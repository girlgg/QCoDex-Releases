#include "ebx.hpp"
#include "transform.hpp"

#include <set>

namespace qcodex::asset_readers::frostbite {
    namespace {
        /** @brief 48 字节原始关节记录包含平移、正向统一缩放、四元数和绑定骨架中的有序编号。 */
        bool pose_rows(View rows,
            std::span<asset::SceneTransform> locals,
            EquipmentAttachment *attachment,
            diagnostics::Failure &failure) {
            for (std::size_t at = 0; at < rows.size(); at += 48) {
                const auto bone = little<std::uint32_t>(rows, at + 32);
                if (bone >= locals.size()) {
                    return invalid_content(failure, "Frostbite equipment pose references an absent skeleton joint");
                }
                asset::BoneTransform pose;
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    pose.translation[axis] = std::bit_cast<float>(little<std::uint32_t>(rows, at + axis * 4));
                }
                const auto scale = std::bit_cast<float>(little<std::uint32_t>(rows, at + 12));
                if (!std::isfinite(scale) || scale <= 0.0f) {
                    return unavailable_content(failure, "Frostbite equipment pose scale is not positive and finite");
                }
                for (std::size_t lane = 0; lane < 4; ++lane) {
                    pose.rotation[lane] = std::bit_cast<float>(little<std::uint32_t>(rows, at + 16 + lane * 4));
                }
                if (!pose.validate(failure)) {
                    return false;
                }
                const auto [x, y, z, w] = pose.rotation;
                const auto norm = 2.f / (x * x + y * y + z * z + w * w);
                const asset::SceneTransform local{scale * (1 - norm * (y * y + z * z)),
                    scale * norm * (x * y + z * w),
                    scale * norm * (x * z - y * w),
                    0,
                    scale * norm * (x * y - z * w),
                    scale * (1 - norm * (x * x + z * z)),
                    scale * norm * (y * z + x * w),
                    0,
                    scale * norm * (x * z + y * w),
                    scale * norm * (y * z - x * w),
                    scale * (1 - norm * (x * x + y * y)),
                    0,
                    pose.translation[0],
                    pose.translation[1],
                    pose.translation[2],
                    1};
                if (attachment && attachment->joint == bone &&
                    std::ranges::equal(local, attachment->offset, [](float a, float b) {
                    return std::abs(a - b) <= 0.000001f;
                })) {
                    locals[bone] = compose(locals[bone], local);
                    attachment->used_in_pose = true;
                } else {
                    locals[bone] = local;
                }
            }
            return true;
        }

        /** @brief 以原始完整导入身份匹配条件；没有匹配时使用同表明确的空引用分支。 */
        bool variant_pose(const Ebx &definition,
            std::size_t variant,
            const std::set<std::string> &active,
            std::span<asset::SceneTransform> locals,
            EquipmentAttachment *attachment,
            diagnostics::Failure &failure) {
            View cases;
            if (!definition.array(variant + ModelDefinitionLayout::cases, 8, cases, failure)) {
                return false;
            }
            if (cases.empty()) {
                return true;
            }
            View conditions;
            if (!definition.array(variant + ModelDefinitionLayout::conditions, 16, conditions, failure)) {
                return false;
            }
            std::optional<std::uint32_t> matched, fallback;
            for (std::size_t at = 0; at < conditions.size(); at += 16) {
                const auto index = little<std::uint32_t>(conditions, at + 8);
                if (index >= cases.size() / 8) {
                    return invalid_content(failure, "Frostbite equipment condition selects an absent pose row");
                }
                if (!little<std::uint64_t>(conditions, at)) {
                    if (fallback && *fallback != index) {
                        return unavailable_content(failure, "Frostbite equipment pose has different default cases");
                    }
                    fallback = index;
                    continue;
                }
                View ids;
                const auto field = static_cast<std::size_t>(conditions.data() - definition.bytes.data()) + at;
                if (!definition.external(field, ids, failure)) {
                    return false;
                }
                if (active.contains(hex_bytes(ids))) {
                    if (matched && *matched != index) {
                        return unavailable_content(failure, "Frostbite equipment pose has incompatible active cases");
                    }
                    matched = index;
                }
            }
            if (!matched) {
                matched = fallback;
            }
            if (!matched && conditions.empty() && cases.size() == 8) {
                matched = 0;
            }
            if (!matched) {
                return unavailable_content(failure, "Frostbite equipment pose has no matched or default case");
            }
            View rows;
            return definition.array(static_cast<std::size_t>(cases.data() - definition.bytes.data()) + *matched * 8,
                       48,
                       rows,
                       failure) &&
                pose_rows(rows, locals, attachment, failure);
        }
    }

    bool equipment_pose(const Ebx &definition,
        std::size_t definition_root,
        const Ebx &skeleton,
        std::size_t skeleton_root,
        std::span<const std::size_t> variants,
        std::map<std::size_t, EquipmentAttachment> &attachments,
        MeshReferenceTransforms &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        asset::SkeletonData bind;
        View local_source, inverse_source, model_pose;
        if (!skeleton_data(skeleton, skeleton_root, bind, failure, stop) ||
            !skeleton.array(skeleton_root + 112, 64, local_source, failure) ||
            !skeleton.array(skeleton_root + 120, 64, inverse_source, failure) ||
            !definition.array(definition_root + 120, 48, model_pose, failure)) {
            return false;
        }
        if (bind.bones.size() >= 0x8000 || model_pose.empty()) {
            return unavailable_content(failure, "Frostbite equipment has no supported original reference pose");
        }
        std::vector<asset::SceneTransform> local(bind.bones.size());
        for (std::size_t n = 0; n < local.size(); ++n) {
            if (!transform(local_source, n * 64, local[n], failure)) {
                return false;
            }
        }
        if (!pose_rows(model_pose, local, nullptr, failure)) {
            return false;
        }
        std::set<std::string> active;
        for (const auto variant : variants) {
            if (!definition.registered(definition.import_offsets, variant + ModelDefinitionLayout::unlock)) {
                continue;
            }
            View ids;
            if (!definition.external(variant + ModelDefinitionLayout::unlock, ids, failure)) {
                return false;
            }
            active.insert(hex_bytes(ids));
        }
        for (const auto variant : variants) {
            const auto attachment = attachments.find(variant);
            if (!variant_pose(definition,
                    variant,
                    active,
                    local,
                    attachment == attachments.end() ? nullptr : &attachment->second,
                    failure)) {
                return false;
            }
        }
        MeshReferenceTransforms result;
        std::vector<asset::SceneTransform> world;
        world.reserve(local.size());
        for (std::size_t n = 0; n < local.size(); ++n) {
            const auto &parent = bind.bones[n].parent;
            world.push_back(parent ? compose(world[*parent], local[n]) : local[n]);
            asset::SceneTransform inverse;
            if (!transform(inverse_source, n * 64, inverse, failure)) {
                return false;
            }
            result.emplace(static_cast<std::uint16_t>(n), compose(world.back(), inverse));
        }
        output = std::move(result);
        return true;
    }
}
