#include <qcodex/localization/message.hpp>
// Preserve native quaternion arithmetic without normalization.
#include "instance_pose.hpp"
#include "feature_layouts.hpp"
#include "geometry.hpp"
#include "fastfile/zone/zone.hpp"
#include <algorithm>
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
    namespace archive_v3 {
        /// @brief 新归档随原始字节携带来源坐标，历史归档仍使用其固定协议。
        struct RetainedPlacement {
            PlacementSnapshot source;
            PlacementCoordinates coordinates;
        };
    } // namespace archive_v3

    namespace {
        PoseCoordinates legacy_pose_coordinates(bool ambient) {
            return {ambient ? 32u : 24u, 0, 12, 20, ambient ? 4u : 2u, 4096, 65535};
        }

        PoseCoordinates native_pose_coordinates(const FeatureRecord &layout) {
            const auto &wire = layout.wire;
            const auto &scale = wire.fields.at("scale");
            return {static_cast<std::uint32_t>(wire.size),
                static_cast<std::uint32_t>(wire.at("position")),
                static_cast<std::uint32_t>(wire.at("orientation")),
                static_cast<std::uint32_t>(scale.offset),
                static_cast<std::uint32_t>(scale.width),
                static_cast<std::uint32_t>(layout.constants.at("position_scale")),
                static_cast<std::uint32_t>(layout.constants.at("orientation_scale"))};
        }

        /// @brief 解释 ff25.placement/2 的归档协议，其中的对应原始记录曾固定其尺寸和位置。
        PlacementCoordinates legacy_placement_coordinates(const PlacementSnapshot &snapshot, bool ambient) {
            PlacementCoordinates layout{.pose = legacy_pose_coordinates(ambient),
                .collection_size = 24,
                .collection_kind = 6,
                .model_index = 8,
                .first = 0,
                .count = 4,
                .model_size = 16,
                .model_key_slot = 0,
                .model_flags = 8,
                .spline_mask = 0x10,
                .ambient_size = ambient ? 12u : 0u,
                .ambient_first = 0,
                .ambient_count = ambient ? 4u : 0u,
                .ordinary_kind = 0,
                .spline_kind = 1,
                .procedural_kind = 2,
                .ambient_kind = 4,
                .alternate_kind = 5,
                .procedural_size = snapshot.procedural ? 96u : 0u,
                .procedural_index_stride = snapshot.procedural ? 2u : 0u};
            if (snapshot.spline) {
                layout.spline = SplineCoordinates{.row_size = 20,
                    .index_stride = 4,
                    .bounds_size = 24,
                    .segment_stride = 88,
                    .origin_word = 0,
                    .scale_word = 4,
                    .horizontal_word = 8,
                    .segment_word = 16,
                    .origin_base = 8192,
                    .scale_base = 16384,
                    .horizontal_base = 17920,
                    .vertical_base = 16896,
                    .segment_start_mask = 0x3ffff,
                    .segment_count_shift = 18,
                    .segment_count_mask = 63,
                    .reserved_shift = 24,
                    .origin_mask = 2047,
                    .scale_shift = 25,
                    .horizontal_shift = 11,
                    .horizontal_mask = 511,
                    .vertical_shift = 6,
                    .vertical_mask = 255,
                    .fixed_angle_mask = 0x80000000,
                    .coefficients_size = 216};
            }
            return layout;
        }

        bool placement_coordinates(const PlacementSnapshot &snapshot,
            const FeatureRecord &draw,
            PlacementCoordinates &output,
            diagnostics::Failure &failure) {
            const auto &types = draw.constants;
            const auto &collection = draw.child("static_collections")->element->wire;
            const auto &model = *draw.child("static_models")->element;
            std::uint16_t kind;
            if (!geometry::u16(snapshot.collection.row.bytes, collection.at("kind"), kind, failure)) {
                return false;
            }
            const bool ambient = kind == types.at("ambient_kind");
            const auto &pose = *draw.child(ambient ? "ambient_poses" : "instance_poses")->element;
            PlacementCoordinates layout{.pose = native_pose_coordinates(pose),
                .collection_size = static_cast<std::uint32_t>(collection.size),
                .collection_kind = static_cast<std::uint32_t>(collection.at("kind")),
                .model_index = static_cast<std::uint32_t>(collection.at("model_index")),
                .first = static_cast<std::uint32_t>(collection.at("first")),
                .count = static_cast<std::uint32_t>(collection.at("count")),
                .model_size = static_cast<std::uint32_t>(model.wire.size),
                .model_key_slot = static_cast<std::uint32_t>(model.child("model")->offset),
                .model_flags = static_cast<std::uint32_t>(model.wire.at("flags")),
                .spline_mask = static_cast<std::uint32_t>(model.constants.at("spline_mask")),
                .ordinary_kind = static_cast<std::uint16_t>(types.at("ordinary_kind")),
                .spline_kind = static_cast<std::uint16_t>(types.at("spline_kind")),
                .procedural_kind = static_cast<std::uint16_t>(types.at("procedural_kind")),
                .ambient_kind = static_cast<std::uint16_t>(types.at("ambient_kind")),
                .alternate_kind = static_cast<std::uint16_t>(types.at("alternate_ordinary_kind"))};
            if (ambient) {
                const auto &ambient_collection = draw.child("ambient_collections")->element->wire;
                layout.ambient_size = static_cast<std::uint32_t>(ambient_collection.size);
                layout.ambient_first = static_cast<std::uint32_t>(ambient_collection.at("first"));
                layout.ambient_count = static_cast<std::uint32_t>(ambient_collection.at("count"));
            }
            if (snapshot.procedural) {
                layout.procedural_size = static_cast<std::uint32_t>(draw.child("procedural_rows")->stride);
                layout.procedural_index_stride = static_cast<std::uint32_t>(draw.child("procedural_indices")->stride);
            }
            if (snapshot.spline) {
                const auto &spline = *draw.child("spline_rows")->element;
                const auto &global = draw.child("spline_globals")->element->wire;
                const auto rule = [&](std::string_view field) {
                    return static_cast<std::uint32_t>(spline.constants.at(std::string(field)));
                };
                layout.spline = SplineCoordinates{.row_size = static_cast<std::uint32_t>(spline.wire.size),
                    .index_stride = static_cast<std::uint32_t>(draw.child("spline_indices")->stride),
                    .bounds_size = static_cast<std::uint32_t>(draw.child("spline_bounds")->stride),
                    .segment_stride = static_cast<std::uint32_t>(draw.child("spline_segments")->stride),
                    .origin_word = static_cast<std::uint32_t>(spline.wire.at("origin_word")),
                    .scale_word = static_cast<std::uint32_t>(spline.wire.at("scale_word")),
                    .horizontal_word = static_cast<std::uint32_t>(spline.wire.at("horizontal_word")),
                    .segment_word = static_cast<std::uint32_t>(spline.wire.at("segment_word")),
                    .origin_base = static_cast<std::uint32_t>(global.at("origin")),
                    .scale_base = static_cast<std::uint32_t>(global.at("scale")),
                    .horizontal_base = static_cast<std::uint32_t>(global.at("horizontal")),
                    .vertical_base = static_cast<std::uint32_t>(global.at("vertical")),
                    .segment_start_mask = rule("segment_start_mask"),
                    .segment_count_shift = rule("segment_count_shift"),
                    .segment_count_mask = rule("segment_count_mask"),
                    .reserved_shift = rule("segment_reserved_shift"),
                    .origin_mask = rule("origin_index_mask"),
                    .scale_shift = rule("scale_index_shift"),
                    .horizontal_shift = rule("horizontal_shift"),
                    .horizontal_mask = rule("horizontal_mask"),
                    .vertical_shift = rule("vertical_shift"),
                    .vertical_mask = rule("vertical_mask"),
                    .fixed_angle_mask = rule("fixed_angle_mask"),
                    .coefficients_size = static_cast<std::uint32_t>(global.fields.at("coefficients").width)};
            }
            output = layout;
            return true;
        }

        bool valid_pose_coordinates(const PoseCoordinates &layout) {
            const auto fits = [&](std::uint32_t at, std::uint32_t width) {
                return at <= layout.size && width <= layout.size - at;
            };
            return layout.position_divisor && layout.orientation_divisor && fits(layout.translation, 12) &&
                fits(layout.orientation, 8) && (layout.scale_width == 2 || layout.scale_width == 4) &&
                fits(layout.scale, layout.scale_width);
        }

        bool validate_spline_placement(
            const SplinePlacement &source, const SplineCoordinates &layout, diagnostics::Failure &failure) {
            if (source.row.bytes.size() != layout.row_size || source.indirection.bytes.size() != layout.index_stride ||
                source.bounds.bytes.size() != layout.bounds_size || source.global_values.bytes.size() != 16 ||
                source.global_coefficients.bytes.size() != layout.coefficients_size || !layout.segment_stride ||
                layout.segment_count_shift >= 32 || layout.reserved_shift >= 32 || layout.scale_shift >= 32 ||
                layout.horizontal_shift >= 32 || layout.vertical_shift >= 32) {
                failure = {"invalid_content", "Native spline placement lacks its original input declarations"};
                return false;
            }
            std::uint32_t index, origin, scale, horizontal, segment;
            if (!geometry::u32(source.indirection.bytes, 0, index, failure) ||
                !geometry::u32(source.row.bytes, layout.origin_word, origin, failure) ||
                !geometry::u32(source.row.bytes, layout.scale_word, scale, failure) ||
                !geometry::u32(source.row.bytes, layout.horizontal_word, horizontal, failure) ||
                !geometry::u32(source.row.bytes, layout.segment_word, segment, failure)) {
                return false;
            }
            const std::array<std::uint64_t, 4> expected_offsets{
                layout.origin_base + std::uint64_t(origin & layout.origin_mask) * 4,
                layout.scale_base + std::uint64_t(scale >> layout.scale_shift) * 4,
                layout.horizontal_base +
                    std::uint64_t((horizontal >> layout.horizontal_shift) & layout.horizontal_mask) * 4,
                layout.vertical_base + std::uint64_t((scale >> layout.vertical_shift) & layout.vertical_mask) * 4};
            const auto segments = (segment >> layout.segment_count_shift) & layout.segment_count_mask;
            if (!index || index != source.index || source.first_segment != (segment & layout.segment_start_mask) ||
                !segments || source.segments.bytes.size() != std::uint64_t(segments) * layout.segment_stride ||
                (segment >> layout.reserved_shift) || !std::ranges::equal(source.global_offsets, expected_offsets) ||
                source.reference_angles.bytes.size() != ((origin & layout.fixed_angle_mask) ? 16 : 0)) {
                failure = {"invalid_content", "Native spline placement differs from its selected raw ranges"};
                return false;
            }
            return true;
        }

        bool validate_placement(
            const PlacementSnapshot &snapshot, const PlacementCoordinates &layout, diagnostics::Failure &failure) {
            const auto &collection = snapshot.collection;
            if (collection.row.bytes.size() != layout.collection_size ||
                collection.model_row.bytes.size() != layout.model_size || layout.model_flags >= layout.model_size ||
                !valid_pose_coordinates(layout.pose)) {
                failure = {"invalid_content", "Native placement collection or model declaration has invalid length"};
                return false;
            }
            std::uint16_t kind, model;
            std::uint64_t declared_model;
            if (!geometry::u16(collection.row.bytes, layout.collection_kind, kind, failure) ||
                !geometry::u16(collection.row.bytes, layout.model_index, model, failure) ||
                !geometry::u64(collection.model_row.bytes, layout.model_key_slot, declared_model, failure)) {
                return false;
            }
            const auto declared_key = declared_model & fastfile::zone::name_mask;
            const bool named_model = declared_key != fastfile::zone::name_mask && declared_key != 0x3fffffffffffffff;
            const bool ambient = kind == layout.ambient_kind;
            const bool ordinary = kind == layout.ordinary_kind || kind == layout.alternate_kind;
            const bool procedural = kind == layout.procedural_kind;
            const bool spline = kind == layout.spline_kind;
            const bool spline_model = (collection.model_row.bytes[layout.model_flags] & layout.spline_mask) != 0;
            std::uint32_t first, count;
            if (ambient) {
                if (collection.ambient_row.bytes.size() != layout.ambient_size ||
                    !geometry::u32(collection.ambient_row.bytes, layout.ambient_first, first, failure) ||
                    !geometry::u32(collection.ambient_row.bytes, layout.ambient_count, count, failure)) {
                    failure = {"invalid_content", "Native ambient collection declaration is invalid"};
                    return false;
                }
            } else {
                std::uint16_t instances;
                if (!collection.ambient_row.bytes.empty() ||
                    !geometry::u32(collection.row.bytes, layout.first, first, failure) ||
                    !geometry::u16(collection.row.bytes, layout.count, instances, failure)) {
                    failure = {"invalid_content", "Native static collection declaration is invalid"};
                    return false;
                }
                count = instances;
            }
            if (model != collection.model_slot ||
                (named_model && declared_key != (snapshot.model_key & fastfile::zone::name_mask)) ||
                !(ordinary || ambient || procedural || spline) || snapshot.pose.bytes.size() != layout.pose.size ||
                (ordinary && spline_model) || snapshot.source_index < first || snapshot.source_index - first >= count) {
                failure = {"invalid_content", "Native placement pose, collection and model declaration differ"};
                return false;
            }
            if (procedural) {
                const auto &source = snapshot.procedural;
                std::uint16_t index;
                if (!source || source->row.bytes.size() != layout.procedural_size ||
                    source->indirection.bytes.size() != layout.procedural_index_stride || !source->index ||
                    !geometry::u16(source->indirection.bytes, 0, index, failure) || index != source->index) {
                    failure = {"invalid_content", "Native procedural placement indirection differs from its row"};
                    return false;
                }
            } else if (snapshot.procedural) {
                failure = {"invalid_content", "Native non-procedural placement carries a procedural row"};
                return false;
            }
            if (spline) {
                if (!snapshot.spline || !layout.spline || !spline_model) {
                    failure = {"invalid_content", "Native spline placement lacks its original input declarations"};
                    return false;
                }
                return validate_spline_placement(*snapshot.spline, *layout.spline, failure);
            }
            if (snapshot.spline) {
                failure = {"invalid_content", "Native non-spline placement carries a spline row"};
                return false;
            }
            return true;
        }
    } // namespace

    bool retain_placement(const PlacementSnapshot &snapshot,
        const FeatureRecord &draw,
        asset::ProviderPayload &output,
        diagnostics::Failure &failure) {
        PlacementCoordinates layout;
        if (!placement_coordinates(snapshot, draw, layout, failure)) {
            return false;
        }
        fastfile::Bytes bytes;
        const bool legacy =
            layout == legacy_placement_coordinates(snapshot, !snapshot.collection.ambient_row.bytes.empty());
        const auto error = legacy ? glz::write_cbor(snapshot, bytes)
                                  : glz::write_cbor(archive_v3::RetainedPlacement{snapshot, layout}, bytes);
        if (error) {
            failure = {"invalid_content", glz::format_error(error, bytes)};
            return false;
        }
        output = {"native", "ff25.placement", legacy ? 2u : 3u, std::move(bytes)};
        return true;
    }

    bool read_placement(const asset::ProviderPayload &payload,
        PlacementSnapshot &output,
        diagnostics::Failure &failure,
        PoseCoordinates *pose_layout) {
        if (payload.provider_id != "native" || payload.format != "ff25.placement" || payload.version < 1 ||
            payload.version > 3) {
            failure = {"invalid_content",
                localization::message("message.material-instance.native_instance_source_payload_format_differs")};
            return false;
        }
        PlacementSnapshot candidate;
        PoseCoordinates pose;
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
            pose = legacy_pose_coordinates(candidate.pose.bytes.size() == 32);
        } else if (payload.version == 2) {
            const auto error = glz::read<options>(candidate, payload.bytes);
            if (error || error.count != payload.bytes.size()) {
                failure = {"invalid_content", "Invalid native instance source payload"};
                return false;
            }
            const auto layout =
                legacy_placement_coordinates(candidate, !candidate.collection.ambient_row.bytes.empty());
            if (!validate_placement(candidate, layout, failure)) {
                return false;
            }
            pose = layout.pose;
        } else {
            archive_v3::RetainedPlacement snapshot;
            const auto error = glz::read<options>(snapshot, payload.bytes);
            if (error || error.count != payload.bytes.size()) {
                failure = {"invalid_content", "Invalid native instance source payload or retained layout"};
                return false;
            }
            if (!validate_placement(snapshot.source, snapshot.coordinates, failure)) {
                return false;
            }
            pose = snapshot.coordinates.pose;
            candidate = std::move(snapshot.source);
        }
        if (pose_layout) {
            *pose_layout = pose;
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
        bool decode(fastfile::ByteSpan bytes,
            const PoseCoordinates &coordinates,
            Pose &operation_output,
            diagnostics::Failure &operation_failure) {
            using namespace geometry;
            if (bytes.size() != coordinates.size || !valid_pose_coordinates(coordinates)) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.instance-pose.native_instance_pose_record_length_differs")};
                return false;
            }
            Pose out;
            for (std::size_t n = 0; n < 3; ++n) {
                std::uint32_t position;
                if (!u32(bytes, coordinates.translation + n * 4, position, operation_failure)) {
                    return false;
                }
                // ambient_gen_pass 的 float3 Load/Store 只传递位模式，最终仍走定点位置消费。
                out.translation[n] = static_cast<float>(std::bit_cast<std::int32_t>(position)) /
                    static_cast<float>(coordinates.position_divisor);
            }
            for (std::size_t n = 0; n < 4; ++n) {
                std::uint16_t read_2;
                if (!u16(bytes, coordinates.orientation + n * 2, read_2, operation_failure)) {
                    return false;
                }
                out.q[n] = std::clamp(
                    static_cast<float>(read_2) / static_cast<float>(coordinates.orientation_divisor) * 2.0f - 1.0f,
                    -1.0f,
                    1.0f);
            }
            if (coordinates.scale_width == 4) {
                float scale;
                if (!f32(bytes, coordinates.scale, scale, operation_failure)) {
                    return false;
                }
                if (!std::isfinite(scale)) {
                    operation_failure = {"invalid_content", "Ambient source scale is not finite"};
                    return false;
                }
                out.scale = geometry::half(geometry::half_bits(scale));
            } else {
                std::uint16_t scale;
                if (!u16(bytes, coordinates.scale, scale, operation_failure)) {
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
        bool pose_transform(const Pose &pose,
            std::optional<asset::SceneTransform> &operation_output,
            diagnostics::Failure &operation_failure) {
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
                    qcodex::localization::message(
                        "message.instance-pose.native_placement_affine_transform_is_non_finite")};
                return false;
            }
            operation_output = std::move(out);
            return true;
        }
    } // namespace
    bool rigid_transform(const asset::Vec3 &translation,
        const asset::Vec4 &rotation,
        asset::SceneTransform &output,
        diagnostics::Failure &failure) {
        std::optional<asset::SceneTransform> transform;
        if (!pose_transform({translation, rotation, 1.f}, transform, failure)) {
            return false;
        }
        output = *transform;
        return true;
    }
    bool transform(
        fastfile::ByteSpan bytes, std::optional<asset::SceneTransform> &output, diagnostics::Failure &failure) {
        return transform(bytes, legacy_pose_coordinates(bytes.size() == 32), output, failure);
    }
    bool transform(fastfile::ByteSpan bytes,
        const FeatureRecord &layout,
        std::optional<asset::SceneTransform> &output,
        diagnostics::Failure &failure) {
        return transform(bytes, native_pose_coordinates(layout), output, failure);
    }
    bool transform(fastfile::ByteSpan bytes,
        const PoseCoordinates &coordinates,
        std::optional<asset::SceneTransform> &output,
        diagnostics::Failure &failure) {
        Pose pose;
        return decode(bytes, coordinates, pose, failure) && pose_transform(pose, output, failure);
    }
    bool source_basis(fastfile::ByteSpan bytes,
        const PoseCoordinates &coordinates,
        std::array<asset::Vec4, 4> &operation_output,
        diagnostics::Failure &operation_failure) {
        Pose pose;
        if (!decode(bytes, coordinates, pose, operation_failure)) {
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
