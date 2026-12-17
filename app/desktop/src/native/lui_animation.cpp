#include "lui_tab.hpp"
#include <qcodex/localization/catalog.hpp>
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <format>

namespace qcodex::desktop {
    namespace {
        std::string display_value(const std::array<double, 3> &value, unsigned channels, std::string_view property) {
            if (property == "Blend_Mode") {
                return value[0] == 2 ? "addWithAlpha" : value[0] == 1 ? "multiply" : "normal";
            }
            if (channels == 3) {
                const auto byte = [&](int i) {
                    return static_cast<unsigned>(std::round(std::clamp(value[i], 0., 1.) * 255));
                };
                return std::format("#{:02X}{:02X}{:02X}", byte(0), byte(1), byte(2));
            }
            if (channels == 2) {
                return std::format("{:.2f}, {:.2f}", value[0], value[1]);
            }
            return std::format("{:.3f}", value[0]);
        }
        std::string short_name(const std::string &name) {
            if (name.starts_with("hash:0:")) {
                return name.substr(7, 8);
            }
            return name;
        }
    }

    const lui::WidgetTree &LuiTab::compose_pointer(const lui::WidgetTree &base) {
        if (!hover_enabled || still || wireframe || task.valid()) {
            if (pointer_frame) {
                pointer_frame.reset();
                pointer_tracks.clear();
                hovered.reset();
                pressed.reset();
                sample_dirty = true;
            }
            return base;
        }
        if (!pointer_frame) {
            pointer_frame = base;
            // 原脚本可能已构造为 ButtonOver。仅在预览开启期间用已登记的 ButtonUp 展示离开态。
            for (std::size_t i = 0; i < base.nodes.size(); ++i) {
                const auto &node = base.nodes[i];
                if (node.hover_clip && node.release_clip && !node.tab_index &&
                    !base.animations[*node.hover_clip].dormant) {
                    const auto &idle = base.animations[*node.release_clip];
                    pointer_tracks[i] = {idle, idle.duration};
                }
            }
            sample_dirty = true;
        }
        auto &frame = *pointer_frame;
        bool refresh = sample_dirty || dirty || preparing.valid() || pending_canvas;
        if (!frozen && !dirty && !preparing.valid() && !pending_canvas) {
            for (auto &[owner, track] : pointer_tracks) {
                if (track.time < track.clip.duration) {
                    track.time = std::min(track.clip.duration, track.time + ImGui::GetIO().DeltaTime * 1000.);
                    refresh = true;
                }
            }
        }
        if (refresh) {
            sample_dirty = true;
            for (std::size_t i = 0; i < base.nodes.size(); ++i) {
                frame.nodes[i].inputs = base.nodes[i].inputs;
                frame.nodes[i].image = base.nodes[i].image;
            }
            for (const auto &[owner, track] : pointer_tracks) {
                lui::overlay_visual(frame, track.clip, track.time);
            }
            if (!lui::compute_layout(frame)) {
                hover_enabled = false;
                return base;
            }
        }
        return frame;
    }

