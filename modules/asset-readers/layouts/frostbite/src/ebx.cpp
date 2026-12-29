#include "enlighten.hpp"
#include "ebx.hpp"
#include "depot.hpp"

#include <qcodex/asset/data.hpp>
#include <qcodex/asset_readers/model/encoding.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <format>
#include <tuple>

namespace qcodex::asset_readers::frostbite {
    bool Ebx::mesh_layout(std::size_t object_at) const {
        const auto id = type(object_at);
        const auto layout = signature(object_at);
        return (id == "cc41fdfcd8915c98754c51b3d1f641e0" && layout == "1386638b") ||
            (id == "e5e20ea976161ff2907a08019229a64d" && layout == "d25f1288") ||
            (id == "ece52a9517fd5861e538557f91e125b7" && layout == "2f99af0c");
    }

    bool enlighten_shader_reference(
        const Ebx &ebx, std::size_t root, std::string &key, std::uint32_t &count, diagnostics::Failure &failure) {
        if (ebx.type(root) != "4351ffa3c9ee080f65d544ff3d9124f2" || ebx.signature(root) != "17c9bd84" ||
            !contains(ebx.bytes.first(ebx.data_end), root, 44)) {
            return unavailable_content(failure, "Frostbite Enlighten shader database owner layout is unsupported");
        }
        count = little<std::uint32_t>(ebx.bytes, root + 40);
        return ebx.resource(root + 32, key, failure);
    }

    bool ocean_cascade_source(
        const Ebx &ebx, std::size_t object, OceanCascadeSource &source, diagnostics::Failure &failure) {
        if (ebx.type(object) != "3011d53a4f498aee45cd01103be713ee" || ebx.signature(object) != "da4a4020") {
            return unavailable_content(failure, "Unverified BF ocean cascade layout");
        }
        if (!contains(ebx.bytes.first(ebx.data_end), object, 355)) {
            return invalid_content(failure, "Truncated BF cascade parameters");
        }
        // 83eb6db..6f0 和 83eb830 的属性缺省地址 162h、134h。负号在 5ca7046 才应用。
        source.tile_size = std::bit_cast<float>(little<std::uint32_t>(ebx.bytes, object + 312));
        source.horizontal_amplitude = std::bit_cast<float>(little<std::uint32_t>(ebx.bytes, object + 308));
        source.enabled = ebx.bytes[object + 354] != 0;
        // 83eb6a3、5c987b9、5c70ac8。CPU 构造的回退不影响显示纹理表索引。
        source.resolution = little<std::uint32_t>(ebx.bytes, object + 268);
        source.cpu_resolution =
            source.resolution >= 16 && std::has_single_bit(source.resolution) ? source.resolution : 64u;
        const auto scalar = [&](std::size_t offset) {
            return std::bit_cast<float>(little<std::uint32_t>(ebx.bytes, object + offset));
        };
        for (std::size_t i = 0; i < source.curve.size(); ++i) {
            source.curve[i] = scalar(32 + 4 * i);
        }
        source.point_count = little<std::uint32_t>(ebx.bytes, object + 240);
        // 83eb830 的属性缺省值，经 5c70980 构造初始频谱参数。
        source.amplitude = scalar(300);
        source.direction_degrees = scalar(320);
        source.speed = scalar(344);
        source.damping = scalar(332);
        source.cutoff = scalar(316);
        source.foam_half_life = scalar(304);
        source.foam_threshold = scalar(328);
        source.foam_divisor = scalar(340);
        source.wave_thickness = ebx.bytes[object + 353] != 0;
        source.thickness_scale = scalar(324);
        if (!std::isfinite(source.tile_size) || !std::isfinite(source.horizontal_amplitude) ||
            !std::isfinite(source.amplitude) || !std::isfinite(source.direction_degrees) ||
            !std::isfinite(source.speed) || !std::isfinite(source.damping) || !std::isfinite(source.cutoff) ||
            !std::isfinite(source.foam_half_life) || !std::isfinite(source.foam_threshold) ||
            !std::isfinite(source.foam_divisor) || (source.wave_thickness && !std::isfinite(source.thickness_scale)) ||
            !std::ranges::all_of(source.curve, [](float v) {
            return std::isfinite(v);
        })) {
            return invalid_content(failure, "Non-finite BF ocean cascade input");
        }
        return true;
    }

    bool ocean_cascade_links(const Ebx &ebx, std::vector<OceanCascadeLink> &links, diagnostics::Failure &failure) {
        if (ebx.objects.empty()) {
            return true;
        }
        const auto root = ebx.object(0);
        const auto type = ebx.type(root);
        const auto signature = ebx.signature(root);
        if (!((type == "134919fc829d1166507c3345a01b1a05" && signature == "7d804702") ||
                (type == "ad30f93dd314013eddab1a00db057512" && signature == "0fb16aa9"))) {
            return true;
        }
        View records;
        if (!ebx.array(root + 32, 24, records, failure)) {
            return false;
        }
        // 5cd3033、309f、3108、3165 依次查询，返回对象保存在实体 +f0..108。
        constexpr std::array keys{0xf157afdfu, 0x1c4dab8du, 0x381bc4c7u, 0x3b945d95u};
        for (std::size_t offset = 0; offset < records.size(); offset += 24) {
            const auto key = little<std::uint32_t>(records, offset + 16);
            const auto match = std::ranges::find(keys, key);
            if (match != keys.end()) {
                links.push_back({static_cast<std::size_t>(records.data() - ebx.bytes.data()) + offset,
                    static_cast<std::size_t>(match - keys.begin())});
            }
        }
        return true;
    }

