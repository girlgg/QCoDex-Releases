#include "model_record.hpp"
#include <qcodex/serialization/binary.hpp>
#include <qcodex/serialization/json.hpp>
#include <qcodex/localization/message.hpp>
#include "model_export.hpp"
#include "materials.hpp"
#include "geometry.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <format>

namespace qcodex::asset_readers::ff25::native {
    namespace export_records {
        /// @brief 导出只读取源证据的已声明通道，不运行预览规则或解释其他私有成员。
        template<class T> struct Channel {
            std::string state;
            std::optional<std::vector<T>> values;
            struct glaze {
                static constexpr auto value = glz::object("state", &Channel::state, "values", &Channel::values);
                static constexpr bool requires_key(std::string_view key, bool) {
                    return key == "state";
                }
            };
        };
        struct VertexInputs {
            Channel<std::uint32_t> primary_uv_words, packed_colors;
            Channel<asset::Vec2> secondary_uvs;
        };
        struct MeshExportView {
            VertexInputs native_vertex_inputs;
            std::optional<std::vector<std::uint16_t>> reference_pose_auxiliary;
        };
        struct TextureBinding {
            std::uint32_t resource = 0, image_slot = 0;
        };
        struct ConstantBinding {
            std::uint32_t resource = 0, value_slot = 0;
        };
        struct Dependency {
            std::uint32_t kind = 0;
            std::optional<std::string> key;
        };
    }
    namespace {
        using namespace geometry;
        using namespace export_records;
        using fastfile::PackageGraph;
        using View = fastfile::zone::View;
        bool exact(const PackageGraph &graph,
            View view,
            std::size_t bytes,
            ByteSpan &operation_output,
            diagnostics::Failure &operation_failure) {
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan value;
            if (!graph.bytes(view, value, operation_failure)) {
                return false;
            }
            if (value.size() != bytes) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.model-export.native_model_export_object_length_differs")};
                return false;
            }
            operation_output = std::move(value);
            return true;
        }
        bool required(const PackageGraph &graph,
            View parent,
            std::size_t field,
            std::size_t bytes,
            View &operation_output,
            diagnostics::Failure &operation_failure) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> target;
            if (!graph.resolve(parent, field, target, operation_failure)) {
                return false;
            }
            if (!target) {
                operation_failure = diagnostics::Failure{"missing_dependency",
                    qcodex::localization::message("message.model-export.model_source_export_reference_is_absent")};
                return false;
            }
            if (ByteSpan validated_bytes; !exact(graph, *target, bytes, validated_bytes, operation_failure)) {
                return false;
            }
            operation_output = *target;
            return true;
        }
        bool array(const PackageGraph &graph,
            View parent,
            std::size_t field,
            std::size_t count,
            std::size_t stride,
            Bytes &operation_output,
            diagnostics::Failure &operation_failure) {
            if (!count) {
                operation_output = Bytes{};
                return true;
            }
            View read_1;
            if (!required(graph, parent, field, count * stride, read_1, operation_failure)) {
                return false;
            }
            ByteSpan value;
            if (!exact(graph, std::move(read_1), count * stride, value, operation_failure)) {
                return false;
            }
            operation_output = Bytes{value.begin(), value.end()};
            return true;
        }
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
        template<class T>
        bool snapshot(
            const asset::ProviderPayload &payload, const char *format, T &output, diagnostics::Failure &failure) {
            if (payload.provider_id != "native" || payload.format != format || payload.version != 1u) {
                failure = {"invalid_content", "Native export source payload format differs"};
                return false;
            }
            constexpr glz::opts options{.format = glz::CBOR,
                .error_on_unknown_keys = false,
                .skip_null_members = false,
                .error_on_missing_keys = true};
            T candidate;
            const auto error = glz::read<options>(candidate, payload.bytes);
            if (error || error.count != payload.bytes.size()) {
                failure = {"invalid_content", "Invalid native export source snapshot"};
                return false;
            }
            output = std::move(candidate);
            return true;
        }
        template<class T>
        bool validate_channel(const Channel<T> &input, const char *name, diagnostics::Failure &failure) {
            if (input.state == "decoded" && input.values) {
                return true;
            }
            if (input.state == "absent" && !input.values) {
                return true;
            }
            if (input.state == "decoded" || input.state == "absent") {
                failure = {"invalid_content", "Native channel storage differs from its declared state"};
                return false;
            }
            failure = {"semantic_unknown",
                localization::message("message.model-export.native_vertex_channels_not_fully_read", {name})};
            return false;
        }
    } // namespace
    bool MaterialReader::record_export_material(asset::MaterialData &material,
        const material_evidence::MaterialSnapshot &raw,
        std::optional<View> image_refs,
        std::size_t image_stride,
        std::size_t image_field,
        diagnostics::Failure &failure) const {
        auto &source = material.native_fields.emplace();
        std::vector<std::optional<std::string>> textures;
        for (const auto &slot : material.texture_slots) {
            std::optional<std::string> texture;
            if (slot.image) {
                if (*slot.image >= result.images.size()) {
                    failure = {"invalid_content", "Native material image reference is out of range"};
                    return false;
                }
                texture = result.images[*slot.image].description.logical_key;
            }
            textures.push_back(std::move(texture));
        }
        std::vector<std::string> refs;
        if (image_refs) {
            ByteSpan bytes;
            if (!graph.bytes(*image_refs, bytes, failure)) {
                return false;
            }
            for (std::size_t offset = 0; offset < bytes.size(); offset += image_stride) {
                std::uint64_t reference;
                if (!u64(bytes, offset + image_field, reference, failure)) {
                    return false;
                }
                refs.push_back(std::format("{:016x}", reference));
            }
        }
        std::vector<export_records::TextureBinding> texture_bindings;
        for (const auto &binding : raw.texture_bindings) {
            texture_bindings.push_back({binding.resource, binding.image_slot});
            source.bindings.push_back({binding.resource, binding.image_slot});
        }
        std::vector<export_records::ConstantBinding> constant_bindings;
        for (const auto &binding : raw.constant_bindings) {
            constant_bindings.push_back({binding.resource, binding.value_slot});
        }
        std::vector<std::string> values;
        for (const auto &value : raw.constant_values) {
            values.push_back(hex(value.bytes.bytes));
        }
        std::optional<export_records::Dependency> dependency;
        if (raw.dependency) {
            dependency = export_records::Dependency{raw.dependency->kind, raw.dependency->key};
        }
        const auto &gpu = raw.gpu;
        // glz::obj 借用字符串，十六进制正文必须存活到写入结束。
        const auto header_hex = hex(raw.header.bytes);
        const auto state_hex = hex(gpu.state.bytes);
        const auto fields = glz::obj{"name",
            material.logical_key,
            "header",
            header_hex,
            "dependency",
            dependency,
            "techset",
            raw.techset,
            "textures",
            textures,
            "image_references",
            refs,
            "texture_bindings",
            texture_bindings,
            "constant_bindings",
            constant_bindings,
            "constant_values",
            values,
            "state",
            state_hex,
            "allocation_or_runtime_index",
            gpu.allocation_or_runtime_index,
            "byte_count_or_runtime_index",
            gpu.byte_count_or_runtime_index,
            "layer_count",
            gpu.layer_count,
            "flags",
            gpu.flags,
            "texture_binding_count",
            gpu.texture_binding_count,
            "constant_binding_count",
            gpu.constant_binding_count,
            "layer_texture_binding_count",
            gpu.layer_texture_binding_count,
            "layer_constant_binding_count",
            gpu.layer_constant_binding_count,
            "image_count",
            gpu.image_count,
            "constant_value_count",
            gpu.constant_value_count};
        if (const auto error = glz::write<serialization::JsonWriteOptions{}>(fields, source.fields_json)) {
            failure = {"invalid_content", glz::format_error(error, source.fields_json)};
            return false;
        }
        return true;
    }
    bool model_export_source(const PackageGraph &graph,
        View view,
        asset::ModelGeometry &model,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const auto *profile = graph.model_layouts(view, operation_failure);
        if (!profile) {
            return false;
        }
        const auto &layouts = *profile;
        ByteSpan h;
        if (!exact(graph, view, layouts.model.size, h, operation_failure)) {
            return false;
        }
        View lods;
        if (!required(graph,
                view,
                layouts.model.at("lods"),
                std::size_t(h[layouts.model.count_at("lods")]) * layouts.lod.size,
                lods,
                operation_failure)) {
            return false;
        }
        qcodex::asset_readers::ff25::native::fastfile::zone::View lod;
        if (!graph.subview(
                lods, std::size_t(model.selected_lod) * layouts.lod.size, layouts.lod.size, lod, operation_failure)) {
            return false;
        }
        model.source_properties.push_back({"header", copied(h)});
        qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_1;
        if (!graph.bytes(lod, read_1, operation_failure)) {
            return false;
        }
        model.source_properties.push_back({"lods", copied(std::move(read_1))});
        if (model.skeleton) {
            const auto &skeleton = *model.skeleton;
            std::optional<View> header;
            if (!graph.resolve(view, layouts.model.at("skeleton"), header, operation_failure)) {
                return false;
            }
            if (!header) {
                operation_failure = {"missing_dependency",
                    localization::message("message.model-export.model_source_export_reference_is_absent")};
                return false;
            }
            const auto *bone_profile = graph.model_layouts(*header, operation_failure);
            if (!bone_profile) {
                return false;
            }
            const auto &bone_layout = bone_profile->skeletal;
            ByteSpan bytes;
            if (!exact(graph, *header, bone_layout.wire.size, bytes, operation_failure)) {
                return false;
            }
            const auto total = skeleton.bones.size();
            const auto roots = std::size_t(skeleton.root_count);
            const auto &parent_row = bone_layout.child("parents");
            const auto &rotation_row = bone_layout.child("local_rotations");
            const auto &translation_row = bone_layout.child("local_translations");
            const auto &matrix_row = bone_layout.child("base_mat");
            const auto &identifier_row = bone_layout.child("bone_identifiers");
            Bytes parents, rotations, translations, reference, identifiers;
            if (!array(graph, *header, parent_row.slot, total - roots, parent_row.stride, parents, operation_failure) ||
                !array(graph,
                    *header,
                    rotation_row.slot,
                    total - roots,
                    rotation_row.stride,
                    rotations,
                    operation_failure) ||
                !array(graph,
                    *header,
                    translation_row.slot,
                    total - roots,
                    translation_row.stride,
                    translations,
                    operation_failure) ||
                !array(graph, *header, matrix_row.slot, total, matrix_row.stride, reference, operation_failure) ||
                !array(graph,
                    *header,
                    identifier_row.slot,
                    total,
                    identifier_row.stride,
                    identifiers,
                    operation_failure)) {
                return false;
            }
            model.skeleton->source_properties.push_back({"header", copied(bytes)});
            for (std::size_t n = 0; n < total; ++n) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                std::uint64_t read_2;
                if (!u64(identifiers, n * identifier_row.stride, read_2, operation_failure)) {
                    return false;
                }
                std::vector<asset::SourceProperty> fields = {{"identifiers", std::vector<std::uint64_t>{read_2}},
                    {"reference_pose", copied(ByteSpan(reference).subspan(n * matrix_row.stride, matrix_row.stride))}};
                if (n >= roots) {
                    const auto i = n - roots;
                    std::uint16_t read_3;
                    if (!u16(parents, i * parent_row.stride, read_3, operation_failure)) {
                        return false;
                    }
                    fields.push_back({"parents", std::vector<std::uint16_t>{read_3}});
                    fields.push_back({"rotations",
                        copied(ByteSpan(rotations).subspan(i * rotation_row.stride, rotation_row.stride))});
                    fields.push_back({"translations",
                        copied(ByteSpan(translations).subspan(i * translation_row.stride, translation_row.stride))});
                }
                model.skeleton->bones[n].source_properties = std::move(fields);
            }
        }
        if (!model.meshes.empty()) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> surfs;
            if (!graph.asset_field(
                    lod, layouts.lod.at("surface_set"), layouts.lod_surface.kind, surfs, operation_failure)) {
                return false;
            }
            if (!surfs) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.model-export.source_model_lod_has_no_surface_reference")};
                return false;
            }
            const auto *surface_profile = graph.model_layouts(*surfs, operation_failure);
            if (!surface_profile) {
                return false;
            }
            View surfaces;
            if (!required(graph,
                    *surfs,
                    surface_profile->surface_set.at("surfaces"),
                    model.meshes.size() * surface_profile->surface.size,
                    surfaces,
                    operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_4;
            if (!graph.bytes(*surfs, read_4, operation_failure)) {
                return false;
            }
            model.source_properties.push_back({"surfs", copied(std::move(read_4))});
            for (std::size_t n = 0; n < model.meshes.size(); ++n) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View v;
                if (!graph.subview(surfaces,
                        n * surface_profile->surface.size,
                        surface_profile->surface.size,
                        v,
                        operation_failure)) {
                    return false;
                }
                qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
                if (!graph.bytes(v, bytes, operation_failure)) {
                    return false;
                }
                auto &mesh = model.meshes[n];
                std::uint16_t read_5;
                if (!u16(bytes, surface_profile->surface.at("flags"), read_5, operation_failure)) {
                    return false;
                }
                const bool complex = (read_5 & 2) != 0;
                bool declared_skin = false;
                if (!mesh.skin) {
                    if (complex) {
                        std::uint32_t read_6;
                        if (!u32(bytes, surface_profile->surface.at("skin_byte_count"), read_6, operation_failure)) {
                            return false;
                        }
                        declared_skin = read_6 != 0;
                    } else {
                        declared_skin = bytes[surface_profile->surface.count_at("rigid_groups")] != 0;
                    }
                }
                if (declared_skin) {
                    operation_failure = diagnostics::Failure{"missing_dependency",
                        qcodex::localization::message(
                            "message.model-export.the_surface_declares_skinning_but_the_native_skeleton_or_weights_were_not_read")};
                    return false;
                }
                if (mesh.payload.provider_id != "native" || mesh.payload.format != "ff25.mesh" ||
                    mesh.payload.version != 1) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message("message.model-export.source_mesh_lacks_native_fields")};
                    return false;
                }
                MeshExportView raw;
                if (!snapshot(mesh.payload, "ff25.mesh", raw, operation_failure)) {
                    return false;
                }
                auto &inputs = raw.native_vertex_inputs;
                mesh.source_properties.push_back({"header", copied(bytes)});
                Bytes rigid;
                if (!array(graph,
                        v,
                        surface_profile->surface.at("rigid_groups"),
                        bytes[surface_profile->surface.count_at("rigid_groups")],
                        surface_profile->rigid_group.size,
                        rigid,
                        operation_failure)) {
                    return false;
                }
                if (!rigid.empty()) {
                    mesh.source_properties.push_back({"rigid", std::move(rigid)});
                }
                if (!validate_channel(inputs.primary_uv_words, "primary_uv_words", operation_failure) ||
                    !validate_channel(inputs.packed_colors, "packed_colors", operation_failure) ||
                    !validate_channel(inputs.secondary_uvs, "secondary_uvs", operation_failure)) {
                    return false;
                }
                if (inputs.primary_uv_words.values) {
                    mesh.source_properties.push_back({"primary_uv_words", std::move(*inputs.primary_uv_words.values)});
                }
                if (inputs.packed_colors.values) {
                    mesh.color_layers.push_back(std::move(*inputs.packed_colors.values));
                }
                if (inputs.secondary_uvs.values) {
                    mesh.uv_layers.push_back(std::move(*inputs.secondary_uvs.values));
                }
                if (mesh.skin && raw.reference_pose_auxiliary) {
                    mesh.source_properties.push_back(
                        {"first_record_high_u16", std::move(*raw.reference_pose_auxiliary)});
                }
            }
        }
        std::uint16_t read_13;
        if (!u16(h, layouts.model.count_at("materials"), read_13, operation_failure)) {
            return false;
        }
        const auto count = std::size_t(read_13);
        Bytes handles;
        if (!array(graph,
                view,
                layouts.model.at("materials"),
                count,
                layouts.model_payloads.at("materials").stride,
                handles,
                operation_failure)) {
            return false;
        }
        if (!handles.empty()) {
            model.source_properties.push_back({"material_handles", std::move(handles)});
        }
        return model.validate(operation_failure);
    }
} // namespace qcodex::asset_readers::ff25::native
