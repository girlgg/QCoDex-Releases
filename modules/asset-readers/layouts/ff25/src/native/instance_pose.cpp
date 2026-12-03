#include <qcodex/localization/message.hpp>
// Preserve native quaternion arithmetic without normalization.
#include "instance_pose.hpp"
#include "geometry.hpp"
#include "fastfile/zone/zone.hpp"
namespace qcodex::asset_readers::ff25::native::instance_pose {
    namespace archive_v1 {
        /// @brief v1归档只保留姿态，不补造其缺失的原始集合行。
        struct PlacementSnapshot {
            PlacementSourceIdentity identity;
            std::uint64_t model_key = 0;
            serialization::Binary pose;
            std::uint32_t source_index = 0;
            std::uint64_t world_key = 0;
        };
    }
    bool read_placement(
        const asset::ProviderPayload &payload, PlacementSnapshot &output, diagnostics::Failure &failure) {
        if (payload.provider_id != "native" || payload.format != "ff25.placement" ||
            (payload.version != 1 && payload.version != 2)) {
            failure = {"invalid_content",
                localization::message("message.material-instance.native_instance_source_payload_format_differs")};
            return false;
        }
        PlacementSnapshot candidate;
        constexpr glz::opts options{.format = glz::CBOR, .error_on_unknown_keys = false, .error_on_missing_keys = true};
        if (payload.version == 1) {
            archive_v1::PlacementSnapshot legacy;
            const auto error = glz::read<options>(legacy, payload.bytes);
            if (error || error.count != payload.bytes.size()) {
                failure = {"invalid_content", "Invalid legacy native instance source payload"};
                return false;
            }
            candidate.identity = std::move(legacy.identity);
            candidate.model_key = legacy.model_key;
            candidate.pose = std::move(legacy.pose);
            candidate.source_index = legacy.source_index;
            candidate.world_key = legacy.world_key;
        } else {
            const auto error = glz::read<options>(candidate, payload.bytes);
            if (error || error.count != payload.bytes.size()) {
                failure = {"invalid_content", "Invalid native instance source payload"};
                return false;
            }
            const auto &collection = candidate.collection;
            if (collection.row.bytes.size() != 24 || collection.model_row.bytes.size() != 16) {
                failure = {"invalid_content", "Native placement collection or model declaration has invalid length"};
                return false;
            }
            std::uint16_t kind, model;
            std::uint64_t declared_model;
            if (!geometry::u16(collection.row.bytes, 6, kind, failure) ||
                !geometry::u16(collection.row.bytes, 8, model, failure) ||
                !geometry::u64(collection.model_row.bytes, 0, declared_model, failure)) {
                return false;
            }
            const auto declared_key = declared_model & fastfile::zone::name_mask;
            const bool named_model = declared_key != fastfile::zone::name_mask && declared_key != 0x3fffffffffffffff;
            std::uint32_t first, count;
            if (kind == 4) {
                if (collection.ambient_row.bytes.size() != 12 ||
                    !geometry::u32(collection.ambient_row.bytes, 0, first, failure) ||
                    !geometry::u32(collection.ambient_row.bytes, 4, count, failure)) {
                    failure = {"invalid_content", "Native ambient collection declaration is invalid"};
                    return false;
                }
            } else {
                std::uint16_t instances;
                if (!collection.ambient_row.bytes.empty() || !geometry::u32(collection.row.bytes, 0, first, failure) ||
                    !geometry::u16(collection.row.bytes, 4, instances, failure)) {
                    failure = {"invalid_content", "Native static collection declaration is invalid"};
                    return false;
                }
                count = instances;
            }
            if (model != collection.model_slot ||
                (named_model && declared_key != (candidate.model_key & fastfile::zone::name_mask)) ||
                (kind == 4 ? candidate.pose.bytes.size() != 32
                           : (kind != 0 && kind != 1 && kind != 2 && kind != 5) || candidate.pose.bytes.size() != 24) ||
                ((kind == 0 || kind == 5) && (collection.model_row.bytes[8] & 0x10)) ||
                candidate.source_index < first || candidate.source_index - first >= count) {
                failure = {"invalid_content", "Native placement pose, collection and model declaration differ"};
                return false;
            }
            if (kind == 2) {
                std::uint16_t index;
                if (!candidate.procedural || candidate.procedural->row.bytes.size() != 96 ||
                    candidate.procedural->indirection.bytes.size() != 2 || !candidate.procedural->index ||
                    !geometry::u16(candidate.procedural->indirection.bytes, 0, index, failure) ||
                    index != candidate.procedural->index) {
                    failure = {"invalid_content", "Native procedural placement indirection differs from its row"};
                    return false;
                }
            } else if (candidate.procedural) {
                failure = {"invalid_content", "Native non-procedural placement carries a procedural row"};
                return false;
            }
            if (kind == 1) {
                if (!candidate.spline || candidate.spline->row.bytes.size() != 20 ||
                    candidate.spline->indirection.bytes.size() != 4 || candidate.spline->bounds.bytes.size() != 24 ||
                    candidate.spline->global_values.bytes.size() != 16 ||
                    candidate.spline->global_coefficients.bytes.size() != 216 ||
                    !(collection.model_row.bytes[8] & 0x10)) {
                    failure = {"invalid_content", "Native spline placement lacks its original input declarations"};
                    return false;
                }
                const auto &source = *candidate.spline;
                std::uint32_t index, first_word, second_word, third_word, last_word;
                if (!geometry::u32(source.indirection.bytes, 0, index, failure) ||
                    !geometry::u32(source.row.bytes, 0, first_word, failure) ||
                    !geometry::u32(source.row.bytes, 4, second_word, failure) ||
                    !geometry::u32(source.row.bytes, 8, third_word, failure) ||
                    !geometry::u32(source.row.bytes, 16, last_word, failure)) {
                    return false;
                }
                const std::array expected_offsets{8192u + (first_word & 2047u) * 4,
                    16384u + (second_word >> 25) * 4,
                    17920u + ((third_word >> 11) & 511u) * 4,
                    16896u + ((second_word >> 6) & 255u) * 4};
                const auto segments = (last_word >> 18) & 63u;
                if (!index || index != source.index || source.first_segment != (last_word & 0x3ffffu) || !segments ||
                    source.segments.bytes.size() != segments * 88 || (last_word >> 24) != 0 ||
                    source.global_offsets != expected_offsets ||
                    source.reference_angles.bytes.size() != ((first_word & 0x80000000u) ? 16 : 0)) {
                    failure = {"invalid_content", "Native spline placement differs from its selected raw ranges"};
                    return false;
                }
            } else if (candidate.spline) {
                failure = {"invalid_content", "Native non-spline placement carries a spline row"};
                return false;
            }
        }
        output = std::move(candidate);
        return true;
    }

