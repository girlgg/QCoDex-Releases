#include "ebx.hpp"
#include "depot.hpp"

#include <qcodex/asset/data.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>
#include <cstring>
#include <format>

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
            // TextureAsset 及数组子类共用已核验的 aa4fa860 ResourceRef 磁盘位置。
            if (native_type == texture_type &&
                ((type == "de33c1eee842b5cfce15c428de4d2f08" && signature == "31365c73") ||
                    (type == "b5d3ac1cade0b933f8e93b03ab3a6347" && signature == "0c44ea8e"))) {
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

        asset::DataValue numeric(View bytes, std::size_t offset, std::size_t width, std::uint64_t number) {
            auto encoding = std::make_shared<asset::DataEncoding>();
            encoding->offset = offset;
            encoding->position = asset::DataPosition{0, offset, true};
            encoding->format = std::format("u{}le", width * 8);
            encoding->bytes.assign(bytes.begin() + offset, bytes.begin() + offset + width);
            asset::DataValue result;
            result.value = number;
            result.encoding = std::move(encoding);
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

        /** @brief 将原始字段绑定到当前来源作用域。外部贴图引用还要与 EBX 导出身份相符。 */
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
                Ebx image;
                std::size_t object;
                if (!image.parse(target.bytes, failure) || !image.export_object(exported, object, failure)) {
                    return false;
                }
                if (hex_bytes(image.file_guid) != key || image.type(object) != "de33c1eee842b5cfce15c428de4d2f08" ||
                    object != image.object(0)) {
                    return invalid_content(failure, "Frostbite Enlighten normal atlas has a different export identity");
                }
            }
            value.value = std::make_shared<const asset::AssetRef>(std::move(target.ref));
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
                    [source, lease, depot, table_at, count](asset::DataValue &output, diagnostics::Failure &failure) {
                if (!lease->verify(failure)) {
                    return false;
                }
                const auto body = depot.body;
                asset::DataValue::Array elements;
                elements.reserve(count);
                for (std::size_t n = 0; n < count; ++n) {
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
                            [source, lease, payload, length](asset::DataValue &output, diagnostics::Failure &failure) {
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

    bool Ebx::array(std::size_t field, std::size_t stride, View &output, diagnostics::Failure &failure) const {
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
        const auto count = little<std::uint32_t>(data, target - 4);
        if (!count) {
            output = {};
            return true;
        }
        if (!contains(data, target, std::uint64_t{count} * stride)) {
            return invalid_content(failure, "EBX array elements exceed EBXD");
        }
        for (std::size_t n = 0; n < arrays.size(); n += 16) {
            if (32ull + little<std::uint32_t>(arrays, n) == target && little<std::uint32_t>(arrays, n + 4) == count) {
                output = data.subspan(target, std::size_t{count} * stride);
                return true;
            }
        }
        return invalid_content(failure, "EBX nonempty array has no exact EBXX declaration");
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

    bool read_record(
        ContentRead &read, const asset::AssetRef &ref, asset::SourceRecord &output, diagnostics::Failure &failure) {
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
            if (ref.type_id == enlighten_asset_type && !enlighten_asset_links(read, ref, ebx, fields, failure)) {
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
        result.data = std::make_shared<const asset::DataValue>(std::move(data));
        result.data_partial = true;
        output = std::move(result);
        return true;
    }
}
