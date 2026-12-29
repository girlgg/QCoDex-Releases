#include "model_materials.hpp"
#include "widgets.hpp"
#include <qcodex/preview/rendering.hpp>
#include <qcodex/composition/model.hpp>
#include <qcodex/localization/catalog.hpp>
#include <misc/cpp/imgui_stdlib.h>
#include <algorithm>
#include <cctype>
#include <charconv>
#include <unordered_map>

namespace qcodex::desktop {
    std::optional<names::IDictionary::LookupKey> material_label_key(
        const asset::SourceReceipt &receipt, std::string_view text, std::optional<std::uint32_t> index) {
        if (receipt.label_domain.empty()) {
            return {};
        }
        if (index) {
            const auto baseline = std::ranges::find(receipt.label_baseline,
                asset::LabelTarget{asset::LabelKind::material, *index},
                &asset::LabelBaseline::target);
            if (baseline != receipt.label_baseline.end()) {
                if (baseline->value || !baseline->key) {
                    return {};
                }
                return names::IDictionary::LookupKey{receipt.label_domain, *baseline->key};
            }
        }
        if (text.starts_with("0x") || text.starts_with("0X")) {
            text.remove_prefix(2);
        }
        std::uint64_t key;
        const auto parsed = std::from_chars(text.data(), text.data() + text.size(), key, 16);
        if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size()) {
            return {};
        }
        return names::IDictionary::LookupKey{receipt.label_domain, key & 0x7fffffffffffffffULL};
    }
    void ModelMaterials::apply_names(const names::Snapshot &snapshot) {
        std::size_t index = 0;
        for (auto &row : rows) {
            if (row.lookup) {
                const auto &name = snapshot.names[index++];
                row.name = name ? name->name : std::string{};
            }
        }
    }
    void ModelMaterials::publish(const preview::PreparedGeometry &geometry) {
        const auto &document = geometry.composition_source;
        auto previous = std::move(rows);
        const auto previous_selected = std::exchange(selected, {});
        const auto previous_solo = std::exchange(solo, {});
        rows.clear();
        groups.clear();
        mesh_rows.assign(geometry.material_slots.size(), std::nullopt);
        if (document && document->parts.size() != geometry.composition_parts.size()) {
            return;
        }
        const auto count = document ? document->parts.size() : 1;
        std::vector<std::vector<std::optional<std::size_t>>> slots(count);
        for (std::size_t part = 0; part < count; ++part) {
            const auto &prepared = document ? geometry.composition_parts[part] : geometry;
            const auto &source = prepared.model_source;
            const auto &projection = prepared.preview_source;
            if ((!source && !projection) || (document && document->parts[part].placement_error)) {
                continue;
            }
            const asset::SourceReceipt &receipt = source ? static_cast<const asset::SourceReceipt &>(*source)
                                                         : static_cast<const asset::SourceReceipt &>(*projection);
            const auto &asset = source ? source->asset : projection->asset;
            const auto &keys = source ? source->model.material_keys : projection->scene.material_keys;
            const auto lod = source ? source->model.selected_lod : projection->selected_lod.value_or(0);
            std::string_view role;
            if (document) {
                role = "ui.AssemblyPane.part";
                if (const auto *character = std::get_if<composition::CharacterSelection>(&document->selection)) {
                    if (character->head_asset_id == asset.asset_id) {
                        role = "message.characters-controller.head";
                    } else if (character->body_asset_id == asset.asset_id) {
                        role = "message.characters-controller.body";
                    }
                }
            }
            Group group{asset.asset_id,
                document ? document->parts[part].name() : std::string{},
                part,
                rows.size(),
                rows.size(),
                role};
            auto &local = slots[part];
            local.resize(keys.size());
            std::unordered_map<std::string, std::size_t> by_key;
            const auto add = [&](std::uint32_t slot, std::uint32_t level, const std::string &key) {
                if (key.empty()) {
                    return;
                }
                const auto [entry, inserted] = by_key.try_emplace(key, rows.size());
                if (inserted) {
                    rows.push_back({key, {}, {slot, level, part}});
                    rows.back().lookup = material_label_key(receipt, key);
                }
                local[slot] = entry->second;
            };
            if (source) {
                for (const auto &level : source->model.lods) {
                    const auto end = std::min(std::size_t(level.surface_start) + level.surface_count, keys.size());
                    for (std::uint32_t slot = level.surface_start; slot < end; ++slot) {
                        if (keys[slot]) {
                            add(slot, level.index, *keys[slot]);
                        }
                    }
                }
            } else {
                for (std::uint32_t slot = 0; slot < keys.size(); ++slot) {
                    if (keys[slot]) {
                        add(slot, lod, *keys[slot]);
                    }
                }
            }
            const auto &appearance = source ? source->appearance : projection->appearance;
            if (appearance) {
                for (const auto &binding : appearance->model_slots) {
                    if (!binding.material || *binding.material >= appearance->materials.size() ||
                        binding.slot >= keys.size()) {
                        continue;
                    }
                    const auto &material = appearance->materials[*binding.material];
                    if (!local[binding.slot]) {
                        add(binding.slot, lod, material.logical_key);
                    }
                    if (local[binding.slot] && material.name && !material.name->empty()) {
                        auto &row = rows[*local[binding.slot]];
                        row.name = *material.name;
                        row.lookup = material_label_key(receipt, row.key, *binding.material);
                    }
                }
            }
            for (const auto &mesh : prepared.material_slots) {
                if (mesh.slot < local.size() && local[mesh.slot]) {
                    auto &row = rows[*local[mesh.slot]];
                    if (!row.current) {
                        row.current = Binding{mesh.slot, lod, part};
                    }
                }
            }
            group.end = rows.size();
            if (group.first != group.end) {
                groups.push_back(std::move(group));
            }
        }
        // 组装会重编号槽和网格，需从原部件逐网格反查；不能把合并后的槽当作局部材质槽。
        for (const auto &mesh : geometry.material_slots) {
            const auto part = mesh.source_part;
            if (part >= slots.size() || mesh.mesh >= mesh_rows.size()) {
                continue;
            }
            const auto &local = document ? geometry.composition_parts[part] : geometry;
            if (mesh.source_mesh < local.material_slots.size()) {
                const auto slot = local.material_slots[mesh.source_mesh].slot;
                if (slot < slots[part].size()) {
                    mesh_rows[mesh.mesh] = slots[part][slot];
                }
            }
        }
        if (previous.size() == rows.size() && std::ranges::equal(previous, rows, [](const Row &a, const Row &b) {
            return a.key == b.key && a.first.part == b.first.part;
        })) {
            for (std::size_t i = 0; i < rows.size(); ++i) {
                rows[i].hidden = previous[i].hidden;
                rows[i].highlighted = previous[i].highlighted;
            }
            selected = previous_selected;
            solo = previous_solo;
        }
    }

    bool ModelMaterials::visible(std::size_t row) const {
        return solo ? *solo == row : !rows[row].hidden;
    }

    std::vector<render::MeshViewState> ModelMaterials::mesh_states() const {
        std::vector<render::MeshViewState> result(mesh_rows.size());
        bool changed = false;
        for (std::size_t i = 0; i < mesh_rows.size(); ++i) {
            const auto row = mesh_rows[i];
            auto &state = result[i];
            state.visible = row ? visible(*row) : !solo;
            state.highlighted = state.visible && row && rows[*row].highlighted;
            changed |= !state.visible || state.highlighted;
        }
        if (!changed) {
            result.clear();
        }
        return result;
    }

    ModelMaterials::Actions ModelMaterials::apply(Operation action, std::size_t index) {
        Actions result;
        if (action == Operation::reset) {
            solo.reset();
            for (auto &row : rows) {
                row.hidden = false;
                row.highlighted = false;
            }
            result.display_changed = true;
            return result;
        }
        if (index >= rows.size()) {
            return result;
        }
        auto &row = rows[index];
        if (action == Operation::select || action == Operation::open) {
            selected = index;
            if (action == Operation::open) {
                result.open = row.current.value_or(row.first);
            }
            return result;
        }
        if (action == Operation::visibility) {
            row.hidden = !row.hidden;
        } else if (action == Operation::isolate) {
            if (solo == index) {
                solo.reset();
            } else {
                solo = index;
            }
        } else if (action == Operation::highlight) {
            row.highlighted = !row.highlighted;
        }
        result.display_changed = true;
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
        const bool search_changed =
            ImGui::InputTextWithHint("##material-search", text("ui.PreviewTab.search_materials").c_str(), &search);
        ImGui::SameLine();
        ImGui::BeginDisabled(!solo && std::ranges::none_of(rows, [](const auto &row) {
            return row.hidden || row.highlighted;
        }));
        if (ui::tool_button("##material-reset",
                ui::Icon::refresh,
                text("ui.ViewportMaterialSlots.restore_material_visibility").c_str())) {
            actions = apply(Operation::reset);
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
            const auto hide = text("ui.PreviewTab.hide_material");
            const auto show = text("ui.PreviewTab.show_material");
            const auto isolate = text("ui.PreviewTab.isolate_material");
            const auto leave_isolate = text("ui.PreviewTab.leave_material_isolation");
            const auto highlight = text("ui.PreviewTab.highlight_material");
            const auto unhighlight = text("ui.PreviewTab.unhighlight_material");
            constexpr float icon_gap = 1.0F;
            const ImVec2 icon_size{button_size, button_size};
            const float name_width = std::max(1.0F, ImGui::GetContentRegionAvail().x - 3.0F * (button_size + icon_gap));
            bool any = false;
            std::vector<std::size_t> filtered;
            for (const auto &group : groups) {
                filtered.clear();
                const auto title = group.role.empty() ? std::string{} : text(group.role);
                const bool all = search.empty() || matches(group.name) || matches(title);
                for (std::size_t index = group.first; index < group.end; ++index) {
                    if (all || matches(rows[index].key) || matches(rows[index].name)) {
                        filtered.push_back(index);
                    }
                }
                if (filtered.empty()) {
                    continue;
                }
                any = true;
                if (!group.role.empty()) {
                    if (!search.empty()) {
                        ImGui::SetNextItemOpen(true, ImGuiCond_Always);
                    }
                    const auto caption = title + " (" + std::to_string(filtered.size()) + ") · " +
                        (group.name.empty() ? group.asset_id : group.name);
                    const auto label = caption + "###part-" + std::to_string(group.part);
                    const bool expanded = ImGui::CollapsingHeader(label.c_str(), ImGuiTreeNodeFlags_DefaultOpen);
                    ImGui::SetItemTooltip("%s", caption.c_str());
                    if (!expanded) {
                        continue;
                    }
                }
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
                            apply(Operation::select, index);
                            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) ||
                                ImGui::IsKeyPressed(ImGuiKey_Enter)) {
                                actions = apply(Operation::open, index);
                            }
                        }
                        if (ImGui::IsItemVisible()) {
                            const auto color =
                                ImGui::GetColorU32(visible(index) ? ImGuiCol_Text : ImGuiCol_TextDisabled);
                            auto &draw = *ImGui::GetWindowDrawList();
                            draw.PushClipRect(origin, {origin.x + name_width, origin.y + button_size}, true);
                            draw.AddText(
                                {origin.x + 2.0F, origin.y + ImGui::GetStyle().FramePadding.y}, color, name.c_str());
                            draw.PopClipRect();
                        }
                        if (row.name.empty()) {
                            ImGui::SetItemTooltip("%s", row.key.c_str());
                        } else {
                            ImGui::SetItemTooltip("%s\n%s", row.name.c_str(), row.key.c_str());
                        }
                        ImGui::SameLine(0.0F, icon_gap);
                        if (ui::tool_button("##visible",
                                row.hidden ? ui::Icon::eye_off : ui::Icon::eye,
                                (row.hidden ? show : hide).c_str(),
                                1.0F,
                                row.hidden,
                                icon_size)) {
                            actions = apply(Operation::visibility, index);
                        }
                        ImGui::SameLine(0.0F, icon_gap);
                        if (ui::tool_button("##solo",
                                ui::Icon::isolate,
                                (solo == index ? leave_isolate : isolate).c_str(),
                                1.0F,
                                solo == index,
                                icon_size)) {
                            actions = apply(Operation::isolate, index);
                        }
                        ImGui::SameLine(0.0F, icon_gap);
                        if (ui::tool_button("##highlight",
                                ui::Icon::highlighter,
                                (row.highlighted ? unhighlight : highlight).c_str(),
                                1.0F,
                                row.highlighted,
                                icon_size)) {
                            actions = apply(Operation::highlight, index);
                        }
                        ImGui::PopID();
                    }
                }
            }
            if (!any) {
                ImGui::TextDisabled("%s", text("ui.PreviewTab.no_matching_materials").c_str());
            }
        }
        ImGui::EndChild();
        return actions;
    }
}
