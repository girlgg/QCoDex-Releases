#include <qcodex/lui/session.hpp>
#include <algorithm>
#include <cmath>
#include <set>

namespace qcodex::lui {
    std::optional<unsigned> blend_index(std::string_view name) {
        if (name.empty() || name == "normal") {
            return 0;
        }
        if (name == "multiply") {
            return 1;
        }
        if (name == "addWithAlpha") {
            return 2;
        }
        return {};
    }
    namespace {
        constexpr std::array<std::string_view, 8> edges{
            "Left_Anchor", "Right_Anchor", "Top_Anchor", "Bottom_Anchor", "Left", "Right", "Top", "Bottom"};
        /// @brief cod-3c tween_values.cpp eased_progress 的二次、三次曲线。未确认编号按线性预览。
        double ease(double x, int mode) {
            const double t = x - 1;
            switch (mode) {
            case 1:
                return x * x;
            case 2:
                return (2 - x) * x;
            case 3:
                return x < .5 ? 2 * x * x : (4 - 2 * x) * x - 1;
            case 4:
                return x * x * x;
            case 5:
                return t * t * t + 1;
            case 6:
                return x < .5 ? 4 * x * x * x : 4 * t * t * t + 1;
            default:
                return x;
            }
        }

        /// @brief 读写使用相同的属性映射，未处理的属性不改静态值。
        template<class Node, class Visitor> unsigned visit(Node &node, std::string_view name, Visitor visit_field) {
            auto &input = node.inputs;
            auto &image = node.image;
            if (name == "RGB") {
                for (unsigned i = 0; i < 3; ++i) {
                    visit_field(input.rgb[i], i);
                }
                return 3;
            }
            if (name == "Scale") {
                for (unsigned i = 0; i < 2; ++i) {
                    visit_field(input.scale[i], i);
                }
                return 2;
            }
            if (name == "Blend_Mode") {
                const auto mode = blend_index(image.blend);
                if (!mode) {
                    return 0;
                }
                double value = *mode;
                visit_field(value, 0);
                if constexpr (!std::is_const_v<Node>) {
                    image.blend = value == 1 ? "multiply" : value == 2 ? "addWithAlpha" : "";
                }
            } else if (name == "Visibility") {
                double hidden = input.visible ? 0. : 1.;
                visit_field(hidden, 0);
                if constexpr (!std::is_const_v<Node>) {
                    input.visible = hidden != 1.;
                }
            } else if (name == "Alpha") {
                visit_field(input.alpha, 0);
            } else if (name == "Brightness") {
                visit_field(input.brightness, 0);
            } else if (name == "Z_Rotation") {
                visit_field(input.rotation_degrees, 0);
            } else if (name == "U_Min") {
                visit_field(image.u_min, 0);
            } else if (name == "U_Max") {
                visit_field(image.u_max, 0);
            } else if (name == "V_Min") {
                visit_field(image.v_min, 0);
            } else if (name == "V_Max") {
                visit_field(image.v_max, 0);
            } else {
                const auto it = std::ranges::find(edges, name);
                if (it == edges.end()) {
                    return 0;
                }
                const auto index = it - edges.begin();
                visit_field(input.bounds[index], 0);
                if constexpr (!std::is_const_v<Node>) {
                    input.written[index] = true;
                }
            }
            return 1;
        }

        // cod-3c tween_update.cpp complete_tween。到达次数上限时停在最后一帧。
        void apply(const AnimationSegment &key, double time, WidgetNode &node, bool automatic) {
            if (!key.channels || time < key.origin) {
                return;
            }
            if (key.period > 0 && (automatic || time > key.origin + key.period)) {
                const auto elapsed = time - key.origin;
                if (key.repetitions >= 0 && elapsed >= key.period * std::max(1, key.repetitions)) {
                    time = key.origin + key.period;
                } else {
                    time = key.origin + std::fmod(elapsed, key.period);
                }
            }
            if (time < key.start) {
                return;
            }
            const auto progress = key.duration > 0 ? std::clamp((time - key.start) / key.duration, 0., 1.) : 1.;
            const auto fraction = key.discrete ? double(progress >= 1.) : ease(progress, key.easing);
            visit(node, key.property, [&](auto &field, unsigned i) {
                field =
                    static_cast<std::remove_reference_t<decltype(field)>>(std::lerp(key.from[i], key.to[i], fraction));
            });
        }

