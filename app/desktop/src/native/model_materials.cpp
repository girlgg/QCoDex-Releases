#include "model_materials.hpp"
#include "widgets.hpp"
#include <qcodex/localization/catalog.hpp>
#include <misc/cpp/imgui_stdlib.h>
#include <algorithm>
#include <cctype>
#include <unordered_map>

namespace qcodex::desktop {
    void ModelMaterials::publish(const asset::SourceModel &source) {
        const auto &model = source.model;
        if (model.material_keys != material_keys) {
            material_keys = model.material_keys;
            slots.assign(material_keys.size(), std::nullopt);
            rows.clear();
            selected.reset();
            solo.reset();
            std::unordered_map<std::string, std::size_t> by_key;
            for (const auto &lod : model.lods) {
                const auto end = std::min(std::size_t(lod.surface_start) + lod.surface_count, material_keys.size());
                for (std::size_t slot = lod.surface_start; slot < end; ++slot) {
                    const auto &key = material_keys[slot];
                    if (!key || key->empty()) {
                        continue;
                    }
                    const auto [entry, inserted] = by_key.try_emplace(*key, rows.size());
                    if (inserted) {
                        rows.push_back({*key, {}, {static_cast<std::uint32_t>(slot), lod.index}});
                    }
                    slots[slot] = entry->second;
                }
            }
        }
        for (auto &row : rows) {
            row.current.reset();
        }
        for (const auto &mesh : model.meshes) {
            if (const auto row = slots[mesh.material_slot]; row && !rows[*row].current) {
                rows[*row].current = Binding{mesh.material_slot, model.selected_lod};
            }
        }
        if (source.appearance) {
            for (const auto &binding : source.appearance->model_slots) {
                if (binding.slot >= slots.size() || !slots[binding.slot] || !binding.material ||
                    *binding.material >= source.appearance->materials.size()) {
                    continue;
                }
                const auto &material = source.appearance->materials[*binding.material];
                if (material.name && !material.name->empty()) {
                    rows[*slots[binding.slot]].name = *material.name;
                }
            }
        }
    }

    bool ModelMaterials::visible(std::size_t row) const {
        return solo ? *solo == row : !rows[row].hidden;
    }

    std::vector<render::MeshViewState> ModelMaterials::mesh_states(const asset::ModelGeometry &model) const {
        std::vector<render::MeshViewState> result(model.meshes.size());
        bool changed = false;
        for (const auto &mesh : model.meshes) {
            const auto row = slots[mesh.material_slot];
            auto &state = result[mesh.surface_index];
            state.visible = row ? visible(*row) : !solo;
            state.highlighted = state.visible && row && rows[*row].highlighted;
            changed |= !state.visible || state.highlighted;
        }
        if (!changed) {
            result.clear();
        }
        return result;
    }

