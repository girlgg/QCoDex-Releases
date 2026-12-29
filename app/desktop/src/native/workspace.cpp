#include "workspace.hpp"
#include "shell/legacy_dock.hpp"
#include <qcodex/localization/catalog.hpp>
#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <array>

namespace qcodex::desktop {
    namespace {
        constexpr std::string_view browse_workspace = "browse";
        constexpr std::string_view material_workspace = "material";
        constexpr std::string_view animation_workspace = "animation";
    }

    Workspace::Workspace(const settings::Repository &repository, std::string language)
        : repository(repository), language(std::move(language)), published(repository.initial().workspace) {
        if (published) {
            options = *published;
        } else {
            options.active = browse_workspace;
            migrate = repository.initial().dock.has_value();
        }
    }

    bool Workspace::add(
        PanelType type, std::string instance_id, std::function<void()> draw, std::string title, bool edge_to_edge) {
        if (instance_id.empty() || !draw || std::ranges::find(panes, instance_id, &Pane::id) != panes.end()) {
            return false;
        }
        panes.push_back({type, std::move(instance_id), std::move(draw), std::move(title), edge_to_edge});
        return true;
    }

    void Workspace::show(std::string_view instance_id) {
        if (const auto found = std::ranges::find(panes, instance_id, &Pane::id); found != panes.end()) {
            found->visible = true;
            found->focus = true;
        }
    }

    bool Workspace::add_document(PanelType type, std::string id, std::string title, std::function<void()> draw) {
        if (!add(type, std::move(id), std::move(draw), std::move(title), true)) {
            return false;
        }
        auto &pane = panes.back();
        pane.document = pane.dock_document = pane.visible = pane.focus = true;
        return true;
    }

    void Workspace::update_document_title(std::string_view id, std::string title) {
        if (const auto found = std::ranges::find(panes, id, &Pane::id); found != panes.end() && found->document) {
            found->title = std::move(title);
        }
    }

    std::vector<std::string> Workspace::take_closed_documents() {
        auto result = std::exchange(closed_documents, {});
        std::erase_if(panes, [&](const Pane &pane) {
            return pane.document && std::ranges::find(result, pane.id) != result.end();
        });
        return result;
    }

    void Workspace::hide(std::string_view instance_id) {
        if (const auto found = std::ranges::find(panes, instance_id, &Pane::id); found != panes.end()) {
            if (found->document && found->visible) {
                closed_documents.push_back(found->id);
            }
            found->visible = false;
        }
    }

    bool Workspace::place(std::vector<std::string> instances, bool floating) {
        if (instances.empty() || !std::ranges::all_of(instances, [&](const auto &id) {
            return std::ranges::find(panes, id, &Pane::id) != panes.end();
        })) {
            return false;
        }
        if (floating && (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable) == 0) {
            return false;
        }
        for (const auto &id : instances) {
            show(id);
        }
        if (floating) {
            pending_float = std::move(instances);
        } else {
            pending_redock = std::move(instances);
        }
        return true;
    }

    bool Workspace::redock_viewport(std::uint32_t viewport) {
        bool found = false;
        for (const auto &pane : panes) {
            auto *window = ImGui::FindWindowByName(name(pane).c_str());
            if (pane.visible && window && window->Viewport && window->Viewport->ID == viewport) {
                pending_redock.push_back(pane.id);
                found = true;
            }
        }
        return found;
    }

    std::optional<std::uint32_t> Workspace::viewport(std::string_view instance_id) const {
        const auto pane = std::ranges::find(panes, instance_id, &Pane::id);
        if (pane == panes.end() || !pane->visible) {
            return {};
        }
        if (const auto *window = ImGui::FindWindowByName(name(*pane).c_str());
            window && window->Active && window->Viewport) {
            return window->Viewport->ID;
        }
        return {};
    }

    std::string Workspace::name(const Pane &pane) const {
        const auto title = pane.title.empty() ? pane.type.title : std::string_view(pane.title);
        if (pane.document) {
            auto label = std::string(title);
            for (std::size_t at = 0; (at = label.find("##", at)) != std::string::npos; at += 3) {
                label.replace(at, 1, "＃");
            }
            return label + "###qcodex.panel." + pane.id;
        }
        return text(title) + "###qcodex.panel." + pane.id;
    }

