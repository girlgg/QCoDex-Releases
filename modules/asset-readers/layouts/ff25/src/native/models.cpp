#include "model_record.hpp"
#include <qcodex/asset_readers/model/encoding.hpp>
#include <qcodex/asset_readers/model/assembly.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
// Established XModel216/XModelSurfs72/XSurface240 consumer and native skeleton.
#include "models.hpp"
#include <qcodex/serialization/cbor.hpp>
#include "geometry.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/memory/budget.hpp>
#include <Windows.h>
#include <algorithm>
#include <map>
#include <format>

namespace qcodex::asset_readers::ff25::native {
    namespace assembly = ::qcodex::asset_readers::model;
    /// @brief 原生骨架的全部已读取区间，按 ff25.skeleton/1 保存 byte string。
    struct SkeletonSnapshot {
        fastfile::Bytes header, identifiers, parents, reference_pose, rotations, translations;
    };

    /// @brief 骨架头身份字段移位时显式保存配装所需的原始标记。
    struct SkeletonSnapshotWithAlias {
        SkeletonSnapshot source;
        std::uint8_t identifier_alias_flags;
    };
    /// @brief 模型头、LOD 及材质句柄的原始区间，不依赖预览派生数据。
    struct ModelSnapshot {
        fastfile::Bytes header, lods, material_handles;
    };
    namespace {
        using namespace geometry;
        using fastfile::PackageGraph;
        using fastfile::zone::View;
        bool exact(const PackageGraph &graph,
            View view,
            std::size_t size,
            ByteSpan &operation_output,
            diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan b;
            if (!graph.bytes(view, b, operation_failure)) {
                return false;
            }
            if (b.size() != size) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.models.materialized_model_object_length_differs_from_its_native_declaration")};
                return false;
            }
            operation_output = std::move(b);
            return true;
        }
        bool required(const PackageGraph &g,
            View parent,
            std::size_t at,
            std::size_t size,
            View &operation_output,
            diagnostics::Failure &operation_failure) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> v;
            if (!g.resolve(parent, at, v, operation_failure)) {
                return false;
            }
            if (!v) {
                operation_failure = diagnostics::Failure{"missing_dependency",
                    qcodex::localization::message(
                        "message.models.model_reference_0x_is_not_materialized", {std::format("{:x}", at)})};
                return false;
            }
            if (ByteSpan validated_bytes; !exact(g, *v, size, validated_bytes, operation_failure)) {
                return false;
            }
            operation_output = *v;
            return true;
        }
        bool array(const PackageGraph &g,
            View parent,
            std::size_t at,
            std::size_t count,
            std::size_t stride,
            ByteSpan &operation_output,
            diagnostics::Failure &operation_failure) {
            if (!count) {
                operation_output = ByteSpan{};
                return true;
            }
            if (count > SIZE_MAX / stride) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.models.model_array_byte_length_overflows")};
                return false;
            }
            View read_1;
            if (!required(g, parent, at, count * stride, read_1, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_2;
            if (!g.bytes(std::move(read_1), read_2, operation_failure)) {
                return false;
            }
            operation_output = std::move(read_2);
            return true;
        }
        /// @brief 读取已选子级的小表及四条内联拓扑流。基础及导出网格仍与原始索引一一对应。
        bool read_subdivision(const PackageGraph &graph,
            View surface_view,
            ByteSpan surface,
            ByteSpan geometry,
            asset::SurfaceSubdivision &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto *profile = graph.model_layouts(surface_view, failure);
            if (!profile) {
                return false;
            }
            const auto &layouts = *profile;
            const auto &subdivision = layouts.subdivision;
            View child;
            ByteSpan native_child;
            if (!required(graph, surface_view, layouts.surface.at("subdivision"), subdivision.size, child, failure) ||
                !exact(graph, child, subdivision.size, native_child, failure)) {
                return false;
            }
            std::array<ByteSpan, 4> streams;
            for (std::size_t index = 0; index < streams.size(); ++index) {
                const auto &input = layouts.subdivision_inputs[index];
                std::uint32_t count;
                if (!u32(native_child, input.count_slot, count, failure) ||
                    !array(graph, child, input.slot, input.bytes(count), 1, streams[index], failure)) {
                    return false;
                }
            }
            return decode_subdivision(surface, layouts, geometry, native_child, streams, output, failure, stop);
        }
        bool name(const PackageGraph &g,
            View model,
            std::optional<std::string> &operation_output,
            diagnostics::Failure &operation_failure) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> view;
            const auto *profile = g.model_layouts(model, operation_failure);
            if (!profile || !g.resolve(model, profile->model.at("name"), view, operation_failure)) {
                return false;
            }
            if (!view) {
                operation_output = std::optional<std::string>{};
                return true;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan b;
            if (!g.bytes(*view, b, operation_failure)) {
                return false;
            }
            const auto end = std::ranges::find(b, 0);
            if (end == b.end() || end - b.begin() >= 1024 || end + 1 != b.end()) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.source.model_name_has_an_invalid_termination_or_length")};
                return false;
            }
            if (end == b.begin()) {
                operation_output = std::optional<std::string>{};
                return true;
            }
            std::string text(b.begin(), end);
            if (!MultiByteToWideChar(
                    CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0)) {
                operation_failure = diagnostics::Failure{
                    "invalid_content", qcodex::localization::message("message.source.model_name_is_not_utf_8")};
                return false;
            }
            operation_output = std::move(text);
            return true;
        }
        bool skeleton(const PackageGraph &g,
            View model,
            std::optional<asset::SkeletonData> &operation_output,
            diagnostics::Failure &operation_failure) {
            QCODEX_MEASURE_SCOPE(Model::Skeleton);
            const auto *model_layouts = g.model_layouts(model, operation_failure);
            if (!model_layouts) {
                return false;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> view;
            if (!g.resolve(model, model_layouts->model.at("skeleton"), view, operation_failure)) {
                return false;
            }
            if (!view) {
                operation_output = std::optional<asset::SkeletonData>{};
                return true;
            }
            const auto *layouts = g.model_layouts(*view, operation_failure);
            if (!layouts) {
                return false;
            }
            const auto &layout = layouts->skeletal;
            ByteSpan h;
            if (!exact(g, *view, layout.wire.size, h, operation_failure)) {
                return false;
            }
            const auto ordinary = std::size_t(h[layout.wire.at("ordinary_bone_count")]);
            const auto roots = std::size_t(h[layout.wire.at("root_count")]);
            std::uint16_t read_1;
            if (!u16(h, layout.wire.at("extra_bone_count"), read_1, operation_failure)) {
                return false;
            }
            const auto total = ordinary + read_1;
            if (!total && !roots) {
                operation_output = std::optional<asset::SkeletonData>{};
                return true;
            }
            if (!roots || roots > ordinary || total > 65536) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.models.model_skeleton_counts_are_invalid")};
                return false;
            }
            const auto children = total - roots;
            const auto &parent_row = layout.child("parents");
            const auto &rotation_row = layout.child("local_rotations");
            const auto &translation_row = layout.child("local_translations");
            const auto &matrix_row = layout.child("base_mat");
            const auto &identifier_row = layout.child("bone_identifiers");
            ByteSpan parents, rotations, translations, reference, identifiers;
            if (!array(g, *view, parent_row.slot, children, parent_row.stride, parents, operation_failure) ||
                !array(g, *view, rotation_row.slot, children, rotation_row.stride, rotations, operation_failure) ||
                !array(g,
                    *view,
                    translation_row.slot,
                    children,
                    translation_row.stride,
                    translations,
                    operation_failure) ||
                !array(g, *view, matrix_row.slot, total, matrix_row.stride, reference, operation_failure) ||
                !array(g, *view, identifier_row.slot, total, identifier_row.stride, identifiers, operation_failure)) {
                return false;
            }
            // 原模型消费从 XModel +0x24 读取比例，+0x58 的普通骨位图将对应项设为 1。
            std::optional<View> translation_scale_view;
            if (!g.resolve(model, model_layouts->model.at("block_58"), translation_scale_view, operation_failure)) {
                return false;
            }
            ByteSpan translation_scale_bits;
            float model_translation_scale = 1.f;
            if (translation_scale_view) {
                ByteSpan model_header;
                if (!exact(g,
                        *translation_scale_view,
                        model_layouts->translation_scale_mask_bytes,
                        translation_scale_bits,
                        operation_failure) ||
                    !exact(g, model, model_layouts->model.size, model_header, operation_failure) ||
                    !f32(model_header,
                        model_layouts->model.at("translation_scale"),
                        model_translation_scale,
                        operation_failure)) {
                    return false;
                }
            }
            SkeletonSnapshot snapshot{Bytes(h.begin(), h.end()),
                Bytes(identifiers.begin(), identifiers.end()),
                Bytes(parents.begin(), parents.end()),
                Bytes(reference.begin(), reference.end()),
                Bytes(rotations.begin(), rotations.end()),
                Bytes(translations.begin(), translations.end())};
            Bytes wire;
            const auto alias_slot = layout.wire.at("identifier_alias_flags");
            const auto version = h.size() == 152 && alias_slot == 8 ? 1u : 2u;
            const auto error = version == 1
                ? glz::write_cbor(snapshot, wire)
                : glz::write_cbor(SkeletonSnapshotWithAlias{std::move(snapshot), h[alias_slot]}, wire);
            if (error) {
                operation_failure = diagnostics::Failure{"invalid_content", glz::format_error(error, wire)};
                return false;
            }
            asset::SkeletonData result;
            result.ordinary_bone_count = static_cast<std::uint32_t>(ordinary);
            result.root_count = static_cast<std::uint32_t>(roots);
            result.bind_pose_verified = true;
            result.payload = {"native", "ff25.skeleton", version, std::move(wire)};
            const std::array rotation_offsets{layout.base_matrix.at("rotation_0"),
                layout.base_matrix.at("rotation_1"),
                layout.base_matrix.at("rotation_2"),
                layout.base_matrix.at("rotation_3")};
            const std::array translation_offsets{layout.base_matrix.at("translation_0"),
                layout.base_matrix.at("translation_1"),
                layout.base_matrix.at("translation_2")};
            result.bones.reserve(total);
            for (std::size_t n = 0; n < total; ++n) {
                asset::Bone bone;
                std::uint64_t read_2;
                if (!u64(identifiers, n * identifier_row.stride, read_2, operation_failure)) {
                    return false;
                }
                bone.identifier = std::format("{:016x}", read_2);
                if (n >= roots) {
                    const auto i = n - roots;
                    std::uint16_t read_3;
                    if (!u16(parents, i * parent_row.stride, read_3, operation_failure)) {
                        return false;
                    }
                    const auto delta = std::size_t(read_3);
                    if (!delta || delta > n) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message("message.models.skeleton_parent_delta_is_invalid")};
                        return false;
                    }
                    bone.parent = static_cast<std::uint32_t>(n - delta);
                    std::array<std::int16_t, 4> encoded_rotation;
                    for (std::size_t component = 0; component < encoded_rotation.size(); ++component) {
                        std::uint16_t rotation_word;
                        if (!u16(rotations,
                                i * rotation_row.stride + component * sizeof(rotation_word),
                                rotation_word,
                                operation_failure)) {
                            return false;
                        }
                        encoded_rotation[component] = std::bit_cast<std::int16_t>(rotation_word);
                    }
                    if (!::qcodex::asset_readers::model::local_rotation(encoded_rotation, bone.local.rotation)) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message("message.models.skeleton_local_rotation_is_not_normalized")};
                        return false;
                    }
                    for (std::size_t c = 0; c < 3; ++c) {
                        float read_5;
                        if (!f32(translations,
                                i * translation_row.stride + c * sizeof(float),
                                read_5,
                                operation_failure)) {
                            return false;
                        }
                        bone.local.translation[c] = read_5;
                    }
                    if (translation_scale_view) {
                        auto &basis = bone.translation_basis.emplace();
                        basis.offset = bone.local.translation;
                        basis.scale = model_translation_scale;
                        if (n < ordinary) {
                            std::uint32_t scale_word;
                            if (!u32(translation_scale_bits, n / 32 * 4, scale_word, operation_failure)) {
                                return false;
                            }
                            if (scale_word & (0x80000000u >> (n % 32))) {
                                basis.scale = 1.f;
                            }
                        }
                    }
                }
                for (std::size_t c = 0; c < 4; ++c) {
                    float read_6;
                    if (!f32(reference, n * matrix_row.stride + rotation_offsets[c], read_6, operation_failure)) {
                        return false;
                    }
                    bone.reference_world.rotation[c] = read_6;
                }
                for (std::size_t c = 0; c < 3; ++c) {
                    float read_7;
                    if (!f32(reference, n * matrix_row.stride + translation_offsets[c], read_7, operation_failure)) {
                        return false;
                    }
                    bone.reference_world.translation[c] = read_7;
                }
                if (!bone.reference_world.validate(operation_failure)) {
                    return false;
                }

                float sum = 0;
                for (auto v : bone.reference_world.rotation) {
                    sum += v * v;
                }
                const auto norm = std::sqrt(sum);
                for (auto &v : bone.reference_world.rotation) {
                    v /= norm;
                }
                result.bones.push_back(std::move(bone));
            }
            if (!result.validate(operation_failure)) {
                return false;
            }

            operation_output = std::move(result);
            return true;
        }
    } // namespace
    bool read_skeleton(const fastfile::PackageGraph &graph,
        fastfile::zone::View model,
        asset::SkeletonData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const auto *profile = graph.model_layouts(model, operation_failure);
        if (ByteSpan validated_bytes;
            !profile || !exact(graph, model, profile->model.size, validated_bytes, operation_failure)) {
            return false;
        }
        std::optional<asset::SkeletonData> result;
        if (!skeleton(graph, model, result, operation_failure)) {
            return false;
        }
        if (!result) {
            operation_failure = diagnostics::Failure{
                "skeleton_unavailable", qcodex::localization::message("message.models.binding_model_has_no_skeleton")};
            return false;
        }
        if (!result->validate(operation_failure)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(*result);
        return true;
    }
    bool skeleton_deformation_restriction(const fastfile::PackageGraph &graph,
        fastfile::zone::View model,
        std::optional<asset::DeformationRestriction> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        const auto *profile = graph.model_layouts(model, operation_failure);
        if (!profile) {
            return false;
        }
        const auto &layouts = *profile;
        using namespace geometry;
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        ByteSpan h;
        if (!exact(graph, model, layouts.model.size, h, operation_failure)) {
            return false;
        }
        std::uint16_t read_1;
        if (!u16(h, layouts.model.count_at("materials"), read_1, operation_failure)) {
            return false;
        }
        const auto materials = std::size_t(read_1);
        const auto lod_count = std::size_t(h[layouts.model.count_at("lods")]);
        if (!materials) {
            operation_output = std::optional<asset::DeformationRestriction>{};
            return true;
        }
        if (!lod_count || lod_count > 32) {
            operation_failure = diagnostics::Failure{
                "invalid_content", qcodex::localization::message("message.models.model_lod_count_is_invalid")};
            return false;
        }
        // The original animation binding reads default LOD 0. Inspect only its
        // physical surface headers; no vertex, weight buffer or material is read.
        View lod_array;
        if (!required(
                graph, model, layouts.model.at("lods"), lod_count * layouts.lod.size, lod_array, operation_failure)) {
            return false;
        }
        qcodex::asset_readers::ff25::native::fastfile::zone::View read_2;
        if (!graph.subview(lod_array, 0, layouts.lod.size, read_2, operation_failure)) {
            return false;
        }
        qcodex::asset_readers::ff25::native::fastfile::ByteSpan row;
        if (!graph.bytes(std::move(read_2), row, operation_failure)) {
            return false;
        }
        std::uint16_t read_3;
        if (!u16(row, layouts.lod.at("surface_count"), read_3, operation_failure)) {
            return false;
        }
        const auto count = std::size_t(read_3);
        std::uint16_t read_4;
        if (!u16(row, layouts.lod.at("surface_start"), read_4, operation_failure)) {
            return false;
        }
        if (read_4 || count > materials) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.models.lod_surfaces_differ_from_model_material_slots")};
            return false;
        }

        if (!count) {
            operation_output = std::optional<asset::DeformationRestriction>{};
            return true;
        }
        qcodex::asset_readers::ff25::native::fastfile::zone::View read_5;
        if (!graph.subview(lod_array, 0, layouts.lod.size, read_5, operation_failure)) {
            return false;
        }
        std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> surfs;
        if (!graph.asset_field(
                read_5, layouts.lod.at("surface_set"), layouts.lod_surface.kind, surfs, operation_failure)) {
            return false;
        }
        if (!surfs) {
            operation_failure = diagnostics::Failure{"missing_dependency",
                qcodex::localization::message("message.models.selected_model_has_no_materialized_surface_header")};
            return false;
        }
        const auto *surface_profile = graph.model_layouts(*surfs, operation_failure);
        if (!surface_profile) {
            return false;
        }
        ByteSpan read_6;
        if (!exact(graph, *surfs, surface_profile->surface_set.size, read_6, operation_failure)) {
            return false;
        }
        std::uint16_t read_7;
        if (!u16(read_6, surface_profile->surface_set.count_at("surfaces"), read_7, operation_failure)) {
            return false;
        }
        if (read_7 != count) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.models.lod_surface_count_differs_from_xmodelsurfs")};
            return false;
        }
        View surfaces;
        if (!required(graph,
                *surfs,
                surface_profile->surface_set.at("surfaces"),
                count * surface_profile->surface.size,
                surfaces,
                operation_failure)) {
            return false;
        }
        for (std::size_t n = 0; n < count; ++n) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            qcodex::asset_readers::ff25::native::fastfile::zone::View read_8;
            if (!graph.subview(surfaces,
                    n * surface_profile->surface.size,
                    surface_profile->surface.size,
                    read_8,
                    operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_9;
            if (!graph.bytes(std::move(read_8), read_9, operation_failure)) {
                return false;
            }
            std::optional<asset::DeformationRestriction> read_10;
            if (!skin_deformation_restriction(read_9, surface_profile->surface, read_10, operation_failure)) {
                return false;
            }
            if (auto restriction = std::move(read_10)) {
                operation_output = std::move(restriction);
                return true;
            }
        }
        operation_output = std::optional<asset::DeformationRestriction>{};
        return true;
    }
    bool static_model_lod_distances(const fastfile::PackageGraph &graph,
        fastfile::zone::View model,
        std::vector<float> &operation_output,
        diagnostics::Failure &operation_failure) {
        QCODEX_MEASURE_SCOPE(Ff25::StaticModelLodDistances);
        const auto *profile = graph.model_layouts(model, operation_failure);
        if (!profile) {
            return false;
        }
        const auto &layouts = *profile;
        using namespace geometry;
        ByteSpan h;
        if (!exact(graph, model, layouts.model.size, h, operation_failure)) {
            return false;
        }
        const auto count = std::size_t(h[layouts.model.count_at("lods")]);
        if (!count || count > 7) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.models.static_model_lod_count_exceeds_original_selector_range")};
            return false;
        }
        View read_1;
        if (!required(graph, model, layouts.model.at("lods"), count * layouts.lod.size, read_1, operation_failure)) {
            return false;
        }
        qcodex::asset_readers::ff25::native::fastfile::ByteSpan rows;
        if (!graph.bytes(std::move(read_1), rows, operation_failure)) {
            return false;
        }
        std::vector<float> out;
        for (std::size_t n = 0; n < count; ++n) {
            float distance;
            if (!f32(rows, n * layouts.lod.size + layouts.lod.at("distance"), distance, operation_failure)) {
                return false;
            }
            if (!std::isfinite(distance) || distance < 0) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.models.static_model_lod_distance_is_invalid")};
                return false;
            }
            out.push_back(distance);
        }
        operation_output = std::move(out);
        return true;
    }
    bool static_surface_fields(const fastfile::PackageGraph &graph,
        fastfile::zone::View model,
        fastfile::PackageGraph::ReferenceBatch &batch,
        StaticSurfaceFields &fields,
        diagnostics::Failure &failure) {
        using namespace geometry;
        const auto *profile = graph.model_layouts(model, failure);
        ByteSpan h;
        if (!profile || !exact(graph, model, profile->model.size, h, failure)) {
            return false;
        }
        const auto count = std::size_t(h[profile->model.count_at("lods")]);
        View rows;
        if (!required(graph, model, profile->model.at("lods"), count * profile->lod.size, rows, failure)) {
            return false;
        }
        if (!count || count > fields.levels.size()) {
            failure = {"invalid_content", "Invalid static model LOD count"};
            return false;
        }
        fields.offset = profile->lod.at("surface_set");
        fields.kind = profile->lod_surface.kind;
        for (std::size_t level = 0; level < count; ++level) {
            View row;
            ByteSpan header;
            std::uint16_t size;
            if (!graph.subview(rows, level * profile->lod.size, profile->lod.size, row, failure) ||
                !graph.bytes(row, header, failure) || !u16(header, profile->lod.at("surface_count"), size, failure)) {
                return false;
            }
            if (!size) {
                continue;
            }
            fields.levels[level] = {row, size};
            std::optional<View> ignored;
            diagnostics::Failure hint;
            graph.asset_field(row,
                fields.offset,
                fields.kind,
                ignored,
                hint,
                false,
                fastfile::PackageGraph::NameReference::regular,
                &batch);
        }
        return true;
    }
    bool static_model_bounds(const fastfile::PackageGraph &graph,
        const StaticSurfaceFields &fields,
        fastfile::PackageGraph::ReferenceBatch &batch,
        std::optional<asset::SceneModelBounds> &output,
        StaticLodBytes &sizes,
        diagnostics::Failure &failure) {
        QCODEX_MEASURE_SCOPE(Ff25::StaticModelBounds);
        using namespace geometry;
        std::optional<asset::SceneModelBounds> result;
        for (std::size_t level = 0; level < fields.levels.size(); ++level) {
            const auto &[row, size] = fields.levels[level];
            if (!size) {
                continue;
            }
            std::optional<View> set;
            if (!graph.asset_field(row,
                    fields.offset,
                    fields.kind,
                    set,
                    failure,
                    false,
                    fastfile::PackageGraph::NameReference::regular,
                    &batch)) {
                return false;
            }
            if (!set) {
                output.reset();
                return true;
            }
            const auto *layout = graph.model_layouts(*set, failure);
            View surfaces;
            ByteSpan data;
            if (!layout ||
                !required(
                    graph, *set, layout->surface_set.at("surfaces"), size * layout->surface.size, surfaces, failure) ||
                !graph.bytes(surfaces, data, failure)) {
                return false;
            }
            for (std::size_t n = 0; n < size; ++n) {
                SurfaceBounds bounds;
                const auto surface = data.subspan(n * layout->surface.size, layout->surface.size);
                std::uint16_t vertices, triangles;
                if (!u16(surface, layout->surface.at("vertex_count"), vertices, failure) ||
                    !u16(surface, layout->surface.at("triangle_count"), triangles, failure) ||
                    !surface_bounds(surface, layout->surface, bounds, failure)) {
                    return false;
                }
                sizes[level] +=
                    std::uint64_t(vertices) * (sizeof(asset::Vec3) * 2 + sizeof(asset::Vec4) + sizeof(asset::Vec2)) +
                    std::uint64_t(triangles) * sizeof(std::array<std::uint32_t, 3>);
                asset::SceneModelBounds box;
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    const auto half = bounds.extent[axis] + bounds.tolerance(axis);
                    const auto low = std::nextafter(float(bounds.center[axis] - half), -INFINITY);
                    const auto high = std::nextafter(float(bounds.center[axis] + half), INFINITY);
                    box.minimum[axis] = result ? (std::min)(low, result->minimum[axis]) : low;
                    box.maximum[axis] = result ? (std::max)(high, result->maximum[axis]) : high;
                }
                result = box;
            }
        }
        output = result;
        return true;
    }

    float static_model_reference_fov() {
        return 2.0f * std::atan(1.0f / 2.118673f);
    }
    struct SurfaceBuffer {
        ByteSpan bytes;
        ByteSpan header;
        std::uint64_t stream_key = 0;
        bool resident = false;
        bool own_shared = false;
    };

    /** @brief 当前 LOD 或表面集合顺序消费的外流缓冲；已装配的网格独立拥有数据。 */
    class SurfaceStreams final {
    public:
        ~SurfaceStreams() {
            QCODEX_MEASURE_COUNT(Ff25::ModelBufferBytesReleasedAtScopeEnd, retained_bytes());
        }

        /// @brief 返回借用的外流数据，有效至当前表面的同步消费结束。
        bool read(std::uint64_t key,
            std::size_t size,
            const ModelStreamReader &read_stream,
            ByteSpan &output,
            diagnostics::Failure &failure) {
            auto found = buffers.find(key);
            if (found == buffers.end() || (found->second.source_size == size && found->second.bytes.empty())) {
                release_under_pressure(size);
                Bytes bytes;
                if (!read_stream(key, size, bytes, failure)) {
                    return false;
                }
                QCODEX_MEASURE_COUNT(Ff25::ModelStreamedTemporaryBytes, bytes.capacity());
                if (found == buffers.end()) {
                    const auto source_size = bytes.size();
                    found = buffers.emplace(key, Buffer{source_size, std::move(bytes)}).first;
                } else {
                    found->second.bytes = std::move(bytes);
                }
            }
            if (found->second.source_size != size || found->second.bytes.size() != size) {
                failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.models.surface_stream_length_contradicts_its_full_key_declaration")};
                return false;
            }
            output = found->second.bytes;
            return true;
        }

    private:
        struct Buffer {
            std::size_t source_size;
            Bytes bytes;
        };
        std::map<std::uint64_t, Buffer> buffers;

        /// @brief 当前表面尚未借用缓冲时，根据主机余量释放前序缓冲，保留已核验的外流长度。
        void release_under_pressure(std::size_t next_bytes) {
            memory::SystemHeadroom headroom;
            if (buffers.empty() || !memory::system_headroom(headroom) ||
                (next_bytes <= headroom.commit && next_bytes <= headroom.physical)) {
                return;
            }
            QCODEX_MEASURE_COUNT(Ff25::ModelBufferBytesReleasedUnderPressure, retained_bytes());
            for (auto &[_, buffer] : buffers) {
                buffer.bytes = Bytes{};
            }
        }

        std::uint64_t retained_bytes() const {
            std::uint64_t size = 0;
            for (const auto &[_, buffer] : buffers) {
                size += buffer.bytes.capacity();
            }
            return size;
        }
    };

    /// @brief 按表面与父集合选择驻留或外流的几何、实例数据。返回字节供当前表面同步消费。
    static bool read_surface_buffer(const PackageGraph &graph,
        std::string_view field,
        View surface_set,
        View surface_view,
        const ModelStreamReader &read_stream,
        SurfaceStreams &buffers,
        SurfaceBuffer &output,
        diagnostics::Failure &failure) {
        const auto *profile = graph.model_layouts(surface_view, failure);
        if (!profile) {
            return false;
        }
        std::optional<View> shared_source;
        if (!graph.resolve(surface_view, profile->surface.at(field), shared_source, failure)) {
            return false;
        }
        const bool own_shared = shared_source.has_value();
        if (!shared_source) {
            const auto *set_profile = graph.model_layouts(surface_set, failure);
            if (!set_profile) {
                return false;
            }
            View parent_shared;
            if (!required(graph,
                    surface_set,
                    set_profile->surface_set.at(field),
                    set_profile->shared_buffer.size,
                    parent_shared,
                    failure)) {
                return false;
            }
            shared_source = parent_shared;
        }
        const auto *shared_profile = graph.model_layouts(*shared_source, failure);
        if (!shared_profile) {
            return false;
        }
        const auto &shared = shared_profile->shared_buffer;
        ByteSpan shared_header;
        if (!exact(graph, *shared_source, shared.size, shared_header, failure)) {
            return false;
        }
        std::uint64_t stream_key;
        if (!u64(shared_header, shared.at("geometry_stream_key"), stream_key, failure)) {
            return false;
        }
        std::uint32_t declared_buffer_size;
        if (!u32(shared_header, shared.at("buffer_byte_count"), declared_buffer_size, failure)) {
            return false;
        }
        const auto buffer_size = std::size_t(declared_buffer_size);
        if (!buffer_size) {
            failure = diagnostics::Failure{
                "invalid_content", qcodex::localization::message("message.models.surface_shared_buffer_is_empty")};
            return false;
        }
        std::uint64_t resident_pointer;
        if (!u64(shared_header, shared.at("inline_data"), resident_pointer, failure)) {
            return false;
        }
        const bool resident = resident_pointer != 0;
        ByteSpan geometry_buffer;
        if (resident) {
            View resident_view;
            if (!required(graph, *shared_source, shared.at("inline_data"), buffer_size, resident_view, failure)) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan resident_bytes;
            if (!graph.bytes(resident_view, resident_bytes, failure)) {
                return false;
            }
            geometry_buffer = resident_bytes;
        } else {
            if (!stream_key) {
                failure = diagnostics::Failure{"missing_dependency",
                    qcodex::localization::message("message.models.surface_has_neither_resident_data_nor_stream_key")};
                return false;
            }
            if (!buffers.read(stream_key, buffer_size, read_stream, geometry_buffer, failure)) {
                return false;
            }
        }
        output = {geometry_buffer, shared_header, stream_key, resident, own_shared};
        return true;
    }

    bool read_surface_set_preview(const PackageGraph &graph,
        View header,
        const ModelStreamReader &read_stream,
        asset::SourceGeometryPreview &preview,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        const auto *profile = graph.model_layouts(header, failure);
        if (!profile) {
            return false;
        }
        const auto &layouts = *profile;
        ByteSpan root;
        std::uint64_t key;
        std::uint16_t count;
        if (!exact(graph, header, layouts.surface_set.size, root, failure) ||
            !u64(root, layouts.surface_set.at("registered_asset_key"), key, failure) ||
            !u16(root, layouts.surface_set.count_at("surfaces"), count, failure)) {
            return false;
        }
        if (!count) {
            failure = {"geometry_unavailable", "FF25 surface set declares no surfaces"};
            return false;
        }
        View array;
        if (!required(graph,
                header,
                layouts.surface_set.at("surfaces"),
                std::size_t(count) * layouts.surface.size,
                array,
                failure)) {
            return false;
        }
        preview.scene.logical_key = std::format("{:016x}", key);
        preview.scene.source_units_per_meter = 1.f / .0254f;
        preview.scene.source_up_axis = asset::SourceUpAxis::positive_z;
        SurfaceStreams buffers;
        const auto meshlet = index_layout(layouts).meshlet;
        for (std::uint32_t i = 0; i < count; ++i) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            diagnostics::Failure surface_failure;
            View view;
            ByteSpan surface;
            SurfaceBuffer buffer;
            asset::MeshData mesh;
            if (graph.subview(
                    array, std::size_t(i) * layouts.surface.size, layouts.surface.size, view, surface_failure) &&
                graph.bytes(view, surface, surface_failure) &&
                read_surface_buffer(
                    graph, "geometry_buffer", header, view, read_stream, buffers, buffer, surface_failure) &&
                decode_surface(surface, layouts.surface, meshlet, buffer.bytes, i, 0, mesh, surface_failure, stop)) {
                assembly::append_surface_preview(preview, i, std::move(mesh));
            } else if (asset::isolatable_content_error(surface_failure.code)) {
                assembly::append_surface_preview(
                    preview, i, {}, asset::DataDiagnostic{surface_failure.code, surface_failure.message});
            } else {
                failure = std::move(surface_failure);
                return false;
            }
        }
        if (preview.scene.meshes.empty()) {
            const auto &issue = *preview.coverage.units.front().diagnostic;
            failure = {issue.code, issue.message};
            return false;
        }
        return true;
    }

    static bool read_model_data(const fastfile::PackageGraph &graph,
        fastfile::zone::View model_view,
        std::uint32_t selected,
        const ModelStreamReader &read_stream,
        asset::ModelGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        ModelAssemblyPurpose purpose,
        bool allow_unresolved_materials,
        asset::GeometryCoverage *coverage,
        const asset::AssetRef *root) {
        const auto *profile = graph.model_layouts(model_view, operation_failure);
        if (!profile) {
            return false;
        }
        const auto &layouts = *profile;
        QCODEX_MEASURE_SCOPE(Model::Assemble);
        using namespace geometry;
        ByteSpan model_header;
        if (!exact(graph, model_view, layouts.model.size, model_header, operation_failure)) {
            return false;
        }
        std::uint64_t model_key;
        if (!u64(model_header, layouts.model.at("registered_asset_key"), model_key, operation_failure)) {
            return false;
        }
        std::uint16_t declared_materials;
        if (!u16(model_header, layouts.model.count_at("materials"), declared_materials, operation_failure)) {
            return false;
        }
        const auto material_count = std::size_t(declared_materials);
        const auto lod_count = std::size_t(model_header[layouts.model.count_at("lods")]);
        if (selected >= lod_count) {
            operation_failure = diagnostics::Failure{
                "invalid_lod", qcodex::localization::message("message.models.model_lod_index_exceeds_its_declaration")};
            return false;
        }
        if (!lod_count || lod_count > 32) {
            operation_failure = diagnostics::Failure{
                "invalid_content", qcodex::localization::message("message.models.model_lod_count_is_invalid")};
            return false;
        }
        View lod_array;
        if (!required(graph,
                model_view,
                layouts.model.at("lods"),
                lod_count * layouts.lod.size,
                lod_array,
                operation_failure)) {
            return false;
        }
        qcodex::asset_readers::ff25::native::fastfile::ByteSpan lods;
        if (!graph.bytes(lod_array, lods, operation_failure)) {
            return false;
        }
        asset::ModelGeometry result;
        // Native CoD coordinates are inches; see docs/preview-capture.md (source scale).
        result.source_units_per_meter = 1.f / .0254f;
        result.source_up_axis = asset::SourceUpAxis::positive_z;
        result.logical_key = std::format("{:016x}", model_key);
        if (diagnostics::Failure name_failure; ![&]() -> bool {
            std::optional<std::string> model_name;
            if (!name(graph, model_view, model_name, name_failure)) {
                return false;
            }
            result.name = std::move(model_name);
            return true;
        }()) {
            const auto &e = name_failure;
            if (!coverage || !asset::isolatable_content_error(e.code)) {
                operation_failure = diagnostics::Failure(e);
                return false;
            }
            coverage->units.push_back(
                {*root, "root", "name", selected, {}, {}, {}, {}, asset::DataDiagnostic{e.code, e.message}});
        }
        result.selected_lod = selected;
        std::vector<assembly::LodDeclaration> declarations;
        declarations.reserve(lod_count);
        for (std::size_t lod_index = 0; lod_index < lod_count; ++lod_index) {
            const auto lod_header = lods.subspan(lod_index * layouts.lod.size, layouts.lod.size);
            std::uint16_t surface_count, surface_start;
            if (!u16(lod_header, layouts.lod.at("surface_count"), surface_count, operation_failure) ||
                !u16(lod_header, layouts.lod.at("surface_start"), surface_start, operation_failure)) {
                return false;
            }
            declarations.push_back({surface_start, surface_count});
        }
        if (!assembly::read_lods(
                declarations, static_cast<std::uint32_t>(material_count), true, result.lods, operation_failure)) {
            return false;
        }
        std::vector<std::optional<fastfile::zone::View>> surface_sets;
        for (std::size_t lod_index = 0; lod_index < lod_count; ++lod_index) {
            auto &lod = result.lods[lod_index];
            const auto count = lod.surface_count;
            if (!count) {
                lod.unavailable_reason = material_count ? "empty_lod" : "no_geometry_declared";
            }
            std::optional<View> surface_set;
            if (count && (!coverage || lod_index == selected)) {
                qcodex::asset_readers::ff25::native::fastfile::zone::View lod_view;
                if (!graph.subview(
                        lod_array, lod_index * layouts.lod.size, layouts.lod.size, lod_view, operation_failure)) {
                    return false;
                }
                std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> resolved_surface_set;
                if (!graph.asset_field(lod_view,
                        layouts.lod.at("surface_set"),
                        layouts.lod_surface.kind,
                        resolved_surface_set,
                        operation_failure)) {
                    return false;
                }
                surface_set = resolved_surface_set;
            }
            if (count && !surface_set && (!coverage || lod_index == selected)) {
                lod.unavailable_reason = "missing_xmodelsurfs";
            }
            if (surface_set) {
                const auto *surface_profile = graph.model_layouts(*surface_set, operation_failure);
                if (!surface_profile) {
                    return false;
                }
                ByteSpan surface_set_header;
                if (!exact(graph,
                        *surface_set,
                        surface_profile->surface_set.size,
                        surface_set_header,
                        operation_failure)) {
                    return false;
                }
                std::uint16_t declared_surfaces;
                if (!u16(surface_set_header,
                        surface_profile->surface_set.count_at("surfaces"),
                        declared_surfaces,
                        operation_failure)) {
                    return false;
                }
                if (declared_surfaces != count) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.models.lod_surface_count_differs_from_xmodelsurfs")};
                    return false;
                }
            }
            surface_sets.push_back(surface_set);
        }
        const auto &lod = result.lods[selected];
        if (lod.unavailable_reason && *lod.unavailable_reason != "no_geometry_declared") {
            operation_failure = diagnostics::Failure{"missing_dependency",
                qcodex::localization::message(
                    "message.models.selected_model_lod_is_unavailable", {*lod.unavailable_reason})};
            return false;
        }
        const auto &material_field = layouts.model_payloads.at("materials");
        const auto &material_slot = *layouts.material_slot;
        std::optional<View> material_array;
        if (diagnostics::Failure materials_failure; ![&]() -> bool {
            if (material_count) {
                View material_view;
                if (!required(graph,
                        model_view,
                        layouts.model.at("materials"),
                        material_count * material_field.stride,
                        material_view,
                        materials_failure)) {
                    return false;
                }
                material_array = std::move(material_view);
            }
            return true;
        }()) {
            const auto &e = materials_failure;
            if (!coverage || !asset::isolatable_content_error(e.code)) {
                operation_failure = diagnostics::Failure(e);
                return false;
            }
            coverage->units.push_back({*root,
                "material_handles",
                "native_material",
                selected,
                {},
                {},
                {},
                {},
                asset::DataDiagnostic{e.code, e.message}});
        }
        {
            QCODEX_MEASURE_SCOPE(Model::MaterialReferences);
            for (std::size_t n = 0; n < material_count; ++n) {
                std::optional<std::string> key;
                std::uint64_t handle = 0;
                if (material_array) {
                    qcodex::asset_readers::ff25::native::fastfile::ByteSpan handles;
                    if (!graph.bytes(*material_array, handles, operation_failure)) {
                        return false;
                    }
                    std::uint64_t value;
                    if (!u64(handles, n * material_field.stride + material_slot.offset, value, operation_failure)) {
                        return false;
                    }
                    handle = value;
                }
                if (handle) {
                    if (diagnostics::Failure material_failure; ![&]() -> bool {
                        std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> material_view;
                        if (!graph.asset_field(*material_array,
                                n * material_field.stride + material_slot.offset,
                                material_slot.kind,
                                material_view,
                                material_failure)) {
                            return false;
                        }
                        if (material_view) {
                            qcodex::asset_readers::ff25::native::fastfile::ByteSpan material_header;
                            if (!graph.bytes(*material_view, material_header, material_failure)) {
                                return false;
                            }
                            std::uint64_t material_key;
                            if (!u64(std::move(material_header), 0, material_key, material_failure)) {
                                return false;
                            }
                            key = std::format("{:016x}", material_key);
                        }
                        return true;
                    }()) {
                        const auto &e = material_failure;
                        const bool optional_material = e.code == "input_missing" || e.code == "missing_input" ||
                            e.code == "semantic_unknown" ||
                            (allow_unresolved_materials && e.code == "dependency_unresolved");
                        if (coverage ? !asset::isolatable_content_error(e.code) : !optional_material) {
                            operation_failure = diagnostics::Failure(e);
                            return false;
                        }
                        if (coverage && n >= lod.surface_start && n < lod.surface_start + lod.surface_count) {
                            coverage->units.push_back({*root,
                                "material_handles",
                                "native_material",
                                selected,
                                {},
                                static_cast<std::uint32_t>(n),
                                {},
                                {},
                                asset::DataDiagnostic{e.code, e.message}});
                        }
                    }
                }
                result.material_keys.push_back(std::move(key));
            }
        }
        ByteSpan material_handles;
        if (material_array) {
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan handles;
            if (!graph.bytes(*material_array, handles, operation_failure)) {
                return false;
            }
            material_handles = handles;
        }
        const ModelSnapshot model_snapshot{Bytes(model_header.begin(), model_header.end()),
            Bytes(lods.begin(), lods.end()),
            Bytes(material_handles.begin(), material_handles.end())};
        Bytes model_wire;
        if (const auto error = glz::write_cbor(model_snapshot, model_wire)) {
            operation_failure = diagnostics::Failure{"invalid_content", glz::format_error(error, model_wire)};
            return false;
        }
        result.payload = {"native", "ff25.model", 1, std::move(model_wire)};
        if (purpose == ModelAssemblyPurpose::model) {
            if (diagnostics::Failure skeleton_failure; ![&]() -> bool {
                std::optional<asset::SkeletonData> skeleton_data;
                if (!skeleton(graph, model_view, skeleton_data, skeleton_failure)) {
                    return false;
                }
                result.skeleton = std::move(skeleton_data);
                return true;
            }()) {
                const auto &e = skeleton_failure;
                if (!coverage || !asset::isolatable_content_error(e.code)) {
                    operation_failure = diagnostics::Failure(e);
                    return false;
                }
                result.skeleton_diagnostic = asset::DataDiagnostic{e.code, e.message};
                coverage->units.push_back(
                    {*root, "skeleton", "skeleton", selected, {}, {}, {}, {}, result.skeleton_diagnostic});
            }
        }
        if (!material_count) {
            return assembly::publish(std::move(result), !coverage, operation_output, operation_failure, stop);
        }
        if (!surface_sets[selected]) {
            operation_failure = diagnostics::Failure{"missing_dependency",
                qcodex::localization::message("message.models.selected_model_has_no_materialized_surface_header")};
            return false;
        }
        const auto surface_set = *surface_sets[selected];
        const auto *surface_profile = graph.model_layouts(surface_set, operation_failure);
        if (!surface_profile) {
            return false;
        }
        View surface_array;
        if (!required(graph,
                surface_set,
                surface_profile->surface_set.at("surfaces"),
                std::size_t(lod.surface_count) * surface_profile->surface.size,
                surface_array,
                operation_failure)) {
            return false;
        }
        SurfaceStreams buffers;
        const auto evidence_layout = index_layout(*surface_profile);
        for (std::size_t surface_index = 0; surface_index < lod.surface_count; ++surface_index) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (diagnostics::Failure surface_failure; ![&]() -> bool {
                qcodex::asset_readers::ff25::native::fastfile::zone::View surface_view;
                if (!graph.subview(surface_array,
                        surface_index * surface_profile->surface.size,
                        surface_profile->surface.size,
                        surface_view,
                        surface_failure)) {
                    return false;
                }
                qcodex::asset_readers::ff25::native::fastfile::ByteSpan surface;
                if (!graph.bytes(surface_view, surface, surface_failure)) {
                    return false;
                }
                SurfaceBuffer buffer;
                if (!read_surface_buffer(graph,
                        "geometry_buffer",
                        surface_set,
                        surface_view,
                        read_stream,
                        buffers,
                        buffer,
                        surface_failure)) {
                    return false;
                }
                const auto &[geometry_buffer, shared_header, stream_key, resident, own_shared] = buffer;
                diagnostics::Failure decode_failure;
                const bool decoded_surface = [&]() -> bool {
                    std::uint16_t surface_flags;
                    if (!u16(surface, surface_profile->surface.at("flags"), surface_flags, decode_failure)) {
                        return false;
                    }
                    std::uint32_t weight_bytes;
                    if (!u32(surface, surface_profile->surface.at("skin_byte_count"), weight_bytes, decode_failure)) {
                        return false;
                    }
                    if ((surface_flags == 0x1403 ||
                            (purpose == ModelAssemblyPurpose::model &&
                                ((surface_flags & 2) && weight_bytes ||
                                    (!(surface_flags & 2) &&
                                        surface[surface_profile->surface.count_at("rigid_groups")])))) &&
                        (!result.skeleton || !result.skeleton->bind_pose_verified)) {
                        decode_failure = diagnostics::Failure{"missing_dependency",
                            result.skeleton_diagnostic ? result.skeleton_diagnostic->message
                                                       : qcodex::localization::message(
                                                             "message.model.skin_requires_a_verified_bind_skeleton")};
                        return false;
                    }
                    asset::MeshData mesh;
                    if (!decode_surface(surface,
                            surface_profile->surface,
                            evidence_layout.meshlet,
                            geometry_buffer,
                            static_cast<std::uint32_t>(surface_index),
                            lod.surface_start + static_cast<std::uint32_t>(surface_index),
                            mesh,
                            decode_failure,
                            stop)) {
                        return false;
                    }
                    std::optional<std::vector<std::uint16_t>> auxiliary;
                    std::optional<serialization::Binary> deformation_factors;
                    if (result.skeleton && result.skeleton->bind_pose_verified) {
                        std::optional<asset::SkinWeights> complex_weights;
                        if (!complex_skin(surface,
                                surface_profile->surface,
                                evidence_layout.meshlet.size,
                                geometry_buffer,
                                *result.skeleton,
                                auxiliary,
                                deformation_factors,
                                complex_weights,
                                decode_failure,
                                stop)) {
                            return false;
                        }
                        mesh.skin = std::move(complex_weights);
                        if (!mesh.skin) {
                            ByteSpan rigid_records;
                            if (!array(graph,
                                    surface_view,
                                    surface_profile->surface.at("rigid_groups"),
                                    surface[surface_profile->surface.count_at("rigid_groups")],
                                    surface_profile->rigid_group.size,
                                    rigid_records,
                                    decode_failure)) {
                                return false;
                            }
                            std::optional<asset::SkinWeights> rigid_weights;
                            if (!rigid_skin(surface,
                                    evidence_layout,
                                    rigid_records,
                                    result.skeleton->bones.size(),
                                    rigid_weights,
                                    decode_failure)) {
                                return false;
                            }
                            mesh.skin = std::move(rigid_weights);
                        }
                        if (mesh.skin &&
                            !attach_frame_rebuild(
                                surface, surface_profile->surface, geometry_buffer, *mesh.skin, decode_failure, stop)) {
                            return false;
                        }
                    }
                    // 8582880 -> 880A870 -> 880AB10。实际可读 0x0012 样本的 LOD +0x40 bit 0
                    // 和 surface +0x0d 都启用唯一的 120 B 子级。
                    if (purpose == ModelAssemblyPurpose::model && mesh.skin &&
                        surface_flags == surface_profile->subdivision_surface_flags &&
                        surface[surface_profile->surface.count_at("subdivision")] == 1 &&
                        (lods[selected * layouts.lod.size + layouts.lod.at("subdivision_flags")] &
                            layouts.subdivision_lod_mask)) {
                        asset::SurfaceSubdivision subdivision;
                        if (!read_subdivision(
                                graph, surface_view, surface, geometry_buffer, subdivision, decode_failure, stop)) {
                            return false;
                        }
                        mesh.subdivision = std::move(subdivision);
                    }
                    const auto &source = graph.zones()[0].source;
                    const auto binary = [](ByteSpan bytes) {
                        return serialization::Binary{Bytes(bytes.begin(), bytes.end())};
                    };
                    const IndexOrigin origin{{source.identity.provider_id,
                                                 source.identity.family_id,
                                                 source.identity.format_version,
                                                 source.adapter_revision},
                        source.reader_revision,
                        model_key,
                        selected,
                        surface_index,
                        own_shared ? "surface_offset80" : "parent_lod_offset10",
                        binary(shared_header),
                        resident ? "resident" : "streamed",
                        stream_key};
                    ByteSpan rigid_records;
                    if (purpose == ModelAssemblyPurpose::model) {
                        ByteSpan records;
                        if (!array(graph,
                                surface_view,
                                surface_profile->surface.at("rigid_groups"),
                                surface[surface_profile->surface.count_at("rigid_groups")],
                                surface_profile->rigid_group.size,
                                records,
                                decode_failure)) {
                            return false;
                        }
                        rigid_records = records;
                    }
                    NativeVertexInputs native_vertices;
                    if (!vertex_inputs(surface,
                            surface_profile->surface,
                            geometry_buffer,
                            mesh.positions.size(),
                            native_vertices,
                            decode_failure)) {
                        return false;
                    }
                    SourceIndices native_indices;
                    if (!source_indices(surface,
                            evidence_layout,
                            geometry_buffer,
                            mesh,
                            origin,
                            native_indices,
                            decode_failure,
                            stop)) {
                        return false;
                    }
                    // 实例流的 +0x58 与几何流不共址。先消费几何，防止额外读取使借用的外流字节失效。
                    if (surface_flags & 0x20u) {
                        std::uint32_t offset;
                        if (!u32(surface,
                                surface_profile->surface.at("self_visibility_offset"),
                                offset,
                                decode_failure)) {
                            return false;
                        }
                        if (offset != UINT32_MAX) {
                            SurfaceBuffer instance;
                            if (!read_surface_buffer(graph,
                                    "instance_buffer",
                                    surface_set,
                                    surface_view,
                                    read_stream,
                                    buffers,
                                    instance,
                                    decode_failure) ||
                                !instance_visibility(surface,
                                    surface_profile->surface,
                                    instance.bytes,
                                    mesh.positions.size(),
                                    native_vertices,
                                    decode_failure)) {
                                return false;
                            }
                        }
                    }
                    const MeshSnapshot snapshot{binary(surface),
                        binary(shared_header),
                        binary(rigid_records),
                        std::move(native_vertices),
                        std::move(auxiliary),
                        std::move(native_indices),
                        purpose == ModelAssemblyPurpose::static_reference,
                        {},
                        std::move(deformation_factors)};
                    std::string encoded;
                    constexpr glz::opts options{.format = glz::CBOR, .skip_null_members = false};
                    if (const auto error = glz::write<options>(snapshot, encoded)) {
                        decode_failure = {"invalid_content", glz::format_error(error, encoded)};
                        return false;
                    }
                    mesh.payload = {"native", "ff25.mesh", 1, Bytes(encoded.begin(), encoded.end())};
                    return assembly::append_surface(result,
                        std::move(mesh),
                        static_cast<std::uint32_t>(surface_index),
                        decode_failure,
                        coverage,
                        root);
                }();
                if (!decoded_surface) {
                    const auto &e = decode_failure;
                    surface_failure = diagnostics::Failure{
                        purpose == ModelAssemblyPurpose::static_reference && e.code == "invalid_content"
                            ? "invalid_geometry"
                            : e.code,
                        qcodex::localization::message("message.models.model_lod_surface_material_slot_stream",
                            {std::format("{:016x}", model_key),
                                selected,
                                surface_index,
                                lod.surface_start + surface_index,
                                std::format("{:016x}", stream_key),
                                e.message})};
                    return false;
                }
                return true;
            }()) {
                const auto &e = surface_failure;
                if (!coverage || !asset::isolatable_content_error(e.code)) {
                    operation_failure = diagnostics::Failure(e);
                    return false;
                }
                coverage->units.push_back({*root,
                    "surface",
                    "geometry",
                    selected,
                    static_cast<std::uint32_t>(surface_index),
                    lod.surface_start + static_cast<std::uint32_t>(surface_index),
                    {},
                    {},
                    asset::DataDiagnostic{e.code, e.message}});
            }
        }
        return assembly::publish(std::move(result), !coverage, operation_output, operation_failure, stop);
    }
    bool read_model_material_declaration(const fastfile::PackageGraph &graph,
        fastfile::zone::View view,
        asset::ModelGeometry &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        const auto *profile = graph.model_layouts(view, failure);
        if (!profile) {
            return false;
        }
        const auto &layouts = *profile;
        using namespace geometry;
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        ByteSpan header;
        std::uint16_t count;
        if (!exact(graph, view, layouts.model.size, header, failure) ||
            !u16(header, layouts.model.count_at("materials"), count, failure)) {
            return false;
        }
        const auto levels = std::size_t(header[layouts.model.count_at("lods")]);
        if (!levels || levels > 32) {
            failure = {"invalid_content", "Model LOD count is invalid"};
            return false;
        }
        ByteSpan lods;
        if (!array(graph, view, layouts.model.at("lods"), levels, layouts.lod.size, lods, failure)) {
            return false;
        }
        std::vector<assembly::LodDeclaration> declarations;
        for (std::size_t n = 0; n < levels; ++n) {
            std::uint16_t surfaces, first;
            if (!u16(lods, n * layouts.lod.size + layouts.lod.at("surface_count"), surfaces, failure) ||
                !u16(lods, n * layouts.lod.size + layouts.lod.at("surface_start"), first, failure)) {
                return false;
            }
            declarations.push_back({first, surfaces});
        }
        asset::ModelGeometry result;
        // Native CoD coordinates are inches; see docs/preview-capture.md (source scale).
        result.source_units_per_meter = 1.f / .0254f;
        result.source_up_axis = asset::SourceUpAxis::positive_z;
        if (!assembly::read_lods(declarations, count, true, result.lods, failure)) {
            return false;
        }
        result.material_keys.resize(count);
        output = std::move(result);
        return true;
    }
    bool read_model(const fastfile::PackageGraph &graph,
        fastfile::zone::View model,
        std::uint32_t selected,
        const ModelStreamReader &stream,
        asset::ModelGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        ModelAssemblyPurpose purpose,
        bool allow_unresolved_materials) {
        asset::ModelGeometry read_1;
        if (!read_model_data(graph,
                model,
                selected,
                stream,
                read_1,
                operation_failure,
                stop,
                purpose,
                allow_unresolved_materials,
                nullptr,
                nullptr)) {
            return false;
        }
        operation_output = std::move(read_1);
        return true;
    }
    void append_model_coverage(asset::GeometryCoverage &destination,
        asset::GeometryCoverage &&candidate,
        std::string_view label,
        std::uint32_t slot_base,
        std::uint32_t mesh_base) {
        for (auto &unit : candidate.units) {
            unit.object = std::format("{}/{}", label, unit.object);
            if (unit.material_slot) {
                unit.object += std::format("/source_slot:{}", *unit.material_slot);
                *unit.material_slot += slot_base;
            }
            if (unit.mesh) {
                *unit.mesh += mesh_base;
            }
            destination.units.push_back(std::move(unit));
        }
    }

    bool read_model_units(const fastfile::PackageGraph &graph,
        fastfile::zone::View model,
        std::uint32_t selected,
        const ModelStreamReader &stream,
        ModelUnits &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const asset::AssetRef &root,
        ModelAssemblyPurpose purpose) {
        ModelUnits result;
        if (diagnostics::Failure attempt_3_failure; ![&]() -> bool {
            asset::ModelGeometry read_1;
            if (!read_model_data(graph,
                    model,
                    selected,
                    stream,
                    read_1,
                    attempt_3_failure,
                    stop,
                    purpose,
                    false,
                    &result.coverage,
                    &root)) {
                return false;
            }
            result.data = std::move(read_1);
            return true;
        }()) {
            const auto &error = attempt_3_failure;
            if (!asset::isolatable_content_error(error.code)) {
                operation_failure = diagnostics::Failure(error);
                return false;
            }
            // LOD, name and skeleton fields have separate source bindings. A
            // missing LOD table cannot invalidate an independently verified frame
            // used to place another component. No geometry or LOD is fabricated.
            const auto *profile = graph.model_layouts(model, operation_failure);
            ByteSpan h;
            if (!profile || !exact(graph, model, profile->model.size, h, operation_failure)) {
                return false;
            }
            std::uint64_t read_1;
            if (!fastfile::u64(h, profile->model.at("registered_asset_key"), read_1, operation_failure)) {
                return false;
            }
            result.data.logical_key = std::format("{:016x}", read_1);
            result.data.selected_lod = selected;
            result.coverage.units.push_back(
                {root, "root", "geometry", selected, {}, {}, {}, {}, asset::DataDiagnostic{error.code, error.message}});
            diagnostics::Failure attempt_2_failure;
            const bool attempt_2 = [&]() -> bool {
                std::optional<std::string> read_1;
                if (!name(graph, model, read_1, attempt_2_failure)) {
                    return false;
                }
                result.data.name = std::move(read_1);
                return true;
            }();
            if (!attempt_2) {
                const auto &issue = attempt_2_failure;
                if (!asset::isolatable_content_error(issue.code)) {
                    operation_failure = issue;
                    return false;
                }
                result.coverage.units.push_back(
                    {root, "root", "name", selected, {}, {}, {}, {}, asset::DataDiagnostic{issue.code, issue.message}});
            }
            if (purpose == ModelAssemblyPurpose::model) {
                diagnostics::Failure attempt_1_failure;
                const bool attempt_1 = [&]() -> bool {
                    std::optional<asset::SkeletonData> read_1;
                    if (!skeleton(graph, model, read_1, attempt_1_failure)) {
                        return false;
                    }
                    result.data.skeleton = std::move(read_1);
                    return true;
                }();
                if (!attempt_1) {
                    const auto &issue = attempt_1_failure;
                    if (!asset::isolatable_content_error(issue.code)) {
                        operation_failure = issue;
                        return false;
                    }
                    result.data.skeleton_diagnostic = asset::DataDiagnostic{issue.code, issue.message};
                    result.coverage.units.push_back(
                        {root, "skeleton", "skeleton", selected, {}, {}, {}, {}, result.data.skeleton_diagnostic});
                }
            }
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
