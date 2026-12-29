#include <qcodex/asset_readers/iw_fastfile/script_file.hpp>
#include <qcodex/asset_readers/iw_fastfile/script_tree.hpp>
#include <qcodex/asset_readers/iw_fastfile/configuration_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/probe_field.hpp>
#include "records.hpp"
#include "dependencies.hpp"
#include "sound.hpp"
#include "types.hpp"
#include "animation_data.hpp"
#include "../native/images.hpp"
#include "../native/material_layout.hpp"
#include "../native/shader_layouts.hpp"
#include "../native/physics_asset.hpp"
#include "../native/physics_library.hpp"
#include "../native/scriptstrings.hpp"
#include "../native/sndasset.hpp"
#include "../native/sound_table_layouts.hpp"
#include "../native/sun_shadow.hpp"
#include "../native/serialization/rawfile.hpp"
#include "../native/serialization/string_table.hpp"
#include "../native/serialization/source_state.hpp"
#include "../native/serialization/structured_layouts.hpp"
#include "../native/serialization/structured_scripts.hpp"
#include <qcodex/asset_readers/iw_fastfile/physics_asset_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/native_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_debug_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_pipeline_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_shape_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_event_data.hpp>
#include "../native/model_record.hpp"
#include "../native/text_layout.hpp"
#include "../native/xanim_layout.hpp"
#include <qcodex/asset_readers/iw_fastfile/surface_topology.hpp>
#include <qcodex/asset_readers/model/encoding.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <array>
#include <bit>
#include <climits>
#include <cmath>
#include <format>
#include <map>
#include <set>
#include <unordered_map>

namespace qcodex::asset_readers::ff24::catalog_detail {
    namespace {
        using iw_fastfile::SourceWord;
        /// @brief 使用已物化的 FF24 正文核验字段、别名及 CString，不持有宿主指针。
        struct DataAccess {
            const native::serialization::Memory &memory;

            std::size_t at(std::size_t base, std::size_t offset, std::size_t) const {
                return base + offset;
            }

            std::optional<asset::DataPosition> position(std::size_t at) const {
                const auto header = memory.header_origins.find(at);
                if (header != memory.header_origins.end()) {
                    return asset::DataPosition{std::nullopt, header->second, true};
                }
                for (std::uint32_t stream = 0; stream < 16; ++stream) {
                    if (at >= memory.starts[stream] && at - memory.starts[stream] < memory.sizes[stream]) {
                        return asset::DataPosition{stream, at - memory.starts[stream]};
                    }
                }
                return {};
            }

            std::vector<std::pair<std::size_t, iw_fastfile::ModelFieldRead>> model_reads(
                std::size_t base, std::size_t size) const {
                std::vector<std::pair<std::size_t, iw_fastfile::ModelFieldRead>> result;
                const auto end = base + size;
                for (auto at = memory.model_fields.lower_bound(base);
                    at != memory.model_fields.end() && at->first < end;
                    ++at) {
                    if (at->second.width <= end - at->first) {
                        result.emplace_back(at->first - base, at->second);
                    }
                }
                return result;
            }

            bool bytes(std::size_t base,
                std::size_t offset,
                std::size_t count,
                native::ByteSpan &output,
                diagnostics::Failure &failure) const {
                return memory.bytes(base + offset, count, output, failure);
            }

            bool resolve(std::size_t base,
                std::size_t offset,
                std::size_t count,
                std::optional<std::size_t> &output,
                diagnostics::Failure &failure) const {
                return memory.resolve(base + offset, count, output, failure);
            }

            bool open_original(std::size_t at,
                std::size_t size,
                decltype(asset::DataEncoding::read_page) &read,
                diagnostics::Failure &failure) const {
                return memory.open_original_payload(at, size, read, failure);
            }

            bool original(std::size_t at, std::span<std::uint8_t> output, diagnostics::Failure &failure) const {
                return memory.original_payload(at, output, failure);
            }

            bool string(std::size_t base,
                std::size_t offset,
                std::string &output,
                bool &present,
                diagnostics::Failure &failure) const {
                std::optional<std::size_t> target;
                if (!resolve(base, offset, 1, target, failure)) {
                    return false;
                }
                present = target.has_value();
                if (!present) {
                    return true;
                }
                bool terminated;
                if (!memory.text(*target, memory.size() - *target, output, terminated, failure)) {
                    return false;
                }
                if (!terminated) {
                    failure = {"invalid_content", "FF24 string-table value is not terminated"};
                    return false;
                }
                return true;
            }
        };
        using iw_fastfile::data_word;

        /** @brief FF24 物理事件原始槽位与同一物化正文的真实目录发生项。 */
        struct EventAccess : DataAccess {
            ReferenceCandidates *candidates;
            asset::SourceRecord &record;

            EventAccess(DataAccess access, ReferenceCandidates *candidates, asset::SourceRecord &record)
                : DataAccess(access), candidates(candidates), record(record) {
                for (std::size_t index = 0; index < record.dependencies.size(); ++index) {
                    dependency_indices.emplace(record.dependencies[index].asset_id, index);
                }
            }

            bool material_reference(
                std::size_t row, native::ByteSpan wire, asset::DataValue &output, diagnostics::Failure &failure) const {
                return typed_reference(row,
                    wire,
                    200,
                    memory.sound_table_layouts().material_sfx.size,
                    8,
                    "materialsfxtable token",
                    output,
                    failure);
            }

            bool effect_reference(
                std::size_t row, native::ByteSpan wire, asset::DataValue &output, diagnostics::Failure &failure) const {
                return typed_reference(row, wire, 62, 128, 0, "vfx token", output, failure);
            }

            bool physics_event_reference(std::size_t row,
                native::ByteSpan wire,
                bool visual,
                asset::DataValue &output,
                diagnostics::Failure &failure) const {
                return typed_reference(row,
                    wire,
                    visual ? 2 : 1,
                    memory.physics_event_layouts().root.size,
                    memory.physics_event_layouts().root.at("registered_asset_key"),
                    visual ? "physicsvfxeventasset token" : "physicssfxeventasset token",
                    output,
                    failure);
            }

            /// @brief 读取物理槽并绑定完整目录身份，保留空槽和未绑定 token。
            bool model_reference(std::size_t row,
                native::ByteSpan wire,
                asset::DataValue &output,
                diagnostics::Failure &failure,
                bool surface_set) const {
                return typed_reference(row,
                    wire,
                    surface_set ? 8 : 11,
                    memory.root_layout(surface_set ? 8 : 11).size,
                    0,
                    surface_set ? "xmodelsurfs token" : "material token",
                    output,
                    failure,
                    true);
            }

            /// @brief Mayhem 的三个模型槽使用 FF24 kind 9 的布局和稳定发生项。
            bool mayhem_model_reference(
                std::size_t row, native::ByteSpan wire, asset::DataValue &output, diagnostics::Failure &failure) const {
                return typed_reference(row,
                    wire,
                    9,
                    memory.root_layout(9).size,
                    memory.root_layout(9).key_offset,
                    "xmodel token",
                    output,
                    failure,
                    true);
            }

            /// @brief 只解析原生直接引用，按实际种类核验稳定发生项。
            bool native_asset_reference(std::size_t row,
                native::ByteSpan wire,
                std::uint32_t kind,
                const char *encoding,
                asset::DataValue &output,
                diagnostics::Failure &failure) const {
                const auto &type = memory.root_layout(kind);
                return typed_reference(row, wire, kind, type.size, type.key_offset, encoding, output, failure);
            }

            /// @brief 使用 XAnim 的通知和脚本属性布局投影 Mayhem 的实际参数绑定。
            bool mayhem_notification(const iw_fastfile::NativeData<EventAccess, std::size_t> &reader,
                native::ByteSpan wire,
                asset::DataValue &output,
                diagnostics::Failure &failure,
                std::stop_token stop) const {
                using namespace iw_fastfile;
                const auto &layouts = memory.animation_layout();
                const auto &notify = layouts.notify;
                const auto &parameter = layouts.parameter;
                const auto count_at = notify.count_at("parameters");
                const auto slot = notify.at("parameters");
                auto fields = reader.fields(wire, notify.words);
                const auto count = static_cast<std::size_t>(data_word(wire.subspan(count_at, 4)));
                if (!reader.array(native_slot(fields, slot),
                        count,
                        parameter.size,
                        stop,
                        failure,
                        [&](const auto &row, native::ByteSpan raw, asset::DataValue &value, diagnostics::Failure &) {
                    const auto tag = std::ranges::find(parameter.words, "tag", &SourceWord::name);
                    const auto word = std::ranges::find(parameter.words, "value", &SourceWord::name);
                    SourceWord attribute[] = {*tag, *word};
                    attribute[1].name = "script_string_index";
                    const auto visible =
                        data_word(raw.subspan(tag->offset, tag->width)) == layouts.script_parameter_tag ? 2u : 1u;
                    value.value = row.fields(raw, std::span{attribute}.first(visible));
                    return true;
                },
                        asset::DataReadRule{
                            .count_offset = count_at, .count_width = 4, .alignment = layouts.parameter_alignment})) {
                    return false;
                }
                output.value = std::move(fields);
                return true;
            }

            static const char *target_type() {
                return "vfx";
            }

        private:
            bool typed_reference(std::size_t row,
                native::ByteSpan wire,
                std::uint32_t kind,
                std::size_t header_size,
                std::optional<std::size_t> key_offset,
                const char *encoding,
                asset::DataValue &output,
                diagnostics::Failure &failure,
                bool model_slot = false) const {
                const auto token = data_word(wire);
                asset::DataValue value;
                if (token) {
                    value.value = asset::DataSymbol{token, {}};
                }
                if (token && candidates) {
                    std::optional<std::size_t> target;
                    diagnostics::Failure binding_failure;
                    if (!memory.resolve_asset(row, kind, header_size, target, binding_failure)) {
                        if (binding_failure.kind == diagnostics::FailureKind::cancelled) {
                            failure = std::move(binding_failure);
                            return false;
                        }
                        value.diagnostic = asset::DataDiagnostic{binding_failure.code, binding_failure.message};
                        record.record.diagnostics.push_back({binding_failure.code, binding_failure.message});
                    } else if (target) {
                        auto key = memory.root_layout(kind).fixed_key.value_or(0);
                        if (key_offset) {
                            native::ByteSpan key_bytes;
                            if (!memory.bytes(*target + *key_offset, 8, key_bytes, failure)) {
                                return false;
                            }
                            key = data_word(key_bytes);
                        }
                        if (key && (model_slot || !(key >> 63))) {
                            std::vector<const catalog::CatalogEntry *> matches;
                            if (!candidates->find(kind, key, target, matches, failure)) {
                                return false;
                            }
                            if (matches.size() == 1 || (model_slot && (key >> 63) && !matches.empty())) {
                                const auto &ref = matches.front()->ref;
                                value.value = std::make_shared<const asset::AssetRef>(ref);
                                const auto known = dependency_indices.equal_range(ref.asset_id);
                                if (std::none_of(known.first, known.second, [&](const auto &entry) {
                                    return record.dependencies[entry.second] == ref;
                                })) {
                                    dependency_indices.emplace(ref.asset_id, record.dependencies.size());
                                    record.dependencies.push_back(ref);
                                }
                            }
                        }
                    }
                }
                if (!token) {
                    value.state = asset::DataFieldState::empty_reference;
                } else if (!std::holds_alternative<std::shared_ptr<const asset::AssetRef>>(value.value)) {
                    value.state = asset::DataFieldState::unbound_reference;
                }
                output = iw_fastfile::with_encoding(std::move(value), 0, encoding, wire);
                return true;
            }

        private:
            /// @brief 原始页保留遇到依赖的顺序，对同一资产 ID 仍核对完整引用身份。
            mutable std::unordered_multimap<std::string, std::size_t> dependency_indices;
        };

        constexpr SourceWord key_layout[] = {{"registered_asset_key", 0, 8, "u64 LE", true}};
        /** @brief 展开 FF24 物理资产的原生槽，目标按自己的计数和步长组织。 */
        bool physics_asset_fields(const EventAccess &access,
            std::size_t header,
            native::ByteSpan original,
            const native::physics_library::Library *reflection,
            asset::DataValue::Object &fields,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using namespace iw_fastfile;
            const auto &layouts = access.memory.physics_asset_layouts();
            fields = physics_fields(original, layouts.root.words);
            locate_fields(fields, access.position(header));
            const auto &payload_layout = layouts.array("payload");
            auto &payload = physics_slot(fields, payload_layout.slot);
            const auto size = static_cast<std::size_t>(data_word(original.subspan(*payload_layout.count_at, 4)));
            asset::DataReadRule payload_rule{.count_offset = *payload_layout.count_at,
                .count_width = 4,
                .count = size,
                .stride = 1,
                .alignment = payload_layout.alignment,
                .condition = "Nonzero presence slot",
                .offset_base = "Local FastFile payload; TAG0 offsets are relative to their source block"};
            if (!data_word(payload.encoding->bytes)) {
                payload.value = std::monostate{};
                payload.state = asset::DataFieldState::empty_reference;
            } else if (size) {
                std::optional<std::size_t> target;
                if (!access.resolve(header, payload_layout.slot, size, target, failure)) {
                    return false;
                }
                if (target) {
                    payload_rule.target = access.position(*target);
                    if (payload_rule.target) {
                        payload_rule.stream = payload_rule.target->stream;
                    }
                    std::vector<std::uint8_t> bytes(size);
                    if (!access.original(*target, bytes, failure)) {
                        return false;
                    }
                    auto value = native::physics_asset::payload_fields(layouts.legacy_payload, bytes, stop);
                    if (reflection) {
                        diagnostics::Failure issue;
                        asset::DataValue declared;
                        if (native::physics_asset::payload_fields(
                                bytes, reflection->payload, reflection->source, declared, issue, stop)) {
                            value = std::move(declared);
                        } else {
                            access.record.record.diagnostics.push_back({issue.code, issue.message});
                        }
                    }
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    physics_target(payload, "Payload bytes", std::move(value));
                }
            }
            payload.read_rule = std::make_shared<const asset::DataReadRule>(std::move(payload_rule));
            for (const auto name : physics_asset_ff24_arrays) {
                const auto &array = layouts.array(name);
                const bool category = name == "array_28";
                const auto element =
                    [&](std::size_t, native::ByteSpan raw, asset::DataValue &value, diagnostics::Failure &) {
                    if (category) {
                        // 0297AA3E…0297AA4A 读取类别元素并与 8/9 比较。
                        value.value = data_word(raw.subspan(array.row->at("category"), 4));
                    } else {
                        value.value = asset::DataRawRange{raw.size()};
                        value.state = asset::DataFieldState::unknown_bytes;
                    }
                    return true;
                };
                if (!physics_array(access,
                        header,
                        physics_slot(fields, array.slot),
                        physics_i32(original, *array.count_at),
                        array.row->size,
                        category ? "u32 LE category" : "raw record bytes",
                        element,
                        failure,
                        stop,
                        {.count_offset = *array.count_at, .count_width = 4, .alignment = array.alignment})) {
                    return false;
                }
            }
            for (const auto name : physics_asset_event_slots) {
                const auto &array = layouts.array(name);
                const auto at = array.row->at("asset");
                const bool visual = name.starts_with("vfx_");
                const auto event =
                    [&](std::size_t slot, native::ByteSpan raw, asset::DataValue &value, diagnostics::Failure &issue) {
                    return access.physics_event_reference(slot + at, raw.subspan(at, 8), visual, value, issue);
                };
                if (!physics_array(access,
                        header,
                        physics_slot(fields, array.slot),
                        std::bit_cast<std::int8_t>(original[*array.count_at]),
                        array.row->size,
                        visual ? "physicsvfxeventasset token" : "physicssfxeventasset token",
                        event,
                        failure,
                        stop,
                        {.count_offset = *array.count_at, .count_width = 1, .alignment = array.alignment})) {
                    return false;
                }
            }
            const auto record =
                [&](std::size_t row, native::ByteSpan raw, asset::DataValue &value, diagnostics::Failure &issue) {
                return physics_effect_record(access, row, raw, layouts, value, issue, stop);
            };
            const auto &records = layouts.array("records");
            return physics_array(access,
                header,
                physics_slot(fields, records.slot),
                physics_i32(original, *records.count_at),
                records.row->size,
                "Effect record",
                record,
                failure,
                stop,
                {.count_offset = *records.count_at, .count_width = 4, .alignment = records.alignment});
        }

        /// @brief 从已绑定的 FF24 材质原根读取槽、表和数组，不请求 shader 或渲染准备。
        bool material_data(const EventAccess &access,
            std::size_t header,
            native::ByteSpan wire,
            asset::DataValue::Object &fields,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using namespace iw_fastfile;
            const auto &layout = access.memory.material_layout();
            const auto &root = layout.root;
            const NativeData bound{access, header};
            const auto selector = root.at("technique_selector");
            const auto technique_field = root.at("technique");
            const auto decal = data_word(wire.subspan(selector, 4)) == layout.decal_selector;
            const auto source = wire.subspan(technique_field, 8);
            const auto encoding = decal ? "decalvolumematerial token" : "techset token";
            asset::DataValue source_reference;
            if (!access.native_asset_reference(
                    header + technique_field, source, decal ? 131 : 20, encoding, source_reference, failure)) {
                return false;
            }
            auto &technique = native_slot(fields, technique_field);
            technique = located(with_encoding(std::move(source_reference), technique_field, encoding, source),
                access.position(header + technique_field));
            technique.read_rule = std::make_shared<const asset::DataReadRule>(asset::DataReadRule{
                .condition = std::format("u32 at +{:#x} equals {:#010x}", selector, layout.decal_selector),
                .branch = decal ? "decalvolumematerial" : "techset"});

            const auto array = [&](native::MaterialChild child, const iw_fastfile::RecordLayout &row, auto project) {
                const auto index = static_cast<std::size_t>(child);
                const auto name = native::material_children[index];
                const auto count = root.count_at(name);
                return bound.array(native_slot(fields, root.at(name)),
                    wire[count],
                    row.size,
                    stop,
                    failure,
                    project,
                    asset::DataReadRule{
                        .count_offset = count, .count_width = 1, .alignment = layout.alignments[index - 1]});
            };
            const auto project = [](const iw_fastfile::RecordLayout &record) {
                return [&record](
                           const auto &row, native::ByteSpan bytes, asset::DataValue &value, diagnostics::Failure &) {
                    value.value = row.fields(bytes, record.words);
                    return true;
                };
            };
            const auto images =
                [&](const auto &row, native::ByteSpan bytes, asset::DataValue &value, diagnostics::Failure &issue) {
                const auto field = layout.image.at("asset");
                return access.native_asset_reference(
                    row.base + field, bytes.subspan(field, 8), 21, "image token", value, issue);
            };
            return array(native::MaterialChild::image_bindings, layout.image_binding, project(layout.image_binding)) &&
                array(native::MaterialChild::images, layout.image, images) &&
                array(native::MaterialChild::constant_indices, layout.constant_index, project(layout.constant_index)) &&
                array(native::MaterialChild::values, layout.value, project(layout.value));
        }

        /** @brief 原生 shader 的字段视图直接消费已绑定的字节来源。
         * @note 03AE3170／03AF27C0 提供私有记录的 CString、字节长度及原始槽。读取不请求程序编译。
         */
        bool shader_data(const DataAccess &access,
            std::size_t header,
            native::ByteSpan wire,
            bool library,
            const std::shared_ptr<const asset::ISourceLease> &lease,
            asset::DataValue::Object &fields,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using namespace iw_fastfile;
            using Reader = NativeData<DataAccess, std::size_t>;
            using Value = asset::DataValue;
            const Reader header_reader{access, header};
            const auto &layouts = access.memory.shader_layouts();
            const auto &root = library ? layouts.library : layouts.compute;
            const auto &record = library ? layouts.library_record : layouts.compute_record;
            const auto children = library ? std::span<const std::string_view>(native::library_shader_children)
                                          : std::span<const std::string_view>(native::compute_shader_children);
            const std::string_view table = library ? "records" : "variants";
            const auto name = [&](const Reader &reader,
                                  const RecordLayout &layout,
                                  asset::DataValue::Object &members,
                                  diagnostics::Failure &issue) {
                const auto offset = layout.at("name");
                std::string text;
                bool present;
                if (!access.string(reader.base, offset, text, present, issue)) {
                    return false;
                }
                auto &slot = native_slot(members, offset);
                if (present) {
                    slot.summary = asset::DataSymbol{data_word(slot.encoding->bytes), {}};
                    slot.value = std::move(text);
                } else {
                    slot.value = std::monostate{};
                    slot.state = asset::DataFieldState::empty_reference;
                }
                return true;
            };
            const auto payload = [&](const Reader &reader,
                                     const RecordLayout &layout,
                                     asset::DataValue::Object &members,
                                     native::ByteSpan bytes,
                                     diagnostics::Failure &issue) {
                const auto count_offset = layout.count_at("payload");
                const auto size = static_cast<std::size_t>(data_word(bytes.subspan(count_offset, 4)));
                auto &slot = native_slot(members, layout.at("payload"));
                asset::DataReadRule rule{.count_offset = count_offset,
                    .count_width = 4,
                    .count = size,
                    .stride = 1,
                    .alignment = layouts.payload_alignment,
                    .offset_base = "Local FastFile reference"};
                std::optional<std::size_t> target;
                if (!reader.target(slot, size, target, issue)) {
                    return false;
                }
                if (target) {
                    rule.target = access.position(*target);
                    if (rule.target) {
                        rule.stream = rule.target->stream;
                    }
                    asset::DataEncoding encoding{0, "shader bytes", {}, rule.target};
                    if (size) {
                        decltype(encoding.read_page) original;
                        diagnostics::Failure source_failure;
                        if (access.open_original(*target, size, original, source_failure)) {
                            encoding.deferred_size = size;
                            encoding.read_page = [lease, original = std::move(original)](
                                                     std::size_t offset, std::span<std::uint8_t> output, auto &issue) {
                                return lease->verify(issue) && original(offset, output, issue) && lease->verify(issue);
                            };
                        } else if (source_failure.kind == diagnostics::FailureKind::cancelled) {
                            issue = std::move(source_failure);
                            return false;
                        } else {
                            slot.state = asset::DataFieldState::read_failed;
                            slot.diagnostic = asset::DataDiagnostic{source_failure.code, source_failure.message};
                        }
                    }
                    if (slot.state == asset::DataFieldState::decoded) {
                        Value bytes_view{asset::DataRawRange{size},
                            std::make_shared<const asset::DataEncoding>(std::move(encoding))};
                        bytes_view.state = asset::DataFieldState::unknown_bytes;
                        physics_target(slot, "Shader bytes", std::move(bytes_view));
                    }
                }
                slot.read_rule = std::make_shared<const asset::DataReadRule>(std::move(rule));
                return true;
            };
            const auto project =
                [&](const Reader &reader, native::ByteSpan bytes, Value &value, diagnostics::Failure &issue) {
                auto members = reader.fields(bytes, record.words);
                for (const auto step : record.read_order) {
                    const bool ok = native::shader_record_children[step] == "name"
                        ? name(reader, record, members, issue)
                        : payload(reader, record, members, bytes, issue);
                    if (!ok) {
                        return false;
                    }
                }
                value.value = std::move(members);
                return true;
            };
            const auto indirect =
                [&](const Reader &reader, native::ByteSpan bytes, Value &value, diagnostics::Failure &issue) {
                const auto &layout = layouts.record_slot;
                const auto &field = layout.fields.at("record");
                const auto token = bytes.subspan(field.offset, field.width);
                value = with_encoding({asset::DataSymbol{data_word(token), {}}}, field.offset, field.encoding, token);
                return reader.array(value,
                    1,
                    record.size,
                    stop,
                    issue,
                    project,
                    asset::DataReadRule{.alignment = layouts.record_alignment});
            };
            for (const auto step : root.read_order) {
                const auto field = children[step];
                const bool read = [&] {
                    if (field == "name") {
                        return name(header_reader, root, fields, failure);
                    }
                    if (field == "payload") {
                        return payload(header_reader, root, fields, wire, failure);
                    }
                    auto &slot = native_slot(fields, root.at(field));
                    if (field == table) {
                        const auto count_offset = root.count_at(field);
                        return header_reader.array(slot,
                            static_cast<std::size_t>(data_word(wire.subspan(count_offset, 4))),
                            layouts.record_slot.size,
                            stop,
                            failure,
                            indirect,
                            asset::DataReadRule{.count_offset = count_offset,
                                .count_width = 4,
                                .alignment = layouts.pointer_table_alignment});
                    }
                    return header_reader.array(slot,
                        1,
                        record.size,
                        stop,
                        failure,
                        project,
                        asset::DataReadRule{.alignment = layouts.record_alignment});
                }();
                if (!read) {
                    return false;
                }
            }
            return true;
        }