    std::string Workspace::text(std::string_view id) const {
        return localization::translate(id, language);
    }

    void Workspace::restore() {
        ImGui::ClearIniSettings();
        const auto found = options.layouts.find(options.active);
        const auto *layout = found == options.layouts.end() ? nullptr : &found->second;
        if (layout && !layout->docking.empty()) {
            ImGui::LoadIniSettingsFromMemory(layout->docking.data(), layout->docking.size());
            ImGui::ClearWindowSettings("###qcodex.panel.tasks");
            ImGui::ClearWindowSettings("###qcodex.panel.updates");
        }
        for (auto &pane : panes) {
            pane.focus = false;
            if (pane.document) {
                pane.dock_document = true;
                continue;
            }
            if (layout) {
                pane.visible = std::ranges::find(layout->open_panels, pane.id) != layout->open_panels.end();
                if (pane.id == panel_types::sequence_view.id) {
                    pane.visible |= std::ranges::find(layout->open_panels, "timeline") != layout->open_panels.end();
                }
            } else {
                pane.visible = pane.id == panel_types::render.id || pane.type.id == panel_types::assets.id;
                if (options.active == material_workspace) {
                    pane.visible |= pane.type.id == panel_types::material_programs.id;
                } else if (options.active == animation_workspace) {
                    pane.visible =
                        pane.type.id == panel_types::sequence_view.id || pane.type.id == panel_types::assets.id;
                }
            }
        }
        restore_pending = false;
    }

    void Workspace::seed(std::uint32_t root_id) {
        const auto *viewport = ImGui::GetMainViewport();
        ImGui::DockBuilderAddNode(root_id, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(root_id, viewport->WorkSize);
        const auto old = legacy_dock::restore(migrate ? repository.initial().dock : std::nullopt);
        auto center = root_id;
        std::array<ImGuiID, legacy_dock::area_count> areas{};
        const float scale = migrate ? 1.0F : viewport->DpiScale;
        const auto ratio = [scale](double size, float extent) {
            return std::clamp(static_cast<float>(size) * scale / std::max(1.0F, extent), 0.10F, 0.60F);
        };
        areas[0] =
            ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, ratio(old.left, viewport->WorkSize.x), nullptr, &center);
        if (options.active == material_workspace || migrate) {
            areas[1] = ImGui::DockBuilderSplitNode(
                center, ImGuiDir_Right, ratio(old.right, viewport->WorkSize.x), nullptr, &center);
        }
        if (migrate) {
            areas[2] = ImGui::DockBuilderSplitNode(
                center, ImGuiDir_Down, ratio(old.bottom, viewport->WorkSize.y), nullptr, &center);
        }
        areas[3] = center;

        if (migrate) {
            for (int area = 4; area < legacy_dock::area_count; ++area) {
                if (!std::ranges::any_of(old.panels, [area](const auto &panel) {
                    return panel.visible && panel.area == area;
                })) {
                    continue;
                }
                const auto &rect = old.floating[area - 4];
                const auto id = ImGui::DockBuilderAddNode();
                const auto width = std::min(viewport->WorkSize.x, static_cast<float>(rect.width));
                const auto height = std::min(viewport->WorkSize.y, static_cast<float>(rect.height));
                const auto x =
                    std::clamp(static_cast<float>(rect.x), 0.0F, std::max(0.0F, viewport->WorkSize.x - width));
                const auto y =
                    std::clamp(static_cast<float>(rect.y), 0.0F, std::max(0.0F, viewport->WorkSize.y - height));
                ImGui::DockBuilderSetNodePos(id, {viewport->WorkPos.x + x, viewport->WorkPos.y + y});
                ImGui::DockBuilderSetNodeSize(id, {width, height});
                areas[area] = id;
            }
            const auto legacy_order = [&](const Pane &pane) {
                const auto index = legacy_dock::panel_index(pane.id);
                return index >= 0 ? old.panels[index].order : 0;
            };
            std::ranges::stable_sort(panes, {}, legacy_order);
        }

        for (auto &pane : panes) {
            ImGuiID target = center;
            if (pane.type.id == panel_types::assets.id) {
                target = areas[0];
            } else if (pane.type.id == panel_types::material_programs.id && areas[1]) {
                target = areas[1];
            } else if (pane.type.id == panel_types::timeline.id && areas[2]) {
                target = areas[2];
            }
            if (migrate) {
                const auto index = legacy_dock::panel_index(pane.id);
                if (index >= 0) {
                    const auto &panel = old.panels[index];
                    pane.visible = panel.visible;
                    pane.focus = pane.visible && old.focused == index;
                    if (areas[panel.area]) {
                        target = areas[panel.area];
                    }
                }
            }
            ImGui::DockBuilderDockWindow(name(pane).c_str(), target);
        }
        ImGui::DockBuilderFinish(root_id);
        migrate = false;
    }

