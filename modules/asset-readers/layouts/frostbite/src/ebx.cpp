#include "ebx.hpp"
#include "depot.hpp"

#include <qcodex/asset/data.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <format>
#include <tuple>

namespace qcodex::asset_readers::frostbite {
    namespace {
        bool tag(View bytes, std::size_t at, std::string_view name) {
            return contains(bytes, at, name.size()) && std::memcmp(bytes.data() + at, name.data(), name.size()) == 0;
        }

        bool table(View bytes, std::size_t &at, std::size_t stride, View &result) {
            if (!contains(bytes, at, 4)) {
                return false;
            }
            const auto count = little<std::uint32_t>(bytes, at);
            at += 4;
            const auto length = std::uint64_t{count} * stride;
            if (!contains(bytes, at, length)) {
                return false;
            }
            result = bytes.subspan(at, static_cast<std::size_t>(length));
            at += static_cast<std::size_t>(length);
            return true;
        }

        std::optional<unsigned> resource_offset(const Ebx &ebx, std::size_t object, std::string_view native_type) {
            const auto signature = ebx.signature(object);
            const auto type = ebx.type(object);
            if (native_type == mesh_set_type &&
                ((type == "cc41fdfcd8915c98754c51b3d1f641e0" && signature == "1386638b") ||
                    (type == "e5e20ea976161ff2907a08019229a64d" && signature == "d25f1288") ||
                    (type == "ece52a9517fd5861e538557f91e125b7" && signature == "2f99af0c"))) {
                return 56;
            }
            // 纹理、数组和原反射体图像共用已核验的 aa4fa860 ResourceRef 磁盘位置。
            if (native_type == texture_type &&
                ((type == "de33c1eee842b5cfce15c428de4d2f08" && signature == "31365c73") ||
                    (type == "b5d3ac1cade0b933f8e93b03ab3a6347" && signature == "0c44ea8e") ||
                    (type == "e834cfc0ad96fc31d1aacd5e7775ebe4" && signature == "86cb5f09"))) {
                return 32;
            }
            if (native_type == atlas_texture_type && type == "188554abc4e5c2ce6fd11753d76efae3" &&
                signature == "e42695cf") {
                return 32;
            }
            if (native_type == ies_resource_type && type == "8593b3ae92b6d20674b6e3e9c59382c0" &&
                signature == "640f40e9") {
                return 32;
            }
            return std::nullopt;
        }

        std::shared_ptr<const asset::DataEncoding> scalar_encoding(
            View bytes, std::size_t offset, std::size_t width, std::string format) {
            auto encoding = std::make_shared<asset::DataEncoding>();
            encoding->offset = offset;
            encoding->position = asset::DataPosition{0, offset, true};
            encoding->format = std::move(format);
            encoding->bytes.assign(bytes.begin() + offset, bytes.begin() + offset + width);
            return encoding;
        }

        asset::DataValue numeric(View bytes, std::size_t offset, std::size_t width, std::uint64_t number) {
            asset::DataValue result;
            result.value = number;
            result.encoding = scalar_encoding(bytes, offset, width, std::format("u{}le", width * 8));
            return result;
        }

        asset::DataValue int32(View bytes, std::size_t offset) {
            asset::DataValue result;
            result.value = static_cast<std::int64_t>(std::bit_cast<std::int32_t>(little<std::uint32_t>(bytes, offset)));
            result.encoding = scalar_encoding(bytes, offset, 4, "i32le");
            return result;
        }

        asset::DataValue float32(View bytes, std::size_t offset) {
            const auto value = std::bit_cast<float>(little<std::uint32_t>(bytes, offset));
            asset::DataValue result;
            result.encoding = scalar_encoding(bytes, offset, 4, "f32le");
            if (std::isfinite(value)) {
                result.value = static_cast<double>(value);
            } else {
                result.value = asset::DataRawRange{4};
                result.state = asset::DataFieldState::unknown_bytes;
            }
            return result;
        }

        asset::DataValue raw(const std::shared_ptr<const Bytes> &source,
            const std::shared_ptr<const asset::ISourceLease> &lease,
            std::size_t offset,
            std::size_t length) {
            auto encoding = std::make_shared<asset::DataEncoding>();
            encoding->offset = offset;
            encoding->position = asset::DataPosition{0, offset, true};
            encoding->format = "bytes";
            encoding->deferred_size = length;
            encoding->read_page = [source, lease, offset, length](std::size_t start,
                                      std::span<std::uint8_t> output,
                                      diagnostics::Failure &failure) {
                if (start > length || output.size() > length - start) {
                    return invalid_content(failure, "Original field page exceeds the verified source range");
                }
                if (!lease->verify(failure)) {
                    return false;
                }
                std::copy_n(source->begin() + offset + start, output.size(), output.begin());
                return true;
            };
            asset::DataValue result;
            result.value = asset::DataRawRange{length};
            result.state = asset::DataFieldState::unknown_bytes;
            result.encoding = std::move(encoding);
            return result;
        }

        /** @brief 将原始字段绑定到当前来源作用域。外部对象引用还要与 EBX 导出身份相符。 */
        bool bind_record_reference(ContentRead &read,
            const asset::AssetRef &owner,
            std::string_view type,
            std::string_view key,
            View exported,
            asset::DataValue &value,
            diagnostics::Failure &failure) {
            Body target;
            diagnostics::Failure issue;
            if (!read.body(owner, type, key, target, issue)) {
                if (issue.code != "missing_dependency" && issue.code != "ambiguous_dependency") {
                    failure = std::move(issue);
                    return false;
                }
                value.state = asset::DataFieldState::unbound_reference;
                value.diagnostic = asset::DataDiagnostic{issue.code, issue.message};
                return true;
            }
            if (!exported.empty()) {
                Ebx reference;
                std::size_t object;
                if (!reference.parse(target.bytes, failure) || !reference.export_object(exported, object, failure)) {
                    return false;
                }
                constexpr std::string_view ebx_prefix = "native:frostbite:ebx:";
                const auto root = reference.object(0);
                if (!type.starts_with(ebx_prefix) || hex_bytes(reference.file_guid) != key ||
                    reference.type(root) != type.substr(ebx_prefix.size())) {
                    return invalid_content(failure, "Frostbite EBX reference has a different export identity");
                }
                if (type == shader_parameter_collection_type) {
                    if (reference.signature(root) != "4848df8f" ||
                        reference.type(object) != ShaderParameterMember::type ||
                        reference.signature(object) != ShaderParameterMember::signature) {
                        value.state = asset::DataFieldState::unbound_reference;
                        value.diagnostic = asset::DataDiagnostic{
                            "unsupported_content", "Frostbite parameter collection export has an unverified layout"};
                        return true;
                    }
                } else if (object != root) {
                    return invalid_content(failure, "Frostbite EBX reference has a different export identity");
                }
                if (type == reflection_volume_texture_asset_type && !resource_offset(reference, object, texture_type)) {
                    return unavailable_content(failure, "Frostbite reflection volume texture has an unverified layout");
                }
            }
            value.value = std::make_shared<const asset::AssetRef>(std::move(target.ref));
            return true;
        }

        /** @brief 保留已声明的原始根对象引用及字段位置。 */
        bool record_root_link(ContentRead &read,
            const asset::AssetRef &owner,
            const Ebx &ebx,
            std::size_t at,
            std::string_view type,
            const char *name,
            asset::DataValue::Object &fields,
            diagnostics::Failure &failure) {
            if (!ebx.registered(ebx.import_offsets, at)) {
                return true;
            }
            View identity;
            if (!ebx.external(at, identity, failure)) {
                return false;
            }
            auto value = numeric(ebx.bytes, at, 4, little<std::uint32_t>(ebx.bytes, at));
            if (!bind_record_reference(
                    read, owner, type, hex_bytes(identity.first(16)), identity.last(16), value, failure)) {
                return false;
            }
            fields.push_back({name, std::move(value)});
            return true;
        }

        /** @brief 保留表现或模拟图节点指向实际编译资源的原始 ResourceRef。 */
        bool expression_program_link(ContentRead &read,
            const asset::AssetRef &owner,
            const Ebx &ebx,
            std::size_t root,
            asset::DataValue::Object &fields,
            diagnostics::Failure &failure) {
            std::optional<std::size_t> resource_field;
            if (!expression_program_field(ebx, root, resource_field, failure)) {
                return false;
            }
            if (!resource_field) {
                return true;
            }
            const auto at = *resource_field;
            std::string key;
            if (!ebx.resource(at, key, failure)) {
                return false;
            }
            auto value = numeric(ebx.bytes, at, 8, little<std::uint64_t>(ebx.bytes, at));
            if (!bind_record_reference(read, owner, expression_program_type, key, {}, value, failure)) {
                return false;
            }
            fields.push_back({"ResourceRef", std::move(value)});
            return true;
        }