        /** @brief 投影 FF24 字符串表字典和经原生 getter 核对的行索引。 */
        /// @brief COD23 0x2ffa3d0 的标量转换和 ScriptLayouts 声明的子树。
        struct BundleLayout {
            using Wire = iw_fastfile::RecordLayout;
            using Layout = native::serialization::ScriptLayouts;
            const Layout &source;
            const Wire &dictionary = source.object.wire, &value = source.value, &text = source.string;
            std::string_view keys = "array_08", secondary = "array_10";
            // configuration.cpp 已核验的属性名；不把普通资产词库用于属性键。
            static std::string_view label(std::uint64_t key) {
                switch (key) {
                case UINT64_C(0x4c960bfa5ecaa9e0):
                    return "headmodel";
                case UINT64_C(0x26e4975a02dc131a):
                    return "headmodelhighres";
                default:
                    return {};
                }
            }
            iw_fastfile::ScriptBranch branch(std::uint8_t tag) const {
                using K = iw_fastfile::ScriptKind;
                using T = Layout::Target;
                if (const auto *rule = source.branch(tag)) {
                    return {rule->target == T::text     ? K::text
                            : rule->target == T::object ? K::dictionary
                            : rule->target == T::lists  ? K::list
                                                        : K::wrapped,
                        rule->wire,
                        rule->reference.offset};
                }
                switch (tag) {
                case 1:
                    return {K::boolean};
                case 2:
                    return {K::integer};
                case 3:
                    return {K::real};
                case 11:
                case 13:
                case 15:
                    return {K::symbol};
                default:
                    return {};
                }
            }
            bool list(auto &tree, std::size_t view, asset::DataValue &out, std::size_t depth) const {
                using V = asset::DataValue;
                auto &fields = out.value.emplace<V::Object>();
                if (!tree.array(view,
                        source.lists.wire,
                        "values",
                        value.size,
                        fields.emplace_back("values", V{}).data,
                        [&](auto row, V &item) {
                    return tree.variant(row, value, item.value.emplace<V::Object>(), depth);
                })) {
                    return false;
                }
                return tree.array(view,
                    source.lists.wire,
                    "lists",
                    source.list.wire.size,
                    fields.emplace_back("lists", V{}).data,
                    [&](auto row, V &item) {
                    auto &record = item.value.emplace<V::Object>();
                    return tree.word(row, 0, 8, record.emplace_back("word_00", V{}).data) &&
                        tree.word(row, 24, 8, record.emplace_back("word_18", V{}).data) &&
                        tree.array(row,
                            source.list.wire,
                            "values",
                            source.list_value.size,
                            record.emplace_back("values", V{}).data,
                            [&](auto slot, V &element) {
                        auto &entry = element.value.emplace<V::Object>();
                        return tree.word(slot, 0, 8, entry.emplace_back("word_00", V{}).data) &&
                            tree.variant(slot, source.list_value, entry, depth);
                    });
                });
            }
        };

        bool string_table_data(const DataAccess &reader,
            std::size_t header,
            asset::DataValue &output,
            bool &partial,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &layout = reader.memory.string_table_layout();
            using E = native::serialization::string_table::Encoding;
            return iw_fastfile::read_table(reader,
                header,
                layout.root,
                layout.column,
                "columns",
                layout.display_indices,
                layout.index_stride,
                layout.auxiliary_stride,
                [&](std::uint8_t tag) {
                const auto &v = layout.values[tag];
                return iw_fastfile::CellLayout{v.stride,
                    v.encoding == E::cstring       ? "string"
                        : v.encoding == E::boolean ? "bool"
                        : v.encoding == E::i64     ? "i64"
                        : v.encoding == E::f32     ? "f32"
                        : v.encoding == E::symbol  ? "symbol"
                                                   : "unknown"};
            },
                output,
                partial,
                failure,
                stop);
        }

        namespace physics = native::physics_library;
        namespace tag0 = native::tag0;
        using asset::DataValue;

        DataValue symbol(std::uint64_t number) {
            return {asset::DataSymbol{number, {}}};
        }

        /// @brief FF24 从 TAG0 的 TYPE/ITEM 定位已有形状及其原比例。
        bool physics_shape_record(const EventAccess &access,
            std::size_t header,
            native::ByteSpan original,
            asset::DataValue &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using namespace iw_fastfile;
            const auto &layouts = access.memory.physics_fx_layouts();
            const auto &layout = layouts.shape;
            const auto &wire = layouts.payload;
            auto fields = source_words(original, layout.words);
            const auto sound = layout.at("materialsfxtable");
            const auto sound_raw = original.subspan(sound, 8);
            asset::DataValue material;
            if (!access.material_reference(header + sound, sound_raw, material, failure)) {
                return false;
            }
            const auto field = std::ranges::find(fields, "materialsfxtable", &asset::DataField::name);
            field->data = with_encoding(std::move(material), sound, "materialsfxtable token", sound_raw);
            const auto size = data_word(original.subspan(layout.count_at("tag0_payload"), 4));
            std::optional<std::size_t> target;
            if (!access.resolve(header, layout.at("tag0_payload"), size, target, failure)) {
                return false;
            }
            if (target) {
                native::ByteSpan blob;
                native::tag0::SourceDocument doc;
                if (!access.bytes(*target, 0, size, blob, failure) ||
                    !native::tag0::read_source(blob, native::tag0::Profile::physics_shape, doc, failure, stop)) {
                    return false;
                }
                if (doc.items.size() <= 1 || doc.types[doc.items[1].type].name != "hkTuple") {
                    return invalid_shape(failure, "FF24 physics shape payload has no hkTuple root");
                }
                const auto base = doc.items[1].offset;
                if (base > doc.data.size() || doc.data.size() - base < wire.shapes.size) {
                    return invalid_shape(failure, "FF24 physics shape tuple array descriptors are truncated");
                }
                const auto array_at = [&](std::string_view name) {
                    return base + wire.shapes.at(name);
                };
                const auto displacement_at = wire.relative64.at("displacement");
                std::uint32_t shape_array = 0, scale_array = 0;
                if (!native::tag0::referenced_item(doc, array_at("shapes") + displacement_at, shape_array, failure) ||
                    !native::tag0::referenced_item(doc, array_at("scales") + displacement_at, scale_array, failure)) {
                    return false;
                }
                if (!shape_array || !scale_array) {
                    return invalid_shape(failure, "FF24 physics shape tuple has no source arrays");
                }
                const auto &items = doc.items[shape_array];
                const auto &scales = doc.items[scale_array];
                if (items.count != scales.count ||
                    native::tag0::type_extent(doc, items.type) != wire.relative_slot.size ||
                    native::tag0::type_extent(doc, scales.type) != wire.scale.size ||
                    doc.types[scales.type].name != "float") {
                    return invalid_shape(failure, "FF24 physics shape ITEM array extents disagree");
                }
                // hkArray 控制字保留盘面值，读取元素仍使用 TAG0 ITEM 的数量和偏移。
                asset::DataValue::Object array_fields;
                for (const auto name : {"shapes", "scales"}) {
                    const auto at = array_at(name);
                    const auto size_at = at + wire.relative64.at("count");
                    const auto capacity_at = at + wire.relative64.at("capacityAndFlags");
                    const auto size_bytes = doc.data.subspan(size_at, 4);
                    const auto size_word = static_cast<std::uint32_t>(data_word(size_bytes));
                    const auto capacity_bytes = doc.data.subspan(capacity_at, 4);
                    array_fields.push_back({std::format("{}.m_size", name),
                        with_encoding({std::int64_t(std::bit_cast<std::int32_t>(size_word))},
                            size_at,
                            "i32 LE · DATA",
                            size_bytes)});
                    array_fields.push_back({std::format("{}.m_capacityAndFlags", name),
                        with_encoding({asset::DataSymbol{data_word(capacity_bytes), {}}},
                            capacity_at,
                            "u32 LE · DATA",
                            capacity_bytes)});
                }
                fields.push_back({"TAG0 array descriptors", {std::move(array_fields)}});
                auto preview = physics_shape_preview(access.record);
                asset::DataValue::Array shapes;
                for (std::uint32_t i = 0; i < items.count; ++i) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    std::uint32_t id = 0;
                    if (!native::tag0::referenced_item(doc,
                            items.offset + i * wire.relative_slot.size + wire.relative_slot.at("displacement"),
                            id,
                            failure)) {
                        return false;
                    }
                    if (!id || doc.items[id].count != 1) {
                        return invalid_shape(failure, "FF24 physics shape ITEM is not a single object");
                    }
                    const auto &item = doc.items[id];
                    const auto &name = doc.types[item.type].name;
                    const auto variant = std::ranges::find(wire.variants, name, &PhysicsShapeVariant::tag0_name);
                    const auto extent = native::tag0::type_extent(doc, item.type);
                    if (variant == wire.variants.end() || !extent || *extent < wire.object.size ||
                        item.offset > doc.data.size() || *extent > doc.data.size() - item.offset ||
                        doc.data[item.offset + wire.object.at("type")] != variant->code) {
                        return invalid_shape(
                            failure, "FF24 physics shape dynamic type does not match its declared object");
                    }
                    const ShapeObject view{.variant = *variant,
                        .index = i,
                        .offset = item.offset,
                        .extent = *extent,
                        .scale_offset = scales.offset + i * wire.scale.size};
                    if (!append_physics_shape(
                            doc.data, view, wire, preview, shapes, access.record.data_partial, failure)) {
                        return false;
                    }
                }
                fields.push_back({"TAG0 shapes", {std::move(shapes)}});
                access.record.geometry_preview =
                    std::make_shared<const asset::SourceGeometryPreview>(std::move(preview));
            }
            output.value = std::move(fields);
            return true;
        }

        /// @brief 标明源块，但不为表行号或未保留位置的令牌分配偏移。
        DataValue physics_provenance(DataValue value, std::string format) {
            value.encoding =
                std::make_shared<const asset::DataEncoding>(asset::DataEncoding{std::nullopt, std::move(format), {}});
            return value;
        }

        DataValue physics_item_reference(const tag0::SourceDocument &source, std::uint32_t item, std::size_t offset) {
            return iw_fastfile::with_encoding(
                {std::uint64_t(item)}, offset, "TAG0 DATA · u32 LE (ITEM index)", source.data.subspan(offset, 4));
        }

        DataValue physics_item_type(const tag0::SourceDocument &source, std::uint32_t item) {
            const auto offset = std::size_t(item) * tag0::SourceItem::wire_size;
            return iw_fastfile::with_encoding({std::uint64_t(source.items[item].type)},
                offset,
                "TAG0 INDX/ITEM · u32 LE (low 24 bits)",
                source.item_records.subspan(offset, 4));
        }

        DataValue physics_type_name(const tag0::SourceDocument &source, const tag0::SourceType &type) {
            return iw_fastfile::with_encoding({type.name},
                type.name_offset,
                "TAG0 TYPE/TST1 via TNA1 · NUL",
                source.type_strings.subspan(type.name_offset, type.name.size() + 1));
        }

        DataValue physics_scalar(
            const native::tag0::SourceDocument &source, std::uint32_t type, std::uint64_t bits, std::size_t width) {
            const auto format = native::tag0::type_format(source, type).value_or(0);
            const auto &name = source.types[type].name;
            if ((format & 31) == 5 && width == 4) {
                const auto value = std::bit_cast<float>(static_cast<std::uint32_t>(bits));
                return std::isfinite(value) ? DataValue{double(value)} : symbol(bits);
            }
            if (name == "hkHalf16") {
                const auto value = std::bit_cast<float>(static_cast<std::uint32_t>(bits) << 16);
                return {DataValue::Object{
                    {"Value", std::isfinite(value) ? DataValue{double(value)} : DataValue{}}, {"Bits", symbol(bits)}}};
            }
            if (name == "hkEnum" || name == "hkFlags" || name == "hknpCollisionFlags" || name.ends_with("::Enum")) {
                return symbol(bits);
            }
            if ((format & 31) == 2 && bits <= 1) {
                return {bits != 0};
            }
            // TAG0 的整数格式字 bit 9 声明有符号宽度，高位扩展后保持实际有符号值。
            if ((format & 31) == 4 && (format & 0x200u)) {
                const auto sign = std::uint64_t{1} << (width * 8 - 1);
                return {std::bit_cast<std::int64_t>((bits ^ sign) - sign)};
            }
            return {bits};
        }

        /// @brief 已投影的源 ITEM 及其元素表，供载荷内引用共享。
        struct PhysicsItemTable {
            std::uint32_t item;
            std::shared_ptr<const asset::DataTable> table;
        };

        DataValue physics_value(
            const physics::Library &library, const physics::Value &value, std::span<const PhysicsItemTable> items) {
            const auto &source = library.source;
            if (value.raw_scalar) {
                return physics_scalar(source, value.type, *value.raw_scalar, value.bytes.size());
            }
            const auto format = native::tag0::type_format(source, value.type).value_or(0);
            if (value.reference) {
                if (!*value.reference) {
                    return format == 8 ? DataValue{DataValue::Array{}} : DataValue{};
                }
                const auto &item = source.items[*value.reference];
                const auto slot = std::size_t(value.bytes.data() - source.data.data());
                const auto count_offset = std::size_t(*value.reference) * tag0::SourceItem::wire_size + 8;
                constexpr auto view = asset::DataFieldRole::view;
                DataValue::Object reference{{"ITEM", physics_item_reference(source, *value.reference, slot), {}, view},
                    {"TYPE", physics_item_type(source, *value.reference), {}, view},
                    {"Type", physics_type_name(source, source.types[item.type]), {}, view},
                    {"Count",
                        iw_fastfile::with_encoding({std::uint64_t(item.count)},
                            count_offset,
                            "TAG0 INDX/ITEM · u32 LE",
                            source.item_records.subspan(count_offset, 4)),
                        {},
                        view}};
                if ((format & 31) == 3) {
                    reference.push_back({"Text",
                        {std::string(
                            reinterpret_cast<const char *>(source.data.data() + item.offset), item.count - 1)}});
                }
                const auto target = std::ranges::find(items, *value.reference, &PhysicsItemTable::item);
                std::optional<std::size_t> elements_field;
                if (target != items.end()) {
                    if (format == 8) {
                        elements_field = reference.size();
                    }
                    reference.push_back({format == 8 ? "Elements" : "Objects", {target->table}});
                }
                return {std::move(reference), {}, elements_field};
            }
            DataValue::Object output;
            if ((format & 31) == 8) {
                DataValue::Array elements;
                elements.reserve(value.elements.size());
                for (const auto &element : value.elements) {
                    elements.push_back(physics_value(library, element, items));
                }
                if (value.ranges.empty()) {
                    return {std::move(elements)};
                }
                output.push_back({"Elements", {std::move(elements)}});
            }
            for (const auto &field : value.members) {
                const auto &member = source.types[field.declaring_type].members[field.member];
                const auto &type = source.types[field.value.type];
                output.push_back({member.name,
                    iw_fastfile::with_encoding(
                        physics_value(library, field.value, items), member.offset, type.name, field.value.bytes)});
            }
            for (const auto &range : value.ranges) {
                if (range.kind == physics::RangeKind::padding) {
                    output.push_back(iw_fastfile::source_padding(range.offset, range.bytes));
                    continue;
                }
                auto field = iw_fastfile::source_range("Bytes", range.offset, range.bytes);
                if (range.kind == physics::RangeKind::initialization) {
                    field.name = "Initialization slot";
                    field.label_id = "ui.DataPreview.initialization_bytes";
                    field.data.state = asset::DataFieldState::initialization;
                } else if (range.kind == physics::RangeKind::empty_storage) {
                    field.name = "Empty type storage";
                    field.label_id = {};
                    field.data.state = asset::DataFieldState::reserved;
                }
                field.role = asset::DataFieldRole::byte_range;
                output.push_back(std::move(field));
            }
            return {std::move(output)};
        }

        /// @brief 仅用 TNA1 参数与 TBDY 关系一致的源声明展开指针和引用名称。
        std::string reflection_type_label(const tag0::SourceDocument &source, std::uint32_t index) {
            std::string suffix;
            while (suffix.size() < source.types.size()) {
                const auto &type = source.types[index];
                if (type.name != "T*" && type.name != "T&") {
                    if (suffix.empty() || type.name.empty()) {
                        return {};
                    }
                    std::ranges::reverse(suffix);
                    return type.name + suffix;
                }
                const auto argument = std::ranges::find(type.parameters, "tT", &tag0::TypeParameter::name);
                if (type.flags != 6 || !type.related || !*type.related || *type.related >= source.types.size() ||
                    argument == type.parameters.end() || argument->value != *type.related) {
                    return {};
                }
                suffix.push_back(type.name.back());
                index = static_cast<std::uint32_t>(*type.related);
            }
            return {};
        }

        /** @brief 保留源 TYPE 声明、成员和源内关系；表外类型没有数组 ITEM 槽。 */
        DataValue physics_type(
            const tag0::SourceDocument &source, std::uint32_t index, std::optional<DataValue> item = std::nullopt) {
            const auto &type = source.types[index];
            DataValue::Array parameters, members, interfaces;
            for (const auto &parameter : type.parameters) {
                parameters.push_back({DataValue::Object{{"Name", {parameter.name}}, {"Value", {parameter.value}}}});
            }
            for (const auto &member : type.members) {
                DataValue::Object field{{"Name", {member.name}},
                    {"TYPE", physics_provenance({std::uint64_t(member.type)}, "TAG0 TYPE/TBDY · packed type index")},
                    {"Offset", symbol(member.offset)},
                    {"Attributes", symbol(member.attributes)}};
                if (member.attribute80) {
                    field.push_back({"Attribute80", symbol(*member.attribute80)});
                }
                members.push_back({std::move(field)});
            }
            for (const auto &[interface_type, value] : type.interfaces) {
                interfaces.push_back({DataValue::Object{
                    {"TYPE", physics_provenance({std::uint64_t(interface_type)}, "TAG0 TYPE/TBDY · packed type index")},
                    {"Value", {value}}}});
            }
            DataValue::Object result{{"Declared", {type.declared}},
                {"Parent TYPE",
                    physics_provenance(type.parent ? DataValue{std::uint64_t(type.parent)} : DataValue{},
                        "TAG0 TYPE/TBDY · packed type index")},
                {"Selection", symbol(type.selection)},
                {"Parameters", {std::move(parameters)}},
                {"Members", {std::move(members)}},
                {"Interfaces", {std::move(interfaces)}}};
            if (item) {
                result.insert(result.begin(), {"ITEM", std::move(*item)});
            } else {
                result.insert(result.begin(),
                    {{"TYPE", physics_provenance({std::uint64_t(index)}, "TAG0 TYPE/TNA1 · type index")},
                        {"Name", physics_type_name(source, type)}});
            }
            if (type.flags) {
                result.push_back({"Format", {*type.flags}});
            }
            if (type.related) {
                const auto related = static_cast<std::size_t>(*type.related);
                DataValue value = related ? DataValue{asset::DataLocalLink{related, source.types[related].name}}
                                          : DataValue{std::uint64_t(0)};
                result.push_back(
                    {"Related TYPE", physics_provenance(std::move(value), "TAG0 TYPE/TBDY · packed type index")});
            }
            for (const auto &[name, value] : {std::pair{"Width", type.extent},
                     {"Alignment", type.alignment},
                     {"Wire04", type.wire04},
                     {"Wire10", type.wire10},
                     {"Wire80", type.wire80}}) {
                if (value) {
                    result.push_back({name, {*value}});
                }
            }
            return {std::move(result)};
        }