    void Workspace::snapshot() {
        if (!layout_ready) {
            return;
        }
        auto &layout = options.layouts[options.active];
        std::size_t size = 0;
        const char *text = ImGui::SaveIniSettingsToMemory(&size);
        layout.docking.assign(text, size);
        layout.open_panels.clear();
        for (const auto &pane : panes) {
            if (pane.visible && !pane.document) {
                layout.open_panels.push_back(pane.id);
            }
        }
    }

    void Workspace::switch_to(std::string workspace) {
        if (options.active != workspace) {
            pending_workspace = std::move(workspace);
        }
    }

    void Workspace::draw_view_menu_items() {
        if (ImGui::MenuItem(text("ui.Main.asset_browser").c_str(), nullptr, options.active == browse_workspace)) {
            switch_to(std::string(browse_workspace));
        }
        if (ImGui::MenuItem(text("ui.Main.material_programs").c_str(), nullptr, options.active == material_workspace)) {
            switch_to(std::string(material_workspace));
        }
        if (ImGui::MenuItem(text("ui.Main.animation").c_str(), nullptr, options.active == animation_workspace)) {
            switch_to(std::string(animation_workspace));
        }
        ImGui::Separator();
        for (auto &pane : panes) {
            if (!pane.document) {
                ImGui::MenuItem(name(pane).c_str(), nullptr, &pane.visible);
            }
        }
        ImGui::Separator();
        if (ImGui::MenuItem(text("ui.Main.restore_default_layout").c_str())) {
            options.layouts.erase(options.active);
            layout_ready = false;
            restore_pending = true;
        }
        if (!save_failure.code.empty() && ImGui::MenuItem(text("ui.Main.retry_saving_layout").c_str())) {
            save(save_failure);
        }
    }

    void Workspace::begin_frame() {
        if (pending_workspace) {
            maximized.reset();
            snapshot();
            options.active = std::move(*pending_workspace);
            pending_workspace.reset();
            restore_pending = true;
        }
        if (restore_pending) {
            restore();
        }
    }

