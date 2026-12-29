#include "model_record.hpp"
#include <qcodex/serialization/cbor.hpp>
#include <qcodex/serialization/json.hpp>
#include <qcodex/localization/message.hpp>
// Export reads source geometry independently of preview materials, colors, transforms and image plans.
#include "model_export.hpp"
#include "model_geometry.hpp"
#include "material_record.hpp"
#include "model_skeleton.hpp"
#include "blend_shapes.hpp"
#include "xanim.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
namespace qcodex::asset_readers::ff24::native {
    namespace export_records {
        struct Techset {
            std::string key;
        };
        /// @brief ff24.material-fields/1 的原生导出视图；header / values 保持原协议的整数数组。
        struct MaterialSnapshot {
            std::vector<std::uint16_t> header;
            std::vector<std::vector<std::uint16_t>> values;
            std::vector<std::uint16_t> table_28, table_38;
            std::optional<Techset> techset;
        };
    }
    namespace {
        using namespace model_geometry;
        using export_records::MaterialSnapshot;
        Bytes copied(ByteSpan bytes) {
            return {bytes.begin(), bytes.end()};
        }
        std::string hex(ByteSpan bytes) {
            std::string value;
            value.reserve(bytes.size() * 2);
            constexpr char alphabet[] = "0123456789abcdef";
            for (const auto b : bytes) {
                value += alphabet[b >> 4];
                value += alphabet[b & 15];
            }
            return value;
        }
    } // namespace
    bool model_export_source(const serialization::Memory &memory,
        std::size_t at,
        asset::ModelGeometry &model,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const auto &layouts = memory.model_layouts();
        const auto &root = layouts.model;
        const auto &skeletal = layouts.skeletal;
        const auto lod_stride = layouts.lod.size;
        qcodex::asset_readers::ff24::native::ByteSpan header;
        if (!memory.bytes(at, root.size, header, operation_failure)) {
            return false;
        }
        model.source_properties.push_back({"header", copied(header)});
        ModelBlendShapes blend_shapes;
        if (!read_model_blend_shapes(memory, at, blend_shapes, operation_failure, stop)) {
            return false;
        }
        if (blend_shapes.present) {
            model.source_properties.push_back({"blend_shape_header", std::move(blend_shapes.header)});
            model.source_properties.push_back({"blend_shape_identifiers", std::move(blend_shapes.identifier_bytes)});
            model.source_properties.push_back({"blend_shape_mappings", std::move(blend_shapes.mapping_bytes)});
        }
        ModelScalarChannels scalar_channels;
        if (!read_model_scalar_channels(memory, at, scalar_channels, operation_failure, stop)) {
            return false;
        }
        if (scalar_channels.present) {
            model.source_properties.push_back({"scalar_channel_header", std::move(scalar_channels.header)});
            model.source_properties.push_back(
                {"scalar_channel_identifiers", std::move(scalar_channels.identifier_bytes)});
            model.source_properties.push_back({"scalar_channel_values", std::move(scalar_channels.value_bytes)});
            model.source_properties.push_back({"scalar_channel_matrix", std::move(scalar_channels.matrix_bytes)});
        }
        if (header[root.count_at("lods")]) {
            qcodex::asset_readers::ff24::native::Bytes lods_input_value;
            if (!material_array(memory,
                    at + root.at("lods"),
                    std::size_t(header[root.count_at("lods")]) * lod_stride,
                    lods_input_value,
                    operation_failure)) {
                return false;
            }
            auto lods = std::move(lods_input_value);
            ByteSpan read_1;
            if (!range(lods, std::size_t(model.selected_lod) * lod_stride, lod_stride, read_1, operation_failure)) {
                return false;
            }
            model.source_properties.push_back({"lods", copied(std::move(read_1))});
        }
        qcodex::asset_readers::ff24::native::Bytes read_2_input_value;
        if (!material_array(memory,
                at + root.at("materials"),
                model.material_keys.size() * layouts.model_child("materials").stride,
                read_2_input_value,
                operation_failure)) {
            return false;
        }
        auto read_2 = std::move(read_2_input_value);
        model.source_properties.push_back({"material_handles", std::move(read_2)});
        if (model.skeleton) {
            std::optional<std::size_t> bone_at;
            if (!memory.resolve(at + root.at("skeleton"), skeletal.size, bone_at, operation_failure)) {
                return false;
            }
            if (!bone_at) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.model-export.iw_ff24_export_has_no_original_skeleton_record")};
                return false;
            }
            qcodex::asset_readers::ff24::native::ByteSpan read_3;
            if (!memory.bytes(*bone_at, skeletal.size, read_3, operation_failure)) {
                return false;
            }
            model.skeleton->source_properties.push_back({"header", copied(std::move(read_3))});
            const auto &skeleton = *model.skeleton;
            ReferenceSkeletonSnapshot skeleton_snapshot;
            if (!decode_reference_skeleton(skeleton.payload.bytes, skeleton_snapshot, operation_failure)) {
                return false;
            }
            model.skeleton->source_properties.push_back(
                {"translation_scale_bits", skeleton_snapshot.translation_scale_bits});
            model.skeleton->source_properties.push_back({"attachment_bones", skeleton_snapshot.attachment_bones});
            model.skeleton->source_properties.push_back(
                {"attachment_translations", skeleton_snapshot.attachment_translations});
            model.skeleton->source_properties.push_back(
                {"attachment_rotations", skeleton_snapshot.attachment_rotations});
            model.skeleton->source_properties.push_back(
                {"attachment_identifiers", skeleton_snapshot.attachment_identifiers});
            for (const auto &auxiliary : skeleton_snapshot.auxiliary) {
                const auto prefix = "auxiliary_" + std::to_string(auxiliary.kind) + "_" + auxiliary.key;
                model.skeleton->source_properties.push_back({prefix + "_header", auxiliary.header});
                for (std::size_t array = 0; array < auxiliary.arrays.size(); ++array) {
                    model.skeleton->source_properties.push_back(
                        {prefix + "_array_" + std::to_string(array), auxiliary.arrays[array]});
                }
                if (auxiliary.response_points) {
                    for (const auto &points : *auxiliary.response_points) {
                        model.skeleton->source_properties.push_back({prefix + "_response_row_" +
                                std::to_string(points.row) + "_channel_" + std::to_string(points.channel),
                            points.values});
                    }
                }
                if (auxiliary.cloth_source) {
                    Bytes wire;
                    if (const auto error = glz::write_cbor(*auxiliary.cloth_source, wire)) {
                        operation_failure = {"invalid_content", glz::format_error(error, wire)};
                        return false;
                    }
                    model.skeleton->source_properties.push_back({prefix + "_cloth_source", std::move(wire)});
                }
            }
            const auto count = skeleton.bones.size();
            const auto roots = std::size_t(skeleton.root_count);
            const auto parent_stride = layouts.skeleton_child("parents").stride;
            const auto rotation_stride = layouts.skeleton_child("local_rotations").stride;
            const auto translation_stride = layouts.skeleton_child("local_translations").stride;
            const auto identifier_stride = layouts.skeleton_child("bone_identifiers").stride;
            const auto matrix_stride = layouts.base_matrix.size;
            Bytes parents, rotations, translations, reference, identifiers;
            if (!material_array(memory,
                    *bone_at + skeletal.at("parents"),
                    (count - roots) * parent_stride,
                    parents,
                    operation_failure) ||
                !material_array(memory,
                    *bone_at + skeletal.at("local_rotations"),
                    (count - roots) * rotation_stride,
                    rotations,
                    operation_failure) ||
                !material_array(memory,
                    *bone_at + skeletal.at("local_translations"),
                    (count - roots) * translation_stride,
                    translations,
                    operation_failure) ||
                !material_array(
                    memory, *bone_at + skeletal.at("base_mat"), count * matrix_stride, reference, operation_failure) ||
                !material_array(memory,
                    *bone_at + skeletal.at("bone_identifiers"),
                    count * identifier_stride,
                    identifiers,
                    operation_failure)) {
                return false;
            }
            for (std::size_t n = 0; n < count; ++n) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                std::uint32_t read_4;
                if (!u32(identifiers, n * identifier_stride, read_4, operation_failure)) {
                    return false;
                }
                ByteSpan read_5;
                if (!range(reference, n * matrix_stride, matrix_stride, read_5, operation_failure)) {
                    return false;
                }
                std::vector<asset::SourceProperty> fields = {
                    {"identifiers", std::vector<std::uint32_t>{read_4}}, {"reference_pose", copied(std::move(read_5))}};
                if (skeleton.bones[n].name) {
                    fields.push_back({"name", *skeleton.bones[n].name});
                }
                if (n >= roots) {
                    const auto local = n - roots;
                    std::uint16_t read_6;
                    if (!u16(parents, local * parent_stride, read_6, operation_failure)) {
                        return false;
                    }
                    fields.push_back({"parents", std::vector<std::uint16_t>{read_6}});
                    ByteSpan read_7;
                    if (!range(rotations, local * rotation_stride, rotation_stride, read_7, operation_failure)) {
                        return false;
                    }
                    fields.push_back({"rotations", copied(std::move(read_7))});
                    ByteSpan read_8;
                    if (!range(
                            translations, local * translation_stride, translation_stride, read_8, operation_failure)) {
                        return false;
                    }
                    fields.push_back({"translations", copied(std::move(read_8))});
                }
                model.skeleton->bones[n].source_properties = std::move(fields);
            }
        }
        for (auto &mesh : model.meshes) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            SurfaceSnapshot record;
            if (!mesh_record(mesh, record, operation_failure)) {
                return false;
            }
            const auto &h = record.header;
            const auto &wire = snapshot_layout(record);
            if (!mesh.skin) {
                std::uint32_t skin_bytes;
                if (!u32(h, wire.skin_bytes, skin_bytes, operation_failure)) {
                    return false;
                }
                if (h[wire.rigid_count] || skin_bytes) {
                    operation_failure = diagnostics::Failure{"missing_dependency",
                        localization::message(
                            "message.model-export.iw_ff24_surface_declares_skin_but_complete_native_skeleton_membership_is_unavailable")};
                    return false;
                }
            }

            mesh.source_properties.push_back({"header", copied(h)});
            const auto &colors = record.colors;
            if (!colors.empty()) {
                std::vector<std::uint32_t> layer;
                layer.reserve(mesh.positions.size());
                for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
                    std::uint32_t packed_color;
                    if (!u32(colors, i * 4, packed_color, operation_failure)) {
                        return false;
                    }
                    layer.push_back(packed_color);
                }
                mesh.color_layers.push_back(std::move(layer));
            }

            mesh.source_properties.push_back({"rigid", std::move(record.rigid)});
            if (record.blend_shapes) {
                mesh.source_properties.push_back({"blend_shapes.header", record.blend_shapes->header});
                mesh.source_properties.push_back({"blend_shapes.controls", record.blend_shapes->controls});
                mesh.source_properties.push_back({"blend_shapes.shared_data", record.blend_shapes->shared_data});
            }
            mesh.source_properties.push_back({"complex_skin", std::move(record.influences)});
        }
        return model.validate(operation_failure);
    }
    bool material_export_fields(
        asset::AppearanceData &appearance, diagnostics::Failure &operation_failure, std::stop_token stop) {
        for (auto &material : appearance.materials) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &p = material.payload;
            if (p.provider_id != "native" || p.format != "ff24.material-fields" || p.version != 1) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.model-export.iw_ff24_export_material_has_no_original_field_snapshot")};
                return false;
            }
            MaterialSnapshot raw;
            constexpr glz::opts options{.format = glz::CBOR,
                .error_on_unknown_keys = false,
                .skip_null_members = false,
                .error_on_missing_keys = true};
            const auto error = glz::read<options>(raw, p.bytes);
            if (error || error.count != p.bytes.size()) {
                operation_failure = {"invalid_content", "Invalid native material snapshot"};
                return false;
            }
            if (raw.header.size() != 120) {
                operation_failure = {"invalid_content",
                    localization::message("message.model-export.iw_ff24_export_material_header_size_differs")};
                return false;
            }
            const auto byte_values = [&](const std::vector<std::uint16_t> &input, Bytes &output) -> bool {
                output.reserve(input.size());
                for (const auto value : input) {
                    if (value > UINT8_MAX) {
                        operation_failure = {"invalid_content", "Native material byte is outside uint8 range"};
                        return false;
                    }
                    output.push_back(static_cast<std::uint8_t>(value));
                }
                return true;
            };
            Bytes h;
            if (!byte_values(raw.header, h)) {
                return false;
            }
            std::vector<std::string> values;
            std::vector<std::optional<std::string>> textures;
            for (const auto &value : raw.values) {
                Bytes bytes;
                if (!byte_values(value, bytes)) {
                    return false;
                }
                values.push_back(hex(bytes));
            }
            auto &data = material.native_fields.emplace();
            for (const auto entry : raw.table_28) {
                const auto index = unsigned(entry >> 8);
                if (index < material.texture_slots.size()) {
                    material.texture_slots[index].resources.push_back(entry & 255u);
                }
            }
            for (const auto entry : raw.table_38) {
                const auto index = unsigned(entry >> 8);
                if (!(entry & 255u) && index < raw.values.size()) {
                    Bytes bytes;
                    if (!byte_values(raw.values[index], bytes)) {
                        return false;
                    }
                    material.constants.push_back({0, index, std::move(bytes)});
                }
            }
            for (const auto &slot : material.texture_slots) {
                std::optional<std::string> texture;
                if (slot.image) {
                    if (*slot.image >= appearance.images.size()) {
                        operation_failure =
                            diagnostics::Failure{"invalid_content", "Native material image reference is out of range"};
                        return false;
                    }
                    texture = appearance.images[*slot.image].description.logical_key;
                }
                textures.push_back(std::move(texture));
                data.bindings.push_back({slot.index, slot.index});
            }
            std::optional<std::string> techset_key;
            if (raw.techset) {
                techset_key = raw.techset->key;
            }
            const auto name = localization::render(material.logical_key, "en");
            // glz::obj 借用字符串，十六进制正文必须存活到写入结束。
            const auto header_hex = hex(h);
            const auto fields = glz::obj{"name",
                name,
                "header",
                header_hex,
                "techset",
                techset_key,
                "table_28",
                raw.table_28,
                "table_38",
                raw.table_38,
                "values",
                values,
                "textures",
                textures};
            if (const auto write_error =
                    glz::write<qcodex::serialization::JsonWriteOptions{}>(fields, data.fields_json)) {
                operation_failure = {"invalid_content", glz::format_error(write_error, data.fields_json)};
                return false;
            }
        }
        return appearance.validate_native_fields(operation_failure);
    }
} // namespace qcodex::asset_readers::ff24::native