        /** @brief 将四路已核验的物理库记录或类型声明投影为通用数据预览。 */
        bool physics_data(const physics::Library &library,
            DataValue &output,
            bool &partial,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            partial = library.unparsed_bytes != 0;
            const auto &source = library.source;
            std::vector<PhysicsItemTable> items;
            for (const auto &object : library.objects) {
                auto values = std::make_shared<asset::DataTable>();
                values->columns = {{"Index", {}, {}}, {"Fields", {}, {}}};
                for (const auto &value : object.values) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    values->columns[0].values.push_back({std::uint64_t(values->rows)});
                    values->columns[1].values.push_back(physics_value(library, value, {}));
                    ++values->rows;
                }
                items.push_back({object.item, std::move(values)});
            }
            const auto reflection = library.branch == physics::Branch::reflection_type;
            auto table = std::make_shared<asset::DataTable>();
            if (reflection) {
                table->columns = {{"TYPE", {}, {}},
                    {"Name", {}, {}},
                    {"Resolved type", {}, {}, "ui.DataPreview.resolved_type"},
                    {"Hash", {}, {}},
                    {"Declaration", {}, {}}};
                table->local_targets.resize(source.types.size());
                auto slot = std::size_t(source.items[library.entries_item].offset);
                for (const auto &reference : library.type_references) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto &type = source.types[reference.type];
                    table->columns[0].values.push_back(physics_item_type(source, reference.item));
                    table->columns[1].values.push_back(physics_type_name(source, type));
                    table->columns[2].values.push_back({reflection_type_label(source, reference.type)});
                    table->columns[3].values.push_back(type.source_hash ? symbol(*type.source_hash) : DataValue{});
                    table->columns[4].values.push_back(
                        physics_type(source, reference.type, physics_item_reference(source, reference.item, slot)));
                    auto &target = table->local_targets[reference.type];
                    if (!target.row) {
                        target.row = table->rows;
                    }
                    ++table->rows;
                    slot += 8;
                }
                for (std::uint32_t index = 1; index < source.types.size(); ++index) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    auto &target = table->local_targets[index];
                    if (!target.row) {
                        target.view = physics_type(source, index);
                    }
                }
            } else {
                table->columns = {{"Index", {}, {}}, {"Name", {}, {}}, {"CRC32", {}, {}}, {"Fields", {}, {}}};
                for (const auto &entry : library.entries) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    table->columns[0].values.push_back({std::uint64_t(table->rows)});
                    table->columns[1].values.push_back(entry.name ? DataValue{std::string(*entry.name)} : DataValue{});
                    const auto crc_offset = source.items[library.crc32s_item].offset + table->rows * 4;
                    table->columns[2].values.push_back(iw_fastfile::with_encoding(symbol(entry.name_crc32),
                        crc_offset,
                        "TAG0 DATA · CRC32 (int LE)",
                        source.data.subspan(crc_offset, 4)));
                    table->columns[3].values.push_back(physics_value(library, entry.value, items));
                    ++table->rows;
                }
                for (const auto &[item, column] :
                    {std::pair{library.names_item, 1}, std::pair{library.crc32s_item, 2}}) {
                    if (item) {
                        auto values = std::make_shared<asset::DataTable>();
                        values->rows = table->rows;
                        values->columns.push_back(table->columns[column]);
                        items.push_back({item, std::move(values)});
                    }
                }
            }
            if (library.entries_item) {
                items.push_back({library.entries_item, table});
            }
            const auto &root = source.items[library.root_item];
            auto root_fields = physics_value(library, library.root_value, items);
            if (library.root_value.reference && !library.root_value.members.empty()) {
                auto *fields = std::get_if<DataValue::Object>(&root_fields.value);
                if (!fields) {
                    fields = &root_fields.value.emplace<DataValue::Object>();
                }
                for (const auto &field : library.root_value.members) {
                    const auto &member = library.source.types[field.declaring_type].members[field.member];
                    const bool repeats_elements =
                        reflection && member.name == "m_data" && field.value.reference == library.root_value.reference;
                    const auto targets = repeats_elements ? std::span<const PhysicsItemTable>{}
                                                          : std::span<const PhysicsItemTable>{items};
                    fields->push_back({member.name,
                        iw_fastfile::with_encoding(physics_value(library, field.value, targets),
                            member.offset,
                            source.types[field.value.type].name,
                            field.value.bytes)});
                }
            }
            constexpr auto view = asset::DataFieldRole::view;
            output.value = DataValue::Object{{"TAG0 root",
                {DataValue::Object{
                    {"ITEM", physics_provenance({std::uint64_t(library.root_item)}, "TAG0 INDX/ITEM · row index")},
                    {"TYPE", physics_item_type(source, library.root_item), {}, view},
                    {"Type", physics_type_name(source, source.types[root.type]), {}, view},
                    {"Fields", std::move(root_fields)}}}}};
            return true;
        }

        /// @brief 按物化的 kind 0 绑定读取 TAG0，独立定位的根在载荷读取失败时仍可查看。
        bool physics_library_data(const DataAccess &access,
            std::size_t header,
            native::ByteSpan original,
            DataValue::Object &fields,
            bool &partial,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using namespace iw_fastfile;
            using asset::DataFieldState;
            const NativeData reader{access, header};
            const auto &layout = access.memory.physics_library_layout();
            const auto count_at = layout.root.count_at("payload");
            auto &slot = native_slot(fields, layout.root.at("payload"));
            asset::DataReadRule rule{.count_offset = count_at,
                .count_width = 4,
                .count = static_cast<std::size_t>(data_word(original.subspan(count_at, 4))),
                .stride = 1,
                .alignment = layout.payload_alignment,
                .condition = "First nonzero TAG0 selector in layout priority",
                .offset_base = "Local FastFile reference; TAG0 ITEM offsets are relative to DATA"};
            std::optional<std::size_t> target;
            if (!reader.target(slot, rule.count, target, failure)) {
                return false;
            }
            if (target) {
                rule.target = access.position(*target);
                if (rule.target) {
                    rule.stream = rule.target->stream;
                }
                native::ByteSpan raw;
                if (!access.bytes(*target, 0, rule.count, raw, failure)) {
                    return false;
                }
                physics::Library library;
                DataValue payload;
                diagnostics::Failure issue;
                if (physics::read_source(layout, original, raw, library, issue, stop)) {
                    constexpr std::array branches{"BodyQuality", "Material", "MotionProperties", "Reflection Type"};
                    rule.branch = branches[static_cast<std::size_t>(library.branch)];
                    if (!physics_data(library, payload, partial, failure, stop)) {
                        return false;
                    }
                    slot.value = std::move(payload.value);
                } else if (issue.kind == diagnostics::FailureKind::cancelled) {
                    failure = std::move(issue);
                    return false;
                } else {
                    slot.value = DataValue::Object{source_range("Bytes", 0, raw)};
                    slot.state = DataFieldState::read_failed;
                    slot.diagnostic = asset::DataDiagnostic{issue.code, issue.message};
                }
                slot.summary = asset::DataSymbol{data_word(slot.encoding->bytes), {}};
            }
            partial |= slot.state != DataFieldState::decoded;
            slot.read_rule = std::make_shared<const asset::DataReadRule>(std::move(rule));
            return true;
        }

        /** @brief 展示原生 XAnim 头、骨骼标识、通知与流包装，不请求外部资源或执行动画求值。 */
        bool xanim_record_fields(const DataAccess &reader,
            std::size_t header,
            native::ByteSpan root,
            asset::DataValue &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using asset::DataValue;
            using iw_fastfile::SourceWord;
            using iw_fastfile::with_encoding;
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto &layouts = reader.memory.animation_layout();
            const auto &layout = layouts.root;
            const auto &notify = layouts.notify;
            const auto &stream = layouts.stream;
            const auto &parameter_layout = layouts.parameter;
            auto fields = iw_fastfile::source_words(root, layout.words);
            const bool external = (root[layout.at("stream_flags")] & layouts.external_mask) != 0;
            const auto table =
                [&](std::size_t slot, std::size_t count, std::size_t stride, std::span<const SourceWord> row_layout) {
                auto &value = std::ranges::find_if(fields, [slot](const auto &field) {
                    return field.data.encoding->offset == slot;
                })->data;
                const auto token = data_word(root.subspan(slot, 8));
                if (!token) {
                    value.value = std::monostate{};
                    return true;
                }
                std::optional<std::size_t> rows;
                std::vector<std::uint8_t> original(count * stride);
                if (count) {
                    if (!reader.resolve(header, slot, original.size(), rows, failure)) {
                        return false;
                    }
                    if (!rows) {
                        failure = {"input_missing", "FF24 XAnim local array has no bound source"};
                        return false;
                    }
                }
                if (rows && !reader.original(*rows, original, failure)) {
                    return false;
                }
                auto result = std::make_shared<asset::DataTable>();
                result->columns = {{"Index", {}, {}}, {"Fields", {}, {}}};
                const auto bytes = std::span<const std::uint8_t>(original);
                for (std::size_t index = 0; index < count; ++index) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto row = bytes.subspan(index * stride, stride);
                    auto row_fields = iw_fastfile::source_words(row, row_layout);
                    if (slot == layout.at("notifications")) {
                        const auto script_index = data_word(row.subspan(notify.at("script_string_index"), 4));
                        if (script_index < reader.memory.scriptstrings.size() &&
                            reader.memory.scriptstrings[static_cast<std::size_t>(script_index)]) {
                            std::ranges::find(row_fields, "script_string_index", &asset::DataField::name)->data.value =
                                asset::DataSymbol{
                                    script_index, *reader.memory.scriptstrings[static_cast<std::size_t>(script_index)]};
                        }
                        auto &parameters = std::ranges::find(row_fields, "parameters", &asset::DataField::name)->data;
                        const auto parameter_count =
                            static_cast<std::size_t>(data_word(row.subspan(notify.count_at("parameters"), 4)));
                        if (!iw_fastfile::source_array(reader,
                                *rows + index * stride,
                                notify.at("parameters"),
                                parameter_count,
                                parameter_layout.size,
                                parameters,
                                failure,
                                stop,
                                [&](std::size_t, auto raw, DataValue &value, diagnostics::Failure &) {
                            auto words = iw_fastfile::source_words(raw, parameter_layout.words);
                            const auto name = data_word(raw.subspan(parameter_layout.at("value"), 4));
                            if (data_word(raw.subspan(parameter_layout.at("tag"), 4)) == layouts.script_parameter_tag &&
                                name < reader.memory.scriptstrings.size() && reader.memory.scriptstrings[name]) {
                                std::ranges::find(words, "value", &asset::DataField::name)->data.value =
                                    asset::DataSymbol{name, *reader.memory.scriptstrings[name]};
                            }
                            value.value = std::move(words);
                            return true;
                        })) {
                            return false;
                        }
                    }
                    if (slot == layout.at("stream_records") && !external) {
                        const auto resident_slot = stream.at("resident_bytes");
                        const auto wire = row.subspan(resident_slot, 8);
                        auto &resident = std::ranges::find(row_fields, "resident_bytes", &asset::DataField::name)->data;
                        if (!data_word(wire)) {
                            resident.value = std::monostate{};
                        } else {
                            const auto size =
                                static_cast<std::size_t>(data_word(row.subspan(stream.count_at("resident_bytes"), 4)));
                            std::optional<std::size_t> data;
                            if (size) {
                                if (!reader.resolve(*rows + index * stride, resident_slot, size, data, failure)) {
                                    return false;
                                }
                                if (!data) {
                                    failure = {"input_missing", "FF24 resident XAnim stream has no bound source"};
                                    return false;
                                }
                            }
                            std::vector<std::uint8_t> payload(size);
                            if (data && !reader.original(*data, payload, failure)) {
                                return false;
                            }
                            resident.value = DataValue::Object{iw_fastfile::source_range("Bytes", 0, payload)};
                            resident.summary = asset::DataSymbol{data_word(wire), {}};
                            resident.navigation_field = 0;
                        }
                    }
                    result->columns[0].values.push_back({static_cast<std::uint64_t>(index)});
                    result->columns[1].values.push_back(
                        with_encoding({std::move(row_fields)}, index * stride, "XAnim record", row));
                    ++result->rows;
                }
                auto elements = with_encoding(
                    {std::shared_ptr<const asset::DataTable>(std::move(result))}, 0, "array bytes", original);
                value.value = DataValue::Object{{"Elements", std::move(elements)}};
                value.summary = asset::DataSymbol{token, {}};
                value.navigation_field = 0;
                return true;
            };
            constexpr SourceWord identifiers[] = {{"identifier", 0, 4, "u32 LE", true}};
            const auto &streams = external ? stream.projections.at("external") : stream.words;
            if (!table(layout.at("bone_identifiers"),
                    data_word(root.subspan(layout.count_at("bone_identifiers"), 2)),
                    4,
                    identifiers) ||
                !table(layout.at("notifications"), root[layout.count_at("notifications")], notify.size, notify.words) ||
                !table(layout.at("stream_records"), root[layout.count_at("stream_records")], stream.size, streams)) {
                return false;
            }
            if (!animation_children(reader, header, root, fields, failure, stop)) {
                return false;
            }
            output.value = std::move(fields);
            return true;
        }
    }

    /// @brief 读取独立表面集的线性结构和原始槽。外部几何只在渲染入口读取。
    static bool surface_set_fields(const DataAccess &reader,
        std::size_t header,
        native::ByteSpan original,
        asset::DataValue &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        using namespace iw_fastfile;
        const auto &layouts = reader.memory.model_layouts();
        const auto &root_layout = layouts.surface_set;
        const auto &surface_layout = layouts.surface;
        const auto &subdivision = layouts.subdivision;
        const auto slot = [](asset::DataValue::Object &fields, std::string_view name) -> asset::DataValue & {
            return std::ranges::find(fields, name, &asset::DataField::name)->data;
        };
        const auto descriptor = [&](std::size_t owner,
                                    std::size_t at,
                                    std::size_t size,
                                    std::span<const SourceWord> layout,
                                    asset::DataValue &field) {
            std::optional<std::size_t> target;
            if (!reader.resolve(owner, at, size, target, failure)) {
                return false;
            }
            if (target) {
                native::Bytes bytes(size);
                if (!reader.original(*target, bytes, failure)) {
                    return false;
                }
                field.value = source_words(bytes, layout);
            } else {
                field.value = std::monostate{};
            }
            return true;
        };
        auto fields = source_words(original, root_layout.words);
        if (!descriptor(header,
                root_layout.at("shared_buffer"),
                layouts.buffer.size,
                layouts.buffer.words,
                slot(fields, "shared_buffer"))) {
            return false;
        }
        const auto count = data_word(original.subspan(root_layout.count_at("surfaces"), 2));
        std::optional<std::size_t> target;
        if (!reader.resolve(header, root_layout.at("surfaces"), count * surface_layout.size, target, failure)) {
            return false;
        }
        asset::DataValue::Array surfaces;
        for (std::size_t i = 0; target && i < count; ++i) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto at = *target + i * surface_layout.size;
            native::Bytes wire(surface_layout.size);
            if (!reader.original(at, wire, failure)) {
                return false;
            }
            auto surface = NativeData{reader, at}.fields(wire, surface_layout.words);

            if (!descriptor(at,
                    surface_layout.at("shared_buffer"),
                    layouts.buffer.size,
                    layouts.buffer.words,
                    slot(surface, "shared_buffer")) ||
                !descriptor(at,
                    surface_layout.at("blend_shape"),
                    layouts.blend.size,
                    layouts.blend.words,
                    slot(surface, "blend_shape"))) {
                return false;
            }

            for (const auto &[name, elements] : {std::pair{std::string_view{"rigid_groups"}, &layouts.rigid},
                     std::pair{std::string_view{"subdivision"}, &subdivision},
                     std::pair{std::string_view{"rigid_bounds"}, &layouts.rigid_bounds}}) {
                const auto offset = surface_layout.at(name);
                const auto stride = elements->size;
                const auto length = wire[surface_layout.count_at(name)];
                std::optional<std::size_t> array;
                if (!reader.resolve(at, offset, static_cast<std::size_t>(stride) * length, array, failure)) {
                    return false;
                }
                auto &field = slot(surface, name);
                if (!array) {
                    field.value = std::monostate{};
                    continue;
                }
                asset::DataValue::Array records;
                for (std::size_t n = 0; n < length; ++n) {
                    native::Bytes bytes(stride);
                    if (!reader.original(*array + n * stride, bytes, failure)) {
                        return false;
                    }
                    if (name == "rigid_groups") {
                        records.push_back({source_words(bytes, layouts.rigid.words)});
                    } else if (name == "subdivision") {
                        auto values =
                            NativeData{reader, reader.at(*array, n * stride, stride)}.fields(bytes, subdivision.words);
                        const auto word = [&](std::size_t at) {
                            return data_word(native::ByteSpan(bytes).subspan(at, 4));
                        };
                        const SurfaceTopologyLayout topology{word(subdivision.at("base_vertex_count")),
                            word(subdivision.at("additional_vertex_count")),
                            word(subdivision.at("face_count")),
                            word(subdivision.at("quad_count")),
                            word(subdivision.count_at("edgePoints")),
                            word(subdivision.at("vertex_count")),
                            word(subdivision.at("fixed_vertex_record_count")),
                            word(subdivision.at("normal_count")),
                            {subdivision.at("facePoints"),
                                subdivision.at("edgePoints"),
                                subdivision.at("vertexPoints"),
                                subdivision.at("normals")},
                            {word(subdivision.count_at("facePoints")) & ~std::size_t{3},
                                std::size_t(static_cast<std::uint32_t>(word(subdivision.count_at("edgePoints"))) * 2u) *
                                    4,
                                word(subdivision.count_at("vertexPoints")) & ~std::size_t{3},
                                word(subdivision.count_at("normals")) & ~std::size_t{3}}};
                        if (!surface_topology(
                                reader, reader.at(*array, n * stride, stride), topology, values, failure, stop)) {
                            return false;
                        }
                        records.push_back({std::move(values)});
                    } else {
                        auto components = source_words(bytes, layouts.rigid_bounds.words);
                        for (const auto &component : layouts.rigid_bounds.words) {
                            if (component.format != "f16 LE" || component.width != 2) {
                                continue;
                            }
                            const auto raw = native::ByteSpan(bytes).subspan(component.offset, component.width);
                            const auto bits = static_cast<std::uint16_t>(data_word(raw));
                            const auto value = model::half_float(bits);
                            asset::DataValue number;
                            if (std::isfinite(value)) {
                                number.value = double(value);
                            } else {
                                number.value = asset::DataSymbol{bits,
                                    std::isnan(value) ? "NaN"
                                        : value < 0   ? "-Infinity"
                                                      : "Infinity"};
                            }
                            slot(components, component.name) =
                                with_encoding(std::move(number), component.offset, "binary16 LE", raw);
                        }
                        records.push_back({std::move(components)});
                    }
                }
                field.value = std::move(records);
            }
            surfaces.push_back({std::move(surface)});
        }
        if (target) {
            slot(fields, "surfaces").value = std::move(surfaces);
        } else if (count) {
            failure = {"invalid_content", "FF24 surface array is missing"};
            return false;
        } else {
            slot(fields, "surfaces").value = std::monostate{};
        }
        output.value = std::move(fields);
        return true;
    }

    namespace {
        /** @brief 使用模型原生子体声明投影已绑定的辅助记录及其源范围。 */
        bool project_model_children(const EventAccess &access,
            std::size_t header,
            native::ByteSpan original,
            asset::DataValue::Object &fields,
            diagnostics::Failure &failure,
            std::stop_token stop);
    }

    template<std::uint32_t kind>
    bool project_data_record(const LoadedSource &source,
        const asset::AssetRef &ref,
        const Occurrence &selected,
        asset::SourceRecord &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const catalog::IReferences *references,
        const native::physics_library::Library *reflection) {
        std::size_t header;
        if (!source.header(ref, header, failure)) {
            return false;
        }
        const DataAccess reader{source.records};
        native::ByteSpan bytes;
        if (!reader.bytes(header, 0, source.records.root_layout(kind).size, bytes, failure)) {
            return false;
        }
        auto data = std::make_shared<asset::DataValue>();
        asset::SourceRecord result;
        static_cast<asset::SourceReceipt &>(result) = source.receipt;
        result.asset = ref;
        result.record.logical_key = std::format("{:016x}", selected.key);
        result.record.native_key = result.record.logical_key;
        result.record.type_name = types[kind].name;
        result.record.pool_enum = kind;
        result.record.record_size = static_cast<std::uint32_t>(bytes.size());
        result.record.bytes.assign(bytes.begin(), bytes.end());
        if constexpr (kind == 71) {
            if (!string_table_data(reader, header, *data, result.data_partial, failure, stop)) {
                return false;
            }
        }
        // Offset and source bytes come from the effective FF/FP before reference fixups.
        std::vector<std::uint8_t> original(bytes.size());
        if (!source.records.original_header(header, original, failure)) {
            return false;
        }
        asset::DataValue::Object fields;
        if (kind == 3) {
            result.record.bytes = original;
            std::optional<ReferenceCandidates> candidates;
            if (references) {
                candidates.emplace(source, ref, *references, stop);
            }
            const EventAccess access{{source.records}, candidates ? &*candidates : nullptr, result};
            if (!physics_asset_fields(access, header, original, reflection, fields, failure, stop)) {
                return false;
            }
        } else if constexpr (kind == 0) {
            fields = iw_fastfile::NativeData{reader, header}.fields(
                original, source.records.physics_library_layout().root.words);
        } else if constexpr (kind == 9) {
            fields =
                iw_fastfile::NativeData{reader, header}.fields(original, source.records.model_layouts().model.words);
        } else if constexpr (kind == 71) {
            fields = iw_fastfile::NativeData{reader, header}.fields(
                original, source.records.string_table_layout().root.words);
        } else if constexpr (kind == 11) {
            fields =
                iw_fastfile::NativeData{reader, header}.fields(original, source.records.material_layout().root.words);
        } else if constexpr (kind == 12 || kind == 14) {
            const auto &layouts = source.records.shader_layouts();
            const auto &layout = kind == 12 ? layouts.compute : layouts.library;
            fields = iw_fastfile::NativeData{reader, header}.fields(original, layout.words);
        } else if constexpr (kind == 21) {
            fields = iw_fastfile::NativeData{reader, header}.fields(original, source.records.image_layout().root.words);
        } else if constexpr (kind == 193) {
            const auto &sound = source.records.sound_layout();
            const auto &layout = sound.root;
            const auto root = native::ByteSpan(original);
            const bool inline_resident = data_word(root.subspan(layout.at("resident_backing"), 8)) &&
                (data_word(root.subspan(layout.at("resident_flags"), 4)) & sound.backing_inline_mask);
            fields = iw_fastfile::NativeData{reader, header}.fields(
                original, inline_resident ? layout.projections.at("resident_inline") : layout.words);
        } else if constexpr (kind == 200) {
            fields = iw_fastfile::NativeData{reader, header}.fields(
                original, source.records.sound_table_layouts().material_sfx.words);
        } else {
            fields = iw_fastfile::NativeData{reader, header}.fields(original, key_layout);
        }
        if (kind == 11) {
            using namespace iw_fastfile;
            std::optional<ReferenceCandidates> candidates;
            if (references) {
                candidates.emplace(source, ref, *references, stop);
            }
            const EventAccess access{{source.records}, candidates ? &*candidates : nullptr, result};
            if (!material_data(access, header, original, fields, failure, stop)) {
                return false;
            }
            result.record.bytes = original;
        }
        if (kind == 12 || kind == 14) {
            if (!shader_data(reader, header, original, kind == 14, result.lease, fields, failure, stop)) {
                return false;
            }
            result.record.bytes = original;
        }
        if (kind == 9) {
            std::optional<ReferenceCandidates> candidates;
            if (references) {
                candidates.emplace(source, ref, *references, stop);
            }
            const EventAccess access{{source.records}, candidates ? &*candidates : nullptr, result};
            using Reader = iw_fastfile::NativeData<DataAccess, std::size_t>;
            const auto &model = source.records.model_layouts();
            const auto &collision = source.records.physics_asset_layouts().model_collision;
            auto layout = model.projection;
            layout.physics_slot = model.model.at("physics");
            layout.collision_dependencies = collision.record.at("dependencies");
            layout.collision = collision.record.words;
            layout.collision_dependency = collision.dependency.words;
            const auto bind = [&access, &layout](const Reader &row,
                                  std::size_t offset,
                                  auto wire,
                                  std::uint32_t kind,
                                  asset::DataValue &value,
                                  diagnostics::Failure &issue) {
                if (kind == layout.surface_kind || kind == layout.material_kind) {
                    return access.model_reference(
                        row.source.at(row.base, offset, 8), wire, value, issue, kind == layout.surface_kind);
                }
                const auto name = kind < types.size() ? std::string(types[kind].name) : std::string{};
                const auto token = data_word(wire);
                value.value = token ? asset::DataValue{asset::DataSymbol{token, name}}.value : asset::DataValue{}.value;
                value.state = token ? asset::DataFieldState::unbound_reference : asset::DataFieldState::empty_reference;
                return true;
            };
            if (!iw_fastfile::project_model_data(
                    Reader{reader, header}, original, layout, bind, result.lease, *data, failure, stop)) {
                return false;
            }
            fields = std::move(std::get<asset::DataValue::Object>(data->value));
            if (!project_model_children(access, header, original, fields, failure, stop)) {
                return false;
            }
            result.record.bytes = original;
        }
        if (kind == 9) {
            std::string name;
            bool present;
            if (!reader.string(header, source.records.model_layouts().model.at("name"), name, present, failure)) {
                return false;
            }
            const auto field = std::ranges::find(fields, "name", &asset::DataField::name);
            field->data.value = present ? asset::DataValue{std::move(name)}.value : asset::DataValue{}.value;
        }
        if (kind == 193) {
            result.record.bytes = original;
            native::ByteSpan preload;
            if (!sound_preload(source.records, header, original, preload, failure)) {
                return false;
            }
            if (!preload.empty()) {
                const auto slot = std::ranges::find(fields, "inline_preload", &asset::DataField::name);
                slot->data.value = asset::DataValue::Object{iw_fastfile::source_range("Preload bytes", 0, preload)};
            }
        }
        if (kind == 0) {
            result.record.bytes = original;
            if (!physics_library_data(reader, header, original, fields, result.data_partial, failure, stop)) {
                return false;
            }
            data->value = std::move(fields);
        } else if (kind == 1 || kind == 2) {
            result.record.bytes = original;
            std::optional<ReferenceCandidates> candidates;
            if (references) {
                candidates.emplace(source, ref, *references, stop);
            }
            const EventAccess access{{source.records}, candidates ? &*candidates : nullptr, result};
            const bool projected = iw_fastfile::physics_event_data(access,
                header,
                original,
                source.records.physics_event_layouts(),
                kind == 2,
                *data,
                result.data_partial,
                failure,
                stop);
            if (!projected) {
                return false;
            }
        } else if (kind == 4) {
            result.record.bytes = original;
            auto pipeline = iw_fastfile::physics_pipeline_fields(original, source.records.physics_fx_layouts());
            result.data_partial = iw_fastfile::pipeline_has_raw_fields(pipeline);
            data->value = std::move(pipeline);
        } else if (kind == 5) {
            result.record.bytes = original;
            std::optional<ReferenceCandidates> candidates;
            if (references) {
                candidates.emplace(source, ref, *references, stop);
            }
            const EventAccess access{{source.records}, candidates ? &*candidates : nullptr, result};
            if (!physics_shape_record(access, header, original, *data, failure, stop)) {
                return false;
            }
        } else if (kind == 6) {
            result.record.bytes = original;
            const auto &layout = source.records.physics_debug_layouts();
            if (!iw_fastfile::physics_debug_data(reader, header, original, layout, *data, failure, stop)) {
                return false;
            }
        } else if (kind == 7) {
            result.record.bytes = original;
            if (!xanim_record_fields(reader, header, original, *data, failure, stop)) {
                return false;
            }
            result.data_partial = true;
        } else if (kind == 8) {
            result.record.bytes = original;
            if (!surface_set_fields(reader, header, original, *data, failure, stop)) {
                return false;
            }
            result.data_partial = iw_fastfile::surface_has_raw_fields(*data);
        } else if (kind == 200) {
            result.record.bytes = original;
            constexpr std::size_t stride = 8;
            const auto &layout = source.records.sound_table_layouts().material_sfx;
            const auto &array = layout.fields.find("surface_sound_alias_keys")->second;
            const auto wire = native::ByteSpan(original).subspan(array.offset, array.width);
            const auto count = wire.size() / stride;
            const auto root_position = reader.position(header);
            auto table_position = root_position;
            if (table_position) {
                table_position->offset += array.offset;
            }
            asset::DataValue::Array aliases;
            aliases.reserve(count);
            for (std::size_t i = 0; i < count; ++i) {
                const auto offset = i * stride;
                const auto raw = wire.subspan(offset, stride);
                auto key = iw_fastfile::with_encoding(symbol(data_word(raw)), offset, "u64 LE", raw);
                auto position = table_position;
                if (position) {
                    position->offset += offset;
                }
                aliases.push_back(iw_fastfile::located(std::move(key), position));
            }
            auto table =
                iw_fastfile::with_encoding({std::move(aliases)}, array.offset, std::format("u64 LE[{}]", count), wire);
            table.read_rule = std::make_shared<const asset::DataReadRule>(asset::DataReadRule{
                .count = count, .stride = stride, .offset_base = "Fixed inline table", .target = table_position});
            iw_fastfile::native_slot(fields, array.offset) = std::move(table);
            iw_fastfile::locate_fields(fields, root_position);
            data->value = std::move(fields);
        } else if (kind == 71) {
            result.configuration_field = fields.size();
            fields.push_back({"Rows", std::move(*data)});
            data->value = std::move(fields);
        } else {
            data->value = std::move(fields);
            result.data_partial = true;
        }
        result.data = std::move(data);
        output = std::move(result);
        return true;
    }

    namespace {
        /// @brief kind 29 的独立固定根。0592fef0 路径在同一 singleton 中按24B步长取行。
        asset::DataValue::Object sound_surface_info(
            const EventAccess &access, std::size_t root, native::ByteSpan wire) {
            using namespace iw_fastfile;
            const auto &layout = access.memory.sound_table_layouts();
            const auto &array = layout.surface_info.fields.find("records")->second;
            const auto &row = layout.surface_row;
            const auto bytes = wire.subspan(array.offset, array.width);
            asset::DataValue::Array rows;
            rows.reserve(bytes.size() / row.size);
            for (std::size_t offset = 0; offset < bytes.size(); offset += row.size) {
                auto members = source_words(bytes.subspan(offset, row.size), row.words);
                locate_fields(members, access.position(root + array.offset + offset));
                rows.push_back({std::move(members)});
            }
            auto value = with_encoding({std::move(rows)}, array.offset, array.encoding, bytes);
            const auto position = access.position(root + array.offset);
            value.read_rule =
                std::make_shared<const asset::DataReadRule>(asset::DataReadRule{.count = bytes.size() / row.size,
                    .stride = row.size,
                    .offset_base = std::format("Inline at root +0x{:x}", array.offset),
                    .target = position});
            auto result = source_words(wire, layout.surface_info.words);
            native_slot(result, array.offset) = std::move(value);
            locate_fields(result, access.position(root));
            return result;
        }

        /// @brief 从根对象的真实内联数组生成本地行，子成员偏移相对单行。
        asset::DataValue inline_rows(native::ByteSpan root,
            std::size_t offset,
            std::size_t width,
            std::size_t stride,
            std::span<const SourceWord> layout,
            std::optional<asset::DataPosition> position,
            std::string format,
            std::string condition = {}) {
            using namespace iw_fastfile;
            const auto bytes = root.subspan(offset, width);
            if (position) {
                position->offset += offset;
            }
            asset::DataValue::Array values;
            values.reserve(width / stride);
            for (std::size_t at = 0; at < width; at += stride) {
                auto row = source_words(bytes.subspan(at, stride), layout);
                auto row_position = position;
                if (row_position) {
                    row_position->offset += at;
                }
                locate_fields(row, row_position);
                values.push_back({std::move(row)});
            }
            auto value = with_encoding({std::move(values)}, offset, std::move(format), bytes);
            value.read_rule = std::make_shared<const asset::DataReadRule>(asset::DataReadRule{.count = width / stride,
                .stride = stride,
                .condition = std::move(condition),
                .offset_base = "Inline in the root",
                .target = position});
            return located(std::move(value), position);
        }

        /// @brief FF24 声道映射根据根的实际存储标志选择几何输入或固定声道系数。
        asset::DataValue::Object speaker_map_fields(const native::SoundTableLayouts &layouts,
            native::ByteSpan wire,
            std::optional<asset::DataPosition> position) {
            using namespace iw_fastfile;
            const auto &root = layouts.speaker_map;
            const auto gate = root.at("fixed_coefficients_gate");
            if (!wire[gate]) {
                const auto &input = root.fields.find("geometric_inputs")->second;
                auto fields = source_words(wire, root.words);
                native_slot(fields, input.offset) = inline_rows(wire,
                    input.offset,
                    input.width,
                    layouts.speaker_vector.size,
                    layouts.speaker_vector.words,
                    position,
                    input.encoding,
                    std::format(
                        "+0x{:02x} is zero; one single-input record followed by two paired-input records", gate));
                locate_fields(fields, position);
                return fields;
            }
            auto fields = source_words(wire, root.projections.at("fixed_coefficients"));
            const auto &scalar = layouts.speaker_coefficient;
            const auto &gain = scalar.fields.find("gain")->second;
            for (const auto &matrix : layouts.matrices) {
                const auto &array = root.fields.find(matrix.field)->second;
                std::vector<std::string> names;
                std::vector<SourceWord> coefficients;
                names.reserve(matrix.outputs);
                coefficients.reserve(matrix.outputs);
                for (std::size_t lane = 0; lane < matrix.outputs; ++lane) {
                    names.push_back(std::format("output_{}", lane));
                    coefficients.push_back({names.back(), lane * scalar.size + gain.offset, gain.width, gain.encoding});
                }
                native_slot(fields, array.offset) = inline_rows(wire,
                    array.offset,
                    array.width,
                    matrix.outputs * scalar.size,
                    coefficients,
                    position,
                    array.encoding,
                    std::format("+0x{:02x} is nonzero", gate));
            }
            locate_fields(fields, position);
            return fields;
        }

        /// @brief FF24 固定对象的已证编码，跳过提交源本身没有布局依据的字节。
        std::optional<asset::DataValue::Object> fixed_root_members(std::uint32_t kind,
            const native::SoundTableLayouts &sound,
            native::ByteSpan wire,
            std::optional<asset::DataPosition> position) {
            using namespace iw_fastfile;
            constexpr SourceWord rumble_fields[] = {
                key_layout[0], {"points", 8, 128, "8 B record[16]"}, {"point_count", 136, 2, "u16 LE"}};
            constexpr SourceWord point[] = {{"abscissa", 0, 4, "f32 LE"}, {"ordinate", 4, 4, "f32 LE"}};
            constexpr SourceWord controls[] = {
                key_layout[0], {"control_gate", 8, 1, "u8"}, {"controls", 12, 176, "44 B record[4]"}};
            constexpr SourceWord control[] = {{"enabled", 0, 1, "u8"},
                {"context_interval_gate", 1, 1, "u8"},
                {"context_channel", 2, 1, "u8"},
                {"context_min", 4, 4, "f32 LE"},
                {"context_max", 8, 4, "f32 LE"},
                {"context_value_mode", 12, 1, "u8"},
                {"clock_mode", 13, 1, "u8"},
                {"shape_mode", 14, 1, "u8"},
                {"shape_parameter", 16, 4, "f32 LE"},
                {"range_start", 20, 4, "f32 LE"},
                {"range_end", 24, 4, "f32 LE"},
                {"period", 28, 4, "i32 LE"},
                {"segmented_mode", 32, 1, "u8"},
                {"segment_count", 36, 4, "i32 LE"},
                {"fold_previous", 40, 1, "u8"},
                {"invert_fold_value", 41, 1, "u8"},
                {"fold_operator", 42, 1, "u8"}};
            constexpr SourceWord nameplate[] = {key_layout[0],
                {"control_groups", 8, 168, "56 B record[3]"},
                {"cutoff", 176, 4, "f32 LE"},
                {"bound_input", 180, 4, "f32 LE"},
                {"override0", 204, 4, "f32 LE"},
                {"override2", 208, 4, "f32 LE"},
                {"override1", 212, 4, "f32 LE"}};
            constexpr SourceWord group[] = {{"threshold_output5", 0, 4, "f32 LE"},
                {"threshold_output3", 4, 4, "f32 LE"},
                {"threshold_output4", 8, 4, "f32 LE"},
                {"threshold_output1", 12, 4, "f32 LE"},
                {"threshold_output0", 16, 4, "f32 LE"},
                {"threshold_output2", 20, 4, "f32 LE"},
                {"tuple_output1", 32, 4, "f32 LE"},
                {"tuple_output0", 36, 4, "f32 LE"},
                {"tuple_output3", 40, 4, "f32 LE"},
                {"tuple_output2", 44, 4, "f32 LE"},
                {"threshold_output6", 48, 4, "f32 LE"},
                {"tuple_output4", 52, 4, "f32 LE"}};
            asset::DataValue::Object fields;
            switch (kind) {
            case 91:
                fields = source_words(wire, rumble_fields);
                native_slot(fields, 8) = inline_rows(
                    wire, 8, 128, 8, point, position, "8 B record[16]", "The u16 at +0x88 selects the active prefix");
                break;
            case 188:
                fields = source_words(wire, sound.sound_event.words);
                break;
            case 196:
                fields = source_words(wire, controls);
                native_slot(fields, 12) = inline_rows(wire, 12, 176, 44, control, position, "44 B record[4]");
                break;
            case 197:
                fields = source_words(wire, nameplate);
                native_slot(fields, 8) = inline_rows(wire, 8, 168, 56, group, position, "56 B record[3]");
                break;
            case 217:
                return speaker_map_fields(sound, wire, position);
            case 245:
                fields = source_words(wire, sound.master_preset.words);
                break;
            default:
                return {};
            }
            locate_fields(fields, position);
            return fields;
        }

        /// @brief 按已经完成的 FF24 读取单元投影真实字段和绑定；定位完成的未知范围保留原字节。
        struct ObservedRecord {
            using Field = iw_fastfile::ObservedField;
            using Kind = Field::Kind;
            using Reader = iw_fastfile::NativeData<EventAccess, std::size_t>;
            const EventAccess &access;
            std::stop_token stop;
            std::uint32_t kind;
            std::vector<std::size_t> parents;
            std::optional<std::uint64_t> root_selection;

            bool members(std::size_t base,
                native::ByteSpan wire,
                asset::DataValue &output,
                diagnostics::Failure &failure,
                std::optional<std::size_t> key_offset = {},
                std::span<const iw_fastfile::SourceWord> declaration = {},
                const native::serialization::StructuredRecord *record = nullptr,
                std::optional<asset::DataPosition> origin = {},
                std::optional<std::size_t> link_offset = {}) {
                using namespace iw_fastfile;
                using asset::DataFieldState;
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (!origin) {
                    origin = access.position(base);
                }
                if (parents.empty() && record && record->root_selector) {
                    root_selection =
                        data_word(wire.subspan(record->root_selector->offset, record->root_selector->width));
                }
                const auto nested_origin = [&](std::size_t offset) {
                    auto result = origin;
                    if (result) {
                        result->offset += offset;
                    }
                    return result;
                };
                const auto &layouts = access.memory.observed_layouts;
                if (declaration.empty()) {
                    const auto captured = layouts.find({base, wire.size()});
                    if (captured != layouts.end()) {
                        declaration = captured->second->words;
                    }
                }
                native::ByteSpan node_variant;
                if (parents.empty() && kind == 225 && wire.size() == 128) {
                    // 原生 reader 以 +0x08 的选择字解释从 +0x18 开始的内嵌存储。
                    node_variant = wire.subspan(24);
                    wire = wire.first(24);
                }
                std::map<std::size_t, Field> observed;
                const auto &source = access.memory.observed_fields;
                for (auto at = source.lower_bound(base); at != source.end() && at->first - base < wire.size(); ++at) {
                    observed.emplace(at->first - base, at->second);
                }
                if (key_offset) {
                    observed.insert_or_assign(*key_offset, Field{.kind = Kind::unsigned_integer, .width = 8});
                }
                if (!node_variant.empty()) {
                    observed.insert_or_assign(
                        8, Field{.kind = Kind::unsigned_integer, .width = 4, .name = "variant_selector"});
                }
                if (parents.empty() && kind == 218) {
                    // 两个原始 u64 处于独立键域。实际 type 39 槽继续由原读取规则投影。
                    observed.insert_or_assign(
                        8, Field{.kind = Kind::unsigned_integer, .width = 8, .name = "lookup_key"});
                    observed.insert_or_assign(
                        16, Field{.kind = Kind::unsigned_integer, .width = 8, .name = "source_sound_asset_key"});
                    for (const auto offset : {36, 40, 44, 48, 56, 60, 64, 68, 72}) {
                        observed.insert_or_assign(offset, Field{.kind = Kind::floating_point, .width = 4});
                    }
                    for (std::size_t offset = 80; offset < 184; offset += 4) {
                        observed.insert_or_assign(offset, Field{.kind = Kind::floating_point, .width = 4});
                    }
                    for (std::size_t offset = 184; offset < 192; ++offset) {
                        observed.insert_or_assign(offset, Field{.kind = Kind::unsigned_integer, .width = 1});
                    }
                }
                asset::DataValue::Object result;
                parents.push_back(base);
                std::size_t end = 0;
                for (const auto &[offset, field] : observed) {
                    if (offset < end || offset >= wire.size() || field.width > wire.size() - offset) {
                        continue;
                    }
                    if (record && !declaration.empty()) {
                        const auto declared = std::ranges::lower_bound(declaration, offset, {}, &SourceWord::offset);
                        // 内嵌子体在下方由自己的布局投影，父级只补充直接槽的实际绑定。
                        if (declared == declaration.end() || declared->offset != offset ||
                            declared->width != field.width || declared->alignment_padding ||
                            declared->format == "embedded record" ||
                            (field.kind == Kind::unsigned_integer && key_offset != offset) ||
                            field.kind == Kind::floating_point) {
                            continue;
                        }
                    } else if (offset > end) {
                        result.push_back(source_range("Bytes", end, wire.subspan(end, offset - end)));
                    }
                    const auto raw = wire.subspan(offset, field.width);
                    const auto number = data_word(raw);
                    asset::DataValue value;
                    if (key_offset == offset) {
                        value = with_encoding({asset::DataSymbol{number, {}}}, offset, "u64 LE", raw);
                    } else if (field.kind == Kind::floating_point) {
                        value = with_encoding(
                            {double(std::bit_cast<float>(static_cast<std::uint32_t>(number)))}, offset, "f32 LE", raw);
                        if (field.name.empty()) {
                            value.state = DataFieldState::unknown_use;
                        }
                    } else if (field.kind == Kind::unsigned_integer) {
                        value = with_encoding({number}, offset, std::format("u{} LE", field.width * 8), raw);
                        if (field.name.empty()) {
                            value.state = DataFieldState::unknown_use;
                        }
                    } else {
                        value = with_encoding({asset::DataSymbol{number, {}}},
                            offset,
                            field.kind == Kind::cstring ? "CString token" : "FastFile token",
                            raw);
                        diagnostics::Failure issue;
                        if (link_offset == offset && field.kind == Kind::array) {
                            value.state = number ? DataFieldState::decoded : DataFieldState::empty_reference;
                        } else if (!reference(Reader{access, base}, wire, raw, field, value, issue, record)) {
                            if (issue.kind == diagnostics::FailureKind::cancelled) {
                                parents.pop_back();
                                failure = std::move(issue);
                                return false;
                            }
                            value.state = DataFieldState::read_failed;
                            value.diagnostic = asset::DataDiagnostic{issue.code, issue.message};
                        }
                    }
                    auto label = key_offset == offset ? "registered_asset_key"
                        : field.name.empty()          ? std::format("field_{:02x}", offset)
                                                      : std::string(field.name);
                    result.push_back({std::move(label), std::move(value)});
                    end = offset + field.width;
                }
                if ((!record || declaration.empty()) && end < wire.size()) {
                    result.push_back(source_range("Bytes", end, wire.subspan(end)));
                }
                if (!node_variant.empty()) {
                    const auto selector = data_word(wire.subspan(8, 4));
                    asset::DataValue variant;
                    if (!members(base + wire.size(),
                            node_variant,
                            variant,
                            failure,
                            {},
                            {},
                            nullptr,
                            nested_origin(wire.size()))) {
                        parents.pop_back();
                        return false;
                    }
                    variant = with_encoding(std::move(variant), wire.size(), "inline variant storage", node_variant);
                    variant.read_rule = std::make_shared<const asset::DataReadRule>(
                        asset::DataReadRule{.condition = "u32(+0x08) selects the inline layout",
                            .branch = selector && selector <= 50 ? std::format("Inline variant {}", selector)
                                                                 : "No selected payload"});
                    result.push_back({"variant_storage", std::move(variant), {}, asset::DataFieldRole::member});
                }
                if (!declaration.empty()) {
                    auto declared = source_words(wire, declaration);
                    for (auto &field : declared) {
                        const auto offset = field.data.encoding->offset;
                        if (field.native_role() != asset::DataFieldRole::member || !offset) {
                            continue;
                        }
                        const auto *step = record ? record->child(field.name) : nullptr;
                        if (step && step->action == native::serialization::StructuredAction::script_string) {
                            const auto index = data_word(wire.subspan(*offset, field.data.encoding->size()));
                            const auto &strings = access.memory.scriptstrings;
                            if (index < strings.size() && strings[static_cast<std::size_t>(index)]) {
                                field.data.value = asset::DataSymbol{index, *strings[static_cast<std::size_t>(index)]};
                            }
                            continue;
                        }
                        if (step && step->action == native::serialization::StructuredAction::inline_array) {
                            asset::DataValue::Array rows;
                            const auto count = *step->fixed_count;
                            rows.reserve(count);
                            for (std::size_t index = 0; index < count; ++index) {
                                const auto at = *offset + index * step->stride;
                                asset::DataValue value;
                                const auto raw = wire.subspan(at, step->stride);
                                if (!members(base + at,
                                        raw,
                                        value,
                                        failure,
                                        {},
                                        step->element->layout.words,
                                        step->element,
                                        nested_origin(at))) {
                                    parents.pop_back();
                                    return false;
                                }
                                rows.push_back(
                                    with_encoding(std::move(value), index * step->stride, "inline structure", raw));
                            }
                            const auto raw = wire.subspan(*offset, field.data.encoding->size());
                            field.data = with_encoding({std::move(rows)}, *offset, "inline array", raw);
                            field.data.read_rule = std::make_shared<const asset::DataReadRule>(
                                asset::DataReadRule{.count = count, .stride = step->stride});
                            continue;
                        }
                        if (step && step->action == native::serialization::StructuredAction::variant) {
                            const auto selector = data_word(wire.subspan(step->selector_offset, step->selector_width));
                            if (const auto *branch = step->alternative(selector)) {
                                const auto raw = wire.subspan(*offset, field.data.encoding->size());
                                asset::DataValue value;
                                if (!members(base + *offset,
                                        raw,
                                        value,
                                        failure,
                                        {},
                                        branch->layout.words,
                                        branch,
                                        nested_origin(*offset))) {
                                    parents.pop_back();
                                    return false;
                                }
                                field.data = with_encoding(std::move(value), *offset, "inline variant", raw);
                            }
                            continue;
                        }
                        if (field.data.encoding->format == "embedded record") {
                            const auto *embedded =
                                step && step->action == native::serialization::StructuredAction::embedded
                                ? step->element
                                : nullptr;
                            const auto nested = layouts.find({base + *offset, field.data.encoding->size()});
                            if (nested != layouts.end()) {
                                const auto raw = wire.subspan(*offset, nested->second->size);
                                asset::DataValue value;
                                if (!members(base + *offset,
                                        raw,
                                        value,
                                        failure,
                                        {},
                                        embedded ? std::span<const iw_fastfile::SourceWord>{embedded->layout.words}
                                                 : std::span<const iw_fastfile::SourceWord>{},
                                        embedded,
                                        nested_origin(*offset))) {
                                    parents.pop_back();
                                    return false;
                                }
                                field.data = with_encoding(std::move(value), *offset, "inline structure", raw);
                            }
                            continue;
                        }
                        const auto native = observed.find(*offset);
                        if (native == observed.end() || native->second.width != field.data.encoding->size() ||
                            (native->second.kind == Kind::unsigned_integer && key_offset != offset) ||
                            native->second.kind == Kind::floating_point) {
                            continue;
                        }
                        const auto actual = std::ranges::find_if(result, [&](const auto &item) {
                            return item.data.encoding && item.data.encoding->offset == offset;
                        });
                        if (actual != result.end()) {
                            field.data = std::move(actual->data);
                        }
                    }
                    result = std::move(declared);
                }
                parents.pop_back();
                locate_fields(result, origin);
                output.value = std::move(result);
                return true;
            }

            bool reference(const Reader &reader,
                native::ByteSpan parent,
                native::ByteSpan raw,
                const Field &field,
                asset::DataValue &slot,
                diagnostics::Failure &failure,
                const native::serialization::StructuredRecord *record) {
                using namespace iw_fastfile;
                using asset::DataFieldState;
                const auto offset = *slot.encoding->offset;
                asset::DataReadRule rule{.count_offset = field.count_offset,
                    .count_width = field.count_width,
                    .count = field.count,
                    .stride = field.stride,
                    .alignment = field.alignment,
                    .condition = std::string(field.count_expression),
                    .branch = std::string(field.branch)};
                const native::serialization::StructuredField *planned = nullptr;
                const native::serialization::StructuredField::PayloadBranch *payload_branch = nullptr;
                if (field.kind == Kind::array) {
                    if (record) {
                        const auto step =
                            std::ranges::find(record->fields, offset, &native::serialization::StructuredField::offset);
                        if (step != record->fields.end() &&
                            (step->action == native::serialization::StructuredAction::array ||
                                step->action == native::serialization::StructuredAction::indexed_array ||
                                step->action == native::serialization::StructuredAction::linked_records ||
                                step->action == native::serialization::StructuredAction::data_reference ||
                                step->action == native::serialization::StructuredAction::streamed_payload ||
                                step->action == native::serialization::StructuredAction::payload ||
                                step->action == native::serialization::StructuredAction::selected_payload ||
                                step->action == native::serialization::StructuredAction::notifications)) {
                            planned = &*step;
                            if (step->action == native::serialization::StructuredAction::selected_payload) {
                                if (step->selector_width) {
                                    payload_branch = step->payload_for(
                                        data_word(parent.subspan(step->selector_offset, step->selector_width)));
                                    rule.condition = step->nonzero_selector
                                        ? std::format("selector +0x{:x} != 0", step->selector_offset)
                                        : std::format("selector +0x{:x}", step->selector_offset);
                                } else if (root_selection) {
                                    payload_branch = step->payload_for(*root_selection);
                                }
                            }
                            if (planned->count_width) {
                                rule.count_offset = planned->count_offset;
                                rule.count_width = planned->count_width;
                            }
                            if (payload_branch) {
                                rule.alignment = payload_branch->alignment;
                            } else if (planned->action != native::serialization::StructuredAction::notifications &&
                                planned->action != native::serialization::StructuredAction::data_reference &&
                                planned->action != native::serialization::StructuredAction::streamed_payload) {
                                rule.alignment = planned->alignment;
                            }
                            if (!planned->count_expression.empty()) {
                                rule.condition = planned->count_expression;
                            }
                        }
                    }
                    rule.offset_base = "Local FastFile reference";
                    slot.read_rule = std::make_shared<const asset::DataReadRule>(rule);
                }
                if (!data_word(raw)) {
                    slot.state = DataFieldState::empty_reference;
                    slot.value = std::monostate{};
                    return true;
                }
                if (field.kind == Kind::asset) {
                    asset::DataValue target;
                    const auto resolved = kind == 10 && field.asset_kind == 9
                        ? access.mayhem_model_reference(reader.base + offset, raw, target, failure)
                        : access.native_asset_reference(
                              reader.base + offset, raw, field.asset_kind, "asset token", target, failure);
                    if (!resolved) {
                        return false;
                    }
                    slot = with_encoding(
                        std::move(target), offset, std::string(types[field.asset_kind].name) + " token", raw);
                    return true;
                }
                if (field.kind == Kind::cstring) {
                    std::string text;
                    bool present;
                    if (!access.string(reader.base, offset, text, present, failure)) {
                        return false;
                    }
                    if (present) {
                        slot.summary = asset::DataSymbol{data_word(raw), {}};
                        if (kind == 59 && parents.size() == 1) {
                            std::optional<std::size_t> target;
                            std::vector<std::uint8_t> bytes(text.size() + 1);
                            if (!access.resolve(reader.base, offset, bytes.size(), target, failure)) {
                                return false;
                            }
                            if (!target) {
                                failure = {"input_missing", "FF24 localized value has no original string range"};
                                return false;
                            }
                            if (!access.original(*target, bytes, failure)) {
                                return false;
                            }
                            const auto position = access.position(*target);
                            auto encoded =
                                with_encoding({asset::DataRawRange{bytes.size()}}, 0, "NUL-terminated bytes", bytes);
                            asset::DataValue::Object views{
                                {"Encoded string", std::move(encoded), {}, asset::DataFieldRole::byte_range}};
                            locate_fields(views, position);
                            std::string decoded;
                            diagnostics::Failure issue;
                            if (native::decode_scriptstring(
                                    native::ByteSpan(bytes).first(text.size()), decoded, issue)) {
                                views.push_back({"Decoded text", {std::move(decoded)}, {}, asset::DataFieldRole::view});
                            } else {
                                slot.state = DataFieldState::read_failed;
                                slot.diagnostic = asset::DataDiagnostic{issue.code, issue.message};
                            }
                            slot.value = std::move(views);
                            slot.read_rule =
                                std::make_shared<const asset::DataReadRule>(asset::DataReadRule{.count = bytes.size(),
                                    .stride = 1,
                                    .condition = "Read through the terminating NUL",
                                    .offset_base = "Local FastFile reference",
                                    .target = position});
                        } else {
                            slot.value = std::move(text);
                        }
                    }
                    return true;
                }
                if (!field.stride || field.count > SIZE_MAX / field.stride) {
                    slot.state = DataFieldState::boundary_stop;
                    return true;
                }
                std::optional<std::size_t> target;
                const auto size = field.count * field.stride;
                if (!reader.target(slot, size, target, failure)) {
                    return false;
                }
                if (!target) {
                    return true;
                }
                if (planned && planned->action == native::serialization::StructuredAction::linked_records) {
                    asset::DataValue::Array rows;
                    std::set<std::size_t> visited;
                    const auto first = access.position(*target);
                    std::vector<std::uint8_t> bytes(planned->stride);
                    while (target) {
                        if (stop.stop_requested()) {
                            failure = diagnostics::cancellation_failure();
                            return false;
                        }
                        if (!visited.insert(*target).second) {
                            failure = {"invalid_content", "FF24 original definition chain contains a cycle"};
                            return false;
                        }
                        const auto position = access.position(*target);
                        asset::DataValue row;
                        if (!access.original(*target, bytes, failure) ||
                            !members(*target,
                                bytes,
                                row,
                                failure,
                                {},
                                planned->element->layout.words,
                                planned->element,
                                position,
                                planned->next_offset)) {
                            return false;
                        }
                        rows.push_back(located(with_encoding(std::move(row), 0, "linked record", bytes), position));
                        if (!access.resolve(*target, planned->next_offset, planned->stride, target, failure)) {
                            return false;
                        }
                    }
                    rule.count = rows.size();
                    rule.stride = planned->stride;
                    rule.target = first;
                    slot.read_rule = std::make_shared<const asset::DataReadRule>(std::move(rule));
                    slot.summary = asset::DataSymbol{data_word(raw), {}};
                    slot.value = std::move(rows);
                    return true;
                }
                if (kind == 10 && planned &&
                    planned->action == native::serialization::StructuredAction::notifications) {
                    return reader.array(slot,
                        field.count,
                        field.stride,
                        stop,
                        failure,
                        [&](const Reader &row, native::ByteSpan wire, asset::DataValue &value, auto &issue) {
                        return access.mayhem_notification(row, wire, value, issue, stop);
                    },
                        rule);
                }
                const auto position = access.position(*target);
                if (position && position->stream == 11) {
                    slot.state = DataFieldState::initialization;
                    rule.target = position;
                    rule.stream = position->stream;
                    rule.branch = "Stream 11 initialization";
                    slot.read_rule = std::make_shared<const asset::DataReadRule>(std::move(rule));
                    return true;
                }
                std::span<const SourceWord> row_layout;
                std::span<const SourceWord> row_declaration;
                const native::serialization::StructuredRecord *row_record = nullptr;
                auto display_count = field.count;
                auto display_stride = field.stride;
                if (planned && planned->element &&
                    (planned->stride == field.stride ||
                        (planned->count_width == 8 && field.stride == 1 && size % planned->stride == 0))) {
                    const auto selector = planned->selector_width
                        ? data_word(parent.subspan(planned->selector_offset, planned->selector_width))
                        : 0;
                    row_record = planned->array_element(selector);
                    row_declaration = row_record->layout.words;
                    display_count = size / planned->stride;
                    display_stride = planned->stride;
                    rule.count = display_count;
                    rule.stride = display_stride;
                }
                if (payload_branch && field.count == 1 && field.stride == payload_branch->element->layout.size) {
                    row_record = payload_branch->element;
                    row_declaration = row_record->layout.words;
                }
                if (record && record->tree_children && offset == record->tree_children->slot &&
                    size % record->layout.size == 0) {
                    row_record = record;
                    row_declaration = row_record->layout.words;
                    display_stride = record->layout.size;
                    display_count = size / display_stride;
                    rule.count_offset = record->tree_children->count_offset;
                    rule.count_width = record->tree_children->count_width;
                }
                const auto &shaders = access.memory.shader_layouts();
                const auto shader_descriptor = kind == 20 && parents.size() == 3 &&
                    std::ranges::any_of(native::technique_stages, [&](const auto stage) {
                    return shaders.technique.at(stage) == offset;
                });
                if (kind == 20 && parents.size() == 1 && offset == shaders.techset.at("techniques")) {
                    row_declaration = shaders.technique_slot.words;
                } else if (kind == 20 && parents.size() == 2 && offset == shaders.technique_slot.at("record")) {
                    row_declaration = shaders.technique.words;
                } else if (kind == 20 && parents.size() == 3) {
                    for (std::size_t index = 0; index < shaders.technique_rows.size(); ++index) {
                        if (shaders.technique.at(native::technique_arrays[index]) == offset) {
                            row_layout = shaders.technique_rows[index].words;
                            break;
                        }
                    }
                }
                const auto &sound = access.memory.sound_table_layouts();
                if (const auto *global = sound.global(kind)) {
                    if (parents.size() == 1) {
                        const auto array = std::ranges::find_if(global->arrays, [&](const auto &child) {
                            return global->root.at(child.field) == offset && child.row->size == field.stride;
                        });
                        if (array != global->arrays.end()) {
                            if (array->read_names || array->target_kind) {
                                row_declaration = array->row->words;
                            } else {
                                row_layout = array->row->words;
                            }
                        }
                    } else if (std::ranges::any_of(global->arrays, &native::SoundTableLayouts::Array::read_names)) {
                        if (parents.size() == 2 && offset == sound.name_row.at("value_rows") &&
                            field.stride == sound.name_value.size) {
                            row_declaration = sound.name_value.words;
                        } else if (parents.size() == 3 && offset == sound.name_value.at("names") &&
                            field.stride == sound.name_pointer.size) {
                            row_declaration = sound.name_pointer.words;
                        }
                    }
                }
                if (!row_layout.empty()) {
                    return reader.array(slot,
                        field.count,
                        field.stride,
                        stop,
                        failure,
                        [&](const Reader &row, native::ByteSpan bytes, asset::DataValue &value, auto &) {
                        auto fields = source_words(bytes, row_layout);
                        locate_fields(fields, access.position(row.base));
                        value.value = std::move(fields);
                        return true;
                    },
                        rule);
                }
                const auto first = access.memory.observed_fields.lower_bound(*target);
                const auto &source = access.memory.observed_fields;
                const auto backed = first != source.end() && first->first - *target < size;
                const auto &layouts = access.memory.observed_layouts;
                const auto row_observation = layouts.lower_bound({*target, 0});
                const bool declared = row_observation != layouts.end() && row_observation->first.first - *target < size;
                if (row_record && row_record->fields.empty() && display_count && !backed) {
                    decltype(asset::DataEncoding::read_page) read;
                    diagnostics::Failure contiguous_failure;
                    if (access.open_original(*target, size, read, contiguous_failure)) {
                        const auto words = row_record->layout.words;
                        rule.count = display_count;
                        rule.stride = display_stride;
                        rule.target = position;
                        if (position) {
                            rule.stream = position->stream;
                        }
                        slot.read_rule = std::make_shared<const asset::DataReadRule>(std::move(rule));
                        // 只读回调同时持有原始正文与该来源的布局加载器。
                        slot.deferred_array = std::make_shared<const asset::DataValue::DeferredArray>(
                            asset::DataValue::DeferredArray{display_count,
                                [read = std::move(read),
                                    words,
                                    count = display_count,
                                    stride = display_stride,
                                    position,
                                    lease = access.record.lease](
                                    asset::DataValue &output, diagnostics::Failure &failure, std::stop_token cancel) {
                            if (!lease->verify(failure)) {
                                return false;
                            }
                            asset::DataValue::Array values;
                            values.reserve(count);
                            const auto page_rows = std::max<std::size_t>(1, (64 * 1024) / stride);
                            std::vector<std::uint8_t> raw(std::min(count, page_rows) * stride);
                            for (std::size_t first = 0; first < count;) {
                                if (cancel.stop_requested()) {
                                    failure = diagnostics::cancellation_failure();
                                    return false;
                                }
                                const auto rows = std::min(page_rows, count - first);
                                const auto page = std::span(raw).first(rows * stride);
                                if (!read(first * stride, page, failure)) {
                                    return false;
                                }
                                for (std::size_t i = 0; i < rows; ++i) {
                                    const auto offset = (first + i) * stride;
                                    auto origin = position;
                                    if (origin) {
                                        origin->offset += offset;
                                    }
                                    const auto row = page.subspan(i * stride, stride);
                                    auto fields = iw_fastfile::source_words(row, words);
                                    locate_fields(fields, origin);
                                    values.push_back(located(
                                        with_encoding({std::move(fields)}, offset, "native element", row), origin));
                                }
                                first += rows;
                            }
                            if (!lease->verify(failure)) {
                                return false;
                            }
                            output.value = std::move(values);
                            return true;
                        }});
                        return true;
                    }
                }
                if ((backed || declared || shader_descriptor || !row_declaration.empty()) &&
                    std::ranges::find(parents, *target) == parents.end()) {
                    const auto &text = access.memory.text_layouts();
                    if (parents.size() == 1 && kind == 75 && offset == text.netconststrings.at("strings")) {
                        row_declaration = text.string_row.words;
                    } else if (parents.size() == 1 && kind == 122 && offset == text.keyvaluepairs.at("pairs")) {
                        row_declaration = text.key_value_row.words;
                    }
                    return reader.array(slot,
                        display_count,
                        display_stride,
                        stop,
                        failure,
                        [&](const Reader &row, native::ByteSpan bytes, asset::DataValue &value, auto &issue) {
                        if (shader_descriptor) {
                            const auto flags = data_word(bytes.subspan(shaders.shader.at("bytecode_flags"), 4));
                            const auto stream = shaders.shader.projections.find("stream_key");
                            const auto &words =
                                (flags & shaders.resident_mask) || stream == shaders.shader.projections.end()
                                ? shaders.shader.words
                                : stream->second;
                            return members(row.base, bytes, value, issue, {}, words);
                        }
                        return members(row.base, bytes, value, issue, {}, row_declaration, row_record);
                    },
                        rule);
                }
                asset::DataEncoding encoding{0, "bytes", {}, position};
                if (size) {
                    decltype(encoding.read_page) raw_read;
                    if (!access.open_original(*target, size, raw_read, failure)) {
                        return false;
                    }
                    encoding.deferred_size = size;
                    encoding.read_page = [lease = access.record.lease, raw_read = std::move(raw_read)](
                                             std::size_t at, std::span<std::uint8_t> bytes, auto &issue) {
                        return lease->verify(issue) && raw_read(at, bytes, issue) && lease->verify(issue);
                    };
                }
                asset::DataValue bytes{
                    asset::DataRawRange{size}, std::make_shared<const asset::DataEncoding>(std::move(encoding))};
                bytes.state = DataFieldState::unknown_bytes;
                physics_target(slot, "Contents", std::move(bytes));
                rule.target = position;
                slot.read_rule = std::make_shared<const asset::DataReadRule>(std::move(rule));
                return true;
            }
        };

        bool project_model_children(const EventAccess &access,
            std::size_t header,
            native::ByteSpan original,
            asset::DataValue::Object &fields,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using Reader = iw_fastfile::NativeData<EventAccess, std::size_t>;
            const auto &model = access.memory.model_layouts().model;
            const Reader reader{access, header};
            ObservedRecord projection{access, stop, 9};
            constexpr std::pair<std::string_view, std::string_view> children[] = {{"packed_88", "ModelPackedData"},
                {"record_b0", "ModelAuxiliaryData"},
                {"image_records", "ModelImageRecord"},
                {"material_rows", "ModelMaterialRows"},
                {"record_e0", "ModelTerminalData"}};
            for (const auto &[name, type] : children) {
                const auto &slot_field = model.fields.find(name)->second;
                const auto &record = access.memory.configuration_record(type);
                asset::DataReadRule rule{.alignment = static_cast<std::size_t>(record.constants.at("alignment")),
                    .condition = record.constants.at("presence") ? "nonzero presence" : "bound FastFile reference",
                    .branch = record.name};
                std::size_t count = 1;
                if (name == "image_records") {
                    rule.count_offset = model.count_at(name);
                    rule.count_width = 2;
                    count = static_cast<std::size_t>(data_word(original.subspan(*rule.count_offset, rule.count_width)));
                }
                if (!reader.array(iw_fastfile::native_slot(fields, slot_field.offset),
                        count,
                        record.layout.size,
                        stop,
                        failure,
                        [&](const Reader &row, auto wire, auto &value, auto &issue) {
                    return projection.members(row.base, wire, value, issue, {}, record.layout.words, &record);
                },
                        rule)) {
                    return false;
                }
            }
            return true;
        }

        /** @brief 统计原始 World 表面所选的分区，保留空引用对应的使用量。 */
        bool world_partition_declarations(const DataAccess &access,
            std::size_t header,
            native::ByteSpan wire,
            asset::RecordData &record,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            // 原始 World 的 40 B 表面指向 128 B 绘制描述，描述 +16 选择 World 的分区槽。
            const auto &world_layout = access.memory.configuration_record("GraphicsMap");
            const auto &geometry = *world_layout.child("geometry");
            const auto &surface = *geometry.element->child("surfaces");
            const auto &draw = *geometry.element->child("draws");
            const auto &zones = *world_layout.child("zones");
            const auto &zone_slot = *zones.element->child("asset");
            const auto surface_count =
                data_word(wire.subspan(geometry.offset + surface.count_offset, surface.count_width));
            const auto draw_count = data_word(wire.subspan(geometry.offset + draw.count_offset, draw.count_width));
            const auto zone_count = data_word(wire.subspan(world_layout.layout.at("zone_count"), 4));
            if (zone_count > *zones.fixed_count) {
                failure = {"invalid_content", "FF24 World zone count exceeds the native slot array"};
                return false;
            }
            if (!surface_count) {
                return true;
            }
            const auto surface_bytes = std::size_t(surface_count) * surface.stride;
            const auto draw_bytes = std::size_t(draw_count) * draw.stride;
            std::optional<std::size_t> surfaces, draws;
            if (!access.resolve(header, geometry.offset + surface.offset, surface_bytes, surfaces, failure) ||
                !access.resolve(header, geometry.offset + draw.offset, draw_bytes, draws, failure)) {
                return false;
            }
            if (!surfaces || !draws) {
                failure = {"missing_dependency", "FF24 World surface or draw table is unbound"};
                return false;
            }
            native::ByteSpan surface_rows, draw_rows;
            if (!access.bytes(*surfaces, 0, surface_bytes, surface_rows, failure) ||
                !access.bytes(*draws, 0, draw_bytes, draw_rows, failure)) {
                return false;
            }
            std::vector<std::uint32_t> uses(zone_count);
            for (std::size_t n = 0; n < surface_count; ++n) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto index =
                    data_word(surface_rows.subspan(n * surface.stride + surface.element->layout.at("draw_index"), 4));
                if (index >= draw_count) {
                    failure = {"invalid_content", "FF24 World surface selects an invalid draw index"};
                    return false;
                }
                const auto zone = data_word(draw_rows.subspan(
                    static_cast<std::size_t>(index) * draw.stride + draw.element->layout.at("zone"), 4));
                if (zone >= zone_count) {
                    failure = {"invalid_content", "FF24 World draw selects an invalid zone index"};
                    return false;
                }
                ++uses[static_cast<std::size_t>(zone)];
            }
            for (std::uint32_t zone = 0; zone < zone_count; ++zone) {
                if (uses[zone]) {
                    record.fields.push_back(
                        {static_cast<std::uint32_t>(zones.offset + zone * zones.stride + zone_slot.offset),
                            8,
                            "world_surface_partition",
                            std::format("index={}, surfaces={}", zone, uses[zone])});
                }
            }
            return true;
        }

        /** @brief 报告原 WaterSystem 绑定与瓦片覆盖选择器，供地图来源核对。 */
        bool world_water_declarations(const DataAccess &access,
            std::size_t header,
            native::ByteSpan wire,
            asset::RecordData &record,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &world_layout = access.memory.configuration_record("GraphicsMap");
            const auto &water_slot = *world_layout.child("water_system");
            const auto slot = static_cast<std::uint32_t>(water_slot.offset);
            const auto &system = *access.memory.root_layout(water_slot.kind).structured;
            const auto &grid = *system.child("grid");
            const auto &tiles_field = *grid.element->child("grid_tile_records");
            const auto &tile = *tiles_field.element;
            const auto count_at = grid.offset + tiles_field.count_offset;
            const auto selector_at = tile.layout.at("coverage_selector");
            const auto code_image_selector = tile.constants.at("code_image_selector");
            const auto unbound_texture_selector = tile.constants.at("unbound_texture_selector");
            const auto token = data_word(wire.subspan(slot, 8));
            std::optional<std::size_t> water;
            const bool resolved =
                access.memory.resolve_asset(header + slot, water_slot.kind, system.layout.size, water, failure);
            if (!resolved || !water) {
                record.fields.push_back({slot,
                    8,
                    "world_water_system",
                    std::format("token=0x{:016x}, {}", token, !resolved || token ? "unresolved" : "absent")});
                return resolved;
            }
            native::ByteSpan water_header;
            if (!access.bytes(*water, 0, system.layout.size, water_header, failure)) {
                return false;
            }
            record.fields.push_back({slot,
                8,
                "world_water_system",
                std::format("token=0x{:016x}, bound_key=0x{:016x}",
                    token,
                    data_word(water_header.subspan(system.layout.at("registered_asset_key"), 8)))});
            const auto count = data_word(water_header.subspan(count_at, tiles_field.count_width));
            record.fields.push_back({static_cast<std::uint32_t>(count_at),
                static_cast<std::uint32_t>(tiles_field.count_width),
                "world_water_tile_count",
                std::to_string(count)});
            if (!count) {
                return true;
            }
            std::optional<std::size_t> tiles;
            if (!access.resolve(*water, grid.offset + tiles_field.offset, count * tiles_field.stride, tiles, failure)) {
                return false;
            }
            if (!tiles) {
                failure = {"missing_dependency", "FF24 WaterSystem tile table is unbound"};
                return false;
            }
            native::ByteSpan rows;
            if (!access.bytes(*tiles, 0, count * tiles_field.stride, rows, failure)) {
                return false;
            }
            std::uint32_t white_count = 0, selector_4000_count = 0;
            for (std::size_t row = 0; row < count; ++row) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto selector = data_word(rows.subspan(row * tiles_field.stride + selector_at, 2));
                white_count += selector == code_image_selector;
                selector_4000_count += selector == unbound_texture_selector;
            }
            record.fields.push_back({static_cast<std::uint32_t>(selector_at),
                2,
                "world_water_code_white_coverage_tiles",
                std::to_string(white_count)});
            record.fields.push_back({static_cast<std::uint32_t>(selector_at),
                2,
                "world_water_4000_coverage_tiles",
                std::to_string(selector_4000_count)});
            return true;
        }

        /** @brief 核对普通 World 的原反射探针 SH 记录范围，保留原探针数量及物化字节数。 */
        bool world_reflection_probe_declarations(const DataAccess &access,
            std::size_t header,
            native::ByteSpan wire,
            asset::RecordData &record,
            diagnostics::Failure &failure) {
            const auto &block = *access.memory.configuration_record("GraphicsMap").child("reflection_probes");
            const auto &probe = *block.element->child("probes");
            const auto &table = *block.element->child("array_78");
            const auto count_slot = static_cast<std::uint32_t>(block.offset + probe.count_offset);
            const auto rows_slot = static_cast<std::uint32_t>(block.offset + table.offset);
            // 055070aa–05507104 将原探针计数乘四，按每行 36 B 提交原记录。
            const auto count = data_word(wire.subspan(count_slot, 4));
            const auto token = data_word(wire.subspan(rows_slot, 8));
            record.fields.push_back({count_slot, 4, "world_reflection_probe_count", std::to_string(count)});
            const auto expected_bytes = count * *table.count_terms[1].literal * table.stride;
            std::optional<std::size_t> offset;
            if (count && !access.resolve(header, rows_slot, expected_bytes, offset, failure)) {
                return false;
            }
            record.fields.push_back({rows_slot,
                8,
                "world_reflection_probe_sh_rows",
                std::format("token=0x{:016x}, bytes={}", token, offset ? expected_bytes : 0)});
            if (count && !offset) {
                failure = {"missing_dependency", "FF24 World reflection probe SH rows are unbound"};
                return false;
            }
            return true;
        }

        /** @brief 描述已核对原图类型的固定原生头，不读取纹理载荷。 */
        std::string world_image_header_description(const native::ImageCoordinates &layout, native::ByteSpan header) {
            return std::format(", key={:016x}, flags=0x{:08x}, width={}, height={}, layers={}, format={}, mips={}",
                data_word(header.subspan(layout.asset_key, 8)),
                data_word(header.subspan(layout.flags, 4)),
                data_word(header.subspan(layout.width, 2)),
                data_word(header.subspan(layout.height, 2)),
                data_word(header.subspan(layout.array_layers, 2)),
                header[layout.internal_format],
                header[layout.mip_count]);
        }

        /** @brief 报告原 Scene CB3 使用的天空间接光图像槽及原块图启用值。 */
        bool world_ct_sky_declarations(const DataAccess &access,
            std::size_t header,
            native::ByteSpan wire,
            asset::RecordData &record,
            diagnostics::Failure &failure) {
            constexpr std::uint32_t image_type = 21;
            const auto &environment = *access.memory.configuration_record("GraphicsMap").child("environment_images");
            const auto &layout = environment.element->layout;
            const auto &image_layout = access.memory.image_layout().coordinates;
            // 05721251–05721400 以 World 图像槽写入前向 space2 的 t13–t18。
            constexpr std::array images{std::pair{"image_0", "CTSkyLightDetailMask"},
                std::pair{"image_8", "CTSkyLightHeightMap"},
                std::pair{"image_10", "CTSkyLightSVDCoefficient"},
                std::pair{"image_18", "CTSkyLightSVDBasis"},
                std::pair{"image_188", "CTSkyLightBlockIndirection"},
                std::pair{"image_190", "CTSkyLightBlockAtlas"}};
            for (const auto &[field, name] : images) {
                const auto slot = static_cast<std::uint32_t>(environment.offset + layout.at(field));
                const auto token = data_word(wire.subspan(slot, 8));
                std::optional<std::size_t> image;
                diagnostics::Failure problem;
                if (token &&
                    !access.memory.resolve_asset(
                        header + slot, image_type, access.memory.root_layout(image_type).size, image, problem)) {
                    if (problem.code != "invalid_fastfile" && !asset::isolatable_content_error(problem.code)) {
                        failure = std::move(problem);
                        return false;
                    }
                    record.diagnostics.push_back({problem.code, problem.message});
                }
                auto value = std::format("source={}, token=0x{:016x}", name, token);
                if (image) {
                    native::ByteSpan fields;
                    if (!access.bytes(*image, 0, access.memory.root_layout(image_type).size, fields, failure)) {
                        return false;
                    }
                    value += world_image_header_description(image_layout, fields);
                    value += std::format(", depth={}", data_word(fields.subspan(image_layout.depth, 2)));
                } else {
                    value += token ? ", unresolved" : ", absent";
                }
                record.fields.push_back({slot, 8, "world_ct_sky_image_reference", std::move(value)});
            }
            const auto block_slot = static_cast<std::uint32_t>(environment.offset + layout.at("sky_block_enable"));
            const auto block_enable =
                std::bit_cast<float>(static_cast<std::uint32_t>(data_word(wire.subspan(block_slot, 4))));
            record.fields.push_back({block_slot,
                4,
                "world_ct_sky_block_enable",
                std::format("value={}, source_state={}", block_enable, block_enable > 0.f ? "enabled" : "disabled")});
            return true;
        }

        /** @brief 按 World 声明的原顺序读取反射探针块中的图像引用和可用图像头。 */
        bool world_reflection_probe_images(const DataAccess &access,
            std::size_t header,
            native::ByteSpan wire,
            std::size_t base,
            const native::serialization::StructuredField &images,
            asset::RecordData &record,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            constexpr std::uint32_t reference_size = 8;
            const auto &image_slot = *images.element->child("image");
            const auto image_type = image_slot.kind;
            const auto count_slot = base + images.count_offset;
            const auto table_slot = static_cast<std::uint32_t>(base + images.offset);
            const auto count = static_cast<std::uint32_t>(data_word(wire.subspan(count_slot, 4)));
            const auto token = data_word(wire.subspan(table_slot, reference_size));
            std::optional<std::size_t> table;
            if (count && !access.resolve(header, table_slot, std::size_t{count} * images.stride, table, failure)) {
                return false;
            }
            const auto state = table ? "bound" : count || token ? "unresolved" : "absent";
            record.fields.push_back({table_slot,
                reference_size,
                "world_reflection_probe_image_table",
                std::format("rows={}, token=0x{:016x}, {}", count, token, state)});
            if (!table) {
                return true;
            }
            native::ByteSpan refs;
            if (!access.bytes(*table, 0, std::size_t{count} * images.stride, refs, failure)) {
                return false;
            }
            for (std::uint32_t i = 0; i < count; ++i) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto offset = std::size_t{i} * images.stride + image_slot.offset;
                const auto image_token = data_word(refs.subspan(offset, reference_size));
                std::optional<std::size_t> image;
                diagnostics::Failure image_failure;
                if (image_token &&
                    !access.memory.resolve_asset(*table + offset,
                        image_type,
                        access.memory.root_layout(image_type).size,
                        image,
                        image_failure)) {
                    if (image_failure.code != "invalid_fastfile" &&
                        !asset::isolatable_content_error(image_failure.code)) {
                        failure = std::move(image_failure);
                        return false;
                    }
                    record.diagnostics.push_back({image_failure.code, image_failure.message});
                }
                auto value = std::format("table=0x{:03x}, index={}, token=0x{:016x}", table_slot, i, image_token);
                if (image) {
                    native::ByteSpan image_header;
                    if (!access.bytes(*image, 0, access.memory.root_layout(image_type).size, image_header, failure)) {
                        return false;
                    }
                    value += world_image_header_description(access.memory.image_layout().coordinates, image_header);
                } else {
                    value += image_token ? ", unresolved" : ", absent";
                }
                record.fields.push_back(
                    {table_slot, reference_size, "world_reflection_probe_image_reference", std::move(value)});
            }
            return true;
        }

        /** @brief 核验探针表的计数与指针，并借用同一 World 解析正文中的已绑定区间。 */
        bool reflection_probe_rows(const DataAccess &access,
            std::size_t header,
            std::size_t pointer,
            std::size_t count,
            std::size_t stride,
            std::optional<std::size_t> &table,
            native::ByteSpan &rows,
            diagnostics::Failure &failure) {
            if (!count) {
                return true;
            }
            if (!access.resolve(header, pointer, count * stride, table, failure)) {
                return false;
            }
            if (!table) {
                failure = {"missing_dependency", "FF24 reflection probe table has no bound source"};
                return false;
            }
            return access.bytes(*table, 0, count * stride, rows, failure);
        }

        /** @brief 按原候选号报告紧随 World 的探针图像地址、常驻描述以及分区配对。 */
        bool world_reflection_probe_routes(const DataAccess &access,
            std::size_t header,
            native::ByteSpan wire,
            asset::RecordData &record,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &block = *access.memory.configuration_record("GraphicsMap").child("reflection_probes");
            const auto &probe = *block.element->child("probes");
            const auto &descriptor = *block.element->child("descriptors");
            const auto &route = *block.element->child("routes");
            const auto &pair = *route.element->child("entries");
            const auto probe_stride = probe.stride;
            const auto descriptor_stride = descriptor.stride;
            const auto route_stride = route.stride;
            const auto pair_stride = pair.stride;
            const auto split_slot = static_cast<std::uint32_t>(block.offset + block.element->layout.at("partitioned"));
            const auto probe_slot = static_cast<std::uint32_t>(block.offset + probe.offset);
            const auto descriptor_slot = static_cast<std::uint32_t>(block.offset + descriptor.offset);
            const auto route_slot = static_cast<std::uint32_t>(block.offset + route.offset);
            const auto split_world = wire[split_slot] != 0;
            const auto probe_count = data_word(wire.subspan(block.offset + probe.count_offset, probe.count_width));
            const auto descriptor_count =
                data_word(wire.subspan(block.offset + descriptor.count_offset, descriptor.count_width));
            const auto route_count = data_word(wire.subspan(block.offset + route.count_offset, route.count_width));
            record.fields.push_back({split_slot,
                1,
                "world_reflection_probe_source_mode",
                std::format("partitioned={}, descriptors={}, candidate_routes={}",
                    split_world,
                    descriptor_count,
                    route_count)});
            std::optional<std::size_t> probes, descriptors, routes;
            native::ByteSpan probe_rows, descriptor_rows, route_rows;
            if (!reflection_probe_rows(
                    access, header, probe_slot, probe_count, probe_stride, probes, probe_rows, failure) ||
                !reflection_probe_rows(access,
                    header,
                    descriptor_slot,
                    descriptor_count,
                    descriptor_stride,
                    descriptors,
                    descriptor_rows,
                    failure) ||
                !reflection_probe_rows(
                    access, header, route_slot, route_count, route_stride, routes, route_rows, failure)) {
                return false;
            }
            // 056a30da–056a3118 选择原探针 52 B 行，低 16 位用于图像号，分区槽取原字的高 12 位。
            for (std::uint32_t index = 0; index < probe_count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto row = probe_rows.subspan(std::size_t{index} * probe_stride, probe_stride);
                const auto address =
                    static_cast<std::uint32_t>(data_word(row.subspan(probe.element->layout.at("image_route"), 4)));
                const auto zone = address >> probe.element->constants.at("image_route_shift");
                record.fields.push_back({probe_slot,
                    static_cast<std::uint32_t>(probe_stride),
                    "world_reflection_probe_octahedron_address",
                    std::format("probe={}, image={}, partition={}, address=0x{:08x}, multiplier_row={}",
                        index,
                        address & 0xffffu,
                        split_world && zone != probe.element->constants.at("world_image_route") ? std::to_string(zone)
                                                                                                : "world",
                        address,
                        data_word(row.subspan(probe.element->layout.at("multiplier_row"), 2)))});
            }
            // 056a1fa1 和 056a10c8 用候选号选常驻 244 B 描述，再从 +0x20 取所属探针。
            for (std::uint32_t index = 0; index < descriptor_count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto row = descriptor_rows.subspan(std::size_t{index} * descriptor_stride, descriptor_stride);
                const auto half_extent_x = std::bit_cast<float>(static_cast<std::uint32_t>(
                    data_word(row.subspan(descriptor.element->layout.at("half_extent"), 4))));
                record.fields.push_back({descriptor_slot,
                    static_cast<std::uint32_t>(descriptor_stride),
                    "world_reflection_probe_descriptor",
                    std::format("descriptor={}, probe={}, priority={}, flags=0x{:02x}, candidate={}",
                        index,
                        data_word(row.subspan(descriptor.element->layout.at("probe_index"), 2)),
                        row[descriptor.element->layout.at("priority")],
                        row[descriptor.element->layout.at("flags")],
                        (row[descriptor.element->layout.at("flags")] &
                            descriptor.element->constants.at("disable_mask")) == 0 &&
                            half_extent_x > 0.f)});
            }
            // 056a15de–056a162c 从每个 16 B 候选首个配对取得分区与分区内描述号。
            for (std::uint32_t index = 0; index < route_count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto offset = std::size_t{index} * route_stride;
                const auto count = data_word(route_rows.subspan(offset + pair.count_offset, pair.count_width));
                std::optional<std::size_t> pairs;
                native::ByteSpan entries;
                if (!reflection_probe_rows(
                        access, *routes + offset, pair.offset, count, pair_stride, pairs, entries, failure)) {
                    return false;
                }
                auto value = std::format("candidate={}, pairs={}", index, count);
                if (count) {
                    value += std::format(", first_partition={}, first_descriptor={}",
                        data_word(entries.subspan(pair.element->layout.at("partition"), 2)),
                        data_word(entries.subspan(pair.element->layout.at("descriptor"), 2)));
                }
                record.fields.push_back({route_slot,
                    static_cast<std::uint32_t>(route_stride),
                    "world_reflection_probe_candidate_route",
                    std::move(value)});
            }
            return true;
        }

        /** @brief 核对分区的原探针描述、候选号表和反射图像载荷描述。 */
        bool zone_reflection_probe_declarations(const DataAccess &access,
            std::size_t zone,
            asset::RecordData &record,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &source_field = *access.memory.configuration_record("GraphicsZone").child("data_refs");
            const auto slot = static_cast<std::uint32_t>(source_field.offset);
            const auto &layout = *source_field.element;
            const auto &indices_field = *layout.child("indices");
            const auto &descriptors_field = *layout.child("rows");
            const auto &images_field = *layout.child("data_refs");
            const auto &reference_field = *images_field.element->child("data_ref");
            const auto &payload = *reference_field.element->child("payload");
            std::optional<std::size_t> header;
            if (!access.resolve(zone, slot, source_field.stride, header, failure)) {
                return false;
            }
            if (!header) {
                record.fields.push_back({slot, 8, "zone_reflection_probe_source", "absent"});
                return true;
            }
            native::ByteSpan source;
            if (!access.bytes(*header, 0, source_field.stride, source, failure)) {
                return false;
            }
            const auto count = data_word(source.subspan(indices_field.count_offset, indices_field.count_width));
            const auto image_count = data_word(source.subspan(images_field.count_offset, images_field.count_width));
            record.fields.push_back({slot,
                8,
                "zone_reflection_probe_source",
                std::format("descriptors={}, images={}", count, image_count)});
            std::optional<std::size_t> ids, descriptors, images;
            native::ByteSpan id_rows, descriptor_rows, image_rows;
            // 056a3c30–056a3c42 读取 +0x08 的候选号；056a3c7b 和 056a3118 分别消费 +0x10 和 +0x18。
            if (!reflection_probe_rows(
                    access, *header, indices_field.offset, count, indices_field.stride, ids, id_rows, failure) ||
                !reflection_probe_rows(access,
                    *header,
                    descriptors_field.offset,
                    count,
                    descriptors_field.stride,
                    descriptors,
                    descriptor_rows,
                    failure) ||
                !reflection_probe_rows(access,
                    *header,
                    images_field.offset,
                    image_count,
                    images_field.stride,
                    images,
                    image_rows,
                    failure)) {
                return false;
            }
            for (std::size_t index = 0; index < image_count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto row = image_rows.subspan(index * images_field.stride, images_field.stride);
                const auto length = data_word(row.subspan(images_field.element->layout.at("image_byte_count"), 4));
                const auto flags = data_word(row.subspan(reference_field.offset + payload.flags_offset, 4));
                if (flags & payload.payload_mask) {
                    asset::ImageData image;
                    diagnostics::Failure problem;
                    if (native::read_partition_reflection_probe(
                            access.memory, *images + index * images_field.stride, {}, {}, image, problem, stop)) {
                        record.fields.push_back({slot,
                            8,
                            "zone_reflection_probe_image",
                            std::format("slot={}, resident, bytes={}, sha256={}", index, length, image.source_sha256)});
                    } else if (asset::isolatable_content_error(problem.code)) {
                        record.diagnostics.push_back({problem.code, problem.message});
                    } else {
                        failure = std::move(problem);
                        return false;
                    }
                } else {
                    const auto key = data_word(row.subspan(reference_field.offset + payload.count_offset, 8));
                    record.fields.push_back({slot,
                        8,
                        "zone_reflection_probe_image",
                        std::format("slot={}, stream_key=0x{:016x}, bytes={}", index, key, length)});
                }
            }
            return true;
        }

        /** @brief 读取原 World 的内联及按原选择器分行的环境回退探针。 */
        bool world_fallback_probe_declarations(const DataAccess &access,
            std::size_t header,
            native::ByteSpan wire,
            asset::RecordData &record,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &world = access.memory.configuration_record("GraphicsMap");
            const auto &environment = *world.child("environment_images");
            const auto &inline_probe = *environment.element->child("fallback_probe");
            const auto &variants = *world.child("probe_variants");
            const auto words = inline_probe.element->layout.at("words");
            const auto base_slot = static_cast<std::uint32_t>(environment.offset + inline_probe.offset + words);
            const auto table_slot = static_cast<std::uint32_t>(variants.offset);
            const auto stride = variants.stride;
            // 056f2538–056f2594：按原 World 状态取 64 B 行，索引越界使用内联 29 个半精度字段。
            record.fields.push_back(iw_fastfile::fallback_probe_field(
                wire.subspan(base_slot).first<58>(), base_slot, "world_fallback_probe_base", "inline"));
            const auto count_bits =
                static_cast<std::uint32_t>(data_word(wire.subspan(variants.count_offset, variants.count_width)));
            if (std::bit_cast<std::int32_t>(count_bits) < 0 || count_bits > UINT32_MAX / stride) {
                failure = {"invalid_content", "FF24 World fallback probe count exceeds its native record extent"};
                return false;
            }
            const auto token = data_word(wire.subspan(table_slot, 8));
            std::optional<std::size_t> table;
            if (count_bits && !access.resolve(header, table_slot, std::size_t(count_bits) * stride, table, failure)) {
                return false;
            }
            const auto status = table ? "bound" : token || count_bits ? "unresolved" : "absent";
            record.fields.push_back({table_slot,
                8,
                "world_fallback_probe_variant_table",
                std::format("token=0x{:016x}, rows={}, {}", token, count_bits, status)});
            if (!table) {
                return true;
            }
            native::ByteSpan rows;
            if (!access.bytes(*table, 0, std::size_t(count_bits) * stride, rows, failure)) {
                return false;
            }
            for (std::uint32_t row = 0; row < count_bits; ++row) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto offset = static_cast<std::uint32_t>(row * stride + words);
                record.fields.push_back(iw_fastfile::fallback_probe_field(rows.subspan(offset).first<58>(),
                    offset,
                    "world_fallback_probe_variant",
                    std::format("row={}", row)));
            }
            return true;
        }

        /** @brief 保留碰撞图环境区声明。此处的图像来源仍需由场景准备实绑。 */
        bool collision_environment_declarations(const DataAccess &access,
            std::size_t header,
            native::ByteSpan wire,
            asset::RecordData &record,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &objects = *access.memory.configuration_record("CollisionMap").child("collision_objects");
            const auto &layout = *objects.element;
            const auto &groups_field = *layout.child("aux");
            const auto row_extent = static_cast<std::uint32_t>(objects.stride);
            const auto count_slot = static_cast<std::uint32_t>(objects.count_offset);
            const auto selector_slot = static_cast<std::uint32_t>(layout.layout.at("directional_light_selector"));
            const auto count = std::uint32_t(wire[count_slot]);
            record.fields.push_back({count_slot, 1, "collision_environment_row_count", std::to_string(count)});
            if (!count) {
                return true;
            }
            std::optional<std::size_t> table;
            if (!access.resolve(header, objects.offset, count * row_extent, table, failure)) {
                return false;
            }
            if (!table) {
                failure = {"missing_dependency", "FF24 collision environment row table is unbound"};
                return false;
            }
            native::ByteSpan rows;
            if (!access.bytes(*table, 0, count * row_extent, rows, failure)) {
                return false;
            }
            for (std::uint32_t index = 0; index < count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto offset = index * row_extent;
                const auto row = rows.subspan(offset, row_extent);
                // 0573c5b0 以第 0 行为缺省；原平面组计数为 +52，天空材质及序列仍由原槽绑定。
                const auto groups = data_word(row.subspan(groups_field.count_offset, groups_field.count_width));
                const auto material = data_word(row.subspan(layout.child("material")->offset, 8));
                const auto timeline = data_word(row.subspan(layout.child("time_lapse_sky")->offset, 8));
                record.fields.push_back({offset + static_cast<std::uint32_t>(groups_field.count_offset),
                    2,
                    "collision_environment_sky",
                    std::format("row={}, convex_groups={}, material_token=0x{:016x}, timeline_token=0x{:016x}",
                        index,
                        groups,
                        material,
                        timeline)});
                // 05728398 / 02fecd94 从已选环境行消费原一字节主方向光选择器。
                record.fields.push_back({offset + selector_slot,
                    1,
                    "collision_environment_light_selector",
                    std::format("row={}, selector={}", index, std::uint32_t(row[selector_slot]))});
            }
            return true;
        }

        /** @brief 报告 FF24 状态体和供原采样着色器读取的十个缓冲范围。 */
        /** @brief 部分 FF24 区域只保存探针格点。由对角点还原完整根表，并核验每个半区的连续编号。 */
        bool prepare_probe_indices(asset::ProviderPayload &frozen, const std::array<native::ByteSpan, 10> &buffers) {
            const auto nonzero = [](auto byte) {
                return byte != 0;
            };
            if (buffers[1].size() <= 4 || std::ranges::any_of(buffers[0], nonzero) ||
                std::ranges::any_of(buffers[1], nonzero)) {
                return true;
            }
            iw_fastfile::ProbeField field;
            std::memcpy(&field, frozen.bytes.data(), sizeof(field));
            const auto [nx, ny, nz] = field.cells;
            const auto columns = std::uint64_t(nx) * ny;
            const auto count = buffers[3].size() / 4;
            if (!columns || !nz || columns != buffers[0].size() / 16 || columns * nz != buffers[1].size() / 4 ||
                field.cell_shift > 29 || !count || buffers[2].size() != 16 * count || buffers[4].size() != 4 * count) {
                return false;
            }
            const auto top = 1u << field.cell_shift;
            for (unsigned axis = 0; axis < 3; ++axis) {
                if (double(field.maximum[axis]) - field.minimum[axis] != double(top) * field.cells[axis]) {
                    return false;
                }
            }
            const auto word = [&](unsigned slot, std::size_t index) {
                std::uint32_t value;
                std::memcpy(&value, buffers[slot].data() + index * 4, 4);
                return value;
            };
            using Row = std::array<std::uint32_t, 4>;
            std::vector<Row> ranges(columns), links(count);
            std::vector<std::uint32_t> roots(columns * nz, UINT32_MAX);
            std::map<Row, std::uint32_t> nodes;
            for (std::uint32_t i = 0; i < count; ++i) {
                const auto level = word(3, i);
                const auto base = word(4, i);
                if (level > 2) {
                    return false;
                }
                const auto side = (1u << level) + 1;
                const auto end = std::size_t(base) + side * side * side - 1;
                if (end >= buffers[5].size() / 4) {
                    return false;
                }
                const auto first = word(5, base);
                const auto last = word(5, end);
                if (std::max(first, last) >= buffers[6].size() / 16) {
                    return false;
                }
                Row key{};
                for (unsigned axis = 0; axis < 3; ++axis) {
                    const double lo = std::bit_cast<float>(word(6, 4 * first + axis));
                    const double hi = std::bit_cast<float>(word(6, 4 * last + axis));
                    const auto origin = lo - field.minimum[axis];
                    const auto width = hi - lo;
                    if (!(origin >= 0 && origin <= UINT32_MAX && width >= 1 && width <= top &&
                            hi <= field.maximum[axis]) ||
                        width != std::floor(width) || origin != std::floor(origin) || (axis && key[3] != width)) {
                        return false;
                    }
                    key[3] = static_cast<std::uint32_t>(width);
                    key[axis] = static_cast<std::uint32_t>(origin);
                    if (key[axis] % key[3]) {
                        return false;
                    }
                }
                if (!nodes.emplace(key, i).second) {
                    return false;
                }
                if (key[3] == top) {
                    const auto col = key[0] / top + nx * (key[1] / top);
                    ranges[col] = {0, nz - 1, col * nz, 0};
                    roots[col * nz + key[2] / top] = i;
                }
            }
            if (std::ranges::find(roots, UINT32_MAX) != roots.end()) {
                return false;
            }
            // 两遍分别生成占用掩码并校验 rank，避免依赖容器遍历次序。
            for (bool verify : {false, true}) {
                for (const auto &[key, id] : nodes) {
                    const auto [x, y, z, width] = key;
                    if (width == top) {
                        continue;
                    }
                    const auto parent = width * 4;
                    const auto it = nodes.find({x - x % parent, y - y % parent, z - z % parent, parent});
                    if (it == nodes.end()) {
                        return false;
                    }
                    auto &link = links[it->second];
                    const auto index = (x / width % 4) + 4 * (y / width % 4) + 16 * (z / width % 4);
                    const auto half = index / 32;
                    const auto bit = 1u << (index % 32);
                    if (verify) {
                        if (id != link[half + 2] + std::popcount(link[half] & (bit - 1))) {
                            return false;
                        }
                    } else {
                        if (!link[half] || link[half + 2] > id) {
                            link[half + 2] = id;
                        }
                        link[half] |= bit;
                    }
                }
            }
            std::memcpy(frozen.bytes.data() + field.ranges[0].offset, ranges.data(), ranges.size() * 16);
            std::memcpy(frozen.bytes.data() + field.ranges[1].offset, roots.data(), roots.size() * 4);
            std::memcpy(frozen.bytes.data() + field.ranges[2].offset, links.data(), links.size() * 16);
            return true;
        }

        bool world_zone_neural_light_grid(const DataAccess &access,
            std::size_t zone,
            asset::RecordData &record,
            diagnostics::Failure &failure,
            std::stop_token stop,
            std::vector<asset::ProviderPayload> *output = nullptr,
            std::uint32_t partition = 0) {
            const auto &group = *access.memory.configuration_record("GraphicsZone").child("geometry_group");
            const auto &neural = *group.element->child("neural");
            const auto slot = static_cast<std::uint32_t>(group.offset + neural.offset);
            const auto &layout = *neural.element;
            const auto &state_slots = *layout.child("rows");
            const auto &state_field = *state_slots.element->child("payload");
            const auto &state_layout = *state_field.element;
            const auto &data = *state_layout.child("data");
            const auto &tables = *data.element->child("meshlets");
            const auto &ranges = tables.element->layout;
            const auto &payload_rule = *data.element->child("payload");
            const auto &point_rows = *state_layout.child("rows");
            std::optional<std::size_t> root;
            if (!access.resolve(zone, slot, neural.stride, root, failure)) {
                return false;
            }
            if (!root) {
                record.fields.push_back({slot, 8, "zone_neural_light_grid", "absent"});
                return true;
            }
            native::ByteSpan fields;
            if (!access.bytes(*root, 0, neural.stride, fields, failure)) {
                return false;
            }
            const auto word = [&](std::size_t offset) {
                return static_cast<std::uint32_t>(data_word(fields.subspan(offset, 4)));
            };
            const auto number = [&](std::size_t offset) {
                return std::bit_cast<float>(word(offset));
            };
            // 05482672 / 05481d41–05481d57 从原网格头按光照状态查询指针表。
            const auto count = word(state_slots.count_offset);
            if (count > UINT32_MAX / state_slots.stride) {
                failure = {"invalid_content", "FF24 neural light grid state count exceeds its source extent"};
                return false;
            }
            record.fields.push_back(
                {slot, 8, "zone_neural_light_grid", std::format("present, declared_states={}", count)});
            const auto point = static_cast<std::uint32_t>(layout.layout.at("authored_point"));
            const auto available = static_cast<std::uint32_t>(layout.layout.at("available"));
            if (fields[available]) {
                // 05482715–05482724 使用原网格头的点替代回退探针复制。
                record.fields.push_back({point,
                    3 * sizeof(float),
                    "zone_neural_light_grid_authored_point",
                    std::format("{}, {}, {}", number(point), number(point + 4), number(point + 8))});
            } else {
                record.fields.push_back({available, 1, "zone_neural_light_grid_authored_point", "author_disabled"});
            }
            if (!count) {
                return true;
            }
            std::optional<std::size_t> states;
            if (!access.resolve(*root, state_slots.offset, std::size_t(count) * state_slots.stride, states, failure)) {
                return false;
            }
            if (!states) {
                failure = {"missing_dependency", "FF24 neural light grid state table is unbound"};
                return false;
            }
            for (std::uint32_t index = 0; index < count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::optional<std::size_t> state;
                const auto wire_slot = static_cast<std::uint32_t>(index * state_slots.stride + state_field.offset);
                if (!access.resolve(*states, wire_slot, state_field.stride, state, failure)) {
                    return false;
                }
                if (!state) {
                    record.fields.push_back({wire_slot, 8, "zone_neural_light_grid_state", "empty"});
                    continue;
                }
                if (!access.bytes(*state, 0, state_field.stride, fields, failure)) {
                    return false;
                }
                record.fields.push_back({wire_slot,
                    8,
                    "zone_neural_light_grid_state",
                    std::format("state={}, cells={}x{}x{}, cell_shift={}, cb4_reg4_x={}",
                        index,
                        word(state_layout.layout.at("probe_dimension_x")),
                        word(state_layout.layout.at("probe_dimension_y")),
                        word(state_layout.layout.at("probe_dimension_z")),
                        word(state_layout.layout.at("cell_shift")),
                        number(state_layout.layout.at("cb4_reg4_x")))});
                // 05482a1f–05482ace 选择原组的九个描述，05481f6f 绑定独立的 t9。
                // 05481d90–05481dfe 将两端、范围倒数及单元数分别送到 b4。
                iw_fastfile::ProbeField field;
                field.state = index;
                field.cell_shift = word(state_layout.layout.at("cell_shift"));
                field.partition = partition;
                for (unsigned axis = 0; axis < 3; ++axis) {
                    field.minimum[axis] = number(4 * axis);
                    field.maximum[axis] = number(12 + 4 * axis);
                    field.cells[axis] = word(state_layout.layout.at("probe_dimension_x") + 4 * axis);
                }
                std::array<native::ByteSpan, 10> buffers{};
                const auto descriptor_count = state_layout.constants.at("readable_gpu_descriptors");
                if (descriptor_count != 9) {
                    failure = {"unsupported_layout", "FF24 probe field requires nine primary descriptors"};
                    return false;
                }
                const auto descriptor_bytes = descriptor_count * tables.stride;
                const auto payload_size = word(data.offset + payload_rule.count_offset);
                const auto points = word(point_rows.count_offset);
                if (points > UINT32_MAX / point_rows.stride) {
                    failure = {"invalid_content", "FF24 neural light grid t9 exceeds its source extent"};
                    return false;
                }
                const auto point_bytes = static_cast<std::uint32_t>(points * point_rows.stride);
                std::optional<std::size_t> descriptors, payload, probes;
                if (!access.resolve(*state, data.offset + tables.offset, descriptor_bytes, descriptors, failure) ||
                    (payload_size &&
                        !access.resolve(*state, data.offset + payload_rule.offset, payload_size, payload, failure)) ||
                    (point_bytes && !access.resolve(*state, point_rows.offset, point_bytes, probes, failure))) {
                    return false;
                }
                if (!descriptors || (payload_size && !payload) || (point_bytes && !probes)) {
                    failure = {"missing_dependency", "FF24 neural light grid has an unbound source buffer"};
                    return false;
                }
                if (!access.bytes(*descriptors, 0, descriptor_bytes, fields, failure)) {
                    return false;
                }
                for (std::uint32_t binding = 0; binding < descriptor_count; ++binding) {
                    const auto begin = binding * tables.stride;
                    const auto offset = word(begin + ranges.at("word_04"));
                    const auto stride = word(begin + ranges.at("word_08"));
                    const auto elements = word(begin + ranges.at("word_0c"));
                    const auto size = std::uint64_t(stride) * elements;
                    if (offset > payload_size || size > payload_size - offset || (elements && !stride)) {
                        failure = {"invalid_content", "FF24 neural light grid buffer exceeds its source allocation"};
                        return false;
                    }
                    if (output && size && !access.bytes(*payload, offset, size, buffers[binding], failure)) {
                        return false;
                    }
                    record.fields.push_back({offset,
                        static_cast<std::uint32_t>(size),
                        "zone_neural_light_grid_buffer",
                        std::format("state={}, t{}, stride={}, count={}, flags=0x{:08x}",
                            index,
                            binding,
                            stride,
                            elements,
                            word(begin + ranges.at("word_00")))});
                }
                if (output && points) {
                    if (!access.bytes(*probes, 0, point_bytes, buffers[9], failure)) {
                        return false;
                    }
                    auto frozen = field.freeze(buffers);
                    if (frozen.bytes.empty()) {
                        failure = {"invalid_content", "FF24 probe field exceeds addressable buffer range"};
                        return false;
                    }
                    if (!prepare_probe_indices(frozen, buffers)) {
                        failure = {"invalid_content", "FF24 probe lattice cannot establish a complete node index"};
                        return false;
                    }
                    output->push_back(std::move(frozen));
                }
                record.fields.push_back({0,
                    point_bytes,
                    "zone_neural_light_grid_buffer",
                    std::format(
                        "state={}, t{}, stride={}, count={}", index, descriptor_count, point_rows.stride, points)});
            }
            return true;
        }

        /** @brief 报告分区中三个环境子体的存在和原始声明数量。 */
        bool world_zone_environment_declarations(
            const DataAccess &access, std::size_t zone, asset::RecordData &record, diagnostics::Failure &failure) {
            const auto &root = access.memory.configuration_record("GraphicsZone");
            const auto &geometry = *root.child("geometry_group");
            const auto &blob = *geometry.element->child("blob_group");
            const auto &lightmap = *root.child("blob_table");
            const auto &decals = *root.child("array_90");
            const std::array fields{std::tuple{lightmap.offset, &lightmap, "zone_surface_lightmaps"},
                std::tuple{geometry.offset + blob.offset, &blob, "zone_baked_lighting"},
                std::tuple{decals.offset, &decals, "zone_static_decals"}};
            // 03aef120 的分区头和三个内嵌子体。图集遍历由 03aeb900 确认，烘焙表由 03aeb490 确认。
            for (const auto &[slot, field, role] : fields) {
                std::optional<std::size_t> target;
                diagnostics::Failure detail;
                std::string value = "absent";
                if (!access.resolve(zone, slot, field->stride, target, detail)) {
                    if (!asset::isolatable_content_error(detail.code)) {
                        failure = std::move(detail);
                        return false;
                    }
                    value = "unresolved";
                    record.diagnostics.push_back({detail.code,
                        localization::Text(std::format("FF24 World zone field 0x{:x}: ", slot)) + detail.message});
                } else if (target) {
                    native::ByteSpan bytes;
                    if (!access.bytes(*target, 0, field->stride, bytes, failure)) {
                        return false;
                    }
                    std::uint32_t count = 0;
                    if (field == &lightmap) {
                        const auto &layers = *field->element->child("layers");
                        const auto format = [&](std::size_t row, std::string_view name) {
                            const auto &channel = *layers.element->child(name);
                            return bytes[row + channel.offset + channel.element->layout.at("format")];
                        };
                        for (std::size_t layer = 0; layer < *layers.fixed_count; ++layer) {
                            const auto row = layers.offset + layer * layers.stride;
                            const auto weight = format(row, "weight");
                            const auto lighting = format(row, "lighting");
                            const auto direction = format(row, "direction");
                            if (!weight && !lighting && !direction) {
                                continue;
                            }
                            ++count;
                            record.fields.push_back({static_cast<std::uint32_t>(row),
                                static_cast<std::uint32_t>(layers.stride),
                                "zone_surface_lightmap_layer_formats",
                                std::format("layer={}, weight={}, lighting={}, direction={}",
                                    layer,
                                    weight,
                                    lighting,
                                    direction)});
                        }
                    } else {
                        const auto &elements = *field->element->child(field == &blob ? "locations" : "array_38");
                        count = static_cast<std::uint32_t>(
                            data_word(bytes.subspan(elements.count_offset, elements.count_width)));
                    }
                    value = count ? std::format("present, declared_count={}", count) : "declared_empty";
                }
                record.fields.push_back({static_cast<std::uint32_t>(slot), 8, role, std::move(value)});
            }
            return true;
        }

        /** @brief 核验 FF24 World 或分区头声明的阴影字节范围，无需物化载荷。 */
        bool open_compressed_sun_shadow(const DataAccess &access,
            std::size_t header,
            std::size_t slot,
            std::uint32_t byte_count,
            decltype(asset::DataEncoding::read_page) &read,
            diagnostics::Failure &failure) {
            std::optional<std::size_t> payload;
            if (!access.resolve(header, slot, byte_count, payload, failure)) {
                return false;
            }
            if (!payload) {
                failure = {"missing_dependency", "FF24 compressed sun shadow byte stream is absent"};
                return false;
            }
            return access.open_original(*payload, byte_count, read, failure);
        }

        /** @brief 还原 05f597a0 生成的原地图单位到阴影 UV 和轴向深度的三行仿射变换。 */
        bool world_compressed_sun_shadow_projection(const iw_fastfile::RecordLayout &layout,
            native::ByteSpan header,
            std::uint32_t header_offset,
            asset::RecordData &record,
            diagnostics::Failure &failure) {
            std::array<std::array<float, 4>, 3> projection;
            float span;
            if (!native::sun_shadow_projection(layout, header, projection, span, failure)) {
                return false;
            }
            const auto &[u, v, depth] = projection;
            const auto first = std::min({layout.at("depth_axis"),
                layout.at("resolution"),
                layout.at("texel_span"),
                layout.at("offset_u"),
                layout.at("offset_v")});
            const auto last = std::max({layout.at("depth_axis") + 12,
                layout.at("resolution") + 4,
                layout.at("texel_span") + 4,
                layout.at("offset_u") + 4,
                layout.at("offset_v") + 4});
            record.fields.push_back({header_offset + static_cast<std::uint32_t>(first),
                static_cast<std::uint32_t>(last - first),
                "world_compressed_sun_shadow_projection",
                std::format("u=[{},{},{},{}], v=[{},{},{},{}], depth=[{},{},{},0], span={}",
                    u[0],
                    u[1],
                    u[2],
                    u[3],
                    v[0],
                    v[1],
                    v[2],
                    v[3],
                    depth[0],
                    depth[1],
                    depth[2],
                    span)});
            return true;
        }

        /** @brief 依原 cs_update_msm_prepassed 的索引解读静态阴影根表及其可访问的树头。 */
        bool world_compressed_sun_shadow_forest(const decltype(asset::DataEncoding::read_page) &read,
            std::uint32_t byte_count,
            asset::RecordData &record,
            diagnostics::Failure &failure) {
            constexpr auto root_offset = 32u;
            if (byte_count < root_offset) {
                failure = {"invalid_content", "FF24 compressed sun shadow is shorter than its root table header"};
                return false;
            }
            std::array<std::uint8_t, root_offset> header;
            if (!read(0, header, failure)) {
                return false;
            }
            const native::ByteSpan wire{header};
            const auto extent = data_word(wire.subspan(4, 4)) & 0x1fffffffu;
            const auto inverse_extent = std::bit_cast<float>(static_cast<std::uint32_t>(data_word(wire.subspan(8, 4))));
            const auto depth_high = std::bit_cast<float>(static_cast<std::uint32_t>(data_word(wire.subspan(20, 4))));
            const auto inverse_depth_span =
                std::bit_cast<float>(static_cast<std::uint32_t>(data_word(wire.subspan(24, 4))));
            const auto grid_bits = data_word(wire.subspan(12, 4));
            const auto tile_width = 1ull << (grid_bits & 31u);
            const auto row_stride = 1ull << ((grid_bits >> 16) & 31u);
            const auto tile_count = (extent + tile_width - 1) / tile_width;
            const auto lane_stride = 1ull << (data_word(wire.subspan(16, 4)) & 31u);
            const auto lane_count = std::min(lane_stride, 4ull);
            const auto available_entries = (byte_count - root_offset) / 4;
            if (tile_count == 0 || tile_count > row_stride ||
                row_stride * (tile_count - 1) + tile_count > available_entries / lane_stride) {
                failure = {"invalid_content", "FF24 compressed sun shadow root table exceeds its original byte range"};
                return false;
            }
            std::size_t empty = 0;
            std::size_t constants = 0;
            std::size_t trees = 0;
            std::array<std::uint8_t, 4096> page;
            std::uint64_t cached_begin = available_entries;
            std::uint64_t cached_end = available_entries;
            for (std::uint64_t y = 0; y < tile_count; ++y) {
                for (std::uint64_t x = 0; x < tile_count; ++x) {
                    const auto index = (y * row_stride + x) * lane_stride;
                    for (std::uint64_t lane = 0; lane < lane_count; ++lane) {
                        const auto entry = index + lane;
                        if (entry < cached_begin || entry >= cached_end) {
                            cached_begin = entry;
                            const auto count = std::min<std::uint64_t>(page.size() / 4, available_entries - entry);
                            cached_end = entry + count;
                            if (!read(root_offset + entry * 4, std::span{page}.first(count * 4), failure)) {
                                return false;
                            }
                        }
                        const auto word = data_word(native::ByteSpan{page}.subspan((entry - cached_begin) * 4, 4));
                        if (word & 0x80000000u) {
                            const auto offset = word & 0x3fffffffu;
                            if (offset > byte_count || byte_count - offset < root_offset) {
                                failure = {"invalid_content",
                                    "FF24 compressed sun shadow tree points outside its original buffer"};
                                return false;
                            }
                            ++trees;
                        } else if (word) {
                            ++constants;
                        } else {
                            ++empty;
                        }
                    }
                }
            }
            record.fields.push_back({0,
                root_offset,
                "world_compressed_sun_shadow_forest",
                std::format("extent={}, tile_width={}, row_stride={}, lanes={}, empty={}, constants={}, trees={}",
                    extent,
                    tile_width,
                    row_stride,
                    lane_count,
                    empty,
                    constants,
                    trees)});
            // 原 cs_update_msm_prepassed %28、%741 分别取归一化采样间距和 World 深度范围。
            record.fields.push_back({8,
                4,
                "world_compressed_sun_shadow_moment_texel_size",
                std::format("inverse_extent={}", inverse_extent)});
            record.fields.push_back({20,
                8,
                "world_compressed_sun_shadow_moment_depth_range",
                std::format("depth_high={}, inverse_depth_span={}", depth_high, inverse_depth_span)});
            return true;
        }

        /** @brief 展示 036fcfe0 发布的分区静态日光阴影来源。 */
        bool world_zone_compressed_sun_shadow(
            const DataAccess &access, std::size_t zone, asset::RecordData &record, diagnostics::Failure &failure) {
            std::optional<native::SunShadowZone> shadow;
            if (!native::read_sun_shadow_zone(access.memory, zone, shadow, failure)) {
                return false;
            }
            const auto state = !shadow    ? "absent"
                : !shadow->declared_bytes ? "declared_empty"
                                          : std::format("present, declared_bytes={}", shadow->declared_bytes);
            const auto &slot = *access.memory.configuration_record("GraphicsZone").child("compressed_sun_shadow");
            const auto &indices = *slot.element->child("root_indices");
            record.fields.push_back({static_cast<std::uint32_t>(slot.offset), 8, "zone_compressed_sun_shadow", state});
            if (shadow) {
                for (std::size_t row = 0; row < shadow->roots.size(); ++row) {
                    const auto &root = shadow->roots[row];
                    record.fields.push_back(
                        {static_cast<std::uint32_t>(row * indices.stride + indices.element->layout.at("index")),
                            4,
                            "zone_compressed_sun_shadow_root",
                            std::format("root={}, streaming_key={}, candidate_kind={}, tree_offset={}, "
                                        "tree_bytes={}, extent={}, encoding={}",
                                root.index,
                                shadow->streaming_key,
                                shadow->candidate,
                                root.offset,
                                root.size,
                                root.extent,
                                root.encoding)});
                }
            }
            return true;
        }

        /** @brief 核对普通记录的内联分区在原恒启用组语义中能替换的 World 根项。 */
        bool world_compressed_sun_shadow_streaming(const DataAccess &access,
            std::size_t world,
            native::ByteSpan header,
            const decltype(asset::DataEncoding::read_page) &read,
            asset::RecordData &record,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &world_layout = access.memory.configuration_record("GraphicsMap");
            const auto &shadow_field = *world_layout.child("compressed_sun_shadow");
            const auto &shadow_layout = *shadow_field.element;
            const auto &zone_field = *world_layout.child("zones");
            const auto &zone_slot = *zone_field.element->child("asset");
            const auto count_offset = world_layout.layout.at("zone_count");
            if (!(header[shadow_field.offset + shadow_layout.layout.at("flags")] &
                    shadow_layout.constants.at("streaming_mask"))) {
                return true;
            }
            const auto count = static_cast<std::uint32_t>(data_word(header.subspan(count_offset, 4)));
            if (count > *zone_field.fixed_count) {
                failure = {"invalid_content", "FF24 sun shadow partition count exceeds the World table"};
                return false;
            }
            std::vector<native::SunShadowZone> zones;
            std::size_t external = 0, deferred = 0;
            for (std::uint32_t i = 0; i < count; ++i) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::optional<std::size_t> zone;
                if (!access.memory.resolve_asset(world + zone_field.offset + i * zone_field.stride + zone_slot.offset,
                        zone_slot.kind,
                        access.memory.root_layout(zone_slot.kind).size,
                        zone,
                        failure)) {
                    return false;
                }
                if (!zone) {
                    continue;
                }
                native::ByteSpan name;
                if (!access.bytes(*zone,
                        access.memory.configuration_record("GraphicsZone").layout.at("registered_asset_key"),
                        8,
                        name,
                        failure)) {
                    return false;
                }
                if (data_word(name) >> 63) {
                    ++external;
                    continue;
                }
                std::optional<native::SunShadowZone> shadow;
                if (!native::read_sun_shadow_zone(access.memory, *zone, shadow, failure)) {
                    return false;
                }
                if (!shadow || shadow->roots.empty()) {
                    continue;
                }
                if (shadow->unconditionally_active()) {
                    zones.push_back(std::move(*shadow));
                } else {
                    ++deferred;
                }
            }
            std::array<std::uint8_t, 32> buffer;
            if (!read(0, buffer, failure)) {
                return false;
            }
            const native::ByteSpan wire{buffer};
            const auto extent = data_word(wire.subspan(4, 4)) & 0x1fffffffu;
            const auto grid = data_word(wire.subspan(12, 4));
            const auto tile_width = 1ull << (grid & 31u);
            const auto row_stride = 1ull << ((grid >> 16) & 31u);
            const auto height = (extent + tile_width - 1) / tile_width;
            const auto lanes = std::min(4u, 1u << (data_word(wire.subspan(16, 4)) & 31u));
            std::vector<native::SunShadowStreamRoot> selected;
            const auto last_row = static_cast<std::uint32_t>(row_stride * (height - 1) + height);
            if (!native::select_sun_shadow_stream_roots(zones, last_row, lanes, selected, failure)) {
                return false;
            }
            record.fields.push_back({static_cast<std::uint32_t>(count_offset),
                4,
                "world_compressed_sun_shadow_streaming",
                std::format("inline_active_partitions={}, external_partitions={}, conditional_partitions={}, roots={}",
                    zones.size(),
                    external,
                    deferred,
                    selected.size())});
            return true;
        }

        /** @brief 依据 FF24 ComMap 原头中的两组灯表和共同 ID 表汇总源布局。 */
        bool common_map_light_declarations(const DataAccess &access,
            std::size_t header,
            native::ByteSpan wire,
            asset::RecordData &data,
            diagnostics::Failure &failure) {
            const auto &layout = access.memory.configuration_record("CommonMap");
            const auto &primary = *layout.child("light_records_0");
            const auto &secondary = *layout.child("light_records_1");
            const auto &ids_field = *layout.child("light_record_ids");
            const auto count_offset = static_cast<std::uint32_t>(primary.count_offset);
            const auto stride = primary.stride;
            const auto count_width = static_cast<std::uint32_t>(primary.count_width);
            const auto count = static_cast<std::uint32_t>(data_word(wire.subspan(count_offset, count_width)));
            if (count > UINT32_MAX / stride) {
                failure = {"resource_limit", "FF24 ComMap light table exceeds native record coordinates"};
                return false;
            }
            data.fields.push_back({count_offset, count_width, "com_map_authored_light_count", std::to_string(count)});
            if (count == 0) {
                return true;
            }
            std::optional<std::size_t> ids;
            if (!access.resolve(header, ids_field.offset, count * ids_field.stride, ids, failure)) {
                return false;
            }
            if (!ids) {
                failure = {"missing_dependency", "FF24 ComMap light IDs are absent"};
                return false;
            }
            const auto &light = primary.element->layout;
            for (const auto slot : {primary.offset, secondary.offset}) {
                std::optional<std::size_t> position;
                if (!access.resolve(header, slot, count * stride, position, failure)) {
                    return false;
                }
                if (!position) {
                    failure = {"missing_dependency", "FF24 ComMap declared a missing authored light table"};
                    return false;
                }
                native::ByteSpan rows;
                if (!access.bytes(*position, 0, count * stride, rows, failure)) {
                    return false;
                }
                data.fields.push_back(iw_fastfile::common_map_light_table_field(
                    rows, static_cast<std::uint32_t>(slot), stride, light.at("kind"), light.at("intensity")));
            }
            return true;
        }

        bool project_observed_record(const LoadedSource &source,
            const asset::AssetRef &ref,
            const Occurrence &selected,
            asset::SourceRecord &output,
            diagnostics::Failure &failure,
            std::stop_token stop,
            const catalog::IReferences *references) {
            std::size_t header;
            const auto &type = source.records.root_layout(selected.kind);
            std::vector<std::uint8_t> wire(type.size);
            if (!source.header(ref, header, failure) || !source.records.original_header(header, wire, failure)) {
                return false;
            }
            asset::SourceRecord result;
            static_cast<asset::SourceReceipt &>(result) = source.receipt;
            result.asset = ref;
            result.record.logical_key = std::format("{:016x}", selected.key);
            result.record.native_key = result.record.logical_key;
            result.record.type_name = type.name;
            result.record.pool_enum = selected.kind;
            result.record.record_size = static_cast<std::uint32_t>(type.size);
            if (selected.kind == 69 || selected.kind == 70 || selected.kind == 76) {
                using Kind = iw_fastfile::FileStorage::Kind;
                const auto &layout = *type.payload;
                const auto count = data_word(native::ByteSpan(wire).subspan(layout.count_offset, layout.count_width));
                const auto size = native::CountedPayload::element_count(count, layout.extra_count) * layout.stride;
                std::optional<std::size_t> target;
                native::ByteSpan stored;
                if (size && !source.records.resolve(header + layout.slot, size, target, failure)) {
                    return false;
                }
                if (size && !target) {
                    failure = {"input_missing", "Missing FF24 file binding"};
                    return false;
                }
                if (size && !source.records.bytes(*target, size, stored, failure)) {
                    return false;
                }
                result.record.bytes = wire;
                const iw_fastfile::FileStorage storage{selected.kind == 69 ? Kind::gsc
                        : selected.kind == 70                              ? Kind::debug
                                                                           : Kind::lua,
                    0,
                    0,
                    selected.kind == 76 && wire[0x0d] == 1};
                if (!iw_fastfile::project_file(result, storage, stored, failure, stop)) {
                    return false;
                }
                output = std::move(result);
                return true;
            }
            std::optional<ReferenceCandidates> candidates;
            if (references) {
                candidates.emplace(source, ref, *references, stop);
                if (source.records.observed_fields.size() > 4096) {
                    std::vector<std::uint32_t> kinds;
                    for (const auto &[slot, observation] : source.records.observed_fields) {
                        if (observation.kind == iw_fastfile::ObservedField::Kind::asset) {
                            kinds.push_back(observation.asset_kind);
                        }
                    }
                    std::ranges::sort(kinds);
                    const auto repeated = std::ranges::unique(kinds);
                    kinds.erase(repeated.begin(), repeated.end());
                    if (!candidates->load_owned(kinds, failure)) {
                        return false;
                    }
                }
            }
            const EventAccess access{{source.records}, candidates ? &*candidates : nullptr, result};
            if (selected.kind == 50) {
                const auto &world_layout = access.memory.configuration_record("GraphicsMap");
                const auto &shadow_field = *world_layout.child("compressed_sun_shadow");
                const auto &shadow_layout = *shadow_field.element;
                const auto &shadow_payload = *shadow_layout.child("payload");
                const auto directional_count =
                    static_cast<std::uint32_t>(world_layout.layout.at("directional_light_count"));
                const auto cell_count =
                    static_cast<std::uint32_t>(world_layout.child("environment_cells")->count_offset);
                const auto depth_count = static_cast<std::uint32_t>(world_layout.child("array_8b0")->count_offset);
                // 02936429 使用 World +0x3b0 作为从 1 开始的主光命名空间长度。
                result.record.fields.push_back({directional_count,
                    4,
                    "world_directional_light_namespace_count",
                    std::to_string(data_word(native::ByteSpan{wire}.subspan(directional_count, 4)))});
                // 05723780 读取相机选区的 72 字节行数，056fd48d 核对同索引的 96 字节投影表。
                result.record.fields.push_back({cell_count,
                    4,
                    "world_environment_cell_count",
                    std::to_string(data_word(native::ByteSpan{wire}.subspan(cell_count, 4)))});
                result.record.fields.push_back({depth_count,
                    4,
                    "world_projected_weather_depth_count",
                    std::to_string(data_word(native::ByteSpan{wire}.subspan(depth_count, 4)))});
                // 0550718d 将 World 的内联头交给 036fbeb0，后者以首字为字节数上传 +0x10 指定的载荷。
                const auto shadow_header = static_cast<std::uint32_t>(shadow_field.offset);
                const auto shadow_flags = shadow_header + static_cast<std::uint32_t>(shadow_layout.layout.at("flags"));
                // 036fbef0 先检查第 0 位，再检查载荷长度及运行时上传句柄。
                result.record.fields.push_back({shadow_flags,
                    1,
                    "world_compressed_sun_shadow_declared_enabled",
                    (wire[shadow_flags] & shadow_layout.constants.at("enabled_mask")) != 0 ? "true" : "false"});
                const auto shadow_size = static_cast<std::uint32_t>(data_word(native::ByteSpan{wire}.subspan(
                    shadow_header + shadow_payload.count_offset, shadow_payload.count_width)));
                std::string shadow_state = "declared_empty";
                if (shadow_size != 0) {
                    diagnostics::Failure shadow_failure;
                    decltype(asset::DataEncoding::read_page) read;
                    const auto bound = open_compressed_sun_shadow(
                        access, header + shadow_header, shadow_payload.offset, shadow_size, read, shadow_failure);
                    shadow_state = bound ? std::format("present, declared_bytes={}", shadow_size) : "unresolved";
                    if (!bound ||
                        !world_compressed_sun_shadow_forest(read, shadow_size, result.record, shadow_failure) ||
                        !world_compressed_sun_shadow_projection(shadow_layout.layout,
                            native::ByteSpan{wire}.subspan(shadow_header, shadow_layout.layout.size),
                            shadow_header,
                            result.record,
                            shadow_failure) ||
                        !world_compressed_sun_shadow_streaming(
                            access, header, wire, read, result.record, shadow_failure, stop)) {
                        if (!asset::isolatable_content_error(shadow_failure.code)) {
                            failure = std::move(shadow_failure);
                            return false;
                        }
                        result.record.diagnostics.push_back({shadow_failure.code, shadow_failure.message});
                    }
                }
                result.record.fields.push_back({shadow_header + static_cast<std::uint32_t>(shadow_payload.count_offset),
                    4,
                    "world_compressed_sun_shadow",
                    std::move(shadow_state)});
                diagnostics::Failure partition_failure;
                if (!world_partition_declarations(access, header, wire, result.record, partition_failure, stop)) {
                    if (!asset::isolatable_content_error(partition_failure.code)) {
                        failure = std::move(partition_failure);
                        return false;
                    }
                    result.record.diagnostics.push_back({partition_failure.code, partition_failure.message});
                }
                diagnostics::Failure water_failure;
                if (!world_water_declarations(access, header, wire, result.record, water_failure, stop)) {
                    if (!asset::isolatable_content_error(water_failure.code)) {
                        failure = std::move(water_failure);
                        return false;
                    }
                    result.record.diagnostics.push_back({water_failure.code, water_failure.message});
                }
                if (!world_ct_sky_declarations(access, header, wire, result.record, failure)) {
                    return false;
                }
                diagnostics::Failure probe_failure;
                if (!world_reflection_probe_declarations(access, header, wire, result.record, probe_failure)) {
                    if (!asset::isolatable_content_error(probe_failure.code)) {
                        failure = std::move(probe_failure);
                        return false;
                    }
                    result.record.diagnostics.push_back({probe_failure.code, probe_failure.message});
                }
                // 03aedc85 和 03aedda2 沿同一反射探针块读取两组类型 21 引用。
                const auto &reflection = *world_layout.child("reflection_probes");
                for (const auto name : {"images_a", "images_b"}) {
                    diagnostics::Failure image_failure;
                    if (world_reflection_probe_images(access,
                            header,
                            wire,
                            reflection.offset,
                            *reflection.element->child(name),
                            result.record,
                            image_failure,
                            stop)) {
                        continue;
                    }
                    if (image_failure.code != "invalid_fastfile" &&
                        !asset::isolatable_content_error(image_failure.code)) {
                        failure = std::move(image_failure);
                        return false;
                    }
                    result.record.diagnostics.push_back({image_failure.code, image_failure.message});
                }
                diagnostics::Failure route_failure;
                if (!world_reflection_probe_routes(access, header, wire, result.record, route_failure, stop)) {
                    if (!asset::isolatable_content_error(route_failure.code)) {
                        failure = std::move(route_failure);
                        return false;
                    }
                    result.record.diagnostics.push_back({route_failure.code, route_failure.message});
                }
                diagnostics::Failure fallback_failure;
                if (!world_fallback_probe_declarations(access, header, wire, result.record, fallback_failure, stop)) {
                    if (!asset::isolatable_content_error(fallback_failure.code)) {
                        failure = std::move(fallback_failure);
                        return false;
                    }
                    result.record.diagnostics.push_back({fallback_failure.code, fallback_failure.message});
                }
            } else if (selected.kind == 40) {
                diagnostics::Failure sky_failure;
                if (!collision_environment_declarations(access, header, wire, result.record, sky_failure, stop)) {
                    if (!asset::isolatable_content_error(sky_failure.code)) {
                        failure = std::move(sky_failure);
                        return false;
                    }
                    result.record.diagnostics.push_back({sky_failure.code, sky_failure.message});
                }
            } else if (selected.kind == 41) {
                diagnostics::Failure light_failure;
                if (!common_map_light_declarations(access, header, wire, result.record, light_failure)) {
                    if (!asset::isolatable_content_error(light_failure.code)) {
                        failure = std::move(light_failure);
                        return false;
                    }
                    result.record.diagnostics.push_back({light_failure.code, light_failure.message});
                }
            } else if (selected.kind == 51) {
                diagnostics::Failure probe_failure;
                if (!zone_reflection_probe_declarations(access, header, result.record, probe_failure, stop)) {
                    if (!asset::isolatable_content_error(probe_failure.code)) {
                        failure = std::move(probe_failure);
                        return false;
                    }
                    result.record.diagnostics.push_back({probe_failure.code, probe_failure.message});
                }
                if (!world_zone_environment_declarations(access, header, result.record, failure)) {
                    return false;
                }
                const auto shadow_field_index = result.record.fields.size();
                diagnostics::Failure shadow_failure;
                if (!world_zone_compressed_sun_shadow(access, header, result.record, shadow_failure)) {
                    if (!asset::isolatable_content_error(shadow_failure.code)) {
                        failure = std::move(shadow_failure);
                        return false;
                    }
                    if (result.record.fields.size() == shadow_field_index) {
                        result.record.fields.push_back({0x98, 8, "zone_compressed_sun_shadow", "unresolved"});
                    }
                    result.record.diagnostics.push_back({shadow_failure.code, shadow_failure.message});
                }
                diagnostics::Failure grid_failure;
                if (!world_zone_neural_light_grid(access, header, result.record, grid_failure, stop)) {
                    if (!asset::isolatable_content_error(grid_failure.code)) {
                        failure = std::move(grid_failure);
                        return false;
                    }
                    result.record.diagnostics.push_back({grid_failure.code, grid_failure.message});
                }
            }
            ObservedRecord projection{access, stop, selected.kind};
            auto data = std::make_shared<asset::DataValue>();
            const auto &sound = source.records.sound_table_layouts();
            const auto *declaration = source.records.text_layouts().root(selected.kind);
            const auto *configured = source.records.root_layout(selected.kind).structured;
            if (configured) {
                declaration = &configured->layout;
            }
            if (selected.kind == 20) {
                declaration = &source.records.shader_layouts().techset;
            }
            if (selected.kind == 140) {
                declaration = &source.records.physics_asset_layouts().ragdoll.root;
            }
            if (const auto *global = sound.global(selected.kind)) {
                declaration = &global->root;
            }
            if (selected.kind == 29) {
                data->value = sound_surface_info(access, header, wire);
            } else if (auto fixed = fixed_root_members(selected.kind, sound, wire, access.position(header))) {
                data->value = std::move(*fixed);
            } else if (!projection.members(header,
                           wire,
                           *data,
                           failure,
                           type.key_offset,
                           declaration ? std::span<const iw_fastfile::SourceWord>{declaration->words}
                                       : std::span<const iw_fastfile::SourceWord>{},
                           configured)) {
                return false;
            }
            if (selected.kind == 115) {
                const BundleLayout layout{source.records.script_layouts()};
                iw_fastfile::ScriptTree<DataAccess, std::size_t, BundleLayout> tree{access, layout, failure, stop};
                asset::DataValue body;
                if (!tree.dictionary(header + layout.source.root.at("data_descriptor"), body, 0)) {
                    return false;
                }
                auto &fields = std::get<asset::DataValue::Object>(data->value);
                result.data_partial = tree.partial;
                result.configuration_field = fields.size();
                fields.push_back({"Properties", std::move(body)});
            }
            result.record.bytes = std::move(wire);
            if (selected.kind != 115) {
                result.data_partial = selected.kind != 59 ||
                    std::ranges::any_of(std::get<asset::DataValue::Object>(data->value), [](const auto &field) {
                    return field.native_role() == asset::DataFieldRole::byte_range ||
                        (field.data.state != asset::DataFieldState::decoded &&
                            field.data.state != asset::DataFieldState::empty_reference);
                });
            }
            result.data = std::move(data);
            output = std::move(result);
            return true;
        }

        bool project_rawfile(const LoadedSource &source,
            const asset::AssetRef &ref,
            const Occurrence &selected,
            asset::SourceRecord &output,
            diagnostics::Failure &failure,
            std::stop_token stop,
            const catalog::IReferences *,
            const native::physics_library::Library *) {
            const auto &layout = source.records.rawfile_layout();
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::size_t header;
            native::Bytes wire(layout.record.size);
            if (!source.header(ref, header, failure) || !source.records.original_header(header, wire, failure)) {
                return false;
            }
            asset::SourceRecord result;
            static_cast<asset::SourceReceipt &>(result) = source.receipt;
            result.asset = ref;
            result.record.logical_key = std::format("{:016x}", selected.key);
            result.record.native_key = result.record.logical_key;
            result.record.type_name = types[selected.kind].name;
            result.record.pool_enum = selected.kind;
            result.record.record_size = static_cast<std::uint32_t>(wire.size());
            result.record.bytes.assign(wire.begin(), wire.end());

            const DataAccess access{source.records};
            const iw_fastfile::NativeData reader{access, header};
            auto fields = reader.fields(wire, layout.record.words);
            auto &slot = iw_fastfile::native_slot(fields, layout.record.at("payload_slot"));
            std::uint32_t compressed, plain;
            if (!native::u32(wire, layout.record.at("compressed_payload_length"), compressed, failure) ||
                !native::u32(wire, layout.record.at("plain_payload_length"), plain, failure)) {
                return false;
            }
            const auto size = layout.stored_size(compressed, plain);
            std::optional<std::size_t> target;
            if (!reader.target(slot, size, target, failure)) {
                return false;
            }
            if (size && !target) {
                failure = {"input_missing", "Missing FF24 RawFile binding"};
                return false;
            }
            native::ByteSpan stored;
            std::uint32_t key;
            if (!native::u32(wire, layout.record.at("storage_type_hash"), key, failure) ||
                (size && !source.records.bytes(*target, size, stored, failure))) {
                return false;
            }
            if (!iw_fastfile::project_file(result,
                    {iw_fastfile::FileStorage::Kind::raw, key, plain, compressed != 0},
                    stored,
                    failure,
                    stop)) {
                return false;
            }
            output = std::move(result);
            return true;
        }

        struct DataRule {
            std::uint32_t kind;
            bool primary;
            decltype(&project_data_record<0>) read;
        };

        constexpr DataRule rules[] = {{0, true, project_data_record<0>},
            {1, true, project_data_record<1>},
            {2, true, project_data_record<2>},
            {3, true, project_data_record<3>},
            {4, true, project_data_record<4>},
            {5, false, project_data_record<5>},
            {6, true, project_data_record<6>},
            {7, false, project_data_record<7>},
            {8, false, project_data_record<8>},
            {9, false, project_data_record<9>},
            {11, false, project_data_record<11>},
            {12, true, project_data_record<12>},
            {14, true, project_data_record<14>},
            {21, false, project_data_record<21>},
            {68, true, project_rawfile},
            {71, true, project_data_record<71>},
            {193, false, project_data_record<193>},
            {200, true, project_data_record<200>}};
    }

    bool zone_probe_fields(const native::serialization::Memory &memory,
        std::size_t zone,
        std::uint32_t partition,
        std::vector<asset::ProviderPayload> &fields,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        asset::RecordData details;
        return world_zone_neural_light_grid(DataAccess{memory}, zone, details, failure, stop, &fields, partition);
    }
    bool data_record_type(std::uint32_t kind) {
        return observed_record_type(kind) || std::ranges::find(rules, kind, &DataRule::kind) != std::end(rules);
    }

    bool primary_data_record_type(std::uint32_t kind) {
        const auto rule = std::ranges::find(rules, kind, &DataRule::kind);
        return observed_record_type(kind) || (rule != std::end(rules) && rule->primary);
    }

    bool observed_record_type(std::uint32_t kind) {
        return kind < types.size() && kind != 66 && types[kind].registered_key &&
            std::ranges::find(rules, kind, &DataRule::kind) == std::end(rules) &&
            native::serialization::SourceState::has_asset_layout(kind);
    }

    bool data_record(const LoadedSource &source,
        const asset::AssetRef &ref,
        const Occurrence &selected,
        asset::SourceRecord &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const catalog::IReferences *references,
        const native::physics_library::Library *reflection) {
        const auto rule = std::ranges::find(rules, selected.kind, &DataRule::kind);
        const auto observed = observed_record_type(selected.kind);
        if (!observed && rule == std::end(rules)) {
            failure = {"unsupported_asset", "FF24 native type has no raw asset rule"};
            return false;
        }
        const auto projected = observed
            ? project_observed_record(source, ref, selected, output, failure, stop, references)
            : rule->read(source, ref, selected, output, failure, stop, references, reflection);
        if (!projected) {
            return false;
        }
        const auto &range = source.records.selected_body_range;
        if (range && range->ordinal == selected.ordinal) {
            output.data_body_range = asset::DataBodyRange{range->begin, range->end, true};
        }
        return true;
    }
}
