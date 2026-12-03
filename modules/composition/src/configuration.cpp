#include <qcodex/composition/configuration.hpp>
#include <qcodex/animation/animation.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <numeric>

namespace qcodex::composition {
    std::optional<ViewmodelHandMounts> viewmodel_hand_mounts(const asset::SkeletonData &skeleton) {
        const auto unique = [&](std::string_view name) -> std::optional<std::uint32_t> {
            std::optional<std::uint32_t> result;
            for (std::uint32_t n = 0; n < skeleton.bones.size(); ++n) {
                if (skeleton.bones[n].name == name) {
                    if (result) {
                        return {};
                    }
                    result = n;
                }
            }
            return result;
        };
        const auto left = unique("tag_weapon_left");
        const auto right = unique("tag_weapon_right");
        const auto left_branch = unique("j_clavicle_le");
        if (!left || !right || !left_branch || !unique("tag_camera")) {
            return {};
        }
        const auto in_left_branch = [&](std::uint32_t bone) {
            for (std::optional<std::uint32_t> index = bone; index && *index < skeleton.bones.size();) {
                if (*index == *left_branch) {
                    return true;
                }
                const auto parent = skeleton.bones[*index].parent;
                if (parent && *parent >= *index) {
                    break;
                }
                index = parent;
            }
            return false;
        };
        if (!in_left_branch(*left) || in_left_branch(*right)) {
            return {};
        }
        return ViewmodelHandMounts{*left, *right, *left_branch};
    }

