#pragma once
#include <qcodex/preview/rendering.hpp>
#include <qcodex/animation/skinning.hpp>

namespace qcodex::preview {
    /**
     * @brief 将独立模型的逆绑定与共享姿态索引配对。附加项只占调色板，不增加骨架关节。
     * @note 静态预览、动画和序列均按对象及部件顺序追加。顶点已转换到组合空间，
     * 因此源绑定也要施加同样的放置变换。可见性和动画通道始终使用原姿态索引。
     */
    struct PartSkin {
        std::vector<asset::BoneTransform> bind;
        std::vector<std::uint32_t> owners;

        bool append(const composition::ModelDocument &document,
            const composition::ModelPart &part,
            const sequence::ObjectRig *rig,
            std::size_t joint_count,
            diagnostics::Failure &failure) {
            if (!std::holds_alternative<composition::CharacterSelection>(document.selection) || part.placement_error ||
                !part.skeleton() || part.bone_map.empty()) {
                return true;
            }
            const auto &bones = part.skeleton()->bones;
            if (bones.size() != part.bone_map.size() || joint_count + bind.size() + bones.size() > 65536) {
                failure = {"invalid_bone_map", "Character skin palette exceeds its joint range"};
                return false;
            }
            const auto transform = rig ? animation::compose(rig->reference, part.reference) : part.reference;
            for (std::size_t i = 0; i < bones.size(); ++i) {
                auto owner = part.bone_map[i];
                if (rig) {
                    if (owner >= rig->bone_map.size()) {
                        failure = {"invalid_bone_map", "Character skin owner missing from object rig"};
                        return false;
                    }
                    owner = rig->bone_map[owner];
                }
                if (owner >= joint_count) {
                    failure = {"invalid_bone_map", "Character skin owner outside pose"};
                    return false;
                }
                owners.push_back(owner);
                bind.push_back(animation::compose(transform, bones[i].reference_world));
            }
            return true;
        }

        bool extend(std::span<const asset::BoneTransform> worlds,
            std::vector<render::Matrix> &matrices,
            diagnostics::Failure &failure) const {
            if (owners.empty()) {
                return true;
            }
            std::vector<asset::BoneTransform> poses;
            poses.reserve(owners.size());
            for (const auto owner : owners) {
                poses.push_back(worlds[owner]);
            }
            animation::SkinningPalette palette;
            std::vector<render::Matrix> extra;
            if (!animation::SkinningPalette::open(bind, poses, palette, failure) || !palette.matrices(extra, failure)) {
                return false;
            }
            const auto rotations = palette.rotations();
            for (std::size_t i = 0; i < extra.size(); ++i) {
                for (std::size_t axis = 0; axis < 4; ++axis) {
                    extra[i][axis * 4 + 3] = rotations[i][axis];
                }
            }
            matrices.insert(matrices.end(), extra.begin(), extra.end());
            return true;
        }
    };
}
