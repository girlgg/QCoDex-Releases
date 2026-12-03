#include <qcodex/serialization/binary.hpp>
#include <qcodex/serialization/json.hpp>
#include <qcodex/localization/message.hpp>
#include "model_export.hpp"
#include "geometry.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <format>
#include <map>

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
        struct ConstantValue {
            serialization::Binary bytes;
        };
        struct Dependency {
            std::uint32_t kind = 0;
            std::optional<std::string> key;
        };
        struct Gpu {
            std::uint32_t allocation_or_runtime_index = 0, byte_count_or_runtime_index = 0, layer_count = 0;
            std::uint32_t flags = 0, texture_binding_count = 0, constant_binding_count = 0;
            std::uint32_t layer_texture_binding_count = 0, layer_constant_binding_count = 0;
            std::uint32_t image_count = 0, constant_value_count = 0;
            serialization::Binary state;
        };
        /// @brief ff25.material/2 原生字段导出视图；未使用的扩展成员由 CBOR 解码器跳过。
        struct MaterialSnapshot {
            Gpu gpu;
            std::vector<TextureBinding> texture_bindings;
            std::vector<ConstantBinding> constant_bindings;
            std::vector<ConstantValue> constant_values;
            std::optional<Dependency> dependency;
            std::optional<std::string> techset;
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
            if (payload.provider_id != "native" || payload.format != format ||
                payload.version != (std::string_view{format} == "ff25.material" ? 2u : 1u)) {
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
        bool channel(
            const Channel<T> &input, const char *name, const std::vector<T> *&output, diagnostics::Failure &failure) {
            if (input.state == "decoded") {
                if (!input.values) {
                    failure = {"invalid_content", "Decoded native channel has no values"};
                    return false;
                }
                output = &*input.values;
                return true;
            }
            if (input.state == "absent") {
                output = nullptr;
                return true;
            }
            failure = {"semantic_unknown",
                localization::message("message.model-export.native_vertex_channels_not_fully_read", {name})};
            return false;
        }
    } // namespace
    bool model_export_source(const PackageGraph &graph,
        View view,
        const asset::ModelGeometry &model,
        const asset::AppearanceData &appearance,
        asset::ModelSourceData &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        ByteSpan h;
        if (!exact(graph, view, 216, h, operation_failure)) {
            return false;
        }
        View lods;
        if (!required(graph, view, 0x90, std::size_t(h[0x12]) * 72, lods, operation_failure)) {
            return false;
        }
        qcodex::asset_readers::ff25::native::fastfile::zone::View lod;
        if (!graph.subview(lods, std::size_t(model.selected_lod) * 72, 72, lod, operation_failure)) {
            return false;
        }
        asset::ModelSourceData result;
        result.properties.push_back({"header", copied(h)});
        qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_1;
        if (!graph.bytes(lod, read_1, operation_failure)) {
            return false;
        }
        result.properties.push_back({"lods", copied(std::move(read_1))});
        if (model.skeleton) {
            const auto &skeleton = *model.skeleton;
            View v;
            if (!required(graph, view, 0x60, 152, v, operation_failure)) {
                return false;
            }
            ByteSpan bytes;
            if (!exact(graph, v, 152, bytes, operation_failure)) {
                return false;
            }
            const auto total = skeleton.bones.size();
            const auto roots = std::size_t(skeleton.root_count);
            Bytes parents;
            if (!array(graph, v, 0x50, total - roots, 2, parents, operation_failure)) {
                return false;
            }
            Bytes rotations;
            if (!array(graph, v, 0x58, total - roots, 8, rotations, operation_failure)) {
                return false;
            }
            Bytes translations;
            if (!array(graph, v, 0x60, total - roots, 12, translations, operation_failure)) {
                return false;
            }
            Bytes reference;
            if (!array(graph, v, 0x70, total, 32, reference, operation_failure)) {
                return false;
            }
            Bytes identifiers;
            if (!array(graph, v, 0x78, total, 8, identifiers, operation_failure)) {
                return false;
            }
            result.skeleton_properties.push_back({"header", copied(bytes)});
            for (std::size_t n = 0; n < total; ++n) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                std::uint64_t read_2;
                if (!u64(identifiers, n * 8, read_2, operation_failure)) {
                    return false;
                }
                std::vector<asset::SourceProperty> fields = {{"identifiers", std::vector<std::uint64_t>{read_2}},
                    {"reference_pose", copied(ByteSpan(reference).subspan(n * 32, 32))}};
                if (n >= roots) {
                    const auto i = n - roots;
                    std::uint16_t read_3;
                    if (!u16(parents, i * 2, read_3, operation_failure)) {
                        return false;
                    }
                    fields.push_back({"parents", std::vector<std::uint16_t>{read_3}});
                    fields.push_back({"rotations", copied(ByteSpan(rotations).subspan(i * 8, 8))});
                    fields.push_back({"translations", copied(ByteSpan(translations).subspan(i * 12, 12))});
                }
                result.bone_properties.push_back(std::move(fields));
            }
        }
        if (!model.meshes.empty()) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> surfs;
            if (!graph.asset_field(lod, 0, 7, surfs, operation_failure)) {
                return false;
            }
            if (!surfs) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.model-export.source_model_lod_has_no_surface_reference")};
                return false;
            }
            View surfaces;
            if (!required(graph, *surfs, 8, model.meshes.size() * 240, surfaces, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_4;
            if (!graph.bytes(*surfs, read_4, operation_failure)) {
                return false;
            }
            result.properties.push_back({"surfs", copied(std::move(read_4))});
            for (std::size_t n = 0; n < model.meshes.size(); ++n) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                qcodex::asset_readers::ff25::native::fastfile::zone::View v;
                if (!graph.subview(surfaces, n * 240, 240, v, operation_failure)) {
                    return false;
                }
                qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
                if (!graph.bytes(v, bytes, operation_failure)) {
                    return false;
                }
                const auto &mesh = model.meshes[n];
                std::uint16_t read_5;
                if (!u16(bytes, 0, read_5, operation_failure)) {
                    return false;
                }
                const bool complex = (read_5 & 2) != 0;
                bool declared_skin = false;
                if (!mesh.skin) {
                    if (complex) {
                        std::uint32_t read_6;
                        if (!u32(bytes, 0x34, read_6, operation_failure)) {
                            return false;
                        }
                        declared_skin = read_6 != 0;
                    } else {
                        declared_skin = bytes[0xc] != 0;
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
                const auto &inputs = raw.native_vertex_inputs;
                asset::MeshSourceData source;
                source.properties.push_back({"header", copied(bytes)});
                Bytes rigid;
                if (!array(graph, v, 0x90, bytes[0xc], 16, rigid, operation_failure)) {
                    return false;
                }
                if (!rigid.empty()) {
                    source.properties.push_back({"rigid", rigid});
                }
                const std::vector<std::uint32_t> *primary_uvs;
                if (!channel(inputs.primary_uv_words, "primary_uv_words", primary_uvs, operation_failure)) {
                    return false;
                }
                if (primary_uvs) {
                    source.properties.push_back({"primary_uv_words", *primary_uvs});
                }
                const std::vector<std::uint32_t> *colors;
                if (!channel(inputs.packed_colors, "packed_colors", colors, operation_failure)) {
                    return false;
                }
                if (colors) {
                    source.color_layers.push_back(*colors);
                }
                const std::vector<asset::Vec2> *secondary_uvs;
                if (!channel(inputs.secondary_uvs, "secondary_uvs", secondary_uvs, operation_failure)) {
                    return false;
                }
                if (secondary_uvs) {
                    source.uv_layers.push_back(*secondary_uvs);
                }

                if (mesh.tangents) {
                    source.properties.push_back({"tangents", *mesh.tangents});
                }
                if (mesh.skin && mesh.skin->reference_pose_only && raw.reference_pose_auxiliary) {
                    source.properties.push_back({"first_record_high_u16", std::move(*raw.reference_pose_auxiliary)});
                }
                result.meshes.push_back(std::move(source));
            }
        }
        std::uint16_t read_13;
        if (!u16(h, 0x10, read_13, operation_failure)) {
            return false;
        }
        const auto count = std::size_t(read_13);
        std::optional<View> handles;
        if (count) {
            View read_14;
            if (!required(graph, view, 0x88, count * 8, read_14, operation_failure)) {
                return false;
            }
            handles = std::move(read_14);
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_15;
            if (!graph.bytes(*handles, read_15, operation_failure)) {
                return false;
            }
            result.properties.push_back({"material_handles", copied(std::move(read_15))});
        }
        std::map<std::uint32_t, View> views;
        if (handles) {
            for (const auto &mesh : model.meshes) {
                if (mesh.material_slot >= appearance.model_slots.size()) {
                    operation_failure = diagnostics::Failure{"invalid_content", "Native material slot is out of range"};
                    return false;

                } else if (const auto material = appearance.model_slots[mesh.material_slot].material) {
                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> target;
                    if (!graph.asset_field(
                            *handles, std::size_t(mesh.material_slot) * 8, 10, target, operation_failure)) {
                        return false;
                    }
                    if (!target) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message(
                                "message.model-export.loaded_material_has_no_native_model_reference")};
                        return false;
                    }
                    views[*material] = *target;
                }
            }
        }
        for (std::size_t n = 0; n < appearance.materials.size(); ++n) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &material = appearance.materials[n];
            MaterialSnapshot raw;
            if (!snapshot(material.payload, "ff25.material", raw, operation_failure)) {
                return false;
            }
            const auto &gpu = raw.gpu;
            const auto found = views.find(static_cast<std::uint32_t>(n));
            if (found == views.end()) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.model-export.material_is_outside_selected_model_references")};
                return false;
            }
            ByteSpan bytes;
            if (!exact(graph, found->second, 0x78, bytes, operation_failure)) {
                return false;
            }
            Bytes image_refs;
            if (!array(graph, found->second, 0x30, material.texture_slots.size(), 8, image_refs, operation_failure)) {
                return false;
            }
            std::vector<std::optional<std::string>> textures;
            std::vector<std::string> refs, values;
            asset::MaterialSourceData source;
            source.name = material.logical_key;
            for (const auto &slot : material.texture_slots) {
                std::optional<std::string> texture;
                if (slot.image) {
                    if (*slot.image >= appearance.images.size()) {
                        operation_failure = {"invalid_content", "Native material image reference is out of range"};
                        return false;
                    }
                    texture = appearance.images[*slot.image].description.logical_key;
                }
                textures.push_back(std::move(texture));
                source.texture_slots.push_back({slot.index, slot.image, {}});
            }
            for (std::size_t i = 0; i < image_refs.size(); i += 8) {
                std::uint64_t key;
                if (!u64(image_refs, i, key, operation_failure)) {
                    return false;
                }
                refs.push_back(std::format("{:016x}", key));
            }
            for (const auto &value : raw.constant_values) {
                values.push_back(hex(value.bytes.bytes));
            }
            const auto fields = glz::obj{"name",
                source.name,
                "header",
                hex(bytes),
                "dependency",
                raw.dependency,
                "techset",
                raw.techset,
                "textures",
                textures,
                "image_references",
                refs,
                "texture_bindings",
                raw.texture_bindings,
                "constant_bindings",
                raw.constant_bindings,
                "constant_values",
                values,
                "state",
                hex(gpu.state.bytes),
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
                operation_failure = {"invalid_content", glz::format_error(error, source.fields_json)};
                return false;
            }
            for (const auto &binding : raw.texture_bindings) {
                source.bindings.push_back({binding.resource, binding.image_slot});
            }
            result.materials.push_back(std::move(source));
        }
        if (!result.validate(model, appearance, operation_failure)) {
            return false;
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::native