    void LuiTab::update_pointer(const lui::WidgetTree &frame, std::optional<std::size_t> target) {
        if (!pointer_frame || frozen || still || !hover_enabled || dirty || preparing.valid() || pending_canvas) {
            return;
        }
        auto down = pressed;
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) || target != hovered) {
            down.reset();
        }
        if (target && frame.nodes[*target].press_clip && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            down = target;
        }
        if (hovered == target && down == pressed) {
            return;
        }
        const auto start = [&](std::size_t owner, std::optional<std::size_t> index) {
            if (!index) {
                pointer_tracks.erase(owner);
                return;
            }
            auto &track = pointer_tracks[owner];
            track = {frame.animations[*index], 0};
            lui::start_transition(frame, track.clip);
        };
        if (hovered && hovered != target) {
            const auto &node = frame.nodes[*hovered];
            const bool active_tab = node.tab_index && node.tab_index == frame.nodes[parents[*hovered]].active_tab;
            start(*hovered, active_tab ? std::nullopt : node.release_clip);
        }
        if (target) {
            const auto &node = frame.nodes[*target];
            start(*target, down ? node.press_clip : node.hover_clip);
        }
        hovered = target;
        pressed = down;
        sample_dirty = true;
    }

    void LuiTab::stop_animation() {
        visual_owner.reset();
        visual_tab.reset();
        playing = false;
        animation_error = false;
        if (still) {
            preview = std::move(*still);
            still.reset();
            if (preparing.valid() || pending_canvas) {
                dirty = true;
            }
            sample_dirty = true;
        }
    }

    void LuiTab::sample(double time) {
        if (!still) {
            return;
        }
        const auto &clip = preview.animations[clip_index];
        playhead = std::clamp(time, 0., clip.duration);
        animation_error = !lui::sample_animation(*still, clip, playhead, preview);
        if (animation_error) {
            playing = false;
            preview.nodes = still->nodes;
            preview.extent = still->extent;
            preview.draw_order = still->draw_order;
        }
        sample_dirty = true;
    }

    void LuiTab::animation_details(const std::string &language) {
        const auto &clip = preview.animations[clip_index];
        const auto &track = clip.segments[segment_index];
        const auto *current_key = &track;
        for (const auto &candidate : clip.segments) {
            if (candidate.target == track.target && candidate.property == track.property &&
                candidate.start <= playhead) {
                current_key = &candidate;
            }
        }
        const auto &key = *current_key;
        if (key.target != selected) {
            return;
        }
        const auto tr = [&](const char *name) {
            return localization::translate(name, language);
        };
        ImGui::SeparatorText(tr("ui.Lui.sample").c_str());
        std::array<double, 3> current{};
        if (key.channels && lui::animation_value(preview.nodes[selected], key.property, current)) {
            ImGui::TextWrapped("%s   %s    %.1f ms",
                key.property.c_str(),
                display_value(current, key.channels, key.property).c_str(),
                playhead);
            ImGui::TextWrapped("%s  ->  %s    %.0f ms",
                display_value(key.from, key.channels, key.property).c_str(),
                display_value(key.to, key.channels, key.property).c_str(),
                key.duration);
            if (key.discrete) {
                ImGui::TextDisabled("%s", tr("ui.Lui.discrete").c_str());
            } else if (key.easing >= 0 && key.easing <= 6) {
                ImGui::TextDisabled("%s %d", tr("ui.Lui.easing").c_str(), key.easing);
            } else {
                ImGui::TextDisabled("%s", tr("ui.Lui.linear").c_str());
            }
        } else {
            ImGui::TextWrapped("%s  %s   %s", key.property.c_str(), key.raw.c_str(), tr("ui.Lui.recordOnly").c_str());
        }
        if (key.continuation) {
            ImGui::TextDisabled("%s   %.1f ms", tr("ui.Lui.continuation").c_str(), key.start);
        }
        if (key.period > 0) {
            ImGui::TextDisabled("%s   %.1f ms", tr("ui.Lui.loop").c_str(), key.period);
        }
        if (key.callback && !key.discrete) {
            ImGui::TextDisabled("%s", tr("ui.Lui.noReplay").c_str());
        }
        if (!preview.nodes[selected].layout.visible) {
            ImGui::TextDisabled("%s", tr("ui.Lui.hidden").c_str());
        }
        ImGui::TextDisabled("%s", clip.name.c_str());
        ImGui::SetItemTooltip("%s", key.source.c_str());
        ImGui::Separator();
    }

    void LuiTab::visual_properties(const std::string &language) {
        const auto tr = [&](const char *name) {
            return localization::translate(name, language);
        };
        const auto &base = still ? *still : preview;
        const auto &node = base.nodes[selected];
        auto manager = selected;
        while (manager && !base.nodes[manager].active_tab) {
            manager = parents[manager];
        }
        const auto &tabs = base.nodes[manager];
        const bool has_tabs = tabs.active_tab.has_value();
        const bool has_states = !node.visual_clips.empty();
        if (!has_tabs && !has_states && node.states.empty()) {
            return;
        }
        if (!ImGui::CollapsingHeader(tr("ui.Lui.visual").c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
            return;
        }
        std::optional<lui::AnimationClip> next;
        std::optional<std::size_t> target;
        if (has_tabs) {
            const auto caption = [&](std::size_t index) {
                const auto &tab = base.nodes[index];
                for (auto child : tab.children) {
                    const auto &label = base.nodes[child];
                    if (label.type == "UIText" || label.type == "UIStyledText") {
                        auto value = display_text(child, language);
                        if (!value.empty()) {
                            return tab.name + "  ·  " + value;
                        }
                    }
                }
                return tab.name;
            };
            const auto active = std::ranges::find_if(tabs.children, [&](auto child) {
                return visual_owner == manager && visual_tab ? child == *visual_tab
                                                             : base.nodes[child].tab_index == tabs.active_tab;
            });
            if (active != tabs.children.end()) {
                ImGui::SetNextItemWidth(-1);
                if (ImGui::BeginCombo("##tabs", caption(*active).c_str())) {
                    for (auto child : tabs.children) {
                        const auto &tab = base.nodes[child];
                        if (!tab.tab_index || !tab.inputs.visible) {
                            continue;
                        }
                        lui::AnimationClip option;
                        const auto status = lui::tab_appearance(base, manager, child, option);
                        const bool supported = status == lui::TabAppearance::ready;
                        auto description = caption(child);
                        if (tab.disabled) {
                            description += "  ·  " + tr("ui.Lui.disabledTab");
                        }
                        if (!supported) {
                            const auto reason = status == lui::TabAppearance::unavailable ? "ui.Lui.unavailableTab"
                                : status == lui::TabAppearance::incompatible              ? "ui.Lui.incompatibleTab"
                                : status == lui::TabAppearance::missing_sequence          ? "ui.Lui.noTabSequence"
                                                                                          : "ui.Lui.noTabTracks";
                            description += "  ·  " + tr(reason);
                        }
                        ImGui::PushID(static_cast<int>(child));
                        if (ImGui::Selectable(
                                description.c_str(), *active == child, supported ? 0 : ImGuiSelectableFlags_Disabled)) {
                            next = std::move(option);
                            target = child;
                        }
                        if (!tab.tab_reference.empty()) {
                            ImGui::SetItemTooltip("focusFunction  %s", tab.tab_reference.c_str());
                        }
                        ImGui::PopID();
                    }
                    ImGui::EndCombo();
                }
                ImGui::TextDisabled("%s", tr("ui.Lui.appearanceOnly").c_str());
            }
        }
        if (has_states) {
            const auto label = visual_owner == selected && !visual_tab ? short_name(preview.animations.back().name)
                                                                       : tr("ui.Lui.selectVisual");
            ImGui::SetNextItemWidth(-1);
            if (ImGui::BeginCombo("##visual", label.c_str())) {
                for (const auto &[name, index] : node.visual_clips) {
                    const auto &clip = base.animations[index];
                    const auto option_label = std::format("{}    {:.0f} ms", short_name(name), clip.duration);
                    ImGui::PushID(static_cast<int>(index));
                    if (ImGui::Selectable(option_label.c_str(),
                            visual_owner == selected && !visual_tab && preview.animations.back().name == name)) {
                        next = clip;
                        next->name = name;
                        next->owner = selected;
                        next->dormant = false;
                    }
                    ImGui::SetItemTooltip("%s  %s", clip.name.c_str(), clip.source.c_str());
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }
        }
        if (has_tabs || has_states) {
            ImGui::Checkbox(tr("ui.Lui.transitions").c_str(), &transitions);
            if (visual_owner) {
                ImGui::SameLine();
                if (ImGui::SmallButton(tr("ui.Lui.resetVisual").c_str())) {
                    stop_animation();
                    return;
                }
            }
        }
        const auto &refs = has_tabs && node.states.empty() ? tabs : node;
        if ((!refs.states.empty() ||
                std::ranges::any_of(refs.history,
                    [](const auto &call) {
            return call.group == "event" && call.method.ends_with("EventHandler");
        })) &&
            ImGui::TreeNode(tr("ui.Lui.visualRefs").c_str())) {
            for (const auto &state : refs.states) {
                ImGui::TextWrapped("%s  %s", refs.active_state == state ? "*" : " ", state.c_str());
            }
            for (const auto &call : refs.history) {
                if (call.group == "event" && call.method.ends_with("EventHandler")) {
                    ImGui::TextWrapped("%s", call.value.substr(0, call.value.find(',')).c_str());
                    ImGui::SetItemTooltip("%s  %s", call.method.c_str(), call.source.c_str());
                }
            }
            ImGui::TreePop();
        }
        if (!next) {
            return;
        }
        lui::start_transition(preview, *next);
        if (still) {
            preview = *still;
        } else {
            still = preview;
        }
        visual_owner = next->owner;
        visual_tab = target;
        scope_node = *visual_owner;
        clip_index = preview.animations.size();
        segment_index = 0;
        dirty = dirty || needs_animation_canvas(*next);
        const auto duration = next->duration;
        preview.animations.push_back(std::move(*next));
        looping = false;
        playing = transitions && duration > 0;
        sample(playing ? 0. : duration);
    }

    void LuiTab::animation_panel(const std::string &language) {
        const auto tr = [&](const char *name) {
            return localization::translate(name, language);
        };
        const auto &clips = preview.animations;
        if (!still) {
            scope_node = selected;
        }
        const float list_width = std::clamp(ImGui::GetContentRegionAvail().x * .23f, 165.f, 330.f);
        ImGui::BeginChild("sequences", {list_width, 0}, ImGuiChildFlags_Borders);
        const auto &scope = preview.nodes[scope_node];
        ImGui::TextUnformatted(scope.name.c_str());
        ImGui::Separator();
        const auto inside = [&](std::size_t index) {
            while (index && index != scope_node) {
                index = parents[index];
            }
            return index == scope_node;
        };
        unsigned matched = 0;
        for (const bool dormant : {false, true}) {
            bool header = false, open = true;
            for (std::size_t i = 0; i < clips.size(); ++i) {
                const auto &clip = clips[i];
                if ((visual_owner && i == clip_index) || clip.dormant != dormant) {
                    continue;
                }
                if (!inside(clip.owner) && !std::ranges::any_of(clip.segments, [&](const auto &k) {
                    return inside(k.target);
                })) {
                    continue;
                }
                ++matched;
                if (!header) {
                    header = true;
                    open = ImGui::CollapsingHeader(
                        tr(dormant ? "ui.Lui.registered" : "ui.Lui.triggered").c_str(), ImGuiTreeNodeFlags_DefaultOpen);
                }
                if (!open) {
                    continue;
                }
                const bool supported = std::ranges::any_of(clip.segments, [](const auto &k) {
                    return k.channels > 0;
                });
                ImGui::PushID(static_cast<int>(i));
                const auto caption = std::format("{}  /  {}   {}",
                    preview.nodes[clip.owner].name,
                    (clip.automatic ? tr("ui.Lui.auto") + " " : "") + short_name(clip.name),
                    supported ? std::format("{:.0f} ms", clip.duration) : tr("ui.Lui.recordOnly"));
                if (ImGui::Selectable(caption.c_str(), still && clip_index == i) && !clip.segments.empty()) {
                    if (still) {
                        preview = *still;
                    } else {
                        still = preview;
                    }
                    visual_owner.reset();
                    visual_tab.reset();
                    clip_index = i;
                    const auto &chosen = preview.animations[i];
                    const auto score = [&](const auto &k) {
                        return int(k.channels > 0) * 16 + int(k.target == scope_node) * 8 + int(k.duration > 0) * 4 +
                            int(k.property == "Alpha") * 2;
                    };
                    const auto best = std::ranges::max_element(chosen.segments, {}, score);
                    segment_index = static_cast<std::size_t>(best - chosen.segments.begin());
                    selected = best->target;
                    dirty = dirty || needs_animation_canvas(chosen);
                    reveal = true;
                    property.clear();
                    playing = false;
                    sample(0);
                }
                ImGui::SetItemTooltip("%s  %s", caption.c_str(), preview.animations[i].source.c_str());
                ImGui::PopID();
            }
        }
        if (!matched) {
            ImGui::TextWrapped("%s", tr("ui.Lui.noClips").c_str());
        }
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("timeline");
        if (!still) {
            ImGui::TextWrapped("%s", tr("ui.Lui.selectClip").c_str());
            ImGui::EndChild();
            return;
        }
        const auto &clip = clips[clip_index];
        const auto seek = [&](double to) {
            playing = false;
            sample(to);
        };
        const auto step = 1000. / 60.;
        const auto button = [&](const char *label, const char *tip) {
            const auto clicked = ImGui::SmallButton(label);
            ImGui::SetItemTooltip("%s", tr(tip).c_str());
            ImGui::SameLine();
            return clicked;
        };
        if (button("|<", "ui.Lui.first")) {
            seek(0);
        }
        if (button("<", "ui.Lui.prev")) {
            seek(playhead - step);
        }
        if (button(tr(playing ? "ui.Lui.pause" : "ui.Lui.play").c_str(), "ui.Lui.playPause")) {
            frozen = false;
            if (playhead >= clip.duration) {
                sample(0);
            }
            playing = !playing && clip.duration > 0;
        }
        if (button(">", "ui.Lui.next")) {
            seek(playhead + step);
        }
        if (button(">|", "ui.Lui.last")) {
            seek(clip.duration);
        }
        ImGui::Checkbox(tr("ui.Lui.loop").c_str(), &looping);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5);
        if (ImGui::BeginCombo("##speed", std::format("{}x", rate).c_str())) {
            for (float value : {.1f, .25f, .5f, 1.f, 2.f}) {
                if (ImGui::Selectable(std::format("{}x", value).c_str(), value == rate)) {
                    rate = value;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        float cursor = static_cast<float>(playhead);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6);
        if (ImGui::DragFloat("##time",
                &cursor,
                .5f,
                0,
                static_cast<float>(clip.duration),
                "%.1f ms",
                ImGuiSliderFlags_AlwaysClamp)) {
            seek(cursor);
        }
        ImGui::SameLine();
        ImGui::Text("/ %.0f ms", clip.duration);
        ImGui::SameLine();
        ImGui::TextDisabled("%s", clip.name.c_str());
        ImGui::SetItemTooltip("%s", clip.source.c_str());
        if (animation_error) {
            ImGui::TextWrapped("%s", tr("ui.Lui.invalidSample").c_str());
        }
        const float row = ImGui::GetTextLineHeightWithSpacing();
        const float width = ImGui::GetContentRegionAvail().x;
        const float label = std::min(width * .39f, ImGui::GetFontSize() * 15);
        const float axis = std::max(1.f, width - label - ImGui::GetFontSize() * 6);
        const double span = std::max(1., clip.duration);
        const auto marker = ImGui::GetColorU32(ImVec4(.94f, .34f, .2f, 1));

        std::map<std::pair<std::size_t, std::string>, std::vector<std::size_t>> tracks;
        std::map<std::size_t, std::vector<std::size_t>> groups;
        for (std::size_t i = 0; i < clip.segments.size(); ++i) {
            const auto &segment = clip.segments[i];
            auto &indices = tracks[{segment.target, segment.property}];
            if (indices.empty()) {
                groups[segment.target].push_back(i);
            }
            indices.push_back(i);
        }
        const auto rail = [&](const lui::AnimationSegment *key) {
            auto *draw = ImGui::GetWindowDrawList();
            const auto pos = ImGui::GetCursorScreenPos();
            ImGui::InvisibleButton("##rail", {axis, row});
            if (ImGui::IsItemActive()) {
                seek(std::round((ImGui::GetIO().MousePos.x - pos.x) * span / axis));
            }
            const float middle = pos.y + row * .5f;
            const auto x = [&](double v) {
                return pos.x + static_cast<float>(v / span) * axis;
            };
            for (int j = 0; j <= 4; ++j) {
                const auto tick = span * j / 4;
                draw->AddLine({x(tick), pos.y}, {x(tick), pos.y + row}, ImGui::GetColorU32(ImGuiCol_Border));
                if (!key && (axis > 200 || j % 2 == 0)) {
                    const auto str = std::format("{:g}", tick);
                    const auto size = ImGui::CalcTextSize(str.c_str());
                    draw->AddText({x(tick) - size.x * j / 4, middle - size.y * .5f},
                        ImGui::GetColorU32(ImGuiCol_TextDisabled),
                        str.c_str());
                }
            }
            if (key) {
                for (auto index : tracks.at({key->target, key->property})) {
                    const auto &part = clip.segments[index];
                    const float l = x(part.start), r = x(part.start + part.duration);
                    const auto color = ImGui::GetColorU32(key->channels ? ImGuiCol_CheckMark : ImGuiCol_TextDisabled);
                    draw->AddRectFilled({l, middle - 4}, {r, middle + 4}, ImGui::GetColorU32(ImGuiCol_Header));
                    for (float at : {l, r}) {
                        draw->AddQuadFilled(
                            {at - 5, middle}, {at, middle - 5}, {at + 5, middle}, {at, middle + 5}, color);
                    }
                }
            }
            draw->AddLine({x(playhead), pos.y}, {x(playhead), pos.y + row}, marker, 2);
        };
        ImGui::TextUnformatted(preview.nodes[clip.owner].name.c_str());
        ImGui::SameLine(label);
        rail(nullptr);
        ImGui::BeginChild("tracks", {}, ImGuiChildFlags_None, ImGuiWindowFlags_AlwaysVerticalScrollbar);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6, 1));
        const auto select = [&](std::size_t i) {
            selected = clip.segments[i].target;
            segment_index = i;
            reveal = true;
            property.clear();
        };
        for (const auto &[target_index, indices] : groups) {
            const auto &item = preview.nodes[target_index];
            ImGui::PushID(static_cast<int>(target_index));
            const auto current = clip.segments[segment_index].target == target_index;
            const auto primary = *std::ranges::max_element(indices, {}, [&](auto i) {
                const auto &k = clip.segments[i];
                return int(i == segment_index) * 8 + int(k.channels > 0) * 4 + int(k.property == "Alpha") * 2 +
                    int(k.duration > 0);
            });
            const auto &main = clip.segments[primary];
            const auto flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_NoTreePushOnOpen |
                (current ? ImGuiTreeNodeFlags_Selected : 0) | (indices.size() == 1 ? ImGuiTreeNodeFlags_Leaf : 0);
            ImGui::PushClipRect(ImGui::GetCursorScreenPos(),
                ImVec2(ImGui::GetCursorScreenPos().x + label - 5, ImGui::GetCursorScreenPos().y + row),
                true);
            const bool expanded =
                ImGui::TreeNodeEx("##node", flags, "%s  /  %s", item.name.c_str(), main.property.c_str());
            if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) {
                select(primary);
            }
            ImGui::PopClipRect();
            ImGui::SameLine(label);
            rail(&main);
            ImGui::SameLine();
            std::array<double, 3> sample_value{};
            if (main.channels && lui::animation_value(item, main.property, sample_value)) {
                ImGui::TextUnformatted(display_value(sample_value, main.channels, main.property).c_str());
            } else {
                ImGui::TextDisabled("%s", tr("ui.Lui.recordOnly").c_str());
            }
            if (expanded && indices.size() > 1) {
                for (const auto i : indices) {
                    const auto &key = clip.segments[i];
                    const auto &target = preview.nodes[key.target];
                    ImGui::PushID(static_cast<int>(i));
                    const auto name = "      " + key.property;
                    if (ImGui::Selectable(name.c_str(), i == segment_index, 0, {label - 8, row})) {
                        selected = key.target;
                        segment_index = i;
                        reveal = true;
                        property.clear();
                    }
                    ImGui::SetItemTooltip("%s   %s   %s", name.c_str(), key.raw.c_str(), key.source.c_str());
                    ImGui::SameLine(label);
                    rail(&key);
                    ImGui::SameLine();
                    std::array<double, 3> value{};
                    if (key.channels && lui::animation_value(target, key.property, value)) {
                        ImGui::TextUnformatted(display_value(value, key.channels, key.property).c_str());
                    } else {
                        ImGui::TextDisabled("%s", tr("ui.Lui.recordOnly").c_str());
                    }
                    ImGui::PopID();
                }
            }
            ImGui::PopID();
        }
        ImGui::PopStyleVar();
        ImGui::EndChild();
        ImGui::EndChild();
    }
}