        // 倒序恢复各属性的首次写入前值，避免等待段提前显示构造终态。
        void restore(const AnimationSegment &key, WidgetNode &node) {
            if (key.channels) {
                visit(node, key.property, [&](auto &field, unsigned i) {
                    field = static_cast<std::remove_reference_t<decltype(field)>>(key.from[i]);
                });
            }
        }
    }

    unsigned animation_value(const WidgetNode &node, std::string_view property, std::array<double, 3> &value) {
        return visit(node, property, [&](auto v, unsigned i) {
            value[i] = v;
        });
    }

    void start_transition(const WidgetTree &current, AnimationClip &clip) {
        std::set<std::pair<std::size_t, std::string>> started;
        for (auto &key : clip.segments) {
            if (key.channels && started.emplace(key.target, key.property).second) {
                animation_value(current.nodes[key.target], key.property, key.from);
            }
        }
    }

    TabAppearance tab_appearance(const WidgetTree &tree, std::size_t manager, std::size_t target, AnimationClip &clip) {
        const auto &nodes = tree.nodes;
        if (manager >= nodes.size() || target >= nodes.size() || !nodes[manager].active_tab) {
            return TabAppearance::unavailable;
        }
        const auto &tabs = nodes[manager].children;
        const auto eligible = [&](std::size_t i) {
            // 禁用限制真实焦点，不影响设计器检查已构造的外观。
            return nodes[i].tab_index && nodes[i].inputs.visible;
        };
        const auto source = std::ranges::find_if(tabs, [&](auto i) {
            return eligible(i) && nodes[i].tab_index == nodes[manager].active_tab;
        });
        if (source == tabs.end() || !eligible(target) || std::ranges::find(tabs, target) == tabs.end()) {
            return TabAppearance::unavailable;
        }

        // 只使用初始 focus_tab 实际触发的轨道。按父子关系、名称和类型匹配，歧义时不套用。
        std::map<std::size_t, std::map<std::size_t, std::size_t>> peers;
        for (auto tab : tabs) {
            if (!eligible(tab) || nodes[tab].type != nodes[*source].type) {
                continue;
            }
            auto &mapping = peers[tab];
            mapping.emplace(*source, tab);
            for (const auto &[left, right] : mapping) {
                for (auto child : nodes[left].children) {
                    const auto matches = [&](auto id) {
                        return nodes[id].name == nodes[child].name && nodes[id].type == nodes[child].type;
                    };
                    const auto &children = nodes[right].children;
                    if (std::ranges::count_if(children, matches) == 1 &&
                        std::ranges::count_if(nodes[left].children, matches) == 1) {
                        mapping.emplace(child, *std::ranges::find_if(children, matches));
                    }
                }
            }
        }
        if (!peers.contains(target) || peers.size() < 2) {
            return TabAppearance::incompatible;
        }
        const auto normal = std::ranges::find_if(peers, [&](const auto &pair) {
            return pair.first != *source;
        });
        AnimationClip result;
        result.owner = manager;
        result.name = nodes[target].name;
        // 只匹配选中标签有真实播放记录、其余标签也各自声明的同键序列。
        const auto &owner = nodes[*source];
        const AnimationClip *selected_clip = nullptr;
        for (const auto &[name, index] : owner.visual_clips) {
            const auto &candidate = tree.animations[index];
            if (candidate.dormant) {
                continue;
            }
            const bool shared = std::ranges::all_of(peers, [&](const auto &peer) {
                if (peer.first == *source) {
                    return true;
                }
                const auto &visuals = nodes[peer.first].visual_clips;
                const auto match = visuals.find(name);
                return match != visuals.end() && tree.animations[match->second].dormant;
            });
            if (!shared) {
                continue;
            }
            if (selected_clip && selected_clip->tab_focus == candidate.tab_focus) {
                return TabAppearance::missing_sequence;
            }
            if (!selected_clip || candidate.tab_focus) {
                selected_clip = &candidate;
            }
        }
        if (!selected_clip) {
            return TabAppearance::missing_sequence;
        }
        for (const auto &[tab, mapping] : peers) {
            const auto &animation = *selected_clip;
            for (const auto &key : animation.segments) {
                if (!key.channels || !peers.at(*source).contains(key.target) || !normal->second.contains(key.target) ||
                    !peers.at(target).contains(key.target)) {
                    continue;
                }
                // 仅移植视觉分量，原始内容、文字、图片键和页面引用保持不变。
                if (!mapping.contains(key.target)) {
                    continue;
                }
                auto &part = result.segments.emplace_back(key);
                part.target = mapping.at(key.target);
                part.owner = tab;
                if (tab != target) {
                    const auto idle = tab == *source ? normal->second.at(key.target) : part.target;
                    animation_value(nodes[idle], part.property, part.to);
                }
                result.duration = std::max(result.duration, part.start + part.duration);
            }
        }
        if (result.segments.empty()) {
            return TabAppearance::missing_tracks;
        }
        clip = std::move(result);
        return TabAppearance::ready;
    }

