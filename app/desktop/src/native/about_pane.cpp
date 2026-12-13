#include "about_pane.hpp"
#include "native_desktop.hpp"
#include "widgets.hpp"
#include <qcodex/io/file.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/localization/catalog.hpp>
#include <qcodex/localization/message.hpp>
#include <SDL3/SDL.h>
#include <Windows.h>
#include <shellapi.h>
#include <algorithm>
#include <tuple>

namespace qcodex::desktop {
    namespace {
        /// @brief 对应便携包 licenses 目录中的组件及声明文件。
        constexpr struct {
            const char *name;
            const char *license;
            const wchar_t *relative;
        } notice_groups[] = {
            {"Dear ImGui", "MIT", L"desktop/Dear-ImGui.txt"},
            {"SDL3", "zlib", L"desktop/SDL3.txt"},
            {"Autodesk FBX SDK", "", L"fbxsdk"},
            {"Vulkan Headers", "Apache-2.0 OR MIT", L"vulkan"},
            {"Vulkan Memory Allocator", "MIT", L"vma"},
            {"DirectX Shader Compiler", "", L"dxc"},
            {"SPIRV-Tools", "Apache-2.0", L"shader-compiler/spirv-tools"},
            {"SPIRV-Headers", "MIT", L"shader-compiler/spirv-headers"},
            {"SPIRV-Reflect", "Apache-2.0", L"shader-compiler/spirv-reflect"},
            {"Open Image Denoise", "Apache-2.0", L"denoise/oidn"},
            {"NVIDIA CUDA", "", L"denoise/CUDA-LICENSE.txt"},
            {"NVIDIA OptiX", "", L"denoise/OptiX-LICENSE.txt"},
            {"OpenCV / libpng / zlib", "", L"opencv"},
            {"Opus / minimp3", "", L"audio"},
            {"Xiph.Org FLAC", "", L"export"},
            {"RenderDoc", "MIT", L"renderdoc/renderdoc_app.h"},
            {"Tracy", "BSD-3-Clause", L"tracy"},
            {"bcdec", "MIT OR Unlicense", L"bcdec"},
            {"LZ4", "BSD-2-Clause", L"lz4"},
            {"Glaze", "MIT", L"glaze"},
            {"SQLite", "", L"sqlite"},
            {"xxHash", "BSD-2-Clause", L"xxhash"},
            {"Radiance HDR", "MIT", L"radiance"},
            {"Studio Small 09 — Sergej Majboroda / Poly Haven", "CC0-1.0", L"environment"},
            {"ui.AboutDialog.additional_notices", "", L"notices/format-reference-MIT.txt"},
        };

        bool is_notice(const std::filesystem::path &path) {
            auto name = path.filename().wstring();
            std::ranges::transform(name, name.begin(), [](wchar_t letter) {
                return static_cast<wchar_t>(letter >= L'A' && letter <= L'Z' ? letter + (L'a' - L'A') : letter);
            });
            return name.starts_with(L"license") || name.starts_with(L"licence") || name.starts_with(L"copying") ||
                name.starts_with(L"notice") || name.starts_with(L"third-party-programs") ||
                name.ends_with(L"-notices.txt") || name == L"origin.txt";
        }

        std::string component_title(std::string_view name, std::string_view language) {
            return name.starts_with("ui.") ? localization::translate(name, language) : std::string(name);
        }
    }

    AboutPane::AboutPane(std::filesystem::path license_directory) : directory(std::move(license_directory)) {}

    void AboutPane::show() {
        if (!window.visible()) {
            product_requested = true;
            copied_until = 0;
        }
        window.show();
    }

    void AboutPane::hide() {
        window.hide();
    }

    std::optional<std::uint32_t> AboutPane::viewport() const {
        return window.viewport();
    }

    void AboutPane::load_components() {
        components_loaded = true;
        for (const auto &group : notice_groups) {
            Component component{group.name, group.license, {}};
            const auto path = directory / group.relative;
            const auto add_file = [&](const std::filesystem::path &file, const std::filesystem::path &base) {
                std::string filename;
                diagnostics::Failure failure;
                if (io::encode_path(file.lexically_relative(base), filename, failure)) {
                    component.notices.push_back({file, std::move(filename)});
                }
            };
            std::error_code error;
            if (std::filesystem::is_regular_file(path, error)) {
                add_file(path, path.parent_path());
            } else if (std::filesystem::is_directory(path, error)) {
                for (std::filesystem::recursive_directory_iterator entry(path, error), end; !error && entry != end;
                     entry.increment(error)) {
                    if (is_notice(entry->path()) && entry->is_regular_file(error)) {
                        add_file(entry->path(), path);
                    }
                }
            }
            if (!component.notices.empty()) {
                std::ranges::sort(component.notices, {}, [](const Notice &notice) {
                    return std::tuple{!io::filename_equals(notice.path, L"NOTICE.txt"), std::string_view(notice.name)};
                });
                components.push_back(std::move(component));
            }
        }
        choose_notice();
    }