    static bool assemble_placements(const ModelConfiguration &config,
        std::span<const std::shared_ptr<const ModelDocument>> inputs,
        ConfigurationAssembly &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        bool infer_base) {
        ConfigurationAssembly result;
        result.placements.resize(inputs.size());
        const auto reject = [&](std::size_t n, std::string code, localization::Text message) {
            result.placements[n].issue = asset::DataDiagnostic{std::move(code), std::move(message)};
        };
        for (std::size_t n = 0; n < inputs.size(); ++n) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (!inputs[n]) {
                reject(n, "model_not_loaded", "模型尚未读取成功");
                continue;
            }
            if (!inputs[n]->verify(failure)) {
                return false;
            }
            const auto &model = *inputs[n];
            if (model.identity != config.identity) {
                reject(n, "model_identity_mismatch", "模型与当前配置的游戏版本不一致");
            } else if (!model.skeleton || !model.skeleton->bind_pose_verified) {
                reject(n, "skeleton_unavailable", "模型没有已核验参考姿态的骨架");
            } else if (!model.skeleton->validate(failure)) {
                return false;
            } else if (std::ranges::any_of(model.parts, [](const auto &part) {
                return part.placement_error.has_value();
            })) {
                reject(n, "source_assembly_incomplete", "原生组装仍有未放置的部件，请先解决来源中的组装问题");
            }
            if (model.skeleton && !model.skeleton->bones.empty()) {
                const auto &root = model.skeleton->bones.front();
                result.placements[n].root_identifier = root.identifier;
                result.placements[n].root_name = root.name.value_or(root.identifier);
            }
        }
        std::vector<bool> usable;
        usable.reserve(inputs.size());
        for (const auto &placement : result.placements) {
            usable.push_back(!placement.issue);
        }
        auto base = config.base;
        if (infer_base && std::ranges::none_of(config.inputs, [](const auto &input) {
            return input.parent.has_value();
        })) {
            std::vector<std::size_t> roots;
            for (std::size_t n = 0; n < inputs.size(); ++n) {
                const auto &placement = result.placements[n];
                if (placement.issue) {
                    continue;
                }
                bool attached = false;
                if (!placement.root_identifier.empty() && inputs[n]->skeleton->root_count == 1) {
                    for (std::size_t parent = 0; parent < inputs.size() && !attached; ++parent) {
                        if (parent != n && usable[parent]) {
                            attached = std::ranges::any_of(inputs[parent]->skeleton->bones, [&](const auto &bone) {
                                return bone.identifier == placement.root_identifier;
                            });
                        }
                    }
                }
                if (!attached) {
                    roots.push_back(n);
                }
            }
            if (roots.size() == 1) {
                base = roots.front();
            }
        }
        for (std::size_t n = 0; n < inputs.size(); ++n) {
            auto &placement = result.placements[n];
            if (n == base || placement.issue) {
                continue;
            }
            if (inputs[n]->skeleton->root_count != 1) {
                reject(n, "mount_root_ambiguous", "子模型没有唯一根骨骼，不能自动确定挂载接点");
                continue;
            }
            std::vector<std::pair<std::size_t, std::uint32_t>> candidates;
            const auto &anchor_id = config.inputs[n].parent_anchor.value_or(placement.root_identifier);
            for (std::size_t parent = 0; parent < inputs.size(); ++parent) {
                if (parent == n || !usable[parent]) {
                    continue;
                }
                const auto &bones = inputs[parent]->skeleton->bones;
                for (std::size_t bone = 0; bone < bones.size(); ++bone) {
                    if (!anchor_id.empty() && bones[bone].identifier == anchor_id) {
                        candidates.emplace_back(parent, static_cast<std::uint32_t>(bone));
                        if (std::ranges::find(placement.parent_candidates, parent) ==
                            placement.parent_candidates.end()) {
                            placement.parent_candidates.push_back(parent);
                        }
                    }
                }
            }
            if (config.inputs[n].parent) {
                std::erase_if(candidates, [&](const auto &candidate) {
                    return candidate.first != *config.inputs[n].parent;
                });
            }
            if (candidates.empty()) {
                reject(n,
                    "mount_bone_missing",
                    config.inputs[n].parent_anchor ? "指定的父挂点已不可用"
                                                   : "没有找到与根骨骼「" + placement.root_name + "」同名的父骨骼");
            } else if (candidates.size() != 1) {
                reject(n,
                    "mount_bone_ambiguous",
                    placement.parent_candidates.size() == 1
                        ? "父模型中的骨骼「" + placement.root_name + "」不唯一，不能自动挂载"
                        : "根骨骼「" + placement.root_name + "」有多个挂载候选");
            } else {
                const auto [parent, anchor] = candidates.front();
                placement.parent = parent;
                placement.parent_bone = anchor;
                const auto &parts = inputs[parent]->parts;
                for (std::size_t part = 0; part < parts.size(); ++part) {
                    if (std::ranges::find(parts[part].bone_map, anchor) == parts[part].bone_map.end()) {
                        continue;
                    }
                    if (placement.parent_part) {
                        placement.parent_part.reset();
                        break;
                    }
                    placement.parent_part = part;
                }
            }
        }
        std::vector<std::size_t> order;
        std::vector<bool> placed(inputs.size());
        if (!result.placements[base].issue) {
            order.push_back(base);
            placed[base] = true;
        }
        for (std::size_t pass = 0; pass < inputs.size(); ++pass) {
            for (std::size_t n = 0; n < inputs.size(); ++n) {
                const auto &placement = result.placements[n];
                if (!placed[n] && !placement.issue && placement.parent && placed[*placement.parent]) {
                    placed[n] = true;
                    order.push_back(n);
                }
            }
        }
        for (std::size_t n = 0; n < inputs.size(); ++n) {
            if (!placed[n] && !result.placements[n].issue) {
                reject(n, "mount_not_connected", "挂载链未连接到基础模型，可能存在循环或父模型尚未就绪");
            }
        }
        if (std::ranges::any_of(result.placements, [](const auto &placement) {
            return placement.issue.has_value();
        })) {
            output = std::move(result);
            return true;
        }
        auto document = std::make_shared<ModelDocument>();
        document->identity = config.identity;
        // selection 保留基础输入的原生选择；整个用户配置由 ModelConfiguration 持有，禁止伪造目录引用。
        document->selection = inputs[base]->selection;
        document->name = config.name;
        document->logical_key = "configuration:" + config.id;
        document->rigid_parts_follow_roots = true;
        std::vector<asset::BoneTransform> transforms(inputs.size());
        std::vector<std::vector<std::uint32_t>> maps(inputs.size());
        asset::SkeletonData skeleton;
        skeleton.bind_pose_verified = true;
        std::vector<bool> ordinary;
        for (const auto n : order) {
            const auto &input = *inputs[n];
            const auto &source = *input.skeleton;
            maps[n].resize(source.bones.size());
            const auto &placement = result.placements[n];
            if (const auto parent = placement.parent) {
                const auto anchor = *placement.parent_bone;
                const auto &parent_bone = inputs[*parent]->skeleton->bones[anchor];
                const auto target = animation::compose(transforms[*parent], parent_bone.reference_world);
                transforms[n] = animation::compose(target, animation::inverse(source.bones.front().reference_world));
                maps[n][0] = maps[*parent][anchor];
            }
            for (std::size_t b = n == base ? 0 : 1; b < source.bones.size(); ++b) {
                auto bone = source.bones[b];
                bone.reference_world = animation::compose(transforms[n], bone.reference_world);
                if (bone.parent) {
                    bone.parent = maps[n][*bone.parent];
                }
                if (bone.parent) {
                    bone.local = animation::compose(
                        animation::inverse(skeleton.bones[*bone.parent].reference_world), bone.reference_world);
                } else {
                    bone.local = bone.reference_world;
                }
                maps[n][b] = static_cast<std::uint32_t>(skeleton.bones.size());
                ordinary.push_back(b < source.ordinary_bone_count && (!bone.parent || ordinary[*bone.parent]));
                skeleton.bones.push_back(std::move(bone));
            }
            document->selection_leases.insert(
                document->selection_leases.end(), input.selection_leases.begin(), input.selection_leases.end());
        }
        std::vector<std::uint32_t> sorted;
        if (skeleton.bones.size() > 65536) {
            failure = {"configuration_bone_limit", "组装骨骼数量超过原生蒙皮 joint 的 16 位范围"};
            return false;
        }
        for (int group = 0; group < 3; ++group) {
            for (std::uint32_t b = 0; b < skeleton.bones.size(); ++b) {
                const auto category = !skeleton.bones[b].parent ? 0 : ordinary[b] ? 1 : 2;
                if (category == group) {
                    sorted.push_back(b);
                    skeleton.root_count += group == 0;
                    skeleton.ordinary_bone_count += group < 2;
                }
            }
        }
        std::vector<std::uint32_t> remap(sorted.size());
        auto bones = std::move(skeleton.bones);
        for (std::uint32_t b = 0; b < sorted.size(); ++b) {
            remap[sorted[b]] = b;
            skeleton.bones.push_back(std::move(bones[sorted[b]]));
        }
        for (auto &bone : skeleton.bones) {
            if (bone.parent) {
                bone.parent = remap[*bone.parent];
            }
        }
        for (const auto n : order) {
            for (auto &bone : maps[n]) {
                bone = remap[bone];
            }
            auto &placement = result.placements[n];
            const auto first_part = document->parts.size();
            placement.first_part = first_part;
            for (auto part : inputs[n]->parts) {
                if (part.skeleton() && part.bone_map.size() != part.skeleton()->bones.size()) {
                    failure = {"invalid_bone_map", "来源部件没有完整骨骼映射"};
                    return false;
                }
                for (auto &bone : part.bone_map) {
                    if (bone >= maps[n].size()) {
                        failure = {"invalid_bone_map", "来源部件骨骼映射越界"};
                        return false;
                    }
                    bone = maps[n][bone];
                }
                part.reference = animation::compose(transforms[n], part.reference);
                if (part.mount) {
                    part.mount->parent += first_part;
                } else if (inputs[n]->parts.size() == 1 && placement.parent_part) {
                    const auto parent = *placement.parent;
                    const auto &anchor = inputs[parent]->skeleton->bones[*placement.parent_bone];
                    part.mount =
                        PartMount{*result.placements[parent].first_part + *placement.parent_part, anchor.identifier};
                }
                document->parts.push_back(std::move(part));
            }
            document->scopes.push_back({std::to_string(n), config.inputs[n].label, maps[n]});
        }
        if (!skeleton.validate(failure)) {
            return false;
        }
        document->skeleton = std::move(skeleton);
        if (!document->verify(failure)) {
            return false;
        }
        result.base = base;
        result.model = std::move(document);
        output = std::move(result);
        return true;
    }

    bool assemble_configuration(const ModelConfiguration &config,
        std::span<const std::shared_ptr<const ModelDocument>> inputs,
        ConfigurationAssembly &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        bool infer_base) {
        if (config.version != 1 || inputs.empty() || inputs.size() != config.inputs.size() ||
            config.base >= inputs.size()) {
            failure = {"invalid_model_configuration", "模型配置的版本、基础模型或输入数量无效"};
            return false;
        }
        if (std::ranges::none_of(inputs, [](const auto &input) {
            return input && input->dual_wield.value_or(false);
        })) {
            return assemble_placements(config, inputs, output, failure, stop, infer_base);
        }
        auto expanded = config;
        std::vector<std::shared_ptr<const ModelDocument>> sources(inputs.begin(), inputs.end());
        std::map<std::size_t, std::size_t> left;
        for (std::size_t n = 0; n < inputs.size(); ++n) {
            if (!inputs[n] || !inputs[n]->dual_wield.value_or(false)) {
                continue;
            }
            std::vector<std::pair<std::size_t, ViewmodelHandMounts>> parents;
            for (std::size_t parent = 0; parent < inputs.size(); ++parent) {
                if (parent == n || !inputs[parent] || !inputs[parent]->skeleton ||
                    (config.inputs[n].parent && config.inputs[n].parent != parent)) {
                    continue;
                }
                if (const auto mounts = viewmodel_hand_mounts(*inputs[parent]->skeleton)) {
                    parents.emplace_back(parent, *mounts);
                }
            }
            if (parents.size() != 1) {
                ConfigurationAssembly result;
                result.placements.resize(inputs.size());
                result.placements[n].issue =
                    asset::DataDiagnostic{"dual_wield_mounts_unavailable", "无法在同一套手臂上确定左右武器挂点"};
                output = std::move(result);
                return true;
            }
            const auto [parent, mounts] = parents.front();
            if (infer_base && expanded.base == n) {
                expanded.base = parent;
            }
            const auto &bones = inputs[parent]->skeleton->bones;
            auto &right = expanded.inputs[n];
            right.parent = parent;
            right.parent_anchor = bones[mounts.right].identifier;
            auto other = right;
            other.parent_anchor = bones[mounts.left].identifier;
            left.emplace(n, sources.size());
            expanded.inputs.push_back(std::move(other));
            sources.push_back(inputs[n]);
        }
        ConfigurationAssembly result;
        if (!assemble_placements(expanded, sources, result, failure, stop, infer_base)) {
            return false;
        }
        for (const auto &[index, occurrence] : left) {
            auto &placement = result.placements[occurrence];
            if (placement.issue && !result.placements[index].issue) {
                result.placements[index].issue = std::move(placement.issue);
            }
            if (result.model) {
                result.left_weapons.emplace(index, std::move(placement));
            }
        }
        result.placements.resize(inputs.size());
        output = std::move(result);
        return true;
    }
}
