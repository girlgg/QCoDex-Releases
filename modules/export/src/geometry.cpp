#include <qcodex/localization/message.hpp>
#include "geometry.hpp"
#include <qcodex/animation/animation.hpp>

namespace qcodex::exporting::detail {
    namespace {
        Matrix matrix(const asset::BoneTransform &t, float scale) {
            const double x = t.rotation[0], y = t.rotation[1], z = t.rotation[2], w = t.rotation[3];
            // 保留源 f32 分量，在 double 域恢复单位刚体，避免把量化舍入残差当作缩放。
            const double factor = 2 / (x * x + y * y + z * z + w * w);
            return {{{1 - factor * (y * y + z * z),
                         factor * (x * y - z * w),
                         factor * (x * z + y * w),
                         double(t.translation[0]) * scale},
                {factor * (x * y + z * w),
                    1 - factor * (x * x + z * z),
                    factor * (y * z - x * w),
                    double(t.translation[1]) * scale},
                {factor * (x * z - y * w),
                    factor * (y * z + x * w),
                    1 - factor * (x * x + y * y),
                    double(t.translation[2]) * scale},
                {0, 0, 0, 1}}};
        }
    } // namespace
    asset::BoneTransform reference_local(const asset::SkeletonData &skeleton, std::size_t index) {
        const auto &bone = skeleton.bones.at(index);
        auto world = bone.reference_world;
        world.rotation = animation::normalize_rotation(world.rotation);
        if (!bone.parent) {
            return world;
        }
        auto parent = skeleton.bones.at(*bone.parent).reference_world;
        parent.rotation = animation::normalize_rotation(parent.rotation);
        auto local = animation::compose(animation::inverse(parent), world);
        local.rotation = animation::normalize_rotation(local.rotation);
        return local;
    }

    std::vector<Matrix> bind_globals(const asset::SkeletonData &skeleton, float scale) {
        std::vector<Matrix> result;
        result.reserve(skeleton.bones.size());
        for (const auto &bone : skeleton.bones) {
            result.push_back(matrix(bone.reference_world, scale));
        }
        return result;
    }
    std::optional<asset::DeformationRestriction> skin_export_restriction(const asset::SkinWeights &skin) {
        if (skin.reference_pose_only) {
            return skin.reference_pose_only;
        }
        if (skin.frame_rebuild) {
            return asset::DeformationRestriction{
                "unsupported_skinning_export", "Native post-skin tangent frame reconstruction"};
        }
        if (skin.frame_factors) {
            return asset::DeformationRestriction{"unsupported_skinning_export",
                skin.weight_blend ? "Native weight-blend with tangent frame factors"
                                  : "Native dual-quaternion deformation factors"};
        }
        if (skin.weight_blend) {
            return asset::DeformationRestriction{
                "unsupported_skinning_export", localization::message("message.model.native_weight_blend_deformation")};
        }
        if (skin.dual_quaternion) {
            return asset::DeformationRestriction{"unsupported_skinning_export", "Native dual-quaternion skinning"};
        }
        return {};
    }
    bool require_exportable_model(
        const asset::SourceModel &source, diagnostics::Failure &operation_failure, ModelSkinning skinning) {
        if (!source.model.validate(operation_failure)) {
            return false;
        }

        if (source.model.meshes.empty()) {
            operation_failure = diagnostics::Failure{"geometry_unavailable",
                qcodex::localization::message("message.geometry.the_model_has_no_exportable_geometry")};
            return false;
        }
        if (skinning == ModelSkinning::supported) {
            for (const auto &mesh : source.model.meshes) {
                const auto restriction = mesh.skin ? skin_export_restriction(*mesh.skin) : std::nullopt;
                if (restriction) {
                    operation_failure = {restriction->reason, restriction->message};
                    return false;
                }
            }
        }
        if (!source.appearance || source.appearance->model_slots.size() != source.model.material_keys.size()) {
            operation_failure = diagnostics::Failure{"invalid_export",
                qcodex::localization::message("message.geometry.the_model_lacks_original_material_slot_sources")};
            return false;
        }
        if (!source.native_export) {
            operation_failure = diagnostics::Failure{"invalid_export",
                qcodex::localization::message("message.geometry.the_export_model_lacks_native_source_fields")};
            return false;
        }
        return source.native_export->validate(source.model, *source.appearance, operation_failure);
    }
} // namespace qcodex::exporting::detail