    ModelMaterials::Actions ModelMaterials::draw(std::string_view language) {
        const auto text = [language](std::string_view key) {
            return localization::translate(key, language);
        };
        Actions actions;
        const float button_size = ImGui::GetFrameHeight();
        const float gap = ImGui::GetStyle().ItemSpacing.x;
        ImGui::SetNextItemWidth(-button_size - gap);
        const bool search_changed = ImGui::InputTextWithHint(
            "##material-search", text("ui.PreviewTab.search_materials").c_str(), &search);
        ImGui::SameLine();
        ImGui::BeginDisabled(!solo && std::ranges::none_of(rows, [](const auto &row) {
            return row.hidden || row.highlighted;
        }));
        if (ui::tool_button("##material-reset",
                ui::Icon::refresh,
                text("ui.ViewportMaterialSlots.restore_material_visibility").c_str())) {
            solo.reset();
            for (auto &row : rows) {
                row.hidden = false;
                row.highlighted = false;
            }
            actions.display_changed = true;
        }
        ImGui::EndDisabled();

        const auto lower = [](unsigned char ch) {
            return std::tolower(ch);
        };
        const auto matches = [&](std::string_view value) {
            return !std::ranges::search(value, search, {}, lower, lower).empty();
        };
        if (search_changed) {
            ImGui::SetNextWindowScroll({-1.0F, 0.0F});
        }
        if (ImGui::BeginChild("##model-material-rows")) {
            std::vector<std::size_t> filtered;
            for (std::size_t index = 0; index < rows.size(); ++index) {
                if (search.empty() || matches(rows[index].key) || matches(rows[index].name)) {
                    filtered.push_back(index);
                }
            }
            if (filtered.empty()) {
                ImGui::TextDisabled("%s", text("ui.PreviewTab.no_matching_materials").c_str());
            }
            const auto hide = text("ui.PreviewTab.hide_material");
            const auto show = text("ui.PreviewTab.show_material");
            const auto isolate = text("ui.PreviewTab.isolate_material");
            const auto leave_isolate = text("ui.PreviewTab.leave_material_isolation");
            const auto highlight = text("ui.PreviewTab.highlight_material");
            const auto unhighlight = text("ui.PreviewTab.unhighlight_material");
            constexpr float icon_gap = 1.0F;
            const ImVec2 icon_size{button_size, button_size};
            const float name_width = std::max(1.0F, ImGui::GetContentRegionAvail().x - 3.0F * (button_size + icon_gap));
            ImGuiListClipper clip;
            clip.Begin(static_cast<int>(filtered.size()));
            while (clip.Step()) {
                for (int n = clip.DisplayStart; n < clip.DisplayEnd; ++n) {
                    const auto index = filtered[n];
                    auto &row = rows[index];
                    const auto &name = row.name.empty() ? row.key : row.name;
                    ImGui::PushID(static_cast<int>(index));
                    const auto origin = ImGui::GetCursorScreenPos();
                    if (ImGui::Selectable("##material-name",
                            selected == index,
                            ImGuiSelectableFlags_AllowDoubleClick,
                            {name_width, button_size})) {
                        selected = index;
                        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) || ImGui::IsKeyPressed(ImGuiKey_Enter)) {
                            actions.open = row.current.value_or(row.first);
                        }
                    }
                    if (ImGui::IsItemVisible()) {
                        const auto color = ImGui::GetColorU32(visible(index) ? ImGuiCol_Text : ImGuiCol_TextDisabled);
                        auto &draw = *ImGui::GetWindowDrawList();
                        draw.PushClipRect(origin, {origin.x + name_width, origin.y + button_size}, true);
                        draw.AddText({origin.x + 2.0F, origin.y + ImGui::GetStyle().FramePadding.y}, color, name.c_str());
                        draw.PopClipRect();
                    }
                    ImGui::SetItemTooltip("%s", name.c_str());
                    ImGui::SameLine(0.0F, icon_gap);
                    if (ui::tool_button("##visible",
                            row.hidden ? ui::Icon::eye_off : ui::Icon::eye,
                            (row.hidden ? show : hide).c_str(),
                            1.0F,
                            row.hidden,
                            icon_size)) {
                        row.hidden = !row.hidden;
                        actions.display_changed = true;
                    }
                    ImGui::SameLine(0.0F, icon_gap);
                    if (ui::tool_button("##solo",
                            ui::Icon::isolate,
                            (solo == index ? leave_isolate : isolate).c_str(),
                            1.0F,
                            solo == index,
                            icon_size)) {
                        if (solo == index) {
                            solo.reset();
                        } else {
                            solo = index;
                        }
                        actions.display_changed = true;
                    }
                    ImGui::SameLine(0.0F, icon_gap);
                    if (ui::tool_button("##highlight",
                            ui::Icon::highlighter,
                            (row.highlighted ? unhighlight : highlight).c_str(),
                            1.0F,
                            row.highlighted,
                            icon_size)) {
                        row.highlighted = !row.highlighted;
                        actions.display_changed = true;
                    }
                    ImGui::PopID();
                }
            }
        }
        ImGui::EndChild();
        return actions;
    }
}