    namespace {
        struct Pose {
            asset::Vec3 translation;
            asset::Vec4 q;
            float scale;
        };
        bool decode(fastfile::ByteSpan bytes, Pose &operation_output, diagnostics::Failure &operation_failure) {
            using namespace geometry;
            const bool ambient = bytes.size() == 32;
            if (bytes.size() != 24 && !ambient) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.instance-pose.native_instance_pose_record_length_differs")};
                return false;
            }
            Pose out;
            for (std::size_t n = 0; n < 3; ++n) {
                std::uint32_t position;
                if (!u32(bytes, n * 4, position, operation_failure)) {
                    return false;
                }
                // ambient_gen_pass 的 float3 Load/Store 只传递位模式，最终仍走定点位置消费。
                out.translation[n] = static_cast<float>(std::bit_cast<std::int32_t>(position)) / 4096.0f;
            }
            for (std::size_t n = 0; n < 4; ++n) {
                std::uint16_t read_2;
                if (!u16(bytes, 12 + n * 2, read_2, operation_failure)) {
                    return false;
                }
                out.q[n] = std::clamp(static_cast<float>(read_2) / 65535.0f * 2.0f - 1.0f, -1.0f, 1.0f);
            }
            if (ambient) {
                float scale;
                if (!f32(bytes, 20, scale, operation_failure)) {
                    return false;
                }
                if (!std::isfinite(scale)) {
                    operation_failure = {"invalid_content", "Ambient source scale is not finite"};
                    return false;
                }
                out.scale = geometry::half(geometry::half_bits(scale));
            } else {
                std::uint16_t scale;
                if (!u16(bytes, 20, scale, operation_failure)) {
                    return false;
                }
                out.scale = half(scale);
            }
            if (!std::isfinite(out.scale)) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.instance-pose.instance_scale_is_not_finite_half_precision")};
                return false;
            }
            operation_output = std::move(out);
            return true;
        }
        std::array<asset::Vec4, 4> basis(const Pose &pose) {
            const auto [x, y, z, w] = pose.q;
            return {{{1.0f - 2.0f * y * y - 2.0f * z * z, 2.0f * x * y + 2.0f * z * w, 2.0f * x * z - 2.0f * y * w, 0},
                {2.0f * x * y - 2.0f * z * w, 1.0f - 2.0f * x * x - 2.0f * z * z, 2.0f * y * z + 2.0f * x * w, 0},
                {2.0f * x * z + 2.0f * y * w, 2.0f * y * z - 2.0f * x * w, 1.0f - 2.0f * x * x - 2.0f * y * y, 0},
                {pose.scale, 0, 0, 0}}};
        }
    } // namespace
    bool transform(fastfile::ByteSpan bytes,
        std::optional<asset::SceneTransform> &operation_output,
        diagnostics::Failure &operation_failure) {
        Pose pose;
        if (!decode(bytes, pose, operation_failure)) {
            return false;
        }
        if (pose.scale == 0) {
            operation_output = std::optional<asset::SceneTransform>{};
            return true;
        }
        const auto columns = basis(pose);
        asset::SceneTransform out{};
        for (std::size_t column = 0; column < 3; ++column) {
            for (std::size_t row = 0; row < 3; ++row) {
                out[column * 4 + row] = columns[column][row] * pose.scale;
            }
        }
        for (std::size_t n = 0; n < 3; ++n) {
            out[12 + n] = pose.translation[n];
        }
        out[15] = 1;
        if (std::ranges::any_of(out, [](float value) {
            return !std::isfinite(value);
        })) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.instance-pose.native_placement_affine_transform_is_non_finite")};
            return false;
        }
        operation_output = std::move(out);
        return true;
    }
    bool source_basis(fastfile::ByteSpan bytes,
        std::array<asset::Vec4, 4> &operation_output,
        diagnostics::Failure &operation_failure) {
        Pose pose;
        if (!decode(bytes, pose, operation_failure)) {
            return false;
        }
        if (pose.scale == 0) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.instance-pose.zero_scale_instance_has_no_render_output")};
            return false;
        }
        operation_output = basis(pose);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native::instance_pose
