#include <qcodex/localization/message.hpp>
#include <qcodex/measurement/scope.hpp>
#include "world.hpp"
#include "scriptable_scene.hpp"
#include <qcodex/serialization/cbor.hpp>
#include "world_geometry.hpp"
#include "world_source.hpp"
#include "model_record.hpp"
#include "geometry.hpp"
#include "instance_pose.hpp"
#include "world_deformation.hpp"
#include "world_clutter.hpp"
#include "read_progress.hpp"
#include <format>
#include <set>
#include <type_traits>

namespace qcodex::asset_readers::ff25::native {
    using instance_pose::PlacementSnapshot;
    namespace {
        using namespace geometry;
        using fastfile::PackageGraph;
        using fastfile::zone::View;
        bool array(const PackageGraph &graph,
            View parent,
            std::size_t slot,
            std::size_t count,
            std::size_t stride,
            std::optional<View> &operation_output,
            diagnostics::Failure &operation_failure) {
            if (!count) {
                operation_output = std::optional<View>{};
                return true;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> target;
            if (!graph.resolve(parent, slot, target, operation_failure)) {
                return false;
            }
            if (!target) {
                operation_failure = diagnostics::Failure{"input_missing",
                    qcodex::localization::message(
                        "message.world.world_static_array_is_not_materialized", {std::format("{:x}", slot)})};
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!graph.subview(*target, 0, count * stride, read_1, operation_failure)) {
                return false;
            }
            operation_output = std::move(read_1);
            return true;
        }
        struct Placement {
            View model;
            asset::SceneTransform transform;
            Bytes pose;
            std::uint32_t source_index, model_slot;
            instance_pose::PlacementCollection collection;
            std::optional<instance_pose::ProceduralPlacement> procedural;
            std::optional<instance_pose::SplinePlacement> spline;
            std::optional<asset::ProviderPayload> clutter;
            std::string clutter_object;
            std::string scene_object;

            std::string label() const {
                return scene_object.empty() ? std::format("static_model_slot:{}", model_slot) : scene_object;
            }
        };
        /** @brief 按原始集合选择姿态；kind1/2绑定曲线输入，kind4使用独立32B ambient记录。 */
        bool placements(const PackageGraph &graph,
            View body,
            std::uint64_t world_key,
            const ModelStreamReader &extract,
            asset::ProviderPayload &clutter_sources,
            std::vector<asset::DataDiagnostic> &diagnostics,
            std::vector<Placement> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            asset::GeometryCoverage *coverage,
            const asset::AssetRef *root) {
            WorldSourceLayout layout;
            if (!world_source_layout(graph, body, layout, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View models;
            if (!graph.subview(body, layout.draw->offset, layout.draw->element->wire.size, models, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan h;
            if (!graph.bytes(models, h, operation_failure)) {
                return false;
            }
            const auto &draw = *layout.draw->element;
            const auto &model_table = *draw.child("static_models");
            const auto &collection_table = *draw.child("static_collections");
            const auto &pose_table = *draw.child("instance_poses");
            const auto &collection_layout = collection_table.element->wire;
            const auto &model_layout = *model_table.element;
            const auto &model_field = *model_layout.child("model");
            const auto model_flags = model_layout.wire.at("flags");
            const auto spline_mask = model_layout.constants.at("spline_mask");
            const auto ordinary_kind = draw.constants.at("ordinary_kind");
            const auto alternate_ordinary_kind = draw.constants.at("alternate_ordinary_kind");
            const auto spline_kind = draw.constants.at("spline_kind");
            const auto procedural_kind = draw.constants.at("procedural_kind");
            const auto clutter_kind = draw.constants.at("clutter_kind");
            const auto ambient_kind = draw.constants.at("ambient_kind");
            std::uint32_t model_count, collection_count, instance_count;
            if (!u32(h, model_table.count_offset, model_count, operation_failure) ||
                !u32(h, collection_table.count_offset, collection_count, operation_failure) ||
                !u32(h, pose_table.count_offset, instance_count, operation_failure)) {
                return false;
            }
            std::optional<View> collections;
            if (!array(graph,
                    models,
                    collection_table.offset,
                    collection_count,
                    collection_table.stride,
                    collections,
                    operation_failure)) {
                return false;
            }
            if (!collections) {
                operation_output = std::vector<Placement>{};
                return true;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan rows;
            if (!graph.bytes(*collections, rows, operation_failure)) {
                return false;
            }
            struct InstanceRange {
                std::size_t model, first, count;
                std::uint16_t kind;
                std::uint32_t collection;
                Bytes ambient_collection;
            };
            std::vector<InstanceRange> ranges;
            std::vector<std::uint32_t> clutter_collections;
            ByteSpan ambient_rows, ambient_poses;
            std::size_t ambient_pose_count = 0;
            const auto *ambient_table = draw.child("ambient_poses");
            const auto ambient_stride = ambient_table ? ambient_table->stride : 0;
            bool ordinary_poses = false;
            std::map<std::uint16_t, std::size_t> unsupported;
            for (std::size_t n = 0; n < collection_count; ++n) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto row = rows.subspan(n * collection_table.stride, collection_table.stride);
                std::uint16_t kind;
                if (!u16(row, collection_layout.at("kind"), kind, operation_failure)) {
                    return false;
                }
                if (kind == clutter_kind && layout.expanded) {
                    clutter_collections.push_back(static_cast<std::uint32_t>(n));
                    continue;
                }
                if (kind != ordinary_kind && kind != alternate_ordinary_kind &&
                    ((kind != spline_kind && kind != procedural_kind && kind != ambient_kind) || !layout.expanded)) {
                    ++unsupported[kind];
                    if (coverage) {
                        coverage->units.push_back({*root,
                            std::format("static_collection:{}", n),
                            "placement",
                            {},
                            {},
                            {},
                            {},
                            {},
                            asset::DataDiagnostic{"semantic_unknown",
                                qcodex::localization::message(
                                    "message.world.static_collections_of_kind_have_no_original_pose_semantics",
                                    {1, kind})}});
                    }
                    continue;
                }
                std::uint32_t read_5;
                if (!u32(row, collection_layout.at("first"), read_5, operation_failure)) {
                    return false;
                }
                auto first = std::size_t(read_5);
                std::uint16_t read_6;
                if (!u16(row, collection_layout.at("count"), read_6, operation_failure)) {
                    return false;
                }
                auto count = std::size_t(read_6);
                std::uint16_t read_7;
                if (!u16(row, collection_layout.at("model_index"), read_7, operation_failure)) {
                    return false;
                }
                const auto model = std::size_t(read_7);
                Bytes ambient_declaration;
                if (kind == ambient_kind) {
                    // 0x8131c50 / ambient_gen_pass：row+12 选择12B ambient集合，
                    // 集合的 first/count 指向独立的32B原始变换，不能套24B instanceData。
                    const auto &ambient_ranges = *draw.child("ambient_collections");
                    const auto &range_layout = ambient_ranges.element->wire;
                    std::uint32_t ambient_count, transform_count, collection;
                    if (!u32(h, ambient_ranges.count_offset, ambient_count, operation_failure) ||
                        !u32(h, ambient_table->count_offset, transform_count, operation_failure) ||
                        !u32(row, collection_layout.at("placement_data_index"), collection, operation_failure)) {
                        return false;
                    }
                    if (collection >= ambient_count) {
                        const auto reason = "World ambient collection index exceeds its declaration";
                        if (!coverage) {
                            operation_failure = {"invalid_content", reason};
                            return false;
                        }
                        coverage->units.push_back({*root,
                            std::format("static_collection:{}", n),
                            "placement",
                            {},
                            {},
                            {},
                            {},
                            {},
                            asset::DataDiagnostic{"invalid_content", reason}});
                        continue;
                    }
                    if (ambient_rows.empty()) {
                        std::optional<View> ambient_collections, transforms;
                        if (!array(graph,
                                models,
                                ambient_ranges.offset,
                                ambient_count,
                                ambient_ranges.stride,
                                ambient_collections,
                                operation_failure) ||
                            !array(graph,
                                models,
                                ambient_table->offset,
                                transform_count,
                                ambient_stride,
                                transforms,
                                operation_failure)) {
                            return false;
                        }
                        if (!ambient_collections || (transform_count && !transforms)) {
                            operation_failure = {"input_missing", "World ambient source arrays are absent"};
                            return false;
                        }
                        if (!graph.bytes(*ambient_collections, ambient_rows, operation_failure) ||
                            (transforms && !graph.bytes(*transforms, ambient_poses, operation_failure))) {
                            return false;
                        }
                        ambient_pose_count = transform_count;
                    }
                    const auto declaration =
                        ambient_rows.subspan(std::size_t(collection) * ambient_ranges.stride, ambient_ranges.stride);
                    std::uint32_t ambient_first, ambient_instances;
                    if (!u32(declaration, range_layout.at("first"), ambient_first, operation_failure) ||
                        !u32(declaration, range_layout.at("count"), ambient_instances, operation_failure)) {
                        return false;
                    }
                    first = ambient_first;
                    count = ambient_instances;
                    ambient_declaration.assign(declaration.begin(), declaration.end());
                }
                const auto source_count = kind == ambient_kind ? ambient_pose_count : instance_count;
                if (model >= model_count || first > source_count || count > source_count - first) {
                    const auto reason = qcodex::localization::message(
                        "message.world.world_ordinary_static_collection_range_or_model_is_invalid");
                    if (!coverage) {
                        operation_failure = diagnostics::Failure{"invalid_content", reason};
                        return false;
                    }
                    coverage->units.push_back({*root,
                        std::format("static_collection:{}", n),
                        "placement",
                        {},
                        {},
                        {},
                        {},
                        {},
                        asset::DataDiagnostic{"invalid_content", reason}});
                    continue;
                }
                if (count) {
                    ranges.push_back(
                        {model, first, count, kind, static_cast<std::uint32_t>(n), std::move(ambient_declaration)});
                    ordinary_poses = ordinary_poses || kind != ambient_kind;
                }
            }
            for (const auto &[kind, count] : unsupported) {
                diagnostics.push_back({"semantic_unknown",
                    qcodex::localization::message(
                        "message.world.static_collections_of_kind_have_no_original_pose_semantics", {count, kind})});
            }
            if (ranges.empty() && clutter_collections.empty()) {
                operation_output = std::vector<Placement>{};
                return true;
            }
            std::optional<View> model_rows;
            if (!array(graph,
                    models,
                    model_table.offset,
                    model_count,
                    model_table.stride,
                    model_rows,
                    operation_failure)) {
                return false;
            }
            std::optional<View> poses;
            if (ordinary_poses &&
                !array(graph, models, pose_table.offset, instance_count, pose_table.stride, poses, operation_failure)) {
                return false;
            }
            if (!model_rows || (ordinary_poses && !poses)) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.world.world_static_model_or_pose_table_is_empty")};
                return false;
            }
            ByteSpan model_declarations;
            if (!graph.bytes(*model_rows, model_declarations, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
            if (poses && !graph.bytes(*poses, bytes, operation_failure)) {
                return false;
            }
            ByteSpan procedural_indirections, procedural_rows;
            std::size_t procedural_first = 0, procedural_count = 0, procedural_row_count = 0;
            std::optional<diagnostics::Failure> procedural_failure;
            const auto *procedural_index = draw.child("procedural_indices");
            const auto *procedural_table = draw.child("procedural_rows");
            if (std::ranges::any_of(ranges, [&](const auto &range) {
                return range.kind == procedural_kind;
            })) {
                diagnostics::Failure failure;
                const bool bound = [&] {
                    std::uint32_t clutter, ambient, count, row_count;
                    if (!u32(h, draw.wire.at("clutter_pose_count"), clutter, failure) ||
                        !u32(h, draw.wire.at("ambient_pose_suffix"), ambient, failure) ||
                        !u32(h, procedural_index->count_offset, count, failure) ||
                        !u32(h, procedural_table->count_offset, row_count, failure)) {
                        return false;
                    }
                    const auto reserved = std::uint64_t(clutter) + ambient + count;
                    if (reserved > instance_count) {
                        failure = {"invalid_content", "World procedural suffix exceeds the instance declaration"};
                        return false;
                    }
                    std::optional<View> indices, records;
                    if (!array(graph,
                            models,
                            procedural_index->offset,
                            count,
                            procedural_index->stride,
                            indices,
                            failure) ||
                        !array(graph,
                            models,
                            procedural_table->offset,
                            row_count,
                            procedural_table->stride,
                            records,
                            failure)) {
                        return false;
                    }
                    if (!indices || !records) {
                        failure = {"input_missing", "World procedural source arrays are absent"};
                        return false;
                    }
                    if (!graph.bytes(*indices, procedural_indirections, failure) ||
                        !graph.bytes(*records, procedural_rows, failure)) {
                        return false;
                    }
                    // MP 0x8394140 / SP 0x85d10a0：全局实例索引先减去三个后缀计数。
                    procedural_first = instance_count - reserved;
                    procedural_count = count;
                    procedural_row_count = row_count;
                    return true;
                }();
                if (!bound) {
                    if (!coverage || !asset::isolatable_content_error(failure.code)) {
                        operation_failure = std::move(failure);
                        return false;
                    }
                    procedural_failure = std::move(failure);
                }
            }
            ByteSpan spline_indirections, spline_rows, spline_bounds, spline_segments, spline_globals;
            std::size_t spline_first = 0, spline_count = 0, spline_row_count = 0, spline_segment_count = 0;
            std::optional<diagnostics::Failure> spline_failure;
            const auto *spline_index = draw.child("spline_indices");
            const auto *spline_table = draw.child("spline_rows");
            const auto *spline_bounds_field = draw.child("spline_bounds");
            const auto *spline_segment_field = draw.child("spline_segments");
            const auto *spline_global = draw.child("spline_globals");
            if (std::ranges::any_of(ranges, [&](const auto &range) {
                return range.kind == spline_kind;
            })) {
                diagnostics::Failure failure;
                const bool bound = [&] {
                    std::uint32_t clutter, ambient, procedural, count, rows, segments, globals;
                    if (!u32(h, draw.wire.at("clutter_pose_count"), clutter, failure) ||
                        !u32(h, draw.wire.at("ambient_pose_suffix"), ambient, failure) ||
                        !u32(h, procedural_index->count_offset, procedural, failure) ||
                        !u32(h, spline_index->count_offset, count, failure) ||
                        !u32(h, spline_table->count_offset, rows, failure) ||
                        !u32(h, spline_segment_field->count_offset, segments, failure) ||
                        !u32(h, draw.wire.at("count_44"), globals, failure)) {
                        return false;
                    }
                    const auto reserved = std::uint64_t(clutter) + ambient + procedural + count;
                    if (reserved > instance_count) {
                        failure = {"invalid_content", "World spline suffix exceeds the instance declaration"};
                        return false;
                    }
                    if (globals != *spline_global->fixed_count) {
                        failure = {
                            "semantic_unknown", "World spline requires its independently verified global table layout"};
                        return false;
                    }
                    std::optional<View> indices, records, bounds, segment_records, global;
                    if (!array(graph, models, spline_index->offset, count, spline_index->stride, indices, failure) ||
                        !array(graph, models, spline_table->offset, rows, spline_table->stride, records, failure) ||
                        !array(graph,
                            models,
                            spline_bounds_field->offset,
                            rows,
                            spline_bounds_field->stride,
                            bounds,
                            failure) ||
                        !array(graph,
                            models,
                            spline_segment_field->offset,
                            segments,
                            spline_segment_field->stride,
                            segment_records,
                            failure) ||
                        !array(graph, models, spline_global->offset, globals, spline_global->stride, global, failure)) {
                        return false;
                    }
                    if (!indices || !records || !bounds || !segment_records || !global) {
                        failure = {"input_missing", "World spline source arrays are absent"};
                        return false;
                    }
                    if (!graph.bytes(*indices, spline_indirections, failure) ||
                        !graph.bytes(*records, spline_rows, failure) || !graph.bytes(*bounds, spline_bounds, failure) ||
                        !graph.bytes(*segment_records, spline_segments, failure) ||
                        !graph.bytes(*global, spline_globals, failure)) {
                        return false;
                    }
                    spline_first = instance_count - reserved;
                    spline_count = count;
                    spline_row_count = rows;
                    spline_segment_count = segments;
                    return true;
                }();
                if (!bound) {
                    if (!coverage || !asset::isolatable_content_error(failure.code)) {
                        operation_failure = std::move(failure);
                        return false;
                    }
                    spline_failure = std::move(failure);
                }
            }
            std::map<std::size_t, std::optional<View>> views;
            std::map<std::size_t, std::size_t> missing;
            std::size_t zero_scale = 0;
            std::vector<Placement> out;
            for (const auto &[model_index, first, count, kind, collection, ambient_declaration] : ranges) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (kind == procedural_kind && procedural_failure) {
                    coverage->units.push_back({*root,
                        std::format("static_collection:{}", collection),
                        "placement",
                        {},
                        {},
                        {},
                        {},
                        {},
                        asset::DataDiagnostic{procedural_failure->code, procedural_failure->message}});
                    continue;
                }
                if (kind == spline_kind && spline_failure) {
                    coverage->units.push_back({*root,
                        std::format("static_collection:{}", collection),
                        "placement",
                        {},
                        {},
                        {},
                        {},
                        {},
                        asset::DataDiagnostic{spline_failure->code, spline_failure->message}});
                    continue;
                }
                if (kind == spline_kind &&
                    !(model_declarations[model_index * model_table.stride + model_flags] & spline_mask)) {
                    const auto reason = "Spline collection model does not declare the inspected spline geometry branch";
                    if (!coverage) {
                        operation_failure = {"semantic_unknown", reason};
                        return false;
                    }
                    coverage->units.push_back({*root,
                        std::format("static_collection:{}", collection),
                        "placement",
                        {},
                        {},
                        {},
                        {},
                        {},
                        asset::DataDiagnostic{"semantic_unknown", reason}});
                    continue;
                }
                // 0x7d6dde0 的 kind5 分支直接解码 instanceData；模型槽 bit0x10
                // 会转入独立 spline 输入，不能将这条分支当作普通仿射姿态。
                if ((kind == ordinary_kind || kind == alternate_ordinary_kind) &&
                    (model_declarations[model_index * model_table.stride + model_flags] & spline_mask)) {
                    const auto reason = "Static spline model requires its original spline placement inputs";
                    if (!coverage) {
                        operation_failure = {"semantic_unknown", reason};
                        return false;
                    }
                    coverage->units.push_back({*root,
                        std::format("static_model_slot:{}", model_index),
                        "placement",
                        {},
                        {},
                        {},
                        static_cast<std::uint32_t>(first),
                        {},
                        asset::DataDiagnostic{"semantic_unknown", reason}});
                    continue;
                }

                if (!views.contains(model_index)) {
                    std::optional<View> view;
                    if (diagnostics::Failure attempt_7_failure; ![&]() -> bool {
                        std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> read_1;
                        if (!graph.asset_field(*model_rows,
                                model_index * model_table.stride + model_field.offset,
                                model_field.kind,
                                read_1,
                                attempt_7_failure)) {
                            return false;
                        }
                        view = std::move(read_1);
                        return true;
                    }()) {
                        const auto &e = attempt_7_failure;
                        if (e.code != "input_missing" && (!coverage || !asset::isolatable_content_error(e.code))) {
                            operation_failure = diagnostics::Failure(e);
                            return false;
                        }
                        diagnostics.push_back({e.code,
                            qcodex::localization::message(
                                "message.world.static_model_slot", {model_index, e.message})});
                    }
                    views.emplace(model_index, view);
                }
                const auto view = views.at(model_index);
                if (!view) {
                    missing[model_index] += count;
                    if (coverage) {
                        coverage->units.push_back({*root,
                            std::format("static_model_slot:{}/instances:{}:{}", model_index, first, count),
                            "placement",
                            {},
                            {},
                            {},
                            static_cast<std::uint32_t>(first),
                            {},
                            asset::DataDiagnostic{"missing_dependency",
                                qcodex::localization::message(
                                    "message.world.static_model_slot_is_unbound_instances_omitted",
                                    {model_index, count})}});
                    }
                    continue;
                }
                for (auto index = first; index < first + count; ++index) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    const auto pose = kind == ambient_kind
                        ? ambient_poses.subspan(index * ambient_stride, ambient_stride)
                        : bytes.subspan(index * pose_table.stride, pose_table.stride);
                    const auto &pose_layout = *(kind == ambient_kind ? ambient_table->element : pose_table.element);
                    if (diagnostics::Failure attempt_6_failure; ![&]() -> bool {
                        std::optional<asset::SceneTransform> m;
                        if (!instance_pose::transform(pose, pose_layout, m, attempt_6_failure)) {
                            return false;
                        }
                        if (!m) {
                            ++zero_scale;
                            return true;
                        }
                        std::optional<instance_pose::ProceduralPlacement> procedural;
                        std::optional<instance_pose::SplinePlacement> spline;
                        if (kind == procedural_kind) {
                            if (index < procedural_first || index - procedural_first >= procedural_count) {
                                attempt_6_failure = {
                                    "invalid_content", "Procedural instance exceeds its indirection range"};
                                return false;
                            }
                            const auto indirection_index = index - procedural_first;
                            std::uint16_t record;
                            if (!u16(procedural_indirections,
                                    indirection_index * procedural_index->stride,
                                    record,
                                    attempt_6_failure)) {
                                return false;
                            }
                            if (!record || record >= procedural_row_count) {
                                attempt_6_failure = {
                                    "invalid_content", "Procedural indirection has no declared nonzero row"};
                                return false;
                            }
                            const auto raw_index = procedural_indirections.subspan(
                                indirection_index * procedural_index->stride, procedural_index->stride);
                            const auto raw_row = procedural_rows.subspan(
                                std::size_t(record) * procedural_table->stride, procedural_table->stride);
                            procedural = instance_pose::ProceduralPlacement{record,
                                static_cast<std::uint32_t>(indirection_index),
                                {Bytes(raw_index.begin(), raw_index.end())},
                                {Bytes(raw_row.begin(), raw_row.end())}};
                        }
                        if (kind == spline_kind) {
                            if (index < spline_first || index - spline_first >= spline_count) {
                                attempt_6_failure = {
                                    "invalid_content", "Spline instance exceeds its indirection range"};
                                return false;
                            }
                            const auto indirection_index = index - spline_first;
                            std::uint32_t record;
                            if (!u32(spline_indirections,
                                    indirection_index * spline_index->stride,
                                    record,
                                    attempt_6_failure)) {
                                return false;
                            }
                            if (!record || record >= spline_row_count) {
                                attempt_6_failure = {
                                    "invalid_content", "Spline indirection has no declared nonzero row"};
                                return false;
                            }
                            const auto raw_row =
                                spline_rows.subspan(std::size_t(record) * spline_table->stride, spline_table->stride);
                            const auto &spline_layout = *spline_table->element;
                            const auto &rules = spline_layout.constants;
                            std::uint32_t origin, scale, horizontal, segment;
                            if (!u32(raw_row, spline_layout.wire.at("origin_word"), origin, attempt_6_failure) ||
                                !u32(raw_row, spline_layout.wire.at("scale_word"), scale, attempt_6_failure) ||
                                !u32(
                                    raw_row, spline_layout.wire.at("horizontal_word"), horizontal, attempt_6_failure) ||
                                !u32(raw_row, spline_layout.wire.at("segment_word"), segment, attempt_6_failure)) {
                                return false;
                            }
                            const auto first_segment =
                                static_cast<std::uint32_t>(segment & rules.at("segment_start_mask"));
                            const auto segments =
                                (segment >> rules.at("segment_count_shift")) & rules.at("segment_count_mask");
                            if ((segment >> rules.at("segment_reserved_shift")) != 0 || !segments ||
                                first_segment > spline_segment_count ||
                                segments > spline_segment_count - first_segment) {
                                attempt_6_failure = {
                                    "semantic_unknown", "Spline selection has no verified segment or global range"};
                                return false;
                            }
                            const auto copy = [](ByteSpan bytes) {
                                return serialization::Binary{Bytes(bytes.begin(), bytes.end())};
                            };
                            instance_pose::SplinePlacement source;
                            source.index = record;
                            source.indirection_index = static_cast<std::uint32_t>(indirection_index);
                            source.first_segment = first_segment;
                            source.indirection = copy(spline_indirections.subspan(
                                indirection_index * spline_index->stride, spline_index->stride));
                            source.row = copy(raw_row);
                            source.bounds = copy(spline_bounds.subspan(
                                std::size_t(record) * spline_bounds_field->stride, spline_bounds_field->stride));
                            source.segments =
                                copy(spline_segments.subspan(std::size_t(first_segment) * spline_segment_field->stride,
                                    segments * spline_segment_field->stride));
                            const auto &global = spline_global->element->wire;
                            const auto offset = [&](std::string_view field, std::size_t index) {
                                return static_cast<std::uint32_t>(global.at(field) + index * sizeof(float));
                            };
                            source.global_offsets = {offset("origin", origin & rules.at("origin_index_mask")),
                                offset("scale", scale >> rules.at("scale_index_shift")),
                                offset("horizontal",
                                    (horizontal >> rules.at("horizontal_shift")) & rules.at("horizontal_mask")),
                                offset("vertical", (scale >> rules.at("vertical_shift")) & rules.at("vertical_mask"))};
                            for (const auto offset : source.global_offsets) {
                                const auto raw = spline_globals.subspan(offset, 4);
                                source.global_values.bytes.insert(
                                    source.global_values.bytes.end(), raw.begin(), raw.end());
                            }
                            const auto &coefficients = global.fields.at("coefficients");
                            source.global_coefficients =
                                copy(spline_globals.subspan(coefficients.offset, coefficients.width));
                            if (origin & rules.at("fixed_angle_mask")) {
                                const auto index = (scale & rules.at("fixed_angle_index_mask"));
                                const auto row_width = sizeof(asset::Vec4);
                                source.reference_angles = copy(
                                    spline_globals.subspan(global.at("fixed_angles") + index * row_width, row_width));
                            }
                            spline = std::move(source);
                        }
                        out.push_back({*view,
                            *m,
                            Bytes(pose.begin(), pose.end()),
                            static_cast<std::uint32_t>(index),
                            static_cast<std::uint32_t>(model_index),
                            {collection,
                                static_cast<std::uint32_t>(model_index),
                                {Bytes(rows.begin() + std::size_t(collection) * collection_table.stride,
                                    rows.begin() + (std::size_t(collection) + 1) * collection_table.stride)},
                                {Bytes(model_declarations.begin() + model_index * model_table.stride,
                                    model_declarations.begin() + (model_index + 1) * model_table.stride)},
                                {ambient_declaration}},
                            std::move(procedural),
                            std::move(spline)});
                        return true;
                    }()) {
                        const auto &e = attempt_6_failure;
                        if (!coverage || !asset::isolatable_content_error(e.code)) {
                            operation_failure = diagnostics::Failure(e);
                            return false;
                        }
                        coverage->units.push_back({*root,
                            std::format("static_model_slot:{}", model_index),
                            "placement",
                            {},
                            {},
                            {},
                            static_cast<std::uint32_t>(index),
                            {},
                            asset::DataDiagnostic{e.code, e.message}});
                    }
                }
            }
            for (const auto &[model, count] : missing) {
                diagnostics.push_back({"input_missing",
                    qcodex::localization::message(
                        "message.world.static_model_slot_is_unbound_instances_omitted", {model, count})});
            }
            if (!clutter_collections.empty()) {
                WorldClutter clutter(graph, models, draw, world_key, extract, stop);
                for (const auto collection : clutter_collections) {
                    std::vector<ClutterPlacement> generated;
                    diagnostics::Failure failure;
                    if (!clutter.read(collection, generated, failure)) {
                        if (!coverage || !asset::isolatable_content_error(failure.code)) {
                            operation_failure = std::move(failure);
                            return false;
                        }
                        coverage->units.push_back({*root,
                            std::format("static_collection:{}/clutter", collection),
                            "placement",
                            {},
                            {},
                            {},
                            {},
                            {},
                            asset::DataDiagnostic{failure.code, failure.message}});
                        continue;
                    }
                    if (coverage && !generated.empty()) {
                        coverage->units.push_back({*root,
                            std::format("static_collection:{}/clutter_frame", collection),
                            "frame_deformation",
                            {},
                            {},
                            {},
                            {},
                            {},
                            asset::DataDiagnostic{"semantic_unknown",
                                "File density candidates use highest declared height pages; runtime page residency, density multiplier, visibility, masks and reactive flags are not reconstructed"}});
                    }
                    for (auto &candidate : generated) {
                        out.push_back({candidate.model,
                            candidate.transform,
                            {},
                            candidate.point,
                            candidate.model_slot,
                            {candidate.collection, candidate.model_slot, {}, {}, {}},
                            {},
                            {},
                            std::move(candidate.payload),
                            std::format("static_collection:{}/clutter_tile:{},{}/point:{}",
                                candidate.collection,
                                candidate.tile_x,
                                candidate.tile_y,
                                candidate.point)});
                    }
                }
                if (!clutter.retain_sources(clutter_sources, operation_failure)) {
                    return false;
                }
            }
            if (zero_scale) {
                diagnostics.push_back({"zero_scale_instance",
                    qcodex::localization::message("message.world.zero_scale_static_instances_omitted", {zero_scale})});
            }
            if (!out.empty()) {
                diagnostics.push_back({"semantic_unknown",
                    qcodex::localization::message(
                        "message.world.ordinary_static_collections_have_unconfirmed_spatial_ownership_retained_in_a_separate_partition")});
            }
            operation_output = std::move(out);
            return true;
        }
        bool rebase(asset::MeshData &mesh, std::uint32_t base, diagnostics::Failure &failure) {
            if (base > UINT32_MAX - mesh.material_slot) {
                failure = {
                    "invalid_content", localization::message("message.world.static_material_slot_rebase_overflows")};
                return false;
            }
            mesh.material_slot += base;
            MeshSnapshot snapshot;
            if (!read_mesh_snapshot(mesh.payload, snapshot, failure)) {
                return false;
            }
            if (auto *indices = std::get_if<ParsedIndices>(&snapshot.native_indices);
                indices && indices->state == "source_parsed") {
                if (indices->preview_mapping.present) {
                    failure = {"invalid_content",
                        localization::message("message.world.static_source_slots_already_have_an_explicit_mapping")};
                    return false;
                }
                if (base > UINT32_MAX - indices->source_material_slot) {
                    failure = {"invalid_content",
                        localization::message("message.world.static_source_material_slot_overflows")};
                    return false;
                }
                indices->preview_material_base = base;
            }
            std::string wire;
            constexpr glz::opts options{.format = glz::CBOR, .skip_null_members = false};
            if (const auto error = glz::write<options>(snapshot, wire)) {
                failure = {"invalid_content", glz::format_error(error, wire)};
                return false;
            }
            mesh.payload.bytes.assign(wire.begin(), wire.end());
            return true;
        }

        /// @brief 已装配网格的拥有型向量容量，供整图读取阶段与 OS 采样独立对照。
        std::uint64_t mesh_geometry_capacity(const asset::MeshData &mesh) {
            const auto bytes = [](const auto &values) -> std::uint64_t {
                return std::uint64_t(values.capacity()) * sizeof(typename std::decay_t<decltype(values)>::value_type);
            };
            std::uint64_t size = bytes(mesh.positions) + bytes(mesh.triangles);
            if (mesh.normals) {
                size += bytes(*mesh.normals);
            }
            if (mesh.tangents) {
                size += bytes(*mesh.tangents);
            }
            if (mesh.uvs) {
                size += bytes(*mesh.uvs);
            }
            if (mesh.skin) {
                size += bytes(mesh.skin->joints) + bytes(mesh.skin->weights);
            }
            return size;
        }

        bool skippable(std::string_view code) {
            for (const auto expected : {"input_missing",
                     "missing_dependency",
                     "missing_stream",
                     "missing_input",
                     "semantic_unknown",
                     "unsupported_skin",
                     "unsupported_geometry",
                     "invalid_geometry",
                     "no_geometry_declared"}) {
                if (code == expected) {
                    return true;
                }
            }
            return false;
        }
    } // namespace
    namespace {
        void append_parts(std::vector<ScenePart> &parts, std::vector<Placement> &instances) {
            for (auto &part : parts) {
                Placement placement{};
                placement.model = part.model;
                placement.source_index = part.index;
                placement.transform = part.transform;
                placement.scene_object = std::move(part.label);
                instances.push_back(std::move(placement));
            }
        }
        /// @brief 当前来源图中的场景与待实例化模型。仅 GfxWorld 使用静态摆放及曲线布局。
        struct SceneInputs {
            std::uint64_t key = 0;
            const FeatureRecord *placement_layout = nullptr;
            const ModelLayouts *source_layout = nullptr;
            asset::SceneGeometry scene;
            asset::ProviderPayload clutter_sources;
            std::vector<Placement> instances;
        };
    } // namespace
    static bool read_scene_inputs(const fastfile::PackageGraph &graph,
        fastfile::zone::View wrapper,
        const ModelStreamReader &stream,
        MaterialReader *appearance,
        SceneInputs &inputs,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        asset::GeometryCoverage *coverage,
        const asset::AssetRef *root,
        const WorldZoneReader &external,
        const asset::GeometryReadProgressSink &progress) {
        using namespace geometry;
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        qcodex::asset_readers::ff25::native::fastfile::ByteSpan header;
        if (!graph.bytes(wrapper, header, operation_failure)) {
            return false;
        }
        if (root && root->type_id == "native:25:f2af5147") {
            auto &key = inputs.key;
            std::vector<ScenePart> parts;
            if (!u64(header, 0, key, operation_failure) ||
                !composite_parts(graph, wrapper, parts, operation_failure, stop)) {
                return false;
            }
            auto &scene = inputs.scene;
            scene.source_units_per_meter = 1.f / .0254f;
            scene.logical_key = std::format("{:016x}", key);
            auto &instances = inputs.instances;
            append_parts(parts, instances);
            return true;
        }
        const auto *shell = world_shell_layout(graph, wrapper, operation_failure);
        if (!shell) {
            if (operation_failure.code == "unsupported_layout") {
                operation_failure = {
                    "invalid_content", localization::message("message.world.main_world_wrapper_length_differs")};
            }
            return false;
        }
        std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> body;
        if (!graph.resolve(wrapper, shell->child("world")->offset, body, operation_failure)) {
            return false;
        }
        if (!body) {
            operation_failure = diagnostics::Failure{"input_missing",
                qcodex::localization::message("message.world.main_world_wrapper_has_no_materialized_body")};
            return false;
        }
        if (!u64(header, shell->wire.at("registered_asset_key"), inputs.key, operation_failure)) {
            return false;
        }
        const auto *world_layout = world_body_layout(graph, *body, operation_failure);
        if (!world_layout) {
            return false;
        }
        inputs.placement_layout = world_layout->child("draw")->element;
        inputs.source_layout = graph.model_layouts(*body, operation_failure);
        if (!inputs.source_layout) {
            return false;
        }
        WorldGeometry geometry;
        asset::GeometryCoverage world_coverage;
        if (diagnostics::Failure attempt_5_failure; ![&]() -> bool {
            qcodex::asset_readers::ff25::native::WorldGeometry read_1_input_value;
            if (!read_world_geometry(graph,
                    *body,
                    read_1_input_value,
                    attempt_5_failure,
                    stop,
                    coverage ? &world_coverage : nullptr,
                    root,
                    external,
                    progress)) {
                return false;
            }
            auto read_1 = std::move(read_1_input_value);
            geometry = std::move(read_1);
            if (coverage) {
                coverage->units.insert(coverage->units.end(),
                    std::make_move_iterator(world_coverage.units.begin()),
                    std::make_move_iterator(world_coverage.units.end()));
            }
            return true;
        }()) {
            const auto &e = attempt_5_failure;
            if (!coverage || !asset::isolatable_content_error(e.code)) {
                operation_failure = diagnostics::Failure(e);
                return false;
            }
            coverage->units.push_back(
                {*root, "world_geometry", "geometry", {}, {}, {}, {}, {}, asset::DataDiagnostic{e.code, e.message}});
        }
        auto &scene = inputs.scene;
        // Native CoD coordinates are inches; see docs/preview-capture.md (source scale).
        scene.source_units_per_meter = 1.f / .0254f;
        scene.logical_key = std::format("{:016x}", inputs.key);
        scene.meshes = std::move(geometry.meshes);
        if (appearance) {
            std::vector<std::optional<std::string>> read_1_input_value;
            if (!appearance->scene_materials(geometry.materials, read_1_input_value, operation_failure, progress)) {
                return false;
            }
            auto read_1 = std::move(read_1_input_value);
            scene.material_keys = std::move(read_1);
        } else {
            for (const auto &material : geometry.materials) {
                std::optional<std::string> key;
                if (material) {
                    qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
                    if (!graph.bytes(*material, bytes, operation_failure)) {
                        return false;
                    }
                    std::uint64_t logical;
                    if (!u64(bytes, 0, logical, operation_failure)) {
                        return false;
                    }
                    key = std::format("{:016x}", logical);
                }
                scene.material_keys.push_back(std::move(key));
            }
        }
        scene.diagnostics = std::move(geometry.diagnostics);
        std::map<std::uint32_t, std::uint32_t> partitions;
        const auto partition = [&](std::uint32_t zone) {
            const auto found = partitions.find(zone);
            if (found != partitions.end()) {
                return found->second;
            }
            const auto index = static_cast<std::uint32_t>(scene.partitions.size());
            scene.partitions.push_back({qcodex::localization::message("message.world.partition", {zone}), {}});
            partitions.emplace(zone, index);
            return index;
        };
        constexpr asset::SceneTransform identity = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        std::size_t auxiliary = 0;
        for (std::size_t n = 0; n < geometry.zones.size(); ++n) {
            if (appearance) {
                bool skip;
                if (!appearance->world_auxiliary_only(scene.meshes[n].material_slot, skip, operation_failure)) {
                    return false;
                }

                if (skip) {
                    ++auxiliary;
                    continue;
                }
            }
            scene.instances.push_back({static_cast<std::uint32_t>(n), partition(geometry.zones[n]), identity});
        }
        if (auxiliary) {
            scene.diagnostics.push_back({"auxiliary_only_world_surface",
                qcodex::localization::message(
                    "message.world.auxiliary_only_world_surfaces_retain_source_meshes_without_an_ordinary_colour_instance",
                    {auxiliary})});
        }
        auto &instances = inputs.instances;
        auto &clutter_sources = inputs.clutter_sources;
        ReadStage placement_source(progress, asset::GeometryReadPhase::placements);
        if (diagnostics::Failure attempt_4_failure; ![&]() -> bool {
            std::vector<Placement> read_1;
            if (!placements(graph,
                    *body,
                    inputs.key,
                    stream,
                    clutter_sources,
                    scene.diagnostics,
                    read_1,
                    attempt_4_failure,
                    stop,
                    coverage,
                    root)) {
                return false;
            }
            instances = std::move(read_1);
            return true;
        }()) {
            const auto &e = attempt_4_failure;
            if (!coverage || !asset::isolatable_content_error(e.code)) {
                operation_failure = diagnostics::Failure(e);
                return false;
            }
            coverage->units.push_back(
                {*root, "static_placements", "geometry", {}, {}, {}, {}, {}, asset::DataDiagnostic{e.code, e.message}});
        }
        std::vector<ScenePart> parts;
        if (!scriptable_parts(graph, inputs.key, parts, scene.diagnostics, operation_failure, stop)) {
            return false;
        }
        append_parts(parts, instances);
        return true;
    }
    static bool read_world_impl(const fastfile::PackageGraph &graph,
        fastfile::zone::View wrapper,
        const ModelStreamReader &stream,
        MaterialReader *appearance,
        asset::SceneGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        asset::GeometryCoverage *coverage,
        const asset::AssetRef *root,
        const WorldZoneReader &external,
        const asset::GeometryReadProgressSink &progress,
        bool coarse_static_lods) {
        using namespace geometry;
        SceneInputs inputs;
        if (!read_scene_inputs(graph,
                wrapper,
                stream,
                appearance,
                inputs,
                operation_failure,
                stop,
                coverage,
                root,
                external,
                progress)) {
            return false;
        }
        auto &[key, placement_layout, source_layout, scene, clutter_sources, instances] = inputs;
        constexpr asset::SceneTransform identity = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        std::set<View> deformed_sources;
        if (coarse_static_lods) {
            for (const auto &placement : instances) {
                if (placement.procedural || placement.spline) {
                    deformed_sources.insert(placement.model);
                }
            }
        }
        std::map<View, std::optional<std::uint32_t>> resources;
        ReadStage static_models(progress, asset::GeometryReadPhase::static_models);
        for (const auto &placement : instances) {
            static_models.update(resources.size());
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (resources.contains(placement.model)) {
                continue;
            }
            if (diagnostics::Failure attempt_3_failure; ![&]() -> bool {
                qcodex::asset_readers::ff25::native::fastfile::ByteSpan model_header;
                if (!graph.bytes(placement.model, model_header, attempt_3_failure)) {
                    return false;
                }
                if (model_header.size() != 216 || !model_header[0x12]) {
                    attempt_3_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.world.static_model_header_or_lod_count_is_invalid")};
                    return false;
                }
                std::uint64_t model_key;
                if (!u64(model_header, 0, model_key, attempt_3_failure)) {
                    return false;
                }
                std::vector<float> distances;
                if (!static_model_lod_distances(graph, placement.model, distances, attempt_3_failure)) {
                    return false;
                }
                asset::SceneModel model;
                model.reference_vertical_fov_radians = static_model_reference_fov();
                model.lods.resize(distances.size());
                const bool coarse = coarse_static_lods && !deformed_sources.contains(placement.model);
                std::optional<std::uint32_t> base;
                bool any = false;
                for (std::size_t attempt = 0; attempt < distances.size(); ++attempt) {
                    if ((stop).stop_requested()) {
                        attempt_3_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    const auto level = coarse ? distances.size() - 1 - attempt : attempt;
                    auto &lod = model.lods[level];
                    lod.max_distance = distances[level];
                    if (coarse && any) {
                        QCODEX_MEASURE_COUNT(Ff25::WorldStaticLodsDeferred, 1);
                        continue;
                    }
                    QCODEX_MEASURE_COUNT(Ff25::WorldStaticLodsRequested, 1);
                    diagnostics::Failure attempt_2_failure;
                    const bool attempt_2 = [&]() -> bool {
                        asset::ModelGeometry decoded;
                        asset::GeometryCoverage candidate;
                        if (coverage) {
                            qcodex::asset_readers::ff25::native::ModelUnits units;
                            if (!read_model_units(graph,
                                    placement.model,
                                    static_cast<std::uint32_t>(level),
                                    stream,
                                    units,
                                    attempt_2_failure,
                                    stop,
                                    *root,
                                    ModelAssemblyPurpose::static_reference)) {
                                return false;
                            }
                            decoded = std::move(units.data);
                            candidate = std::move(units.coverage);
                        } else {
                            asset::ModelGeometry read_1;
                            if (!read_model(graph,
                                    placement.model,
                                    static_cast<std::uint32_t>(level),
                                    stream,
                                    read_1,
                                    attempt_2_failure,
                                    stop,
                                    ModelAssemblyPurpose::static_reference)) {
                                return false;
                            }
                            decoded = std::move(read_1);
                        }
                        if (coarse && decoded.meshes.empty()) {
                            const auto issue = std::ranges::find_if(candidate.units, [](const auto &unit) {
                                return unit.capability == "geometry" && unit.diagnostic.has_value();
                            });
                            if (issue != candidate.units.end()) {
                                attempt_2_failure = {issue->diagnostic->code, issue->diagnostic->message};
                            } else {
                                attempt_2_failure = {"input_missing", "FF25 static model LOD has no drawable geometry"};
                            }
                            return false;
                        }
                        if (!base) {
                            if (scene.material_keys.size() > UINT32_MAX) {
                                attempt_2_failure = diagnostics::Failure{"invalid_content",
                                    qcodex::localization::message("message.world.scene_material_count_exceeds_u32")};
                                return false;
                            }
                            base = static_cast<std::uint32_t>(scene.material_keys.size());
                            scene.material_keys.insert(
                                scene.material_keys.end(), decoded.material_keys.begin(), decoded.material_keys.end());
                            diagnostics::Failure attempt_1_failure;
                            const bool attempt_1 = [&]() -> bool {
                                if (appearance) {
                                    if (!appearance->model(placement.model, decoded, attempt_1_failure, !coarse, *base)) {
                                        return false;
                                    }
                                }
                                return true;
                            }();
                            if (!attempt_1) {
                                const auto &e = attempt_1_failure;
                                if (!coverage || !asset::isolatable_content_error(e.code)) {
                                    attempt_2_failure = diagnostics::Failure(e);
                                    return false;
                                }
                                coverage->units.push_back({*root,
                                    placement.label(),
                                    "native_material",
                                    {},
                                    {},
                                    {},
                                    {},
                                    {},
                                    asset::DataDiagnostic{e.code, e.message}});
                            }
                        }
                        const auto mesh_base = scene.meshes.size();
                        for (auto &mesh : decoded.meshes) {
                            if (!rebase(mesh, *base, attempt_2_failure)) {
                                return false;
                            }
                        }
                        if (decoded.meshes.size() > UINT32_MAX - scene.meshes.size()) {
                            attempt_2_failure = diagnostics::Failure{"invalid_content",
                                qcodex::localization::message("message.world.scene_mesh_count_exceeds_u32")};
                            return false;
                        }
                        for (auto &mesh : decoded.meshes) {
                            if (scene.meshes.size() > UINT32_MAX) {
                                attempt_2_failure = diagnostics::Failure{"invalid_content",
                                    qcodex::localization::message("message.world.scene_mesh_count_exceeds_u32")};
                                return false;
                            }
                            lod.meshes.push_back(static_cast<std::uint32_t>(scene.meshes.size()));
                            QCODEX_MEASURE_COUNT(Ff25::WorldStaticMeshGeometryBytes, mesh_geometry_capacity(mesh));
                            QCODEX_MEASURE_COUNT(Ff25::WorldStaticMeshEvidenceBytes, mesh.payload.bytes.capacity());
                            scene.meshes.push_back(std::move(mesh));
                            any = true;
                        }
                        if (coverage) {
                            for (auto &unit : candidate.units) {
                                unit.object = std::format("{}/{}", placement.label(), unit.object);
                                if (unit.material_slot) {
                                    unit.object += std::format("/source_slot:{}", *unit.material_slot);
                                    *unit.material_slot += *base;
                                }
                                if (unit.mesh) {
                                    *unit.mesh += static_cast<std::uint32_t>(mesh_base);
                                }
                                coverage->units.push_back(std::move(unit));
                            }
                        }
                        return true;
                    }();
                    if (!attempt_2) {
                        const auto &e = attempt_2_failure;
                        // 单个模型 LOD 的冻结来源歧义保留为缺口；不选择任意同键来源，
                        // 也不丢弃主场景已核验的世界表面和其他静态模型。
                        const bool ambiguous_model = coverage && e.code == "ambiguous_dependency";
                        if (!skippable(e.code) && !ambiguous_model &&
                            (!coverage || !asset::isolatable_content_error(e.code))) {
                            attempt_3_failure = diagnostics::Failure{e.code,
                                qcodex::localization::message("message.world.static_model_lod",
                                    {std::format("{:016x}", model_key), level, e.message})};
                            return false;
                        }
                        if (coverage) {
                            coverage->units.push_back({*root,
                                std::format("static_model:{:016x}", model_key),
                                "geometry",
                                static_cast<std::uint32_t>(level),
                                {},
                                {},
                                {},
                                {},
                                asset::DataDiagnostic{e.code, e.message}});
                        }
                        scene.diagnostics.push_back({e.code,
                            qcodex::localization::message("message.world.static_model_lod_unavailable",
                                {std::format("{:016x}", model_key), level, e.message})});
                    }
                }
                std::optional<std::uint32_t> index;
                if (any) {
                    index = static_cast<std::uint32_t>(scene.models.size());
                    scene.models.push_back(std::move(model));
                }
                resources.emplace(placement.model, index);
                return true;
            }()) {
                const auto &e = attempt_3_failure;
                if (!coverage || !asset::isolatable_content_error(e.code)) {
                    operation_failure = diagnostics::Failure(e);
                    return false;
                }
                resources.emplace(placement.model, std::nullopt);
                coverage->units.push_back({*root,
                    placement.label(),
                    "geometry",
                    {},
                    {},
                    {},
                    {},
                    {},
                    asset::DataDiagnostic{e.code, e.message}});
            }
        }
        static_models.update(resources.size());
        std::optional<std::uint32_t> static_partition, object_partition;
        // 派生网格反复引用同一原网格；保存索引可跨coverage扩容，重复证明仍保持歧义。
        std::map<std::uint32_t, std::optional<std::size_t>> base_geometry_units;
        if (coverage) {
            for (std::size_t n = 0; n < coverage->units.size(); ++n) {
                const auto &unit = coverage->units[n];
                if (unit.mesh && unit.capability == "geometry" && !unit.diagnostic) {
                    const auto [found, inserted] = base_geometry_units.emplace(*unit.mesh, n);
                    if (!inserted) {
                        found->second.reset();
                    }
                }
            }
        }
        std::map<std::tuple<View, std::uint16_t, std::uint32_t>, std::optional<std::uint32_t>> deformed_models;
        std::size_t procedural_instances = 0;
        std::size_t spline_instances = 0;
        std::uint64_t released_curve_payload_capacity = 0;
        const auto &source = graph.zones()[0].source;
        QCODEX_MEASURE_SCOPE(Ff25::RealizeWorldPlacements);
        ReadStage placement_progress(progress, asset::GeometryReadPhase::placements, instances.size());
        std::size_t placement_count = 0;
        for (auto &placement : instances) {
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            placement_progress.update(placement_count++);
            auto index = resources.at(placement.model);
            if (!index) {
                continue;
            }
            if (placement.procedural || placement.spline) {
                const auto kind = std::uint16_t(placement.spline ? 1 : 2);
                const auto row = placement.spline ? placement.spline->index : placement.procedural->index;
                const auto row_name = placement.spline ? "spline_row" : "procedural_rest_row";
                const auto deformed_identity = std::tuple{placement.model, kind, row};
                auto found = deformed_models.find(deformed_identity);
                if (found == deformed_models.end()) {
                    diagnostics::Failure failure;
                    std::optional<std::uint32_t> prepared;
                    const bool generated = [&] {
                        QCODEX_MEASURE_SCOPE(Ff25::DeformWorldPlacement);
                        auto model = scene.models[*index];
                        std::vector<asset::MeshData> meshes;
                        std::vector<asset::GeometryUnit> proofs;
                        for (auto &lod : model.lods) {
                            for (auto &mesh_index : lod.meshes) {
                                auto mesh = scene.meshes[mesh_index];
                                const auto source_material_slot = mesh.material_slot;
                                bool packed_spline = false;
                                if (placement.spline && appearance && root &&
                                    !appearance->spline_frame_requested(mesh.material_slot, packed_spline, failure)) {
                                    return false;
                                }
                                const auto ready = placement.spline
                                    ? spline_geometry(*placement.spline,
                                          mesh,
                                          failure,
                                          stop,
                                          packed_spline,
                                          &source_layout->features.spline)
                                    : procedural_rest_geometry(*placement.procedural,
                                          *placement_layout->child("procedural_rows")->element,
                                          mesh,
                                          failure,
                                          stop);
                                if (!ready) {
                                    return false;
                                }
                                if (packed_spline &&
                                    !appearance->bind_spline_reference(mesh, *root, scene.material_keys, failure)) {
                                    return false;
                                }
                                // 派生网格随场景保存完整原证据，序列化增长所余的容量无需随之存活。
                                auto &retained_wire = mesh.payload.bytes;
                                const auto encoded_capacity = retained_wire.capacity();
                                retained_wire.shrink_to_fit();
                                released_curve_payload_capacity += encoded_capacity - retained_wire.capacity();
                                if (scene.meshes.size() + meshes.size() >= UINT32_MAX) {
                                    failure = {"invalid_content", "Deformed mesh count exceeds uint32"};
                                    return false;
                                }
                                const auto prepared_mesh =
                                    static_cast<std::uint32_t>(scene.meshes.size() + meshes.size());
                                if (coverage) {
                                    const auto original = base_geometry_units.find(mesh_index);
                                    if (original == base_geometry_units.end()) {
                                        failure = {
                                            "missing_dependency", "Deformed base mesh has no source coverage unit"};
                                        return false;
                                    }
                                    if (!original->second) {
                                        failure = {"ambiguous_dependency",
                                            "Deformed base mesh has multiple source coverage units"};
                                        return false;
                                    }
                                    auto proof = coverage->units[*original->second];
                                    proof.object += std::format("/{}:{}", row_name, row);
                                    proof.instance = placement.source_index;
                                    proof.mesh = prepared_mesh;
                                    if (packed_spline) {
                                        if (proof.material_slot != source_material_slot) {
                                            failure = {"source_changed",
                                                "Spline coverage slot differs from its original source mesh"};
                                            return false;
                                        }
                                        // 预览槽跟随实际派生网格；原槽与完整来源仍保留于样条私有映射。
                                        proof.material_slot = mesh.material_slot;
                                    }
                                    proofs.push_back(std::move(proof));
                                }
                                mesh_index = prepared_mesh;
                                meshes.push_back(std::move(mesh));
                            }
                        }
                        if (scene.models.size() >= UINT32_MAX) {
                            failure = {"invalid_content", "Deformed model count exceeds uint32"};
                            return false;
                        }
                        prepared = static_cast<std::uint32_t>(scene.models.size());
                        scene.meshes.insert(scene.meshes.end(),
                            std::make_move_iterator(meshes.begin()),
                            std::make_move_iterator(meshes.end()));
                        scene.models.push_back(std::move(model));
                        if (coverage) {
                            coverage->units.insert(coverage->units.end(),
                                std::make_move_iterator(proofs.begin()),
                                std::make_move_iterator(proofs.end()));
                        }
                        return true;
                    }();
                    if (!generated) {
                        if (!coverage || (!skippable(failure.code) && !asset::isolatable_content_error(failure.code))) {
                            operation_failure = std::move(failure);
                            return false;
                        }
                        coverage->units.push_back({*root,
                            std::format("{}:{}", row_name, row),
                            "geometry",
                            {},
                            {},
                            {},
                            placement.source_index,
                            {},
                            asset::DataDiagnostic{failure.code, failure.message}});
                    }
                    found = deformed_models.emplace(deformed_identity, prepared).first;
                }
                index = found->second;
                if (!index) {
                    continue;
                }
                if (placement.spline) {
                    ++spline_instances;
                } else {
                    ++procedural_instances;
                }
                if (coverage && placement.procedural) {
                    coverage->units.push_back({*root,
                        std::format("procedural_row:{}/frame_deformation", placement.procedural->index),
                        "frame_deformation",
                        {},
                        {},
                        {},
                        placement.source_index,
                        {},
                        asset::DataDiagnostic{"semantic_unknown",
                            "Procedural rest curve is available; frame wind, camera minimum thickness and ground deformation are not reconstructed"}});
                }
            }
            if (!placement.scene_object.empty()) {
                if (!object_partition) {
                    object_partition = static_cast<std::uint32_t>(scene.partitions.size());
                    scene.partitions.push_back({placement_layout ? "Scriptable" : "XCompositeModel", {}});
                }
                if (coverage) {
                    coverage->units.push_back({*root,
                        std::move(placement.scene_object),
                        "placement",
                        {},
                        {},
                        {},
                        placement.source_index,
                        {},
                        {}});
                }
                scene.model_instances.push_back({*index, *object_partition, placement.transform, {}});
                continue;
            }
            if (!static_partition) {
                static_partition = static_cast<std::uint32_t>(scene.partitions.size());
                scene.partitions.push_back({qcodex::localization::message("message.world.regular_static_objects"),
                    std::move(clutter_sources)});
            }
            if (placement.clutter) {
                if (coverage) {
                    coverage->units.push_back(
                        {*root, std::move(placement.clutter_object), "placement", {}, {}, {}, {}, {}, {}});
                }
                scene.model_instances.push_back(
                    {*index, *static_partition, placement.transform, std::move(*placement.clutter)});
                continue;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_2;
            if (!graph.bytes(placement.model, read_2, operation_failure)) {
                return false;
            }
            std::uint64_t read_3;
            if (!u64(std::move(read_2), 0, read_3, operation_failure)) {
                return false;
            }
            // 原生 UGB 曲线已在世界空间生成，序列化的原姿态只用于来源核验。
            const auto &transform = placement.procedural || placement.spline ? identity : placement.transform;
            const PlacementSnapshot snapshot{{source.adapter_revision,
                                                 source.identity.family_id,
                                                 source.identity.format_version,
                                                 source.identity.provider_id},
                read_3,
                serialization::Binary{std::move(placement.pose)},
                placement.source_index,
                key,
                std::move(placement.collection),
                std::move(placement.procedural),
                std::move(placement.spline)};
            asset::ProviderPayload payload;
            if (!instance_pose::retain_placement(snapshot, *placement_layout, payload, operation_failure)) {
                return false;
            }
            if (coverage) {
                coverage->units.push_back(
                    {*root, placement.label(), "placement", {}, {}, {}, placement.source_index, {}, {}});
            }
            scene.model_instances.push_back({*index, *static_partition, transform, std::move(payload)});
        }
        placement_progress.update(placement_count);
        QCODEX_MEASURE_COUNT(Ff25::ReleasedCurvePayloadCapacity, released_curve_payload_capacity);
        if (procedural_instances) {
            scene.diagnostics.push_back({"procedural_rest_geometry",
                std::format("{} procedural instances retain native rest curves; frame deformation remains unavailable",
                    procedural_instances)});
        }
        if (spline_instances) {
            scene.diagnostics.push_back({"spline_geometry",
                std::format("{} spline instances use native segment, orientation and output quantization inputs",
                    spline_instances)});
        }
        if (scene.instances.empty() && scene.model_instances.empty()) {
            operation_failure = diagnostics::Failure{"geometry_unavailable",
                qcodex::localization::message(
                    "message.world.world_has_no_available_surface_or_static_model_placements")};
            return false;
        }
        if (!scene.validate(operation_failure)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(scene);
        return true;
    }
    bool read_world(const fastfile::PackageGraph &graph,
        fastfile::zone::View root,
        const ModelStreamReader &stream,
        MaterialReader &appearance,
        asset::SceneGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        asset::GeometryCoverage *coverage,
        const asset::AssetRef *ref,
        const WorldZoneReader &external,
        const asset::GeometryReadProgressSink &progress,
        bool coarse_static_lods) {
        asset::SceneGeometry read_1;
        if (!read_world_impl(
                graph,
                root,
                stream,
                &appearance,
                read_1,
                operation_failure,
                stop,
                coverage,
                ref,
                external,
                progress,
                coarse_static_lods)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }
    bool read_world_data(const fastfile::PackageGraph &graph,
        fastfile::zone::View root,
        const ModelStreamReader &stream,
        asset::SceneGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        asset::GeometryCoverage *coverage,
        const asset::AssetRef *ref,
        const WorldZoneReader &external) {
        asset::SceneGeometry read_1;
        if (!read_world_impl(
                graph, root, stream, nullptr, read_1, operation_failure, stop, coverage, ref, external, {}, false)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }

} // namespace qcodex::asset_readers::ff25::native