    bool ocean_source(const Ebx &ebx, std::size_t object, OceanSource &source, diagnostics::Failure &failure) {
        const auto bytes = ebx.bytes.first(ebx.data_end);
        if (!contains(bytes, object, OceanSource::overlap_offset + 1)) {
            return invalid_content(failure, "Truncated Frostbite ocean fields");
        }
        // 83ed7a5..7c8 和 5c718e0 将 16 字节项的数组传给 P+80。5c9a9c1 优先检查 P+136。
        View regions;
        if (!ebx.array(object + 336, 16, regions, failure)) {
            return false;
        }
        source.key = little<std::uint64_t>(bytes, object + OceanSource::key_offset);
        source.region_count = static_cast<std::uint32_t>(regions.size() / 16);
        const bool centered = bytes[object + 633] != 0;
        source.subdivision_mode = centered ? 2u : (source.region_count ? 1u : 0u);
        // 83ed89a..8aa、83ed8fe..920、83ed94e..95f 对应 5c9dcd4..dd32 的三个输入。
        source.simulation_requested = bytes[object + OceanSource::simulation_offset] != 0;
        source.advection_requested = source.simulation_requested && bytes[object + 630] != 0 && centered;
        return true;
    }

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
            if (native_type == mesh_set_type && ebx.mesh_layout(object)) {
                return 56;
            }
            const auto signature = ebx.signature(object);
            const auto type = ebx.type(object);
            // 纹理、数组、调色立方体和原反射体图像共用已核验的 ResourceRef 磁盘位置。
            if (native_type == texture_type &&
                ((type == "de33c1eee842b5cfce15c428de4d2f08" && signature == "31365c73") ||
                    (type == "b5d3ac1cade0b933f8e93b03ab3a6347" && signature == "0c44ea8e") ||
                    (type == "69c3a1ca0aea24094ff61e7367ee4d08" && signature == "41f02375") ||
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
            if (ebx.signature(root) != ModelDefinitionLayout::signature) {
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
                if (ebx.type(slot) != "254683b22805a2cacf746081516fe298" ||
                    ebx.signature(slot) != ModelDefinitionLayout::slot_signature) {
                    continue;
                }
                View variants;
                if (!ebx.array(slot + ModelDefinitionLayout::variants, 8, variants, failure)) {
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
                        ebx.signature(variant) != ModelDefinitionLayout::variant_signature) {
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

        /** @brief 保留原始水体字段和各候选程序实际读取的材质绑定，区分条件未定、来源缺失与字段未提供。 */
        bool ocean_record(ContentRead &read,
            const asset::AssetRef &owner,
            const Ebx &ebx,
            std::size_t index,
            asset::DataValue::Array &records,
            diagnostics::Failure &failure) {
            const auto object = ebx.object(index);
            const auto bytes = ebx.bytes.first(ebx.data_end);
            OceanSource source;
            if (!ocean_source(ebx, object, source, failure)) {
                return false;
            }
            const auto key = source.key;
            asset::DataValue::Object fields{{"object_index", {static_cast<std::uint64_t>(index)}},
                {"compiled_key", numeric(bytes, object + OceanSource::key_offset, 8, key)},
                {"field_46e91f2f", {hex_bytes(bytes.subspan(object + 621, 4))}},
                {"field_0f56593e", {hex_bytes(bytes.subspan(object + 625, 4))}},
                {"field_2a7b2af9", numeric(bytes, object + 633, 1, bytes[object + 633])}};

            // 5c6f81e 的配置初值为 2。5cc71f1..727c 选择两对参数，5cc9af0 按输入类型取用。
            constexpr auto settings_index = OceanSource::settings_index;
            const auto switch_at = object + 625 + settings_index;
            const bool enabled = bytes[switch_at] != 0;
            asset::DataValue::Object transform_inputs{{"settings_index", {settings_index}},
                {"selector", numeric(bytes, switch_at, 1, bytes[switch_at])},
                {"type_1",
                    {asset::DataValue::Object{
                        {"vertical_offset_source", float32(bytes, object + (enabled ? 540 : 596))},
                        {"scale_source", float32(bytes, object + (enabled ? 572 : 600))}}}},
                {"type_2",
                    {asset::DataValue::Object{
                        {"vertical_offset_source", float32(bytes, object + (enabled ? 508 : 592))},
                        {"scale_source", float32(bytes, object + (enabled ? 484 : 552))}}}}};
            fields.push_back({"construction_transform_inputs", {std::move(transform_inputs)}});

            // 83ed733、83ed9aa、83ed9c1 的三组浮点数分别进入 P+dc、cc、ec。
            const auto lane = settings_index * 4;
            const auto simulation = object + OceanSource::simulation_offset;
            const auto resolution = object + OceanSource::resolution_offset;
            asset::DataValue::Object tree{{"settings_index", {settings_index}},
                {"region_count", {std::uint64_t(source.region_count)}},
                {"subdivision_mode", {std::uint64_t(source.subdivision_mode)}},
                {"field_88d8f424", float32(bytes, object + 452 + lane)},
                {"field_5c3ecd02", float32(bytes, object + 404 + lane)},
                {"field_51b13362", float32(bytes, object + 420 + lane)},
                {"simulation_selector", numeric(bytes, simulation, 1, bytes[simulation])},
                {"simulation_requested", {source.simulation_requested}},
                {"resolution_input", numeric(bytes, resolution, 4, little<std::uint32_t>(bytes, resolution))},
                {"field_0dcf66e0", numeric(bytes, object + 630, 1, bytes[object + 630])},
                {"field_e95d1d95", numeric(bytes, object + 636, 1, bytes[object + 636])},
                {"overlap_enabled",
                    numeric(
                        bytes, object + OceanSource::overlap_offset, 1, bytes[object + OceanSource::overlap_offset])},
                {"overlap_scale_x", float32(bytes, object + OceanSource::overlap_scale)},
                {"overlap_height_scale", float32(bytes, object + OceanSource::overlap_scale + 4)},
                {"overlap_scale_z", float32(bytes, object + OceanSource::overlap_scale + 8)},
                {"overlap_shear_x", float32(bytes, object + OceanSource::overlap_shear)},
                {"overlap_shear_z", float32(bytes, object + OceanSource::overlap_shear + 4)},
                {"overlap_angle", float32(bytes, object + OceanSource::overlap_angle)},
                {"advection_requested", {source.advection_requested}}};
            const auto &patch = ocean_patch();
            asset::DataValue::Array blocks;
            for (std::uint64_t i = 0; i < patch.used_indices.size(); ++i) {
                blocks.push_back({asset::DataValue::Object{{"z_pair", {i / 5}},
                    {"x_pair", {i % 5}},
                    {"first_index", {i * OceanPatch::block_indices}},
                    {"used_indices", {std::uint64_t(patch.used_indices[i])}}}});
            }
            tree.push_back({"patch_vertices", {std::uint64_t(patch.vertices.size())}});
            tree.push_back({"patch_indices", {std::uint64_t(patch.indices.size())}});
            tree.push_back({"patch_stride_indices", {std::uint64_t(OceanPatch::block_indices)}});
            tree.push_back({"patch_blocks", {std::move(blocks)}});
            tree.push_back({"far_first_index", {std::uint64_t(OceanPatch::far_offset)}});
            // 5c9aa45..a6d。分区模式 1 的根边长依赖世界变换，不套用固定边长。
            if (source.subdivision_mode != 1) {
                const auto density = std::bit_cast<float>(little<std::uint32_t>(bytes, object + 420 + lane));
                const auto cells = density > 0 ? (0.0625f / (1.f / density)) * 65536.f : 0.f;
                if (std::isfinite(cells) && cells >= 1.f && cells < 4294967296.f) {
                    const auto depth = std::bit_width(static_cast<std::uint32_t>(cells)) - 1;
                    tree.push_back({"root_side", {65536.0}});
                    tree.push_back({"maximum_depth", {static_cast<std::uint64_t>(depth)}});
                }
            }
            fields.push_back({"construction_water_tree", {std::move(tree)}});
            const asset::ImageReadOptions options{};
            BundleMaterials materials(read, options, owner);
            std::vector<ShaderSelection> programs;
            diagnostics::Failure issue;
            asset::DataValue value;
            if (!materials.map_programs(owner, key, programs, issue)) {
                if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                    issue.code != "ambiguous_dependency") {
                    failure = std::move(issue);
                    return false;
                }
                value.state = asset::DataFieldState::unknown_use;
                value.diagnostic = asset::DataDiagnostic{std::move(issue.code), std::move(issue.message)};
            } else {
                asset::DataValue::Array rows;
                fields.push_back({"construction_index", {ocean_construction_index}});
                for (const auto &item : programs) {
                    asset::DataValue::Object row{{"record", {std::uint64_t(item.record)}},
                        {"technique", {std::format("{:016x}", item.technique)}}};
                    const auto technique = std::ranges::find(ocean_techniques, item.technique);
                    if (technique != ocean_techniques.end()) {
                        const auto selector = static_cast<std::uint64_t>(technique - ocean_techniques.begin());
                        row.push_back({"ocean_index", {selector}});
                        row.push_back({"matches_construction", {selector == ocean_construction_index}});
                    }
                    if (item.leaf) {
                        row.push_back({"leaf", {std::uint64_t(*item.leaf)}});
                        row.push_back({"permutation", {item.permutation}});
                        row.push_back({"vs_sha256", {item.shader.stage_digests[0]}});
                        row.push_back({"ps_sha256", {item.shader.stage_digests[1]}});
                        asset::DataValue::Array sets;
                        for (std::size_t slot = 0; slot < item.shader.sets.size(); ++slot) {
                            sets.push_back({little<std::uint64_t>(item.shader.shared, 24 + slot * 8)});
                        }
                        row.push_back({"binding_sets", {std::move(sets)}});
                        asset::DataValue::Array inputs;
                        for (const auto &binding : item.material_bindings) {
                            if (binding.table.source != 2) {
                                continue;
                            }
                            for (const auto &arg : binding.arguments) {
                                asset::DataValue::Object input{{"identity", {hex_bytes(arg.identity)}},
                                    {"category", {std::uint64_t(binding.table.category)}},
                                    {"space", {std::uint64_t(binding.table.space)}},
                                    {"type", {std::uint64_t(arg.type)}},
                                    {"aux", {std::uint64_t(arg.auxiliary)}},
                                    {"register_base", {std::uint64_t(binding.table.register_base)}},
                                    {"destination", {std::uint64_t(arg.destination)}},
                                    {"present", {arg.present}}};
                                if (arg.present) {
                                    input.push_back({"raw", {hex_bytes(arg.value)}});
                                    if (binding.table.category == 0 && !arg.value.empty() &&
                                        little<std::uint32_t>(arg.identity, 8) == depot_texture_parameter) {
                                        // Depot 保存实例在前、文件在后的 GUID 对。按完整导出身份取纹理 RES。
                                        Body texture;
                                        asset::DataValue reference;
                                        diagnostics::Failure missing;
                                        if (texture_source(read, owner, arg.value, texture, missing)) {
                                            reference.value =
                                                std::make_shared<const asset::AssetRef>(std::move(texture.ref));
                                        } else if (missing.code == "missing_dependency" ||
                                            missing.code == "ambiguous_dependency" ||
                                            missing.code == "unsupported_content") {
                                            reference.state = asset::DataFieldState::unbound_reference;
                                            reference.diagnostic = asset::DataDiagnostic{
                                                std::move(missing.code), std::move(missing.message)};
                                        } else {
                                            failure = std::move(missing);
                                            return false;
                                        }
                                        input.push_back({"texture", std::move(reference)});
                                    }
                                }
                                inputs.push_back({std::move(input)});
                            }
                        }
                        row.push_back({"set0", {std::move(inputs)}});
                    } else {
                        row.push_back({"unresolved_condition", {hex_bytes(item.unresolved_identity)}});
                    }
                    rows.push_back({std::move(row)});
                }
                value.value = std::move(rows);
            }
            fields.push_back({"programs", std::move(value)});
            records.push_back({std::move(fields)});
            return true;
        }

        /** @brief 连接的两端可以来自不同 EBX。文件身份只定位正文，具体实例由导出 GUID 决定。 */
        bool ocean_endpoint(ContentRead &read,
            const asset::AssetRef &owner,
            const Ebx &ebx,
            std::size_t field,
            bool cascade,
            asset::DataValue &value,
            diagnostics::Failure &failure) {
            const Ebx *target = &ebx;
            Ebx imported;
            Body body;
            std::size_t object;
            asset::DataValue::Object info;
            if (ebx.registered(ebx.import_offsets, field)) {
                View ids;
                if (!ebx.external(field, ids, failure)) {
                    return false;
                }
                const auto key = hex_bytes(ids.first(16));
                info.push_back({"file", {key}});
                info.push_back({"export", {hex_bytes(ids.last(16))}});
                diagnostics::Failure issue;
                if (!read.body(owner, {}, key, body, issue)) {
                    if (issue.code != "missing_dependency" && issue.code != "ambiguous_dependency") {
                        failure = std::move(issue);
                        return false;
                    }
                    value.value = std::move(info);
                    value.state = asset::DataFieldState::unbound_reference;
                    value.diagnostic = asset::DataDiagnostic{issue.code, issue.message};
                    return true;
                }
                if (!imported.parse(body.bytes, failure) || !imported.export_object(ids.last(16), object, failure)) {
                    return false;
                }
                if (!std::ranges::equal(imported.file_guid, ids.first(16))) {
                    return invalid_content(failure, "BF ocean link file GUID does not match its import");
                }
                info.push_back({"asset", {std::make_shared<const asset::AssetRef>(std::move(body.ref))}});
                target = &imported;
            } else if (!ebx.internal(field, object, failure)) {
                return false;
            }
            info.push_back({"object_offset", {std::uint64_t(object)}});
            if (cascade) {
                OceanCascadeSource source;
                diagnostics::Failure issue;
                if (ocean_cascade_source(*target, object, source, issue)) {
                    info.push_back({"tile_size", {static_cast<double>(source.tile_size)}});
                    info.push_back(
                        {"authored_horizontal_amplitude", {static_cast<double>(source.horizontal_amplitude)}});
                    info.push_back({"authored_enabled", {source.enabled}});
                    info.push_back({"authored_foam_half_life", {static_cast<double>(source.foam_half_life)}});
                    info.push_back({"authored_foam_threshold", {static_cast<double>(source.foam_threshold)}});
                    info.push_back({"authored_foam_divisor", {static_cast<double>(source.foam_divisor)}});
                    info.push_back({"wave_thickness", {source.wave_thickness}});
                    if (source.wave_thickness) {
                        info.push_back({"thickness_scale", {static_cast<double>(source.thickness_scale)}});
                    }
                    info.push_back({"resolution", {static_cast<std::uint64_t>(source.resolution)}});
                    info.push_back({"cpu_resolution", {static_cast<std::uint64_t>(source.cpu_resolution)}});
                    info.push_back({"direction_curve_points", {static_cast<std::uint64_t>(source.point_count)}});
                    info.push_back({"authored_direction_degrees", {static_cast<double>(source.direction_degrees)}});
                    info.push_back({"authored_speed", {static_cast<double>(source.speed)}});
                    info.push_back({"authored_amplitude", {static_cast<double>(source.amplitude)}});
                    info.push_back({"authored_damping", {static_cast<double>(source.damping)}});
                    info.push_back({"authored_cutoff", {static_cast<double>(source.cutoff)}});
                    OceanSpectrumSummary spectrum;
                    asset::DataValue initial;
                    if (ocean_initial_spectrum(source, read.stop(), spectrum, issue)) {
                        asset::DataValue::Object statistics{{"nonzero_bins", {spectrum.nonzero}},
                            {"energy", {spectrum.energy}},
                            {"peak_energy", {spectrum.peak_energy}},
                            {"max_omega", {static_cast<double>(spectrum.max_omega)}},
                            {"max_inverse_k", {static_cast<double>(spectrum.max_inverse_k)}}};
                        if (spectrum.nonzero) {
                            statistics.push_back({"peak_index", {spectrum.peak_index}});
                        }
                        initial.value = std::move(statistics);
                    } else if (issue.code == "unsupported_content") {
                        initial.state = asset::DataFieldState::unknown_use;
                        initial.diagnostic = asset::DataDiagnostic{issue.code, issue.message};
                    } else {
                        failure = std::move(issue);
                        return false;
                    }
                    info.push_back({"authored_initial_spectrum", std::move(initial)});
                } else if (issue.code == "unsupported_content") {
                    value.state = asset::DataFieldState::unknown_use;
                    value.diagnostic = asset::DataDiagnostic{issue.code, issue.message};
                } else {
                    failure = std::move(issue);
                    return false;
                }
            } else if (!ocean_layout(target->type(object), target->signature(object))) {
                value.state = asset::DataFieldState::unknown_use;
                value.diagnostic = asset::DataDiagnostic{"unsupported_content", "Unverified ocean connection endpoint"};
            }
            value.value = std::move(info);
            return true;
        }

        /** @brief 显示原始环境组件的作者值、引用和发生项，按对象类型区分海洋和反射体。 */
        bool environment_links(ContentRead &read,
            const asset::AssetRef &owner,
            const Ebx &ebx,
            asset::DataValue::Object &fields,
            diagnostics::Failure &failure) {
            std::vector<OceanCascadeLink> links;
            if (!ocean_cascade_links(ebx, links, failure)) {
                return false;
            }
            asset::DataValue::Array connections;
            for (const auto &link : links) {
                asset::DataValue water, cascade;
                if (!ocean_endpoint(read, owner, ebx, link.field, false, water, failure) ||
                    !ocean_endpoint(read, owner, ebx, link.field + 8, true, cascade, failure)) {
                    return false;
                }
                const auto key = link.field + 16;
                connections.push_back({asset::DataValue::Object{{"slot", {std::uint64_t(link.slot)}},
                    {"key", numeric(ebx.bytes, key, 4, little<std::uint32_t>(ebx.bytes, key))},
                    {"water", std::move(water)},
                    {"cascade", std::move(cascade)}}});
            }
            if (!connections.empty()) {
                fields.push_back({"ocean_cascade_links", {std::move(connections)}});
            }
            asset::DataValue::Array components, oceans;
            for (std::size_t index = 0; index < ebx.objects.size() / 4; ++index) {
                if (read.stop().stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto object = ebx.object(index);
                const auto type = ebx.type(object), signature = ebx.signature(object);
                if (ocean_layout(type, signature)) {
                    if (!ocean_record(read, owner, ebx, index, oceans, failure)) {
                        return false;
                    }
                    continue;
                }
                const auto *layout = reflection_volume_layout(type, signature);
                if (!layout) {
                    continue;
                }
                const auto data = ebx.bytes.first(ebx.data_end);
                if (!contains(data, object, layout->field_159eebcb + 4)) {
                    return invalid_content(failure, "Frostbite reflection volume controls are truncated");
                }
                asset::DataValue::Object member{{"object_index", {static_cast<std::uint64_t>(index)}}};
                member.push_back(
                    {"scope", {std::string(layout->kind == ReflectionVolumeKind::distant ? "distant" : "local")}});
                if (layout->kind != ReflectionVolumeKind::distant) {
                    member.push_back(
                        {"shape", {std::string(layout->kind == ReflectionVolumeKind::box ? "box" : "sphere")}});
                }
                asset::DataValue::Object controls;
                // 只有局部盒体具有额外两个向量。
                const auto vector_field = [&](std::string name, std::size_t at) {
                    controls.push_back({std::move(name),
                        {asset::DataValue::Object{{"x", float32(data, object + at)},
                            {"y", float32(data, object + at + 4)},
                            {"z", float32(data, object + at + 8)}}}});
                };
                if (layout->kind != ReflectionVolumeKind::box) {
                    vector_field("field_4cf16169", 96);
                } else {
                    vector_field("field_33ea740d", 96);
                    vector_field("field_4cf16169", 112);
                    vector_field("field_c973d2b8", 128);
                }
                const auto mode = object + layout->mode_offset;
                const auto value_mode = little<std::uint32_t>(data, mode);
                controls.push_back({"field_c755b26c", numeric(data, mode, 4, value_mode)});
                controls.push_back({"mode_name", {std::string(reflection_mode_name(value_mode))}});
                const auto at = object + layout->field_159eebcb;
                controls.push_back({"field_159eebcb", numeric(data, at, 4, little<std::uint32_t>(data, at))});
                // 安装包字段 78b3e11a 指向 rveg/ 原始对象。字段 a8285286 指向反射立方图像。
                for (const auto &[name, field, reference_type] :
                    {std::tuple{"field_78b3e11a", layout->data_offset, reflection_volume_data_asset_type},
                        std::tuple{"texture", layout->texture_offset, reflection_volume_texture_asset_type}}) {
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
                            !bind_record_reference(read,
                                owner,
                                reference_type,
                                hex_bytes(identity.first(16)),
                                identity.last(16),
                                value,
                                failure)) {
                            return false;
                        }
                    }
                    member.push_back({name, std::move(value)});
                }
                member.push_back({"authored_controls", {std::move(controls)}});
                components.push_back({std::move(member)});
            }
            if (!oceans.empty()) {
                fields.push_back({"oceans", {std::move(oceans)}});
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

        /** @brief 呈现已校验的 GESG 求解域和计数的来源位置。 */
        void enlighten_solver_domain(
            View data, std::size_t descriptor, const EnlightenSolver &solver, asset::DataValue &output) {
            const auto source = little<std::uint64_t>(data, descriptor + 48);
            auto value = numeric(data, descriptor + 48, 8, source);
            if (!solver.source) {
                value.state = asset::DataFieldState::unknown_use;
                output = std::move(value);
                return;
            }
            value.value = asset::DataValue::Object{{"groups", numeric(data, source + 8, 4, solver.groups)},
                {"input_workspaces", numeric(data, source + 12, 4, solver.inputs)},
                {"output_texels", numeric(data, source + 24, 4, solver.texels)},
                {"reduced_texels", numeric(data, source + 28, 4, solver.reduced_texels)},
                {"peak_transfer_row_sum", {solver.peak_row_sum}},
                {"bound_inputs", {std::uint64_t{solver.bound_inputs}}},
                {"special_inputs", {std::uint64_t{solver.special_inputs}}},
                {"environment_face_edge", {std::uint64_t{solver.environment_edge}}},
                {"environment_terms", {solver.environment_terms}},
                {"environment_texels", {solver.environment_coverage.affected}},
                {"unresolved_inputs", {std::uint64_t{solver.inputs - solver.bound_inputs - solver.special_inputs}}},
                {"weight_count", {solver.terms}},
                {"sentinel_count", {solver.sentinels}}};
            output = std::move(value);
        }

        /** @brief 绑定原工作区的大图集更新区域，列中的坐标与尺寸单位为 texel。 */
        bool enlighten_atlas_regions(const EnlightenTables &tables,
            std::size_t workspace_offset,
            std::uint32_t workspace_count,
            asset::DataValue &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto data = tables.data;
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
                EnlightenSolver domain;
                if (!enlighten_solver(tables, row, domain, failure, stop)) {
                    return false;
                }
                regions->columns[0].values.push_back({std::uint64_t{n}});
                regions->columns[1].values.push_back(numeric(data, row + 64, 4, x));
                regions->columns[2].values.push_back(numeric(data, row + 68, 4, y));
                regions->columns[3].values.push_back(numeric(data, descriptor + 16, 4, width));
                regions->columns[4].values.push_back(numeric(data, descriptor + 20, 4, height));
                regions->columns[5].values.push_back(numeric(data, row + 120, 8, descriptor));
                asset::DataValue solver;
                enlighten_solver_domain(data, descriptor, domain, solver);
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
            EnlightenTables tables;
            if (!enlighten_tables(body, *source, tables, failure, stop)) {
                return false;
            }
            const auto data = tables.data;
            const auto workspace_count = little<std::uint32_t>(data, 108);
            fields.push_back({"lookup_value_count", numeric(data, 80, 4, little<std::uint32_t>(data, 80))});
            fields.push_back({"placement_lookup_count", numeric(data, 72, 4, little<std::uint32_t>(data, 72))});
            fields.push_back({"workspace_count", numeric(data, 108, 4, workspace_count)});
            auto append = [&](std::string_view name, View table) {
                fields.push_back({std::string(name), raw(source, lease, table.data() - data.data(), table.size())});
            };
            append("placement_lookup", tables.lookup);
            append("lookup_values", tables.values);
            append("primary_uv_scale_offsets", tables.transforms);
            append("workspaces", tables.workspaces);
            auto placements = std::make_shared<asset::DataTable>();
            placements->columns = {
                {"workspace"}, {"lookup_index"}, {"placement_key"}, {"value_count"}, {"first_mapping"}};
            for (std::size_t n = 0; n < tables.placement_indices.size(); ++n) {
                const auto indices = tables.placement_indices[n];
                for (std::size_t pos = 0; pos < indices.size(); pos += 4) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto index = little<std::uint32_t>(indices, pos);
                    const auto at = (tables.lookup.data() - data.data()) + 32ull * index;
                    placements->columns[0].values.push_back({std::uint64_t{n}});
                    placements->columns[1].values.push_back(
                        numeric(data, (indices.data() - data.data()) + pos, 4, index));
                    placements->columns[2].values.push_back(numeric(data, at, 4, little<std::uint32_t>(data, at)));
                    placements->columns[3].values.push_back(
                        numeric(data, at + 4, 4, little<std::uint32_t>(data, at + 4)));
                    const auto first = little<std::uint64_t>(data, at + 8);
                    if (little<std::uint32_t>(data, at + 4)) {
                        placements->columns[4].values.push_back(
                            numeric(data, first, 4, little<std::uint32_t>(data, first)));
                    } else {
                        placements->columns[4].values.emplace_back();
                    }
                    ++placements->rows;
                }
            }
            fields.push_back(
                {"workspace_placements", {std::shared_ptr<const asset::DataTable>(std::move(placements))}});
            auto inputs = std::make_shared<asset::DataTable>();
            inputs->columns = {{"workspace"}, {"guid"}, {"samples"}, {"clusters"}, {"capacity"}};
            auto distribution = std::make_shared<asset::DataTable>();
            distribution->columns = {
                {"workspace"}, {"cluster"}, {"slot"}, {"material_id"}, {"shader_key"}, {"samples"}};
            for (const auto &[id, input] : tables.inputs) {
                inputs->columns[0].values.push_back({std::uint64_t{input.workspace}});
                inputs->columns[1].values.push_back({hex_bytes(id)});
                inputs->columns[2].values.push_back(numeric(data, input.block + 36, 4, input.samples));
                inputs->columns[3].values.push_back(numeric(data, input.block + 40, 4, input.clusters));
                inputs->columns[4].values.push_back(numeric(data, input.block + 44, 4, input.capacity));
                ++inputs->rows;
                for (const auto &item : input.distribution) {
                    const auto &material = input.materials[item.slot];
                    distribution->columns[0].values.push_back({std::uint64_t{input.workspace}});
                    distribution->columns[1].values.push_back({std::uint64_t{item.cluster}});
                    distribution->columns[2].values.push_back({std::uint64_t{item.slot}});
                    distribution->columns[3].values.push_back({material.id});
                    distribution->columns[4].values.push_back({hex_bytes(material.key)});
                    distribution->columns[5].values.push_back({std::uint64_t{item.samples}});
                    ++distribution->rows;
                }
            }
            fields.push_back({"cluster_materials", {std::shared_ptr<const asset::DataTable>(std::move(distribution))}});
            fields.push_back({"input_workspaces", {std::shared_ptr<const asset::DataTable>(std::move(inputs))}});
            asset::DataValue atlas_regions;
            if (!enlighten_atlas_regions(
                    tables, little<std::uint64_t>(data, 112), workspace_count, atlas_regions, failure, stop)) {
                return false;
            }
            fields.push_back({"atlas_width", numeric(data, 0, 4, little<std::uint32_t>(data, 0))});
            fields.push_back({"atlas_height", numeric(data, 4, 4, little<std::uint32_t>(data, 4))});
            fields.push_back({"workspace_atlas_regions", std::move(atlas_regions)});
            fields.push_back({"resource_relocations", raw(source, lease, data.size(), source->size() - data.size())});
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

    namespace {
        /** @brief 27309814 RVA 05FDD990..05FDDBD0。角度单位为度，X、Z 采用各自的周期折叠和多项式。 */
        std::array<float, 2> wind_direction(float degrees) {
            constexpr float tau = 6.2831854820251465f;
            constexpr float inverse_tau = 0.15915493667125702f;
            const float radians = degrees * 0.01745329238474369f;
            float angle = radians - std::floor(radians * inverse_tau) * tau;
            if (angle > 3.1415927410125732f) {
                angle -= tau;
            }
            const float square = angle * angle;
            float sine = 1.3611596572093987e-10f;
            for (const float coefficient : {-2.4728366909698707e-08f,
                     2.7535800199984806e-06f,
                     -0.00019840530876535922f,
                     0.008333321660757065f,
                     -0.1666666716337204f,
                     1.0f}) {
                sine = sine * square + coefficient;
            }
            const float turns = std::abs(radians) * -inverse_tau;
            const float rounded = (turns - 12582912.0f) + 12582912.0f;
            const float phase = std::abs(rounded - turns - 0.5f) - 0.25f;
            const float phase_square = phase * phase;
            float power = phase;
            float cosine = phase * tau;
            for (const float coefficient : {-41.34170150756836f,
                     81.6052474975586f,
                     -76.70585632324219f,
                     42.058692932128906f,
                     -15.094642639160156f,
                     3.8199524879455566f,
                     -0.7181223034858704f,
                     0.1042291596531868f,
                     -0.012031585909426212f}) {
                power *= phase_square;
                cosine += coefficient * power;
            }
            return {std::clamp(cosine, -1.0f, 1.0f), sine * angle};
        }
    }

    bool read_visual_environment(ContentRead &read,
        const asset::AssetRef &selection,
        asset::ProviderPayload &result,
        diagnostics::Failure &failure) {
        Body body;
        Ebx ebx;
        if (!read.root(selection, body, failure) || !ebx.parse(body.bytes, failure)) {
            return false;
        }
        if (ebx.objects.empty() || selection.native_key != hex_bytes(ebx.file_guid)) {
            return invalid_content(failure, "BF environment differs from its selected source");
        }
        const auto preset = ebx.object(0);
        if (ebx.type(preset) != "aee1eea628afc38fe224e3fdd35d126a" || ebx.signature(preset) != "07c8a00d") {
            return unavailable_content(failure, "BF visual environment preset has an unverified layout");
        }
        std::size_t parameters;
        if (!ebx.internal(preset + 104, parameters, failure)) {
            return false;
        }
        if (ebx.type(parameters) != "082d095d79d163e840e20941339db9c4" || ebx.signature(parameters) != "91e8b903") {
            return unavailable_content(failure, "BF visual environment parameters have an unverified layout");
        }
        View components;
        if (!ebx.array(parameters + 96, 8, components, failure)) {
            return false;
        }
        VisualEnvironmentInputs inputs;
        for (std::size_t i = 0; i < components.size(); i += 8) {
            if (!little<std::uint64_t>(components, i)) {
                continue;
            }
            std::size_t component;
            if (!ebx.internal(components.data() - ebx.bytes.data() + i, component, failure)) {
                return false;
            }
            inputs.collect(ebx, component, 0);
        }
        return inputs.prepare(result, failure);
    }

    void VisualEnvironmentInputs::collect(const Ebx &ebx, std::size_t component, std::size_t member) {
        const auto type = ebx.type(component);
        const auto add = [&](Component &input) {
            if (!input.ebx) {
                input = {&ebx, component, member};
            } else if (input.ebx != &ebx || input.offset != component) {
                input.ambiguous = true;
            }
        };
        if (type == "33c2000acadb090239b2de71abfaa2c8") {
            add(wind);
        } else if (type == "73e40c6b36623b1bc6ada800c6fa014a") {
            add(scattering);
        } else if (type == "7e49f7888f813abc49f1dee700ff16a9" && ebx.signature(component) == "5e788ff8" &&
            contains(ebx.bytes.first(ebx.data_end), component, 160)) {
            switch (little<std::uint64_t>(ebx.bytes, component + 128)) {
            case 0xd2a095efabc305b2ull:
                add(character);
                break;
            case global_color_collection:
                add(global_color);
                break;
            case 0xfd81291dc4db2707ull:
                add(effects);
                break;
            }
        }
    }

    bool VisualEnvironmentInputs::prepare(asset::ProviderPayload &result, diagnostics::Failure &failure) const {
        View source, wind_data;
        if (wind.ebx) {
            const auto &ebx = *wind.ebx;
            if (wind.ambiguous || ebx.signature(wind.offset) != "d5301215") {
                return unavailable_content(failure, "BF wind component is ambiguous or has an unverified layout");
            }
            if (!contains(ebx.bytes.first(ebx.data_end), wind.offset, 176)) {
                return invalid_content(failure, "BF visual environment wind exceeds its source");
            }
            wind_data = ebx.bytes.subspan(wind.offset, 176);
        }
        if (scattering.ebx) {
            const auto &ebx = *scattering.ebx;
            if (scattering.ambiguous || ebx.signature(scattering.offset) != "6ab59e79") {
                return unavailable_content(failure, "BF scattering component is ambiguous or has an unverified layout");
            }
            if (!contains(ebx.bytes.first(ebx.data_end), scattering.offset, 0x1e3)) {
                return invalid_content(failure, "BF scattering component exceeds its source");
            }
            source = ebx.bytes.subspan(scattering.offset + 0x80, 8 * 44);
        }
        if (source.empty() && wind_data.empty() && !character.ebx && !global_color.ebx && !effects.ebx) {
            return unavailable_content(failure, "BF visual environment has no supported shading inputs");
        }

        // 27309814：8521963..8521b41 先按字段重排，6269079..62691f9 再按 0,6,4,1,7,3,5,2 取出。
        // 5205e5e..5205f21 和 62842e0..628436d 写入分块光照 cb0[10..26]。
        constexpr std::array order{2, 6, 4, 7, 3, 5, 0, 1};
        std::array<std::uint32_t, 156> words{};
        float maximum_radius = 0;
        for (std::size_t j = 0; !source.empty() && j < order.size(); ++j) {
            const auto record = source.subspan(44 * order[j], 44);
            if (record[40] > 1 || record[41] > 1 || record[42] > 1) {
                return invalid_content(failure, "BF scattering flags are not boolean");
            }
            if (!record[40] && !record[42]) {
                continue;
            }
            if (little<std::uint32_t>(record, 4) != 0) {
                return unavailable_content(failure, "BF scattering profile requires an unresolved preset");
            }
            const auto real = [&](std::size_t at) {
                return std::bit_cast<float>(little<std::uint32_t>(record, at));
            };
            const std::array channels{real(24), real(16), real(36)};
            // 5205dc0..520612a。计算卷积只读每组中心项 w，权重由着色器按深度差计算。
            if (record[40]) {
                const auto radius = real(20);
                const auto a = real(32);
                const float center = 1 + a / (1 - std::min(a, 0.95f));
                const float support = std::ranges::max(channels) * (3 * radius);
                if (!(radius > 0 && center > 0 && support > 0) || !std::isfinite(center) || !std::isfinite(support)) {
                    return invalid_content(failure, "BF scattering radius or central weight is invalid");
                }
                for (std::size_t i = 0; i < channels.size(); ++i) {
                    const float falloff = -6.4921274185f / (channels[i] * channels[i]);
                    if (!(channels[i] > 0) || !std::isfinite(falloff)) {
                        return invalid_content(failure, "BF scattering channel scale is invalid");
                    }
                    words[68 + 4 * j + i] = std::bit_cast<std::uint32_t>(falloff);
                }
                maximum_radius = std::max(maximum_radius, radius);
                words[66] |= 1u << j;
                words[71 + 4 * j] = std::bit_cast<std::uint32_t>(center);
                words[100 + j] = std::bit_cast<std::uint32_t>(support);
                // 52060b7 将原始半径单独存到 B+3080，分类阈值不使用卷积支撑范围。
                words[108 + j] = std::bit_cast<std::uint32_t>(radius);
            }
            if (!record[42]) {
                continue;
            }
            if (!(real(28) > 0) || !std::isfinite(real(28)) || !std::isfinite(1.0f / real(28)) ||
                !std::isfinite(real(0)) || !std::isfinite(real(8)) || !std::isfinite(real(12))) {
                return invalid_content(failure, "BF transmission profile contains invalid parameters");
            }
            for (std::size_t i = 0; i < 3; ++i) {
                const float variance = channels[i] * channels[i] * (1.0f / 9.0f);
                if (!std::isfinite(variance)) {
                    return invalid_content(failure, "BF transmission variance is not finite");
                }
                words[4 * j + i] = std::bit_cast<std::uint32_t>(variance);
            }
            words[4 * j + 3] = little<std::uint32_t>(record, 12);
            words[32 + 4 * j] = std::bit_cast<std::uint32_t>(1.0f / real(28));
            words[33 + 4 * j] = little<std::uint32_t>(record, 0);
            words[34 + 4 * j] = little<std::uint32_t>(record, 28);
            words[35 + 4 * j] = little<std::uint32_t>(record, 8);
            words[64] |= 1u << j;
            words[65] |= std::uint32_t(record[41]) << j;
        }
        words[67] = std::bit_cast<std::uint32_t>(maximum_radius);
        if (!wind_data.empty()) {
            // 8513c20..8514238 取直接声明的字段，5fddbd0..5fddca4 生成四行 VeWind。
            const auto real = [&](std::size_t offset) {
                return std::bit_cast<float>(little<std::uint32_t>(wind_data, offset));
            };
            for (std::size_t i = 128; i < 168; i += 4) {
                if (!std::isfinite(real(i))) {
                    return invalid_content(failure, "BF wind preset contains a non-finite coefficient");
                }
            }
            const auto direction = wind_direction(real(140));
            const std::array<float, 16> rows{direction[0],
                0,
                direction[1],
                0,
                real(156),
                0,
                real(128),
                real(160),
                real(144),
                real(136),
                real(132),
                real(148),
                real(152),
                real(164),
                0,
                0};
            if (!std::ranges::all_of(rows, [](float x) {
                return std::isfinite(x);
            })) {
                return invalid_content(failure, "BF wind direction is not finite");
            }
            std::memcpy(words.data() + 116, rows.data(), sizeof(rows));
            words[130] = 0x3ff;
        }
        // 27309814 spc_character 的身份表 +32、范围表 +224。前 60 字节是声明字段，末字保存本地分量掩码。
        struct Field {
            std::uint64_t key, type;
            std::uint32_t offset, size;
        };
        static constexpr Field character_fields[]{{0x78f7c8aba88ad4cbull, 0xc2a6800114a0b1c1ull, 0, 4},
            {0xa379ea55ccfc2173ull, 0xa5ae800125f81af1ull, 4, 12},
            {0x8bdf944b4d6ffcffull, 0x5a3d800114a0b1c1ull, 16, 4},
            {0x044161b5c71ebba1ull, 0x9b5c800114a0b1c1ull, 20, 4},
            {0xbf717f33309acd8full, 0xcdc1800139ab6941ull, 24, 8},
            {0x82fb63b9202d8e7cull, 0xc2d6800114a0b1c1ull, 32, 4},
            {0x7f6f4a6b6905c223ull, 0x05bf800114a0b1c1ull, 36, 4},
            {0xb7ad30490e247ff9ull, 0x543d800114a0b1c1ull, 40, 4},
            {0xfdc22b6805a0e5d9ull, 0x494b800114a0b1c1ull, 44, 4},
            {0x98a3a4645d9953fcull, 0x9ed2800114a0b1c1ull, 48, 4},
            {0x0be11ec07f3ac680ull, 0x5b81800114a0b1c1ull, 52, 4},
            {0xf3ce5f34cae1464full, 0xaf3d800114a0b1c1ull, 56, 4}};
        // 两个 RGB 来源分别取 spc_globalparameters +48、spc_effectscommon +16，紧密写入视图行。
        static constexpr Field global_fields[]{{0x03e3c009237bbf2aull, 0xb7b9800125f81af1ull, 0, 12}};
        static constexpr Field effect_fields[]{{0x1fe7b0838fd8c161ull, 0x7b20800125f81af1ull, 0, 12}};
        const auto collect_values =
            [&](const Component &input, std::span<const Field> fields, std::span<std::uint32_t> output) {
            if (!input.ebx) {
                return true;
            }
            if (input.ambiguous) {
                return unavailable_content(failure, "BF shader collection has multiple environment sources");
            }
            const auto &ebx = *input.ebx;
            View entries;
            if (!ebx.array(input.offset + 136, 40, entries, failure)) {
                return false;
            }
            for (std::size_t i = 0; i < entries.size(); i += 40) {
                const auto field = std::ranges::find(fields, little<std::uint64_t>(entries, i + 16), &Field::key);
                if (field == fields.end()) {
                    continue;
                }
                if (field->type != little<std::uint64_t>(entries, i + 24)) {
                    return unavailable_content(failure, "Unverified BF shader collection field");
                }
                const auto at = static_cast<std::size_t>(entries.data() - ebx.bytes.data()) + i + 8;
                const auto relative = std::bit_cast<std::int32_t>(little<std::uint32_t>(entries, i + 8));
                const auto target = static_cast<std::int64_t>(at) + relative;
                if (!relative || target < 32 || !ebx.registered(ebx.pointers, at) ||
                    !contains(ebx.bytes.first(ebx.data_end), static_cast<std::size_t>(target), field->size)) {
                    return invalid_content(failure, "Invalid BF shader collection value reference");
                }
                for (std::uint32_t j = 0; j < field->size; j += 4) {
                    const auto lane = (field->offset + j) / 4;
                    const auto value = little<std::uint32_t>(ebx.bytes, static_cast<std::size_t>(target) + j);
                    if ((output.back() & (1u << lane)) || !std::isfinite(std::bit_cast<float>(value))) {
                        return invalid_content(failure, "Repeated or non-finite BF shader environment field");
                    }
                    output[lane] = value;
                    output.back() |= 1u << lane;
                }
            }
            return true;
        };
        auto values = std::span(words);
        if (!collect_values(character, character_fields, values.subspan(132, 16)) ||
            !collect_values(global_color, global_fields, values.subspan(148, 4)) ||
            !collect_values(effects, effect_fields, values.subspan(152, 4))) {
            return false;
        }
        result = {"native", "frostbite.visual_environment", 3, {}};
        result.bytes.resize(sizeof(words));
        std::memcpy(result.bytes.data(), words.data(), sizeof(words));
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
            if (target >= 0 && object(n) == static_cast<std::size_t>(target)) {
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
                    source + 8,
                    source + 16,
                    source + 24,
                    source + 48,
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

    bool scatter_sources(ContentRead &read,
        BundleMaterials &materials,
        const asset::AssetRef &owner,
        const Ebx &ebx,
        std::size_t root,
        ScatterSources &output,
        diagnostics::Failure &failure) {
        if (owner.type_id != scatter_asset_type || ebx.type(root) != "c18f173020880a200a07cc8a45202aa2" ||
            ebx.signature(root) != "616c5e37") {
            return unavailable_content(failure, "Scattering database asset layout is unsupported");
        }
        Body database;
        std::string key;
        ScatterSources result;
        result.owner = owner;
        if (!ebx.resource(root + 32, key, failure) ||
            !read.body(owner, scatter_database_type, key, database, failure) ||
            !scatter_meshes(read, database, result.meshes, failure)) {
            return false;
        }
        for (const auto &mesh : result.meshes) {
            for (const auto &section : mesh.sections) {
                if (!section.compiled_key) {
                    continue;
                }
                auto [it, inserted] = result.programs.try_emplace(section.compiled_key);
                if (inserted && !materials.map_programs(owner, section.compiled_key, it->second, failure)) {
                    failure.message += std::format(" [scatter {} LOD {} section {} key {:016x}]",
                        mesh.path,
                        section.lod,
                        section.section,
                        section.compiled_key);
                    return false;
                }
            }
        }
        output = std::move(result);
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
                    fields.insert(
                        fields.end(), std::make_move_iterator(members.begin()), std::make_move_iterator(members.end()));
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
            if (ref.type_id == scatter_asset_type && !ebx.objects.empty()) {
                const asset::ImageReadOptions options{};
                BundleMaterials materials(read, options, ref);
                ScatterSources sources;
                diagnostics::Failure issue;
                asset::DataValue scatter;
                if (!scatter_sources(read, materials, ref, ebx, ebx.object(0), sources, issue)) {
                    if (issue.code != "unsupported_content" && issue.code != "missing_dependency" &&
                        issue.code != "ambiguous_dependency") {
                        failure = std::move(issue);
                        return false;
                    }
                    scatter.state = asset::DataFieldState::unknown_use;
                    scatter.diagnostic = asset::DataDiagnostic{std::move(issue.code), std::move(issue.message)};
                } else {
                    asset::DataValue::Array types, programs;
                    for (const auto &mesh : sources.meshes) {
                        asset::DataValue::Array sections;
                        for (const auto &section : mesh.sections) {
                            sections.push_back({asset::DataValue::Object{{"lod", {std::uint64_t(section.lod)}},
                                {"section", {std::uint64_t(section.section)}},
                                {"base_key", {std::format("{:016x}", section.base_key)}},
                                {"compiled_key", {std::format("{:016x}", section.compiled_key)}}}});
                        }
                        types.push_back({asset::DataValue::Object{{"type_index", {std::uint64_t(types.size())}},
                            {"mesh_path", {mesh.path}},
                            {"file_guid", {mesh.guid}},
                            {"type_guid", {mesh.type_guid}},
                            {"mesh_resource", {mesh.resource}},
                            {"selector", {std::uint64_t(mesh.selector)}},
                            {"sample_count", {std::uint64_t(mesh.sample_count)}},
                            {"material_offset", {std::format("{:016x}", mesh.material_offset)}},
                            {"sections", {std::move(sections)}}}});
                    }
                    for (const auto &[key, items] : sources.programs) {
                        for (const auto &item : items) {
                            asset::DataValue::Object row{{"compiled_key", {std::format("{:016x}", key)}},
                                {"record", {std::uint64_t(item.record)}},
                                {"technique", {std::format("{:016x}", item.technique)}}};
                            if (item.leaf) {
                                row.push_back({"leaf", {std::uint64_t(*item.leaf)}});
                                row.push_back({"permutation", {item.permutation}});
                                row.push_back({"vs_sha256", {item.shader.stage_digests[0]}});
                                row.push_back({"ps_sha256", {item.shader.stage_digests[1]}});
                            }
                            programs.push_back({std::move(row)});
                        }
                    }
                    scatter.value =
                        asset::DataValue::Object{{"types", {std::move(types)}}, {"programs", {std::move(programs)}}};
                }
                fields.push_back({"mesh_scattering", std::move(scatter)});
            }
            if (ref.type_id == enlighten_shader_asset_type) {
                if (ebx.objects.empty()) {
                    return invalid_content(failure, "Frostbite Enlighten shader asset has no root");
                }
                const auto root = ebx.object(0);
                std::string key;
                std::uint32_t count;
                if (!enlighten_shader_reference(ebx, root, key, count, failure)) {
                    return false;
                }
                auto database = numeric(ebx.bytes, root + 32, 8, little<std::uint64_t>(ebx.bytes, root + 32));
                if (!bind_record_reference(read, ref, enlighten_shader_database_type, key, {}, database, failure)) {
                    return false;
                }
                fields.push_back({"shader_database", std::move(database)});
                fields.push_back({"shader_record_count", numeric(ebx.bytes, root + 40, 4, count)});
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
            if (!environment_links(read, ref, ebx, fields, failure)) {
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
                        asset::DataValue::Array matrix;
                        for (std::size_t axis = 0; axis < 3; ++axis) {
                            asset::DataValue::Array values;
                            for (std::size_t col = 0; col < 4; ++col) {
                                const auto bits = little<std::uint16_t>(view, row_at + axis * 8 + col * 2);
                                values.push_back({static_cast<double>(model::half_float(bits))});
                            }
                            matrix.push_back({std::move(values)});
                        }
                        asset::DataValue row;
                        row.value = asset::DataValue::Object{{"part_index", numeric(view, index_at, 4, index)},
                            {"part_guid", {hex_bytes(guid)}},
                            {"matrix_rows", {std::move(matrix)}},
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
            if (ref.type_id == enlighten_shader_database_type) {
                EnlightenShaders index;
                if (!enlighten_shaders(body, view, index, failure, read.stop())) {
                    return false;
                }
                auto records = std::make_shared<asset::DataTable>();
                records->columns = {
                    {"key"}, {"float_32"}, {"float_36"}, {"float_40"}, {"float_52"}, {"float_56"}, {"flags_64"}};
                for (std::size_t i = 0; i < index.size(); ++i) {
                    const auto at = i * 80;
                    records->columns[0].values.push_back({hex_bytes(view.subspan(at, 16))});
                    std::size_t column = 1;
                    for (const auto offset : {32, 36, 40, 52, 56}) {
                        records->columns[column++].values.push_back(float32(view, at + offset));
                    }
                    records->columns[6].values.push_back(
                        numeric(view, at + 64, 4, little<std::uint32_t>(view, at + 64)));
                    ++records->rows;
                }
                fields.push_back({"shader_records", {std::shared_ptr<const asset::DataTable>(std::move(records))}});
                fields.push_back(
                    {"shader_tables", raw(source, result.lease, index.size() * 80, view.size() - index.size() * 80)});
            }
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