    void overlay_visual(WidgetTree &frame, const AnimationClip &clip, double time) {
        for (const auto &key : clip.segments) {
            if (key.target < frame.nodes.size()) {
                apply(key, time, frame.nodes[key.target], false);
            }
        }
    }

    bool sample_animation(const WidgetTree &base, const AnimationClip &clip, double time, WidgetTree &output) {
        if (output.nodes.size() != base.nodes.size() || !std::isfinite(time)) {
            return false;
        }
        for (const auto &key : clip.segments) {
            if (key.target >= output.nodes.size()) {
                return false;
            }
            auto &node = output.nodes[key.target];
            node.inputs = base.nodes[key.target].inputs;
            node.image = base.nodes[key.target].image;
        }
        for (auto it = clip.segments.rbegin(); it != clip.segments.rend(); ++it) {
            restore(*it, output.nodes[it->target]);
        }
        for (const auto &key : clip.segments) {
            apply(key, time, output.nodes[key.target], false);
        }
        return compute_layout(output);
    }

    bool sample_effects(const WidgetTree &base, double time, const AnimationClip *selected, WidgetTree &output) {
        if (output.nodes.size() != base.nodes.size() || !std::isfinite(time)) {
            return false;
        }
        for (std::size_t i = 0; i < base.nodes.size(); ++i) {
            output.nodes[i].inputs = base.nodes[i].inputs;
            output.nodes[i].image = base.nodes[i].image;
        }
        for (const auto &clip : base.animations) {
            if (!clip.automatic || time < clip.trigger) {
                continue;
            }
            const auto overridden = [&](const AnimationSegment &key) {
                return selected && std::ranges::any_of(selected->segments, [&](const auto &other) {
                    return other.channels && key.target == other.target && key.property == other.property;
                });
            };
            for (auto it = clip.segments.rbegin(); it != clip.segments.rend(); ++it) {
                if (it->target >= output.nodes.size()) {
                    return false;
                }
                if (!overridden(*it)) {
                    restore(*it, output.nodes[it->target]);
                }
            }
            for (const auto &key : clip.segments) {
                if (!overridden(key)) {
                    apply(key, time - clip.trigger, output.nodes[key.target], true);
                }
            }
        }
        return compute_layout(output);
    }
}