    void Workspace::draw() {
        const auto dockspace = ImHashStr("qcodex.workbench");
        if (!ImGui::DockBuilderGetNode(dockspace)) {
            seed(dockspace);
        }
        if (!pending_float.empty()) {
            const auto *main = ImGui::GetMainViewport();
            const float scale = main->DpiScale;
            const auto floating = ImGui::DockBuilderAddNode();
            ImGui::DockBuilderSetNodePos(floating, {main->WorkPos.x + 72.0F * scale, main->WorkPos.y + 72.0F * scale});
            ImGui::DockBuilderSetNodeSize(floating, {640.0F * scale, 450.0F * scale});
            for (const auto &id : pending_float) {
                if (const auto found = std::ranges::find(panes, id, &Pane::id); found != panes.end()) {
                    ImGui::DockBuilderDockWindow(name(*found).c_str(), floating);
                }
            }
            ImGui::DockBuilderFinish(floating);
            pending_float.clear();
        }
        if (!pending_redock.empty()) {
            const auto *central = ImGui::DockBuilderGetCentralNode(dockspace);
            for (const auto &id : pending_redock) {
                if (const auto found = std::ranges::find(panes, id, &Pane::id); found != panes.end()) {
                    ImGui::DockBuilderDockWindow(name(*found).c_str(), central ? central->ID : dockspace);
                }
            }
            pending_redock.clear();
        }
        ImGui::DockSpaceOverViewport(dockspace, ImGui::GetMainViewport());
        for (auto &pane : panes) {
            if (!pane.visible) {
                continue;
            }
            if (std::exchange(pane.focus, false)) {
                ImGui::SetNextWindowFocus();
            }
            ImGuiWindowClass dockable;
            dockable.DockingAlwaysTabBar = true;
            dockable.ViewportFlagsOverrideSet = ImGuiViewportFlags_NoAutoMerge;
            ImGui::SetNextWindowClass(&dockable);
            if (pane.type.id == panel_types::python_console.id) {
                ImGui::SetNextWindowSize({640.0F, 380.0F}, ImGuiCond_FirstUseEver);
            }
            if (pane.edge_to_edge) {
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{});
            }
            if (std::exchange(pane.dock_document, false)) {
                const auto *central = ImGui::DockBuilderGetCentralNode(dockspace);
                ImGui::SetNextWindowDockID(central ? central->ID : dockspace, ImGuiCond_Always);
            }
            const bool draw_content = ImGui::Begin(name(pane).c_str(),
                &pane.visible,
                pane.document ? ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar
                              : ImGuiWindowFlags_None);
            if (pane.edge_to_edge) {
                ImGui::PopStyleVar();
            }
            if (draw_content) {
                if (maximized != pane.id) {
                    pane.draw();
                }
                const bool render_view = pane.document || pane.type.id == panel_types::render.id ||
                    pane.type.id == panel_types::sequence_view.id;
                if (!render_view && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
                    ImGui::IsMouseReleased(ImGuiMouseButton_Right) && !ImGui::IsAnyItemHovered()) {
                    ImGui::OpenPopup("##panel-actions");
                }
                if (ImGui::BeginPopup("##panel-actions")) {
                    const auto *node = ImGui::GetWindowDockNode();
                    if (node && (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable) != 0 &&
                        ImGui::MenuItem(text("ui.Workspace.float_panel").c_str())) {
                        place({pane.id}, true);
                    }
                    if (node && node->Windows.Size > 1 &&
                        (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable) != 0 &&
                        ImGui::MenuItem(text("ui.Workspace.float_group").c_str())) {
                        std::vector<std::string> instances;
                        for (const auto &member : panes) {
                            const auto *window = ImGui::FindWindowByName(name(member).c_str());
                            if (member.visible && window && window->DockNode == node) {
                                instances.push_back(member.id);
                            }
                        }
                        place(std::move(instances), true);
                    }
                    if (ImGui::GetWindowViewport()->ID != ImGui::GetMainViewport()->ID &&
                        ImGui::MenuItem(text("ui.Workspace.dock_to_main").c_str())) {
                        redock_viewport(ImGui::GetWindowViewport()->ID);
                    }
                    if (ImGui::MenuItem(text("ui.Workspace.maximize_panel").c_str())) {
                        maximized = pane.id;
                    }
                    ImGui::EndPopup();
                }
            }
            ImGui::End();
            if (pane.document && !pane.visible) {
                closed_documents.push_back(pane.id);
            }
        }
        if (maximized) {
            const auto id = viewport(*maximized);
            const auto *host = id ? ImGui::FindViewportByID(*id) : nullptr;
            const auto pane = std::ranges::find(panes, *maximized, &Pane::id);
            if (host && pane != panes.end()) {
                ImGui::SetNextWindowViewport(host->ID);
                ImGui::SetNextWindowPos(host->WorkPos);
                ImGui::SetNextWindowSize(host->WorkSize);
                if (ImGui::Begin("###qcodex.maximized-pane",
                        nullptr,
                        ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings |
                            ImGuiWindowFlags_NoDecoration)) {
                    if (ImGui::Button(text("ui.Workspace.restore_panel").c_str())) {
                        maximized.reset();
                    } else {
                        pane->draw();
                    }
                }
                ImGui::End();
            } else {
                maximized.reset();
            }
        }
        layout_ready = true;
        if (std::exchange(ImGui::GetIO().WantSaveIniSettings, false) && save_failure.code.empty()) {
            save(save_failure);
        }
    }

    bool Workspace::save(diagnostics::Failure &failure) {
        snapshot();
        if (!layout_ready || (published && *published == options)) {
            failure = {};
            return true;
        }
        if (!repository.save(options, failure)) {
            return false;
        }
        published = options;
        failure = {};
        return true;
    }
}