    void AboutPane::choose_notice() {
        notice_preview = Preview::unavailable;
        notice_text.clear();
        open_failed = false;
        if (components.empty()) {
            return;
        }
        const auto &notice = components[component_index].notices[notice_index];
        if (io::filename_equals(notice.path.extension(), L".rtf")) {
            notice_preview = Preview::document;
            return;
        }
        diagnostics::Failure failure;
        if (io::load_text_utf8(notice.path, notice_text, failure)) {
            notice_preview = Preview::text;
        }
    }

    void AboutPane::draw_identity(NativeDesktop &desktop, std::string_view version, std::string_view language) {
        const float scale = ImGui::GetFontSize() / ui::body_size;
        const auto copy = localization::translate("ui.AboutDialog.copy_version", language);
        const auto copied = localization::translate("ui.AboutDialog.version_copied", language);
        const float button_width =
            std::max(ImGui::CalcTextSize(copy.c_str()).x, ImGui::CalcTextSize(copied.c_str()).x) +
            2 * ImGui::GetStyle().FramePadding.x;
        const float icon_size = 48.0F * scale;
        const bool wide = ImGui::GetContentRegionAvail().x >= button_width + 168.0F * scale;
        ImGui::Dummy({0, 4.0F * scale});
        if (ImGui::BeginTable("##about-identity", wide ? 3 : 2, ImGuiTableFlags_NoPadOuterX)) {
            ImGui::TableSetupColumn("icon", ImGuiTableColumnFlags_WidthFixed, icon_size);
            ImGui::TableSetupColumn("product", ImGuiTableColumnFlags_WidthStretch);
            if (wide) {
                ImGui::TableSetupColumn("copy", ImGuiTableColumnFlags_WidthFixed, button_width);
            }
            ImGui::TableNextColumn();
            if (auto *icon = desktop.application_icon()) {
                ImGui::Image(icon->GetTexRef(), {icon_size, icon_size});
            } else {
                ui::icon(ui::Icon::folder, 48.0F);
            }
            ImGui::TableNextColumn();
            ui::heading("QCoDex", 25.0F);
            const auto version_label = localization::render(
                localization::message("ui.AboutDialog.version", {std::string(version)}), language);
            ui::detail(version_label.c_str());
            if (wide) {
                ImGui::TableNextColumn();
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (icon_size - ImGui::GetFrameHeight()) * 0.5F);
            }
            const auto label = (ImGui::GetTime() < copied_until ? copied : copy) + "###about-copy-version";
            if (ImGui::Button(label.c_str(), {button_width, 0}) &&
                SDL_SetClipboardText(("QCoDex " + std::string(version)).c_str())) {
                copied_until = ImGui::GetTime() + 2.0;
            }
            ImGui::EndTable();
        }
        ImGui::Dummy({0, 4.0F * scale});
    }

    void AboutPane::open_path(const std::filesystem::path &path) {
        const auto result = ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        open_failed = reinterpret_cast<std::intptr_t>(result) <= 32;
    }

    void AboutPane::draw_notice(std::string_view language, float height) {
        const auto text = [language](std::string_view id) {
            return localization::translate(id, language);
        };
        const auto &component = components[component_index];
        ui::heading(component_title(component.name, language).c_str(), 17.0F);
        if (!component.license.empty()) {
            ui::detail(component.license.data());
        }
        if (component.notices.size() == 1) {
            ui::detail(component.notices.front().name.c_str());
        } else {
            ImGui::SetNextItemWidth(-1.0F);
            if (ImGui::BeginCombo("##notice-file", component.notices[notice_index].name.c_str())) {
                for (std::size_t index = 0; index < component.notices.size(); ++index) {
                    if (ImGui::Selectable(component.notices[index].name.c_str(), index == notice_index)) {
                        notice_index = index;
                        choose_notice();
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::SetItemTooltip("%s", text("ui.AboutDialog.notice_file").c_str());
        }
        const auto &notice = component.notices[notice_index];
        if (notice_preview == Preview::text) {
            ImGui::PushID(notice.name.c_str());
            ImGui::InputTextMultiline("##license-text",
                notice_text.data(),
                notice_text.size() + 1,
                {-1, height},
                ImGuiInputTextFlags_ReadOnly | ImGuiInputTextFlags_WordWrap);
            ImGui::PopID();
        } else {
            const auto message = notice_preview == Preview::document ? "ui.AboutDialog.original_document"
                                                                     : "ui.AboutDialog.notice_unavailable";
            ui::detail(text(message).c_str());
        }
        const auto file_action = text("ui.AboutDialog.open_original");
        const auto directory_action = text("ui.AboutDialog.open_directory");
        const float action_width = ImGui::CalcTextSize(file_action.c_str()).x +
            ImGui::CalcTextSize(directory_action.c_str()).x + 4.0F * ImGui::GetStyle().FramePadding.x +
            ImGui::GetStyle().ItemSpacing.x;
        const bool inline_actions = action_width <= ImGui::GetContentRegionAvail().x;
        if (ImGui::Button(file_action.c_str())) {
            open_path(notice.path);
        }
        if (inline_actions) {
            ImGui::SameLine();
        }
        if (ImGui::Button(directory_action.c_str())) {
            open_path(directory);
        }
        if (open_failed) {
            ui::detail(text("ui.AboutDialog.open_failed").c_str());
        }
    }

    void AboutPane::draw_licenses(std::string_view language) {
        if (!components_loaded) {
            load_components();
        }
        if (components.empty()) {
            ui::detail(localization::translate("ui.AboutDialog.notice_unavailable", language).c_str());
            return;
        }
        const float scale = ImGui::GetFontSize() / ui::body_size;
        const auto choose_component = [&](std::size_t index) {
            if (component_index != index) {
                component_index = index;
                notice_index = 0;
                choose_notice();
            }
        };
        const float width = ImGui::GetContentRegionAvail().x;
        if (width < 470.0F * scale) {
            ImGui::SetNextItemWidth(-1.0F);
            if (ImGui::BeginCombo("##about-components", component_title(components[component_index].name, language).c_str())) {
                for (std::size_t index = 0; index < components.size(); ++index) {
                    const auto title = component_title(components[index].name, language);
                    if (ImGui::Selectable(title.c_str(), index == component_index)) {
                        choose_component(index);
                    }
                }
                ImGui::EndCombo();
            }
            draw_notice(language, 184.0F * scale);
            return;
        }
        if (ImGui::BeginTable("##about-licenses", 2, ImGuiTableFlags_NoPadOuterX)) {
            ImGui::TableSetupColumn("components", ImGuiTableColumnFlags_WidthFixed, 173.0F * scale);
            ImGui::TableSetupColumn("notice", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableNextColumn();
            if (ImGui::BeginChild("##about-components", {-1.0F, 306.0F * scale}, ImGuiChildFlags_Borders)) {
                for (std::size_t index = 0; index < components.size(); ++index) {
                    ImGui::PushID(static_cast<int>(index));
                    const auto title = component_title(components[index].name, language);
                    if (ui::selectable_row(title.c_str(), index == component_index, ImGuiSelectableFlags_None)) {
                        choose_component(index);
                    }
                    ImGui::SetItemTooltip("%s", title.c_str());
                    ImGui::PopID();
                }
            }
            ImGui::EndChild();
            ImGui::TableNextColumn();
            draw_notice(language, 202.0F * scale);
            ImGui::EndTable();
        }
    }

    void AboutPane::draw(NativeDesktop &desktop, std::string_view version, std::string_view language) {
        if (!window.visible()) {
            return;
        }
        const auto title = localization::translate("ui.Main.about_qcodex", language);
        const auto close = localization::render(localization::message("ui.UiDialog.close", {title}), language);
        if (!window.begin(desktop, title, close, 640.0F)) {
            return;
        }
        draw_identity(desktop, version, language);
        if (ImGui::BeginTabBar("##about-pages", ImGuiTabBarFlags_DrawSelectedOverline)) {
            const auto product = localization::translate("ui.AboutDialog.product", language) + "###about-product";
            if (ImGui::BeginTabItem(product.c_str(), nullptr, product_requested ? ImGuiTabItemFlags_SetSelected : 0)) {
                product_requested = false;
                const float scale = ImGui::GetFontSize() / ui::body_size;
                const auto heading = localization::translate("ui.AboutDialog.workbench", language);
                const auto description = localization::translate("ui.AboutDialog.description", language);
                ImGui::Dummy({0, 4.0F * scale});
                ui::heading(heading.c_str());
                ui::detail(description.c_str());
                ImGui::Dummy({0, 8.0F * scale});
                ImGui::EndTabItem();
            }
            const auto third_party = localization::translate("ui.AboutDialog.third_party", language) + "###about-licenses";
            if (ImGui::BeginTabItem(third_party.c_str())) {
                draw_licenses(language);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        window.end();
    }
}