        /** @brief 沿载具实体引用的组件组读取原表现代理和原运动状态机。 */
        bool vehicle_group_links(ContentRead &read,
            const asset::AssetRef &owner,
            const Ebx &ebx,
            std::size_t group,
            asset::DataValue::Object &fields,
            diagnostics::Failure &failure) {
            using Presentation = VehiclePresentationComponent;
            View members;
            if (!ebx.array(group + Presentation::members, 8, members, failure)) {
                return false;
            }
            for (std::size_t i = 0; i < members.size(); i += 8) {
                if (read.stop().stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto at = static_cast<std::size_t>(members.data() - ebx.bytes.data()) + i;
                if (!little<std::uint64_t>(members, i) || ebx.registered(ebx.import_offsets, at)) {
                    continue;
                }
                std::size_t component;
                if (!ebx.internal(at, component, failure)) {
                    return false;
                }
                const auto component_type = ebx.type(component);
                const auto signature = ebx.signature(component);
                if (component_type == Presentation::type && signature == Presentation::signature &&
                    !record_root_link(read,
                        owner,
                        ebx,
                        component + Presentation::proxy,
                        vehicle_presentation_proxy_type,
                        "presentation_proxy",
                        fields,
                        failure)) {
                    return false;
                }
                if (component_type == "29d5bb9455350629579f53a39e238632" && signature == "7e18d317" &&
                    !record_root_link(read,
                        owner,
                        ebx,
                        component + 336,
                        vehicle_motion_machine_type,
                        "motion_machine",
                        fields,
                        failure)) {
                    return false;
                }
            }
            return true;
        }

        /** @brief 保留原载具组件选择的表现代理、运动状态机、模型定义和参数集合。 */
        bool vehicle_blueprint_links(ContentRead &read,
            const asset::AssetRef &owner,
            const Ebx &ebx,
            asset::DataValue::Object &fields,
            diagnostics::Failure &failure) {
            using Component = VehicleModelComponent;
            const auto root = ebx.object(0);
            const auto entity_field = root + 104;
            if (ebx.signature(root) != "5e3bad4b" || !ebx.registered(ebx.pointers, entity_field) ||
                ebx.registered(ebx.import_offsets, entity_field)) {
                return true;
            }
            std::size_t entity;
            if (!ebx.internal(entity_field, entity, failure)) {
                return false;
            }
            if (ebx.type(entity) != Component::entity_type || ebx.signature(entity) != Component::entity_signature) {
                return true;
            }
            View components;
            if (!ebx.array(entity + Component::components_offset, 8, components, failure)) {
                return false;
            }
            asset::DataValue::Array references;
            for (std::size_t i = 0; i < components.size(); i += 8) {
                if (read.stop().stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto component_field = static_cast<std::size_t>(components.data() - ebx.bytes.data()) + i;
                if (!little<std::uint64_t>(components, i) || ebx.registered(ebx.import_offsets, component_field)) {
                    continue;
                }
                std::size_t component;
                if (!ebx.internal(component_field, component, failure)) {
                    return false;
                }
                const auto component_type = ebx.type(component);
                const auto signature = ebx.signature(component);
                if (component_type == VehiclePresentationComponent::group_type &&
                    signature == VehiclePresentationComponent::group_signature &&
                    !vehicle_group_links(read, owner, ebx, component, fields, failure)) {
                    return false;
                }
                if (component_type != Component::type || signature != Component::signature) {
                    continue;
                }
                if (!record_root_link(read,
                        owner,
                        ebx,
                        component + Component::model_offset,
                        vehicle_model_definition_type,
                        "model_definition",
                        fields,
                        failure)) {
                    return false;
                }
                View collection;
                if (!ebx.array(component + Component::shader_parameters_offset, 8, collection, failure)) {
                    return false;
                }
                for (std::size_t j = 0; j < collection.size(); j += 8) {
                    const auto at = static_cast<std::size_t>(collection.data() - ebx.bytes.data()) + j;
                    const auto word = little<std::uint32_t>(collection, j);
                    if (!word || !ebx.registered(ebx.import_offsets, at)) {
                        continue;
                    }
                    View identity;
                    if (!ebx.external(at, identity, failure)) {
                        return false;
                    }
                    auto asset = numeric(ebx.bytes, at, 4, word);
                    if (!bind_record_reference(read,
                            owner,
                            shader_parameter_collection_type,
                            hex_bytes(identity.first(16)),
                            identity.last(16),
                            asset,
                            failure)) {
                        return false;
                    }
                    references.push_back({asset::DataValue::Object{
                        {"export_guid", {hex_bytes(identity.last(16))}}, {"collection", std::move(asset)}}});
                }
            }
            if (!references.empty()) {
                fields.push_back({"shader_parameter_collections", {std::move(references)}});
            }
            return true;
        }

        /** @brief 保留源状态机中各个已核验状态对象及它所引用的控制器。 */
        bool vehicle_motion_controller_links(ContentRead &read,
            const asset::AssetRef &owner,
            const Ebx &ebx,
            asset::DataValue::Object &fields,
            diagnostics::Failure &failure) {
            asset::DataValue::Array controllers;
            for (std::size_t n = 0; n < ebx.objects.size() / 4; ++n) {
                if (read.stop().stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto at = ebx.object(n);
                if (ebx.type(at) != "0c202f57e6d4a6c16e7695d9f221738a" || ebx.signature(at) != "5c0187c7" ||
                    !ebx.registered(ebx.import_offsets, at + 72)) {
                    continue;
                }
                asset::DataValue::Object row{{"object_ordinal", {static_cast<std::uint64_t>(n)}}};
                if (!record_root_link(
                        read, owner, ebx, at + 72, vehicle_motion_controller_type, "controller", row, failure)) {
                    return false;
                }
                controllers.push_back({std::move(row)});
            }
            if (!controllers.empty()) {
                fields.push_back({"motion_controllers", {std::move(controllers)}});
            }
            return true;
        }

        /** @brief 从 EBXX 核对非空数组的原始注册和实际序列化元素身份。 */
        bool declared_vehicle_array(const Ebx &ebx,
            View values,
            std::uint32_t name,
            std::uint16_t flags,
            std::string_view type = {},
            std::string_view signature = {}) {
            const auto start = static_cast<std::size_t>(values.data() - ebx.bytes.data());
            for (std::size_t at = 0; at < ebx.arrays.size(); at += 16) {
                if (32ull + little<std::uint32_t>(ebx.arrays, at) != start) {
                    continue;
                }
                if (little<std::uint32_t>(ebx.arrays, at + 8) != name ||
                    little<std::uint16_t>(ebx.arrays, at + 12) != flags) {
                    return false;
                }
                const auto index = std::size_t{little<std::uint16_t>(ebx.arrays, at + 14)};
                if (type.empty()) {
                    return index == 0xffff;
                }
                return contains(ebx.types, index * 16, 16) && contains(ebx.signatures, index * 4, 4) &&
                    hex_bytes(ebx.types.subspan(index * 16, 16)) == type &&
                    hex_bytes(ebx.signatures.subspan(index * 4, 4)) == signature;
            }
            return false;
        }

        /** @brief 保留 EFIX 导入的原文件与导出 GUID，以及源对象内的指针位置。 */
        bool vehicle_bone_state_identity(const Ebx &ebx,
            std::size_t at,
            const char *name,
            asset::DataValue::Object &row,
            diagnostics::Failure &failure) {
            if (!ebx.registered(ebx.import_offsets, at)) {
                return true;
            }
            View identity;
            if (!ebx.external(at, identity, failure)) {
                return false;
            }
            row.push_back({name,
                {asset::DataValue::Object{{"file_guid", {hex_bytes(identity.first(16))}},
                    {"export_guid", {hex_bytes(identity.last(16))}},
                    {"pointer", numeric(ebx.bytes, at, 4, little<std::uint32_t>(ebx.bytes, at))}}}});
            return true;
        }

        /** @brief 按原顺序读取已核验的模型变体关节状态组及阈值。 */
        bool vehicle_bone_state_groups(ContentRead &read,
            const asset::AssetRef &owner,
            const Ebx &ebx,
            std::size_t variant,
            asset::DataValue::Array &groups,
            diagnostics::Failure &failure) {
            using Layout = VehicleBoneStateLayout;
            const auto data = ebx.bytes.first(ebx.data_end);
            const auto internal_pointer = [&ebx](View rows, std::size_t i, std::size_t &at) {
                at = static_cast<std::size_t>(rows.data() - ebx.bytes.data()) + i;
                return little<std::uint64_t>(rows, i) && !ebx.registered(ebx.import_offsets, at);
            };
            View source_groups;
            if (!ebx.array(variant + Layout::groups, 8, source_groups, failure)) {
                return false;
            }
            for (std::size_t i = 0; i < source_groups.size(); i += 8) {
                std::size_t at, group;
                if (!internal_pointer(source_groups, i, at)) {
                    continue;
                }
                if (!ebx.internal(at, group, failure)) {
                    return false;
                }
                if (ebx.type(group) != Layout::group_type || ebx.signature(group) != Layout::group_signature) {
                    continue;
                }
                View source_bindings;
                asset::DataValue::Object group_fields{{"group", {static_cast<std::uint64_t>(i / 8)}}};
                if (!ebx.array(group + Layout::bindings, 8, source_bindings, failure) ||
                    !vehicle_bone_state_identity(
                        ebx, group + Layout::skeleton_id, "skeleton_id", group_fields, failure) ||
                    !record_root_link(read,
                        owner,
                        ebx,
                        group + Layout::skeleton,
                        skeleton_asset_type,
                        "skeleton",
                        group_fields,
                        failure)) {
                    return false;
                }
                asset::DataValue::Array bindings;
                for (std::size_t j = 0; j < source_bindings.size(); j += 8) {
                    std::size_t binding;
                    if (!internal_pointer(source_bindings, j, at)) {
                        continue;
                    }
                    if (!ebx.internal(at, binding, failure)) {
                        return false;
                    }
                    if (ebx.type(binding) != Layout::binding_type ||
                        ebx.signature(binding) != Layout::binding_signature) {
                        continue;
                    }
                    View source_states;
                    asset::DataValue::Object binding_fields{{"binding", {static_cast<std::uint64_t>(j / 8)}}};
                    if (!ebx.array(binding + Layout::states, 8, source_states, failure) ||
                        !vehicle_bone_state_identity(
                            ebx, binding + Layout::gameplay_bone, "gameplay_bone", binding_fields, failure)) {
                        return false;
                    }
                    asset::DataValue::Array states;
                    for (std::size_t k = 0; k < source_states.size(); k += 8) {
                        std::size_t state;
                        if (!internal_pointer(source_states, k, at)) {
                            continue;
                        }
                        if (!ebx.internal(at, state, failure)) {
                            return false;
                        }
                        if (ebx.type(state) != Layout::state_type || ebx.signature(state) != Layout::state_signature) {
                            continue;
                        }
                        if (!contains(data, state, Layout::state_bytes)) {
                            return invalid_content(failure, "Frostbite vehicle bone state exceeds its source object");
                        }
                        states.push_back({asset::DataValue::Object{{"state", {static_cast<std::uint64_t>(k / 8)}},
                            {"relative_joint", int32(data, state + Layout::relative_joint)},
                            {"threshold", float32(data, state + Layout::threshold)},
                            {"byte_0x30", numeric(data, state + Layout::flags, 1, data[state + Layout::flags])},
                            {"byte_0x31",
                                numeric(data, state + Layout::flags + 1, 1, data[state + Layout::flags + 1])}}});
                    }
                    binding_fields.push_back({"states", {std::move(states)}});
                    bindings.push_back({std::move(binding_fields)});
                }
                group_fields.push_back({"bindings", {std::move(bindings)}});
                groups.push_back({std::move(group_fields)});
            }
            return true;
        }

        /** @brief 保留原模型变体的关节状态、物理帧、骨架与边界。索引与边界按文件顺序配对。 */
        bool vehicle_model_definition_fields(ContentRead &read,
            const asset::AssetRef &owner,
            const Ebx &ebx,
            asset::DataValue::Object &fields,
            diagnostics::Failure &failure) {
            const auto root = ebx.object(0);
            if (ebx.signature(root) != "a730e61f") {
                return true;
            }
            View slots;
            if (!ebx.array(root + 104, 8, slots, failure)) {
                return false;
            }
            asset::DataValue::Array frames, bone_state_variants;
            const auto offset = [&ebx](View bytes) {
                return static_cast<std::size_t>(bytes.data() - ebx.bytes.data());
            };
            constexpr std::size_t frame_bytes = 144;
            for (std::size_t i = 0; i < slots.size(); i += 8) {
                std::size_t slot;
                if (!ebx.internal(offset(slots) + i, slot, failure)) {
                    return false;
                }
                if (ebx.type(slot) != "254683b22805a2cacf746081516fe298" || ebx.signature(slot) != "005e120e") {
                    continue;
                }
                View variants;
                if (!ebx.array(slot + 48, 8, variants, failure)) {
                    return false;
                }
                for (std::size_t j = 0; j < variants.size(); j += 8) {
                    if (read.stop().stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    std::size_t variant;
                    if (!ebx.internal(offset(variants) + j, variant, failure)) {
                        return false;
                    }
                    if (ebx.type(variant) != "7d2e4292526e581b2a516899eb9e8a52" ||
                        ebx.signature(variant) != "953cde99") {
                        continue;
                    }
                    asset::DataValue::Array groups;
                    if (!vehicle_bone_state_groups(read, owner, ebx, variant, groups, failure)) {
                        return false;
                    }
                    if (!groups.empty()) {
                        bone_state_variants.push_back(
                            {asset::DataValue::Object{{"slot", {static_cast<std::uint64_t>(i / 8)}},
                                {"variant", {static_cast<std::uint64_t>(j / 8)}},
                                {"groups", {std::move(groups)}}}});
                    }
                    View source_frames;
                    if (!ebx.array(variant + 120, frame_bytes, source_frames, failure)) {
                        return false;
                    }
                    if (source_frames.empty() ||
                        !declared_vehicle_array(
                            ebx, source_frames, 0x07a755fb, 72, "9bc12145ae0ef1ae4347dbcc83488309", "def71f87")) {
                        continue;
                    }
                    for (std::size_t k = 0; k < source_frames.size(); k += frame_bytes) {
                        const auto frame = offset(source_frames) + k;
                        asset::DataValue::Object row{{"slot", {static_cast<std::uint64_t>(i / 8)}},
                            {"variant", {static_cast<std::uint64_t>(j / 8)}},
                            {"frame", {static_cast<std::uint64_t>(k / frame_bytes)}}};
                        for (const auto &[part, type, name] : {std::tuple{80, skeleton_asset_type, "skeleton"},
                                 std::tuple{96, vehicle_physics_asset_type, "physics_asset"}}) {
                            const auto at = frame + part;
                            if (!ebx.registered(ebx.import_offsets, at)) {
                                continue;
                            }
                            View link;
                            if (!ebx.external(at, link, failure)) {
                                return false;
                            }
                            auto value = numeric(ebx.bytes, at, 4, little<std::uint32_t>(ebx.bytes, at));
                            if (!bind_record_reference(
                                    read, owner, type, hex_bytes(link.first(16)), link.last(16), value, failure)) {
                                return false;
                            }
                            row.push_back({name, std::move(value)});
                        }
                        View indices, bounds;
                        if (!ebx.array(frame + 120, 4, indices, failure) ||
                            !ebx.array(frame + 128, 32, bounds, failure)) {
                            return false;
                        }
                        if (!indices.empty() && indices.size() / 4 == bounds.size() / 32 &&
                            declared_vehicle_array(ebx, indices, 0x96dd03e4, 0x208) &&
                            declared_vehicle_array(
                                ebx, bounds, 0x66be9fab, 72, "11c7c0c47c9a537014f1711c724ed6ef", "3e1e3a7b")) {
                            asset::DataValue::Array members;
                            for (std::size_t n = 0; n < indices.size() / 4; ++n) {
                                const auto index = offset(indices) + 4 * n;
                                const auto aabb = offset(bounds) + 32 * n;
                                asset::DataValue::Array lower, upper;
                                for (std::size_t axis = 0; axis < 12; axis += 4) {
                                    lower.push_back(float32(ebx.bytes, aabb + axis));
                                    upper.push_back(float32(ebx.bytes, aabb + 16 + axis));
                                }
                                members.push_back({asset::DataValue::Object{{"joint_index", int32(ebx.bytes, index)},
                                    {"bounds_min", {std::move(lower)}},
                                    {"bounds_max", {std::move(upper)}}}});
                            }
                            row.push_back({"joint_bounds", {std::move(members)}});
                        }
                        frames.push_back({std::move(row)});
                    }
                }
            }
            if (!frames.empty()) {
                fields.push_back({"physics_frames", {std::move(frames)}});
            }
            if (!bone_state_variants.empty()) {
                fields.push_back({"bone_state_variants", {std::move(bone_state_variants)}});
            }
            return true;
        }

        /** @brief 展示已核验的集合成员、作者 Float32 值及各自的原始车型槽链接。 */
        bool shader_parameter_collection_fields(ContentRead &read,
            const asset::AssetRef &owner,
            const Ebx &ebx,
            asset::DataValue::Object &fields,
            diagnostics::Failure &failure) {
            using Member = ShaderParameterMember;
            const auto root = ebx.object(0);
            if (ebx.signature(root) != "4848df8f") {
                return true;
            }
            View entries;
            if (!ebx.array(root + 32, 8, entries, failure)) {
                return false;
            }
            const auto data = ebx.bytes.first(ebx.data_end);
            asset::DataValue::Array members;
            for (std::size_t i = 0; i < entries.size(); i += 8) {
                if (read.stop().stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (!little<std::uint64_t>(entries, i)) {
                    continue;
                }
                std::size_t member;
                if (!ebx.internal(static_cast<std::size_t>(entries.data() - data.data()) + i, member, failure)) {
                    return false;
                }
                if (ebx.type(member) != Member::type || ebx.signature(member) != Member::signature ||
                    !contains(data, member, Member::parameter_offset + 16)) {
                    continue;
                }
                asset::DataValue::Object row{
                    {"parameter_guid", {hex_bytes(data.subspan(member + Member::parameter_offset, 16))}}};
                for (std::size_t index = 0; index < ebx.exported_count; ++index) {
                    if (ebx.object(index) == member) {
                        row.push_back({"export_guid", {hex_bytes(data.subspan(member - 16, 16))}});
                        break;
                    }
                }
                const auto source_value = member + Member::default_offset;
                if (little<std::uint64_t>(data, source_value) == 0x80000260u) {
                    const auto relative = std::bit_cast<std::int64_t>(little<std::uint64_t>(data, source_value + 8));
                    const auto from = source_value + 8;
                    if (relative >= -static_cast<std::int64_t>(from) &&
                        relative <= static_cast<std::int64_t>(data.size() - from)) {
                        const auto offset = static_cast<std::size_t>(static_cast<std::int64_t>(from) + relative);
                        for (std::size_t box = 0; box < ebx.boxes.size(); box += 16) {
                            if (32ull + little<std::uint32_t>(ebx.boxes, box) == offset &&
                                little<std::uint32_t>(ebx.boxes, box + 4) == 1 &&
                                little<std::uint32_t>(ebx.boxes, box + 12) == 0xffff0260u &&
                                contains(data, offset, 4)) {
                                row.push_back({"authored_value", float32(data, offset)});
                                break;
                            }
                        }
                    }
                }
                const auto slot = member + Member::slot_offset;
                const auto word = little<std::uint32_t>(data, slot);
                auto value = numeric(data, slot, 4, word);
                if (!word) {
                    value.state = asset::DataFieldState::empty_reference;
                } else if (ebx.registered(ebx.import_offsets, slot)) {
                    View identity;
                    if (!ebx.external(slot, identity, failure) ||
                        !bind_record_reference(read,
                            owner,
                            vehicle_model_slot_type,
                            hex_bytes(identity.first(16)),
                            identity.last(16),
                            value,
                            failure)) {
                        return false;
                    }
                } else {
                    value.state = asset::DataFieldState::unbound_reference;
                }
                row.push_back({"model_slot", std::move(value)});
                members.push_back({std::move(row)});
            }
            fields.push_back({"shader_parameters", {std::move(members)}});
            return true;
        }

        /** @brief 显示原始反射组件的作者值、原始对象引用和对应的实际发生项。 */
        bool reflection_volume_links(ContentRead &read,
            const asset::AssetRef &owner,
            const Ebx &ebx,
            asset::DataValue::Object &fields,
            diagnostics::Failure &failure) {
            using Component = ReflectionVolumeComponent;
            asset::DataValue::Array components;
            for (std::size_t index = 0; index < ebx.objects.size() / 4; ++index) {
                if (read.stop().stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto object = ebx.object(index);
                if (ebx.type(object) != Component::type || ebx.signature(object) != Component::signature) {
                    continue;
                }
                const auto data = ebx.bytes.first(ebx.data_end);
                if (!contains(data, object, 184)) {
                    return invalid_content(failure, "Frostbite reflection volume controls are truncated");
                }
                asset::DataValue::Object member{{"object_index", {static_cast<std::uint64_t>(index)}}};
                asset::DataValue::Object controls;
                // 向量类型 bd17c2baece50223320df681ba6c1763 的三项 f32 分别位于 +0/+4/+8。
                for (const auto &[name, at] :
                    {std::pair{"field_33ea740d", 96u}, {"field_4cf16169", 112u}, {"field_c973d2b8", 128u}}) {
                    controls.push_back({name,
                        {asset::DataValue::Object{{"x", float32(data, object + at)},
                            {"y", float32(data, object + at + 4)},
                            {"z", float32(data, object + at + 8)}}}});
                }
                // c755b26c 是类型 db0c21b4bfdb9d401125558dbb19e1a0 的原始枚举值。
                const auto mode = object + Component::mode_offset;
                controls.push_back({"field_c755b26c", numeric(data, mode, 4, little<std::uint32_t>(data, mode))});
                controls.push_back(
                    {"field_159eebcb", numeric(data, object + 180, 4, little<std::uint32_t>(data, object + 180))});
                // 安装包字段 78b3e11a 指向 rveg/ 原始对象。字段 a8285286 指向反射立方图像。
                for (const auto &[name, field, type] :
                    {std::tuple{"field_78b3e11a", Component::data_offset, reflection_volume_data_asset_type},
                        std::tuple{"texture", Component::texture_offset, reflection_volume_texture_asset_type}}) {
                    const auto offset = object + field;
                    const auto word = little<std::uint32_t>(data, offset);
                    auto value = numeric(data, offset, 4, word);
                    if (!word) {
                        value.state = asset::DataFieldState::empty_reference;
                    } else if (!ebx.registered(ebx.import_offsets, offset)) {
                        value.state = asset::DataFieldState::unbound_reference;
                        value.diagnostic = asset::DataDiagnostic{
                            "unsupported_content", "Frostbite reflection volume field has no verified external route"};
                    } else {
                        View identity;
                        if (!ebx.external(offset, identity, failure) ||
                            !bind_record_reference(
                                read, owner, type, hex_bytes(identity.first(16)), identity.last(16), value, failure)) {
                            return false;
                        }
                    }
                    member.push_back({name, std::move(value)});
                }
                member.push_back({"authored_controls", {std::move(controls)}});
                components.push_back({std::move(member)});
            }
            if (!components.empty()) {
                fields.push_back({"reflection_volumes", {std::move(components)}});
            }
            return true;
        }

        /** @brief 解析 Enlighten 原始数据库及法线图集的实际发生项。 */
        bool enlighten_asset_links(ContentRead &read,
            const asset::AssetRef &owner,
            const Ebx &ebx,
            asset::DataValue::Object &fields,
            diagnostics::Failure &failure) {
            if (ebx.objects.empty()) {
                return invalid_content(failure, "Frostbite Enlighten asset has no root object");
            }
            const auto root = ebx.object(0);
            if (ebx.type(root) != "9e36ed46b4cded79b73ec0be2e1808ea" || ebx.signature(root) != "b3702cd5" ||
                !contains(ebx.bytes.first(ebx.data_end), root, 96)) {
                return unavailable_content(failure, "Frostbite Enlighten asset root layout is unsupported");
            }
            std::string database_key;
            if (!ebx.resource(root + 88, database_key, failure)) {
                return false;
            }
            const auto normal_word = little<std::uint32_t>(ebx.bytes, root + 40);
            View normal_ids;
            if (normal_word && !ebx.external(root + 40, normal_ids, failure)) {
                return false;
            }
            auto database = numeric(ebx.bytes, root + 88, 8, little<std::uint64_t>(ebx.bytes, root + 88));
            auto normal = numeric(ebx.bytes, root + 40, 4, normal_word);
            if (!bind_record_reference(read, owner, enlighten_database_type, database_key, {}, database, failure)) {
                return false;
            }
            if (normal_ids.empty()) {
                normal.state = asset::DataFieldState::empty_reference;
            } else if (!bind_record_reference(read,
                           owner,
                           texture_asset_type,
                           hex_bytes(normal_ids.first(16)),
                           normal_ids.subspan(16),
                           normal,
                           failure)) {
                return false;
            }
            fields.push_back({"enlighten_database", std::move(database)});
            fields.push_back({"radiosity_normal_texture", std::move(normal)});
            // 只保留源码字段名和原始位模式，未知指针用途仍由 EBX 原始字段呈现。
            for (const auto &[name, offset] : {std::pair{"43e87a27", 72u}, std::pair{"5029d348", 80u}}) {
                auto value = numeric(ebx.bytes, root + offset, 4, little<std::uint32_t>(ebx.bytes, root + offset));
                value.state = little<std::uint32_t>(ebx.bytes, root + offset) == 0u
                    ? asset::DataFieldState::empty_reference
                    : asset::DataFieldState::unknown_use;
                fields.push_back({name, std::move(value)});
            }
            return true;
        }

        /** @brief 读取原设置中控制方向光照图选择的布尔值，保留各字段在 EBXD 中的位置。 */
        bool render_exported_gi_fields(
            const Ebx &ebx, asset::DataValue::Object &fields, diagnostics::Failure &failure) {
            if (ebx.objects.empty()) {
                return invalid_content(failure, "Frostbite render settings have no root object");
            }
            const auto root = ebx.object(0);
            if (ebx.type(root) != "276227182767b56f608d1ec3e90a55ca" || ebx.signature(root) != "46109c65") {
                return unavailable_content(failure, "Frostbite render settings root layout is unsupported");
            }
            View settings;
            if (!ebx.array(root + 32, 8, settings, failure)) {
                return false;
            }
            constexpr std::string_view primary_type = "2203bd10923560f9949a0c5e0df19e48";
            constexpr std::string_view options_type = "420816ddd23fa55402344a0050809f06";
            std::optional<std::size_t> primary, options;
            const auto data = ebx.bytes.first(ebx.data_end);
            if (!settings.empty()) {
                const auto first = static_cast<std::size_t>(settings.data() - data.data());
                for (std::size_t offset = 0; offset < settings.size(); offset += 8) {
                    const auto field = first + offset;
                    if (little<std::uint32_t>(data, field) == 0) {
                        continue;
                    }
                    std::size_t object = 0;
                    if (!ebx.internal(field, object, failure)) {
                        return false;
                    }
                    const auto type = ebx.type(object);
                    if (type != primary_type && type != options_type) {
                        continue;
                    }
                    const bool is_primary = type == primary_type;
                    auto &selected = is_primary ? primary : options;
                    if (selected) {
                        return invalid_content(failure, "Frostbite primary GI settings occur more than once");
                    }
                    const auto signature = is_primary ? "9b18fb2a" : "39a5c8bd";
                    const auto size = is_primary ? 72u : 192u;
                    if (ebx.signature(object) != signature || !contains(data, object, size)) {
                        return unavailable_content(failure, "Frostbite primary GI settings layout is unsupported");
                    }
                    selected = object;
                }
            }
            if (!primary || !options) {
                return unavailable_content(failure, "Frostbite render settings do not declare the primary GI inputs");
            }
            // 原设置合成器写入方向光照图选择开关，实际帧仍需光照图资源及原渲染模式。
            const auto lightmap = *primary + 0x3e;
            const auto option_a = *options + 0x23;
            const auto option_b = *options + 0x65;
            if (data[lightmap] > 1 || data[option_a] > 1 || data[option_b] > 1) {
                return invalid_content(failure, "Frostbite primary GI settings contain an invalid Boolean value");
            }
            asset::DataValue source_values;
            source_values.value =
                asset::DataValue::Object{{"primary_settings_0x3e", numeric(data, lightmap, 1, data[lightmap])},
                    {"render_settings_0x23", numeric(data, option_a, 1, data[option_a])},
                    {"render_settings_0x65", numeric(data, option_b, 1, data[option_b])}};
            asset::DataValue enabled;
            enabled.value = data[lightmap] != 0 && (data[option_a] != 0 || data[option_b] != 0);
            fields.push_back({"directional_lightmap_source_settings", std::move(source_values)});
            fields.push_back({"directional_lightmap_allowed_by_settings", std::move(enabled)});
            return true;
        }

        /** @brief 验证 GESG 求解域和组内原始像素坐标，保留各计数的来源位置。 */
        bool enlighten_solver_domain(View data,
            std::size_t descriptor,
            std::uint32_t width,
            std::uint32_t height,
            asset::DataValue &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto source = little<std::uint64_t>(data, descriptor + 48);
            if (source < 240 || !contains(data, source, 32)) {
                return invalid_content(failure, "Frostbite Enlighten solver source exceeds the original body");
            }
            auto value = numeric(data, descriptor + 48, 8, source);
            if (little<std::uint32_t>(data, source) != 0x47534547u || little<std::uint32_t>(data, source + 4) != 37) {
                value.state = asset::DataFieldState::unknown_use;
                output = std::move(value);
                return true;
            }

            const auto groups = little<std::uint32_t>(data, source + 8);
            const auto inputs = little<std::uint32_t>(data, source + 12);
            const auto texels = little<std::uint32_t>(data, source + 24);
            const auto directory_bytes = 32 + std::uint64_t{groups} * 32 + std::uint64_t{inputs} * 20;
            if (little<std::uint16_t>(data, source + 16) != width ||
                little<std::uint16_t>(data, source + 18) != height || texels > std::uint64_t{width} * height ||
                !contains(data, source, directory_bytes)) {
                return invalid_content(failure, "Frostbite Enlighten solver directory disagrees with the output area");
            }
            std::vector<std::uint32_t> output_indices;
            for (std::uint32_t n = 0; n < groups; ++n) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto row = source + 32 + std::uint64_t{n} * 32;
                const auto pixels = little<std::uint16_t>(data, row);
                const auto reduced_pixels = little<std::uint16_t>(data, row + 2);
                const auto weights = little<std::uint16_t>(data, row + 8);
                const auto shift = data[row + 10];
                const auto input_table = little<std::uint16_t>(data, row + 12);
                const auto relative = little<std::uint32_t>(data, row + 16);
                const auto start = row + relative;
                if (relative > 0x7fffffffu || start < source + directory_bytes || shift > 1 || input_table != inputs) {
                    return invalid_content(failure, "Frostbite Enlighten solver group has an invalid source layout");
                }
                const auto lists = (start + 2 * std::uint64_t{weights} + 3) & ~std::uint64_t{3};
                const auto matrix = (lists + 4 * (std::uint64_t{weights} + input_table) + 15) & ~std::uint64_t{15};
                const auto coordinates = (matrix + ((std::uint64_t{pixels} * weights) >> shift) +
                                             std::uint64_t{reduced_pixels} * weights + 3) &
                    ~std::uint64_t{3};
                if (pixels > texels - output_indices.size() ||
                    !contains(data, coordinates, 4 * std::uint64_t{pixels})) {
                    return invalid_content(failure, "Frostbite Enlighten solver pixel table exceeds its source");
                }
                for (std::uint16_t pixel = 0; pixel < pixels; ++pixel) {
                    const auto x = little<std::uint16_t>(data, coordinates + 2 * std::size_t{pixel});
                    const auto y = little<std::uint16_t>(data, coordinates + 2 * (std::size_t{pixels} + pixel));
                    if (x >= width || y >= height) {
                        return invalid_content(failure, "Frostbite Enlighten solver pixel is outside its output area");
                    }
                    output_indices.push_back(y * width + x);
                }
            }
            std::ranges::sort(output_indices);
            if (output_indices.size() != texels || std::ranges::adjacent_find(output_indices) != output_indices.end()) {
                return invalid_content(
                    failure, "Frostbite Enlighten solver pixel coverage disagrees with its directory");
            }

            value.value = asset::DataValue::Object{{"groups", numeric(data, source + 8, 4, groups)},
                {"input_workspaces", numeric(data, source + 12, 4, inputs)},
                {"output_texels", numeric(data, source + 24, 4, texels)}};
            output = std::move(value);
            return true;
        }

        /** @brief 绑定原工作区的大图集更新区域，列中的坐标与尺寸单位为 texel。 */
        bool enlighten_atlas_regions(View data,
            std::size_t workspace_offset,
            std::uint32_t workspace_count,
            asset::DataValue &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto atlas_width = little<std::uint32_t>(data, 0);
            const auto atlas_height = little<std::uint32_t>(data, 4);
            auto regions = std::make_shared<asset::DataTable>();
            regions->columns = {{"workspace"}, {"x"}, {"y"}, {"width"}, {"height"}, {"output_precomp"}, {"solver"}};
            for (std::uint32_t n = 0; n < workspace_count; ++n) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto row = workspace_offset + std::size_t{n} * 272;
                if ((little<std::uint32_t>(data, row + 264) & 2u) == 0) {
                    continue;
                }
                const auto x = little<std::uint32_t>(data, row + 64);
                const auto y = little<std::uint32_t>(data, row + 68);
                const auto width = little<std::uint32_t>(data, row + 72);
                const auto height = little<std::uint32_t>(data, row + 76);
                const auto descriptor = little<std::uint64_t>(data, row + 120);
                if (descriptor < 240 || !contains(data, descriptor, 56) ||
                    !std::ranges::equal(data.subspan(descriptor, 16), data.subspan(row + 248, 16))) {
                    return invalid_content(
                        failure, "Frostbite Enlighten atlas region has no matching output descriptor");
                }
                if (!width || !height || std::uint64_t{x} + width > atlas_width ||
                    std::uint64_t{y} + height > atlas_height || little<std::uint32_t>(data, descriptor + 16) != width ||
                    little<std::uint32_t>(data, descriptor + 20) != height) {
                    return invalid_content(
                        failure, "Frostbite Enlighten atlas region dimensions disagree with its source");
                }
                regions->columns[0].values.push_back({std::uint64_t{n}});
                regions->columns[1].values.push_back(numeric(data, row + 64, 4, x));
                regions->columns[2].values.push_back(numeric(data, row + 68, 4, y));
                regions->columns[3].values.push_back(numeric(data, descriptor + 16, 4, width));
                regions->columns[4].values.push_back(numeric(data, descriptor + 20, 4, height));
                regions->columns[5].values.push_back(numeric(data, row + 120, 8, descriptor));
                asset::DataValue solver;
                if (!enlighten_solver_domain(data, descriptor, width, height, solver, failure, stop)) {
                    return false;
                }
                regions->columns[6].values.push_back(std::move(solver));
                ++regions->rows;
            }
            output.value = std::shared_ptr<const asset::DataTable>(std::move(regions));
            return true;
        }

        /** @brief 核对原生数据库的查找节点、值表、缩放偏移与工作区范围。详情按源范围分页。 */
        bool enlighten_database_fields(const Body &body,
            const std::shared_ptr<const Bytes> &source,
            const std::shared_ptr<const asset::ISourceLease> &lease,
            asset::DataValue::Object &fields,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            Bytes metadata;
            if (!decode_resmeta(body.location.metadata, metadata, failure)) {
                return false;
            }
            if (!contains(metadata, 0, 16)) {
                return invalid_content(failure, "Frostbite Enlighten resource metadata is truncated");
            }
            const auto body_bytes = little<std::uint32_t>(metadata, 0);
            const auto fixup_bytes = little<std::uint32_t>(metadata, 4);
            if (body_bytes < 240 || std::uint64_t{body_bytes} + fixup_bytes != source->size()) {
                return invalid_content(
                    failure, "Frostbite Enlighten body and relocation sizes disagree with the source");
            }
            const View bytes(*source);
            const auto data = bytes.first(body_bytes);
            const auto value_count = little<std::uint32_t>(data, 72);
            const auto lookup_count = little<std::uint32_t>(data, 80);
            const auto workspace_count = little<std::uint32_t>(data, 108);
            struct Table {
                std::string_view name;
                std::uint64_t offset, length;
            };
            const std::array tables{
                Table{"placement_lookup", little<std::uint64_t>(data, 84), std::uint64_t{lookup_count} * 32},
                Table{"lookup_values", little<std::uint64_t>(data, 92), std::uint64_t{value_count} * 16},
                Table{"primary_uv_scale_offsets", little<std::uint64_t>(data, 100), std::uint64_t{lookup_count} * 16},
                Table{"workspaces", little<std::uint64_t>(data, 112), std::uint64_t{workspace_count} * 272}};
            for (const auto &array : tables) {
                if (!contains(data, array.offset, array.length) || (array.length && array.offset < 240)) {
                    return invalid_content(failure, "Frostbite Enlighten table exceeds the original body");
                }
            }
            const auto lookup = data.subspan(tables[0].offset, tables[0].length);
            const auto &values = tables[1];
            for (std::size_t offset = 0; offset < lookup.size(); offset += 32) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto count = little<std::uint32_t>(lookup, offset + 4);
                const auto address = little<std::uint64_t>(lookup, offset + 8);
                if (address < values.offset || address > values.offset + values.length ||
                    (address - values.offset) % 16 ||
                    std::uint64_t{count} * 16 > values.offset + values.length - address) {
                    return invalid_content(
                        failure, "Frostbite Enlighten placement lookup exceeds the original value table");
                }
            }
            fields.push_back({"lookup_value_count", numeric(data, 72, 4, value_count)});
            fields.push_back({"placement_lookup_count", numeric(data, 80, 4, lookup_count)});
            fields.push_back({"workspace_count", numeric(data, 108, 4, workspace_count)});
            for (const auto &array : tables) {
                fields.push_back({std::string(array.name), raw(source, lease, array.offset, array.length)});
            }
            asset::DataValue atlas_regions;
            if (!enlighten_atlas_regions(data, tables[3].offset, workspace_count, atlas_regions, failure, stop)) {
                return false;
            }
            fields.push_back({"atlas_width", numeric(data, 0, 4, little<std::uint32_t>(data, 0))});
            fields.push_back({"atlas_height", numeric(data, 4, 4, little<std::uint32_t>(data, 4))});
            fields.push_back({"workspace_atlas_regions", std::move(atlas_regions)});
            fields.push_back({"resource_relocations", raw(source, lease, body_bytes, fixup_bytes)});
            return true;
        }

        /** @brief 展开原模型包实际有序部件，按完整导入身份核验可导航网格。 */
        bool bundle_parts(
            ContentRead &read, const Body &body, asset::DataValue &output, diagnostics::Failure &failure) {
            Ebx ebx;
            if (!ebx.parse(body.bytes, failure)) {
                return false;
            }
            if (ebx.objects.empty() || body.ref.native_key != hex_bytes(ebx.file_guid)) {
                return invalid_content(failure, "Frostbite model bundle does not match its root identity");
            }
            std::vector<ModelBundlePart> parts;
            if (!model_bundle_parts(ebx, parts, failure)) {
                return false;
            }
            const auto data = ebx.bytes.first(ebx.data_end);
            asset::DataValue::Array values;
            for (const auto &part : parts) {
                const auto pointer = little<std::uint64_t>(data, part.mesh_field);
                auto mesh = numeric(data, part.mesh_field, 8, pointer);
                asset::DataValue::Object entry{{"member", {std::uint64_t{part.member}}},
                    {"part", {std::uint64_t{part.part}}},
                    {"binding", {std::uint64_t{part.binding}}}};
                if (pointer) {
                    View ids;
                    if (!ebx.external(part.mesh_field, ids, failure)) {
                        return false;
                    }
                    const auto key = hex_bytes(ids.first(16));
                    entry.push_back({"file_guid", {key}});
                    entry.push_back({"instance_guid", {hex_bytes(ids.last(16))}});
                    Body target;
                    diagnostics::Failure issue;
                    if (!read.body(body.ref, {}, key, target, issue)) {
                        if (issue.code != "missing_dependency" && issue.code != "ambiguous_dependency") {
                            failure = std::move(issue);
                            return false;
                        }
                        mesh.state = asset::DataFieldState::unbound_reference;
                        mesh.diagnostic = asset::DataDiagnostic{std::move(issue.code), std::move(issue.message)};
                    } else {
                        Ebx object;
                        std::size_t selected;
                        if (!object.parse(target.bytes, failure) ||
                            !object.export_object(ids.last(16), selected, failure)) {
                            return false;
                        }
                        if (!std::ranges::equal(object.file_guid, ids.first(16))) {
                            return invalid_content(
                                failure, "Frostbite bundle part differs from its imported file GUID");
                        }
                        if (!model_type(target.ref.type_id) || selected != object.object(0)) {
                            mesh.state = asset::DataFieldState::unbound_reference;
                            mesh.diagnostic = asset::DataDiagnostic{"unsupported_content",
                                "Frostbite bundle part does not have a standalone root mesh view"};
                        } else {
                            mesh.value = std::make_shared<const asset::AssetRef>(std::move(target.ref));
                        }
                    }
                }
                entry.push_back({"mesh", std::move(mesh)});
                if (little<std::uint64_t>(data, part.cloth_field)) {
                    View ids;
                    if (!ebx.external(part.cloth_field, ids, failure)) {
                        return false;
                    }
                    entry.push_back({"cloth_file_guid", {hex_bytes(ids.first(16))}});
                    entry.push_back({"cloth_instance_guid", {hex_bytes(ids.last(16))}});
                }
                asset::DataValue value;
                value.value = std::move(entry);
                values.push_back(std::move(value));
            }
            output.value = std::move(values);
            return true;
        }
        /** @brief 解码已登记的参数头和元素边界，保留未知参数语义及实际 GUID 字节。 */
        bool parameter_fields(const std::shared_ptr<const Bytes> &source,
            const std::shared_ptr<const asset::ISourceLease> &lease,
            std::size_t start,
            std::size_t length,
            asset::DataValue &output,
            diagnostics::Failure &failure) {
            if (!lease->verify(failure)) {
                return false;
            }
            const View bytes(*source);
            std::vector<DepotParameter> parameters;
            if (!depot_parameters(bytes.subspan(start, length), parameters, failure)) {
                return false;
            }
            asset::DataValue::Array values;
            values.reserve(parameters.size());
            for (const auto &parameter : parameters) {
                const auto at = static_cast<std::size_t>(parameter.header.data() - bytes.data());
                const auto control_at = static_cast<std::size_t>(parameter.control.data() - bytes.data());
                asset::DataValue::Object fields{{"key", numeric(bytes, at, 8, parameter.key())},
                    {"type", numeric(bytes, at + 8, 4, parameter.type())},
                    {"flags", numeric(bytes, at + 12, 2, little<std::uint16_t>(parameter.header, 12))},
                    {"name_word", numeric(bytes, at + 14, 2, little<std::uint16_t>(parameter.header, 14))}};
                if (parameter.type() == depot_texture_parameter) {
                    fields.push_back({"present", numeric(bytes, control_at, 1, parameter.control[0])});
                    if (!parameter.value.empty()) {
                        fields.push_back({"instance_guid", {hex_bytes(parameter.value.first(16))}});
                        fields.push_back({"file_guid", {hex_bytes(parameter.value.last(16))}});
                    }
                } else {
                    fields.push_back(
                        {"value_count", numeric(bytes, control_at, 4, little<std::uint32_t>(parameter.control, 0))});
                    if (!parameter.value.empty()) {
                        const auto value_at = static_cast<std::size_t>(parameter.value.data() - bytes.data());
                        fields.push_back({"value_bytes", raw(source, lease, value_at, parameter.value.size())});
                    }
                }
                asset::DataValue value;
                value.value = std::move(fields);
                values.push_back(std::move(value));
            }
            output.value = std::move(values);
            return true;
        }

        /** @brief 投影当前 ShaderBlockDepot 的键、描述和原始参数区，保留同一 payload 的各条目录键。 */
        bool depot_fields(const Body &body,
            const std::shared_ptr<const Bytes> &source,
            const std::shared_ptr<const asset::ISourceLease> &lease,
            asset::DataValue::Object &fields,
            diagnostics::Failure &failure) {
            DepotView depot;
            if (!depot.parse(*source, body.location.metadata, failure)) {
                return false;
            }
            const View bytes(*source);
            const auto table_at = static_cast<std::size_t>(depot.table.data() - bytes.data());
            fields.push_back({"table_offset", numeric(bytes, 0, 8, table_at)});
            asset::DataValue entries;
            const auto count = depot.count();
            entries.summary = asset::DataSymbol{count, {}};
            entries.deferred_array =
                std::make_shared<const asset::DataValue::DeferredArray>(asset::DataValue::DeferredArray{count,
                    [source, lease, depot, table_at, count](
                        asset::DataValue &output, diagnostics::Failure &failure, std::stop_token stop) {
                if (!lease->verify(failure)) {
                    return false;
                }
                const auto body = depot.body;
                asset::DataValue::Array elements;
                elements.reserve(count);
                for (std::size_t n = 0; n < count; ++n) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto at = table_at + n * 16;
                    DepotEntry native;
                    if (!depot.entry(n, native, failure)) {
                        return false;
                    }
                    const auto payload = static_cast<std::size_t>(native.parameters.data() - body.data());
                    const auto length = native.parameters.size();
                    const auto descriptor = native.descriptor_offset;
                    const auto parameter_count = little<std::uint32_t>(native.parameters, 0);
                    asset::DataValue parameters;
                    parameters.summary = asset::DataSymbol{parameter_count, {}};
                    parameters.deferred_array = std::make_shared<const asset::DataValue::DeferredArray>(
                        asset::DataValue::DeferredArray{parameter_count,
                            [source, lease, payload, length](
                                asset::DataValue &output, diagnostics::Failure &failure, std::stop_token stop) {
                        if (stop.stop_requested()) {
                            failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        return parameter_fields(source, lease, payload, length, output, failure);
                    }});
                    asset::DataValue entry;
                    entry.value = asset::DataValue::Object{{"key", numeric(body, at, 8, native.key)},
                        {"payload_offset", numeric(body, descriptor, 8, payload)},
                        {"payload_hash", numeric(body, descriptor + 8, 8, little<std::uint64_t>(body, descriptor + 8))},
                        {"payload_length", numeric(body, descriptor + 16, 8, length)},
                        {"parameter_count", numeric(body, payload, 4, parameter_count)},
                        {"parameters", std::move(parameters)},
                        {"compiled_parameters", raw(source, lease, payload + 4, static_cast<std::size_t>(length - 4))}};
                    elements.push_back(std::move(entry));
                }
                output.value = std::move(elements);
                return true;
            }});
            fields.push_back({"entries", std::move(entries)});
            fields.push_back({"relocations", raw(source, lease, depot.body.size(), depot.relocations.size())});
            return true;
        }
    }

    bool expression_program_field(
        const Ebx &ebx, std::size_t root, std::optional<std::size_t> &output, diagnostics::Failure &failure) {
        output.reset();
        const auto graph_field = root + 120;
        if (!ebx.registered(ebx.pointers, graph_field) || ebx.registered(ebx.import_offsets, graph_field)) {
            return true;
        }
        std::size_t graph;
        if (!ebx.internal(graph_field, graph, failure)) {
            return false;
        }
        const auto resource_field = graph + 88;
        if (ebx.type(graph) == "68831f9ddd8458b473e7845f1473b61c" && ebx.signature(graph) == "48dfaad9" &&
            ebx.registered(ebx.resources, resource_field)) {
            output = resource_field;
        }
        return true;
    }

    bool Ebx::parse(View source, diagnostics::Failure &failure) {
        bytes = source;
        if (!contains(source, 0, 32) || !tag(source, 0, "RIFF") ||
            (!tag(source, 8, std::string_view("EBX\0", 4)) && !tag(source, 8, "EBXS")) || !tag(source, 12, "EBXD") ||
            std::uint64_t{little<std::uint32_t>(source, 4)} + 8 != source.size()) {
            return invalid_content(failure, "Frostbite EBX has an invalid RIFF/EBXD boundary");
        }
        const auto end = std::uint64_t{little<std::uint32_t>(source, 16)} + 20;
        const auto fix = (end + 1) & ~1ull;
        if (end < 32 || !contains(source, fix, 24) || !tag(source, fix, "EFIX")) {
            return invalid_content(failure, "Frostbite EBX has no EFIX table");
        }
        data_end = static_cast<std::uint32_t>(end);
        fix_at = static_cast<std::uint32_t>(fix);
        const auto length = little<std::uint32_t>(source, fix + 4);
        if (length < 16 || !contains(source, fix + 8, length)) {
            return invalid_content(failure, "EFIX exceeds the EBX body");
        }
        fix_end = static_cast<std::uint32_t>(fix + 8 + length);
        const auto fixup = source.first(fix_end);
        file_guid = fixup.subspan(fix + 8, 16);
        std::size_t at = fix + 24;
        if (!table(fixup, at, 16, types) || !table(fixup, at, 4, signatures) || !contains(fixup, at, 4)) {
            return invalid_content(failure, "EFIX type and export tables exceed their body");
        }
        exported_count = little<std::uint32_t>(fixup, at);
        at += 4;
        if (!table(fixup, at, 4, objects) || exported_count > objects.size() / 4 || !table(fixup, at, 4, pointers) ||
            !table(fixup, at, 4, resources) || !table(fixup, at, 32, imports) || !table(fixup, at, 4, import_offsets) ||
            !table(fixup, at, 4, type_offsets) || !contains(fixup, at, 12)) {
            return invalid_content(failure, "EFIX references exceed the declared table boundaries");
        }
        if (!contains(source, fix_end, 16) || !tag(source, fix_end, "EBXX")) {
            return invalid_content(failure, "Frostbite EBX has no EBXX table");
        }
        const auto xx_length = little<std::uint32_t>(source, fix_end + 4);
        const auto array_count = little<std::uint32_t>(source, fix_end + 8);
        const auto boxed_count = little<std::uint32_t>(source, fix_end + 12);
        if (8 + (std::uint64_t{array_count} + boxed_count) * 16 != xx_length ||
            !contains(source, fix_end + 8, xx_length)) {
            return invalid_content(failure, "EBXX arrays exceed the declared table boundaries");
        }
        xx_end = fix_end + 8 + xx_length;
        arrays = source.subspan(fix_end + 16, std::size_t{array_count} * 16);
        boxes = source.subspan(fix_end + 16 + arrays.size(), std::size_t{boxed_count} * 16);
        const auto data = source.first(data_end);
        for (std::size_t n = 0; n < objects.size() / 4; ++n) {
            const auto position = object(n);
            if (!contains(data, position, 2) || (n < exported_count && position < 48) ||
                little<std::uint16_t>(data, position) >= types.size() / 16) {
                return invalid_content(failure, "EFIX object has no valid location or class");
            }
        }
        return true;
    }

    std::size_t Ebx::object(std::size_t index) const {
        return 32ull + little<std::uint32_t>(objects, index * 4);
    }

    std::string Ebx::type(std::size_t object_at) const {
        return hex_bytes(types.subspan(little<std::uint16_t>(bytes, object_at) * 16, 16));
    }

    std::string Ebx::signature(std::size_t object_at) const {
        const auto at = little<std::uint16_t>(bytes, object_at) * 4;
        return contains(signatures, at, 4) ? hex_bytes(signatures.subspan(at, 4)) : std::string{};
    }

    bool Ebx::registered(View table, std::size_t field) const {
        for (std::size_t at = 0; at < table.size(); at += 4) {
            if (32ull + little<std::uint32_t>(table, at) == field) {
                return true;
            }
        }
        return false;
    }

    bool Ebx::array_extent(std::size_t field, EbxArrayExtent &output, diagnostics::Failure &failure) const {
        const auto data = bytes.first(data_end);
        if (!contains(data, field, 8)) {
            return invalid_content(failure, "EBX array pointer exceeds EBXD");
        }
        const auto relative = std::bit_cast<std::int32_t>(little<std::uint32_t>(data, field));
        if (!relative) {
            output = {};
            return true;
        }
        const auto target = static_cast<std::int64_t>(field) + relative;
        if (!registered(pointers, field) || target < 36 || !contains(data, target - 4, 4)) {
            return invalid_content(failure, "EBX array target is not a registered bounded location");
        }
        const auto start = static_cast<std::size_t>(target);
        const auto count = little<std::uint32_t>(data, start - 4);
        if (!count) {
            output = {start, 0, {}};
            return true;
        }
        for (std::size_t at = 0; at < arrays.size(); at += 16) {
            if (32ull + little<std::uint32_t>(arrays, at) == start && little<std::uint32_t>(arrays, at + 4) == count) {
                output = {start, count, arrays.subspan(at, 16)};
                return true;
            }
        }
        return invalid_content(failure, "EBX nonempty array has no exact EBXX declaration");
    }

    bool Ebx::array(std::size_t field, std::size_t stride, View &output, diagnostics::Failure &failure) const {
        EbxArrayExtent extent;
        if (!array_extent(field, extent, failure)) {
            return false;
        }
        if (!extent.count) {
            output = {};
            return true;
        }
        const auto data = bytes.first(data_end);
        if (extent.start > data.size() || stride > (data.size() - extent.start) / extent.count) {
            return invalid_content(failure, "EBX array elements exceed EBXD");
        }
        output = data.subspan(extent.start, std::size_t{extent.count} * stride);
        return true;
    }

    /** @brief 借用已核验 CString 字段指向的原始 EBXD 字节，排除结束空字符。 */
    bool Ebx::string(std::size_t field, std::string_view &output, diagnostics::Failure &failure) const {
        const auto data = bytes.first(data_end);
        if (!contains(data, field, 8)) {
            return invalid_content(failure, "Frostbite CString field exceeds EBXD");
        }
        const auto displacement = std::bit_cast<std::int32_t>(little<std::uint32_t>(data, field));
        const auto target = static_cast<std::int64_t>(field) + displacement;
        if (displacement == 0 || displacement == -1 || target < 32 || !contains(data, target, 1)) {
            return invalid_content(failure, "Frostbite CString has no source string inside EBXD");
        }
        const auto source = data.subspan(target);
        const auto end = std::ranges::find(source, 0);
        if (end == source.end()) {
            return invalid_content(failure, "Frostbite CString is unterminated inside EBXD");
        }
        output = std::string_view(reinterpret_cast<const char *>(source.data()), end - source.begin());
        return true;
    }

    bool Ebx::internal(std::size_t field, std::size_t &output, diagnostics::Failure &failure) const {
        if (!contains(bytes.first(data_end), field, 8) || !registered(pointers, field)) {
            return invalid_content(failure, "Internal object reference is absent from the EFIX pointer table");
        }
        const auto relative = std::bit_cast<std::int32_t>(little<std::uint32_t>(bytes, field));
        const auto target = static_cast<std::int64_t>(field) + relative;
        for (std::size_t n = 0; relative && n < objects.size() / 4; ++n) {
            if (object(n) == target) {
                output = object(n);
                return true;
            }
        }
        return invalid_content(failure, "Internal object reference has no declared target");
    }

    bool Ebx::external(std::size_t field, View &identity, diagnostics::Failure &failure) const {
        if (!contains(bytes.first(data_end), field, 8) || !registered(import_offsets, field)) {
            return invalid_content(failure,
                std::format("External object reference at 0x{:x} in {} is absent from the EFIX import table",
                    field,
                    hex_bytes(file_guid)));
        }
        const auto raw = little<std::uint32_t>(bytes, field);
        const auto at = std::size_t{raw >> 1} * 32;
        if (!(raw & 1) || !contains(imports, at, 32)) {
            return invalid_content(failure, "External object reference does not select a full GUID pair");
        }
        identity = imports.subspan(at, 32);
        return true;
    }

    bool Ebx::export_object(View guid, std::size_t &output, diagnostics::Failure &failure) const {
        for (std::size_t n = 0; n < exported_count; ++n) {
            const auto at = object(n);
            if (std::ranges::equal(bytes.subspan(at - 16, 16), guid)) {
                output = at;
                return true;
            }
        }
        failure = {"missing_dependency", "EBX file does not export the required instance GUID"};
        return false;
    }

    bool Ebx::resource(std::size_t field, std::string &key, diagnostics::Failure &failure) const {
        if (!contains(bytes.first(data_end), field, 8) || !registered(resources, field)) {
            return invalid_content(failure, "ResourceRef is outside EBXD or absent from its EFIX table");
        }
        const auto value = little<std::uint64_t>(bytes, field);
        if (!value) {
            failure = {"missing_dependency", "Frostbite asset has an empty ResourceRef"};
            return false;
        }
        key = resource_key(value);
        return true;
    }

    bool model_bundle_parts(const Ebx &ebx, std::vector<ModelBundlePart> &output, diagnostics::Failure &failure) {
        if (ebx.objects.empty()) {
            return invalid_content(failure, "Frostbite model bundle has no root object");
        }
        const auto root = ebx.object(0);
        if (ebx.type(root) != "ce02ce54721d0cac107ee516dbe1e749" || ebx.signature(root) != "79e3c67e") {
            return unavailable_content(failure, "Frostbite model bundle has an unverified root layout");
        }
        std::size_t wrapper;
        if (!ebx.internal(root + 32, wrapper, failure)) {
            return false;
        }
        if (ebx.type(wrapper) != "f0e74e9e74d275c476f65cee1c2e547d" || ebx.signature(wrapper) != "7301b133") {
            return unavailable_content(failure, "Frostbite model bundle has an unverified container layout");
        }
        View members;
        if (!ebx.array(wrapper + 104, 8, members, failure)) {
            return false;
        }
        std::vector<ModelBundlePart> result;
        for (std::size_t member = 0; member < members.size(); member += 8) {
            if (!little<std::uint64_t>(members, member)) {
                continue;
            }
            std::size_t owner;
            if (!ebx.internal(members.data() - ebx.bytes.data() + member, owner, failure)) {
                return false;
            }
            if (ebx.type(owner) != "15a9ac63a244400797316c5035490d53" || ebx.signature(owner) != "e70bb714") {
                continue;
            }
            View parts;
            constexpr std::uint32_t stride = 120;
            if (!ebx.array(owner + 24, stride, parts, failure)) {
                return false;
            }
            for (std::size_t part = 0; part < parts.size(); part += stride) {
                const auto source = static_cast<std::size_t>(parts.data() - ebx.bytes.data()) + part;
                result.push_back({member / 8,
                    part / stride,
                    source + 16,
                    source + 24,
                    source + 56,
                    source + 64,
                    little<std::uint32_t>(parts, part + 112)});
            }
        }
        output = std::move(result);
        return true;
    }

    bool model_bundle_skin_overrides(
        const Ebx &ebx, const ModelBundlePart &part, View &output, diagnostics::Failure &failure) {
        View rows;
        if (!ebx.array(part.skin_overrides_field, bind_override_bytes, rows, failure)) {
            return false;
        }
        if (!rows.empty()) {
            const auto source = static_cast<std::size_t>(rows.data() - ebx.bytes.data());
            bool typed = false;
            for (std::size_t n = 0; n < ebx.arrays.size(); n += 16) {
                if (32ull + little<std::uint32_t>(ebx.arrays, n) != source ||
                    little<std::uint32_t>(ebx.arrays, n + 4) != rows.size() / bind_override_bytes) {
                    continue;
                }
                const auto class_index = std::size_t{little<std::uint16_t>(ebx.arrays, n + 14)};
                if (little<std::uint32_t>(ebx.arrays, n + 8) != 0xa6951342 ||
                    little<std::uint16_t>(ebx.arrays, n + 12) != 72 || !contains(ebx.types, class_index * 16, 16) ||
                    !contains(ebx.signatures, class_index * 4, 4) ||
                    hex_bytes(ebx.types.subspan(class_index * 16, 16)) != "e20c88f8cda8e4ea0172d4204b3ea65e" ||
                    hex_bytes(ebx.signatures.subspan(class_index * 4, 4)) != "2b5125ed") {
                    return unavailable_content(failure, "Model bundle uses an unverified skin override array type");
                }
                typed = true;
            }
            if (!typed) {
                return invalid_content(failure, "Model bundle skin override rows have no declared EBXX element type");
            }
        }
        output = rows;
        return true;
    }

    bool model_type(std::string_view type) {
        return type == mesh_set_type || std::ranges::find(mesh_asset_types, type) != std::end(mesh_asset_types);
    }

    bool image_type(std::string_view type) {
        return type == texture_type || type == atlas_texture_type || type == atlas_texture_asset_type ||
            type == ies_resource_type || type == ies_asset_type || std::ranges::contains(texture_asset_types, type);
    }

    bool payload_resource(ContentRead &read,
        const Body &root,
        std::string_view native_type,
        Body &output,
        diagnostics::Failure &failure) {
        Ebx ebx;
        if (!ebx.parse(root.bytes, failure)) {
            return false;
        }
        if (root.ref.native_key != hex_bytes(ebx.file_guid) || ebx.objects.empty()) {
            return invalid_content(failure, "EBX file GUID or root does not match the selected occurrence");
        }
        const auto object = ebx.object(0);
        const auto offset = resource_offset(ebx, object, native_type);
        if (!offset) {
            return unavailable_content(failure, "Frostbite EBX root does not have a verified resource field layout");
        }
        std::string key;
        return ebx.resource(object + *offset, key, failure) && read.body(root.ref, native_type, key, output, failure);
    }

    bool aftermath_parts(const Ebx &ebx,
        std::size_t object,
        AftermathParts &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (ebx.type(object) != "aab603d946eb0a72a3b2ff73c3367b46" || ebx.signature(object) != "c794683f") {
            return unavailable_content(failure, "Frostbite AftermathAsset uses an unverified layout");
        }
        AftermathParts parts;
        if (!ebx.array(object + 80, AftermathParts::row_bytes, parts.rows, failure) ||
            !ebx.array(object + 88, 4, parts.indices, failure) || !ebx.array(object + 96, 16, parts.guids, failure)) {
            return false;
        }
        if (parts.rows.size() / AftermathParts::row_bytes != parts.indices.size() / 4) {
            return invalid_content(failure, "Frostbite AftermathAsset part rows and index counts disagree");
        }
        for (std::size_t n = 0; n < parts.indices.size() / 4; ++n) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (little<std::uint32_t>(parts.indices, n * 4) >= parts.guids.size() / 16) {
                return invalid_content(failure, "Frostbite AftermathAsset part index exceeds the original GUID table");
            }
            const auto row = parts.rows.subspan(n * AftermathParts::row_bytes, AftermathParts::row_bytes);
            for (std::size_t component = 0; component < 12; ++component) {
                if ((little<std::uint16_t>(row, component * 2) & 0x7c00u) == 0x7c00u) {
                    return invalid_content(failure, "Frostbite AftermathAsset part has a nonfinite matrix component");
                }
            }
        }
        output = parts;
        return true;
    }

    bool read_record(ContentRead &read,
        const asset::AssetRef &ref,
        bool shared_layout,
        asset::SourceRecord &output,
        diagnostics::Failure &failure,
        bool include_body) {
        Body body;
        if (!read.root(ref, body, failure)) {
            return false;
        }
        asset::DataValue parts;
        if (ref.type_id == model_bundle_type && !bundle_parts(read, body, parts, failure)) {
            return false;
        }
        auto source = std::make_shared<const Bytes>(std::move(body.bytes));
        const View view(*source);
        asset::DataValue::Object fields;
        std::shared_ptr<const std::vector<asset::DataLocalTarget>> local_targets;
        const bool ebx_record = ref.type_id.starts_with("native:frostbite:ebx:");
        const bool texture_asset_record = std::ranges::contains(texture_asset_types, ref.type_id);
        Ebx ebx;
        if (ebx_record) {
            if (!ebx.parse(view, failure)) {
                return false;
            }
            if (ref.native_key != hex_bytes(ebx.file_guid)) {
                return invalid_content(failure, "EBX file GUID differs from the catalog occurrence");
            }
            if (shared_layout) {
                if (ebx.objects.empty()) {
                    return invalid_content(failure, "EBX raw asset has no declared root");
                }
                const auto root = ebx.object(0);
                if ("native:frostbite:ebx:" + ebx.type(root) != ref.type_id) {
                    return invalid_content(failure, "EBX root type differs from the catalog occurrence");
                }
                asset::DataValue structured;
                diagnostics::Failure issue;
                if (read_rfl2_record(read, ref, ebx, structured, issue)) {
                    auto &members = std::get<asset::DataValue::Object>(structured.value);
                    fields.insert(fields.end(),
                        std::make_move_iterator(members.begin()), std::make_move_iterator(members.end()));
                    local_targets = std::move(structured.local_targets);
                } else if (issue.code == "unsupported_content" || issue.code == "not_found" ||
                    issue.code == "io_not_found") {
                    asset::DataValue unavailable;
                    unavailable.state = asset::DataFieldState::unknown_use;
                    unavailable.diagnostic = asset::DataDiagnostic{std::move(issue.code), std::move(issue.message)};
                    fields.push_back({"RFL2", std::move(unavailable)});
                } else {
                    failure = std::move(issue);
                    return false;
                }
            }
            if (ref.type_id == enlighten_asset_type && !enlighten_asset_links(read, ref, ebx, fields, failure)) {
                return false;
            }
            if (ref.type_id == render_exported_settings_type && !render_exported_gi_fields(ebx, fields, failure)) {
                return false;
            }
            if (!ebx.objects.empty()) {
                if (ref.type_id == vehicle_blueprint_type &&
                    !vehicle_blueprint_links(read, ref, ebx, fields, failure)) {
                    return false;
                }
                if (ref.type_id == shader_parameter_collection_type &&
                    !shader_parameter_collection_fields(read, ref, ebx, fields, failure)) {
                    return false;
                }
                if (ref.type_id == vehicle_model_definition_type &&
                    !vehicle_model_definition_fields(read, ref, ebx, fields, failure)) {
                    return false;
                }
                const auto root = ebx.object(0);
                using Presentation = VehiclePresentationComponent;
                if (ref.type_id == vehicle_presentation_proxy_type &&
                    ebx.signature(root) == Presentation::proxy_signature &&
                    !record_root_link(read,
                        ref,
                        ebx,
                        root + Presentation::graph,
                        presentation_expression_type,
                        "presentation_graph",
                        fields,
                        failure)) {
                    return false;
                }
                if (ref.type_id == vehicle_motion_machine_type && ebx.signature(root) == "7b7b1a54" &&
                    !vehicle_motion_controller_links(read, ref, ebx, fields, failure)) {
                    return false;
                }
                if (ref.type_id == vehicle_motion_controller_type && ebx.signature(root) == "e260d0cf" &&
                    !record_root_link(
                        read, ref, ebx, root + 64, simulation_expression_type, "simulation_graph", fields, failure)) {
                    return false;
                }
                const bool source_expression = (ref.type_id == presentation_expression_type &&
                                                   ebx.signature(root) == Presentation::graph_signature) ||
                    (ref.type_id == simulation_expression_type && ebx.signature(root) == "052332fe");
                if (source_expression && !expression_program_link(read, ref, ebx, root, fields, failure)) {
                    return false;
                }
                if (ref.type_id == vehicle_physics_asset_type && ebx.signature(root) == "00b3864b") {
                    const auto at = root + 40;
                    if (!contains(view.first(ebx.data_end), at, 8)) {
                        return invalid_content(failure, "Frostbite vehicle physics resource reference exceeds EBXD");
                    }
                    const auto value = little<std::uint64_t>(view, at);
                    auto field = numeric(view, at, 8, value);
                    if (value) {
                        std::string key;
                        if (!ebx.resource(at, key, failure) ||
                            !bind_record_reference(
                                read, ref, "native:frostbite:res:41759364", key, {}, field, failure)) {
                            return false;
                        }
                    }
                    fields.push_back({"ResourceRef", std::move(field)});
                }
                if (ref.type_id == vehicle_model_slot_type && ebx.signature(root) == "b8c32b17") {
                    if (!contains(view.first(ebx.data_end), root, 36)) {
                        return invalid_content(failure, "Frostbite vehicle slot fields exceed EBXD");
                    }
                    std::string_view name;
                    if (!ebx.string(root + 24, name, failure)) {
                        return false;
                    }
                    fields.push_back({"name", {std::string(name)}});
                    fields.push_back({"slot_id", numeric(view, root + 32, 4, little<std::uint32_t>(view, root + 32))});
                }
            }
            if (!reflection_volume_links(read, ref, ebx, fields, failure)) {
                return false;
            }
            if (texture_asset_record && !ebx.objects.empty()) {
                const auto at = ebx.object(0);
                if (const auto offset = resource_offset(ebx, at, texture_type)) {
                    std::string key;
                    if (!ebx.resource(at + *offset, key, failure)) {
                        return false;
                    }
                    auto field = numeric(view, at + *offset, 8, little<std::uint64_t>(view, at + *offset));
                    if (!bind_record_reference(read, ref, texture_type, key, {}, field, failure)) {
                        return false;
                    }
                    fields.push_back({"ResourceRef", std::move(field)});
                }
            }
        }
        asset::SourceRecord result;
        result.asset = ref;
        if (!read.seal(ref, result, failure)) {
            return false;
        }
        result.record.logical_key = ref.asset_id;
        result.record.native_key = ref.native_key;
        result.record.type_name = ref.type_id;
        result.record.record_size = static_cast<std::uint32_t>(view.size());
        result.data_body_range = asset::DataBodyRange{0, view.size(), false};
        if (include_body) {
            auto original = std::make_shared<asset::DataBodyView>();
            original->size = view.size();
            original->root = 0;
            original->read_page = [source](std::size_t offset,
                                      std::span<std::uint8_t> bytes,
                                      diagnostics::Failure &issue,
                                      std::stop_token stop) {
                if (stop.stop_requested()) {
                    issue = diagnostics::cancellation_failure();
                    return false;
                }
                if (offset > source->size() || bytes.size() > source->size() - offset) {
                    issue = {"invalid_content", "Serialized read is outside the original asset bytes"};
                    return false;
                }
                std::ranges::copy(View(*source).subspan(offset, bytes.size()), bytes.begin());
                return true;
            };
            result.body = std::move(original);
        }

        if (ebx_record) {
            fields.push_back({"EBXD", raw(source, result.lease, 20, ebx.data_end - 20)});
            fields.push_back({"EFIX", raw(source, result.lease, ebx.fix_at, ebx.fix_end - ebx.fix_at)});
            fields.push_back({"EBXX", raw(source, result.lease, ebx.fix_end, ebx.xx_end - ebx.fix_end)});
            if (ebx.xx_end < view.size()) {
                fields.push_back({"RIFF tail", raw(source, result.lease, ebx.xx_end, view.size() - ebx.xx_end)});
            }
            if (ref.type_id == model_bundle_type) {
                fields.push_back({"parts", std::move(parts)});
            }
            if (!ebx.objects.empty()) {
                const auto at = ebx.object(0);
                if (ref.type_id == skeleton_asset_type) {
                    asset::SkeletonData skeleton;
                    if (!skeleton_data(ebx, at, skeleton, failure, read.stop())) {
                        return false;
                    }
                    asset::DataValue::Array bones;
                    bones.reserve(skeleton.bones.size());
                    for (const auto &bone : skeleton.bones) {
                        asset::DataValue key, name, parent;
                        key.value = bone.identifier;
                        if (bone.name) {
                            name.value = *bone.name;
                        }
                        parent.value = bone.parent ? static_cast<std::int64_t>(*bone.parent) : -1;
                        asset::DataValue joint;
                        joint.value = asset::DataValue::Object{
                            {"key", std::move(key)}, {"name", std::move(name)}, {"parent", std::move(parent)}};
                        bones.push_back(std::move(joint));
                    }
                    asset::DataValue joints, bind;
                    joints.value = std::move(bones);
                    bind.value = skeleton.bind_pose_verified;
                    fields.push_back({"joints", std::move(joints)});
                    fields.push_back({"bind_pose_verified", std::move(bind)});
                }
                if (ref.type_id == aftermath_asset_type) {
                    AftermathParts original;
                    if (!aftermath_parts(ebx, at, original, failure, read.stop())) {
                        return false;
                    }
                    asset::DataValue::Array rows;
                    const auto count = original.indices.size() / 4;
                    rows.reserve(count);
                    for (std::size_t n = 0; n < count; ++n) {
                        const auto index = little<std::uint32_t>(original.indices, n * 4);
                        const auto index_at = static_cast<std::size_t>(original.indices.data() - view.data()) + n * 4;
                        const auto row_at = static_cast<std::size_t>(original.rows.data() - view.data()) +
                            n * AftermathParts::row_bytes;
                        const auto guid = original.guids.subspan(std::size_t{index} * 16, 16);
                        asset::DataValue row;
                        row.value = asset::DataValue::Object{{"part_index", numeric(view, index_at, 4, index)},
                            {"part_guid", {hex_bytes(guid)}},
                            {"packed_row", raw(source, result.lease, row_at, AftermathParts::row_bytes)}};
                        rows.push_back(std::move(row));
                    }
                    asset::DataValue entries;
                    entries.value = std::move(rows);
                    fields.push_back({"aftermath_parts", std::move(entries)});
                }
                const auto type = model_type(ref.type_id)     ? mesh_set_type
                    : ref.type_id == atlas_texture_asset_type ? atlas_texture_type
                    : ref.type_id == ies_asset_type           ? ies_resource_type
                                                              : texture_type;
                if (const auto offset = resource_offset(ebx, at, type); offset && !texture_asset_record) {
                    std::string key;
                    if (!ebx.resource(at + *offset, key, failure)) {
                        return false;
                    }
                    auto field = numeric(view, at + *offset, 8, little<std::uint64_t>(view, at + *offset));
                    std::vector<catalog::CatalogEntry> matches;
                    if (!read.candidates(type, key, matches, failure)) {
                        return false;
                    }
                    if (matches.size() == 1) {
                        field.value = std::make_shared<const asset::AssetRef>(matches.front().ref);
                    } else {
                        field.state = asset::DataFieldState::unbound_reference;
                    }
                    fields.push_back({"ResourceRef", std::move(field)});
                }
            }
        } else if (ref.type_id == depot_type) {
            if (!depot_fields(body, source, result.lease, fields, failure)) {
                return false;
            }
        } else {
            if (ref.type_id == enlighten_database_type &&
                !enlighten_database_fields(body, source, result.lease, fields, failure, read.stop())) {
                return false;
            }
            if (ref.type_id == mesh_set_type && contains(view, 0, 128)) {
                fields.push_back({"section_stride", numeric(view, 8, 4, little<std::uint32_t>(view, 8))});
                fields.push_back({"mesh_type", numeric(view, 124, 1, view[124])});
            }
            if (ref.type_id == texture_type && contains(view, 0, 180)) {
                fields.push_back({"type", numeric(view, 8, 4, little<std::uint32_t>(view, 8))});
                fields.push_back({"format", numeric(view, 12, 4, little<std::uint32_t>(view, 12))});
                fields.push_back({"flags", numeric(view, 20, 2, little<std::uint16_t>(view, 20))});
                fields.push_back({"width", numeric(view, 22, 2, little<std::uint16_t>(view, 22))});
                fields.push_back({"height", numeric(view, 24, 2, little<std::uint16_t>(view, 24))});
                fields.push_back({"declared_depth", numeric(view, 26, 2, little<std::uint16_t>(view, 26))});
                fields.push_back({"declared_slices", numeric(view, 28, 2, little<std::uint16_t>(view, 28))});
                fields.push_back({"mip_count", numeric(view, 30, 1, view[30])});
                fields.push_back({"streaming_first_mip", numeric(view, 31, 1, view[31])});
                fields.push_back({"main_chunk_guid", raw(source, result.lease, 40, 16)});
                fields.push_back({"declared_mip_sizes", raw(source, result.lease, 56, 60)});
                fields.push_back({"declared_chunk_size", numeric(view, 116, 4, little<std::uint32_t>(view, 116))});
                fields.push_back({"top_chunk_guid", raw(source, result.lease, 164, 16)});
            }
            if (ref.type_id == atlas_texture_type && contains(view, 0, 92)) {
                fields.push_back({"flags", numeric(view, 0, 2, little<std::uint16_t>(view, 0))});
                fields.push_back({"width", numeric(view, 2, 2, little<std::uint16_t>(view, 2))});
                fields.push_back({"height", numeric(view, 4, 2, little<std::uint16_t>(view, 4))});
                fields.push_back({"mip_count", numeric(view, 6, 1, view[6])});
                fields.push_back({"chunk_guid", raw(source, result.lease, 16, 16)});
                fields.push_back({"declared_mip_sizes", raw(source, result.lease, 32, 60)});
            }
            if (ref.type_id == newwave_type) {
                asset::DataValue banks;
                if (!newwave_banks(view, body.location.metadata, banks, failure)) {
                    return false;
                }
                fields.push_back({"banks", std::move(banks)});
            }
            fields.push_back({"CAS body", raw(source, result.lease, 0, view.size())});
        }
        asset::DataValue data;
        data.value = std::move(fields);
        data.local_targets = std::move(local_targets);
        result.data = std::make_shared<const asset::DataValue>(std::move(data));
        result.data_partial = true;
        output = std::move(result);
        return true;
    }
}
