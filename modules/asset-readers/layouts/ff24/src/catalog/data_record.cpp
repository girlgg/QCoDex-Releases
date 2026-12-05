#include "records.hpp"
#include "dependencies.hpp"
#include "sound.hpp"
#include "types.hpp"
#include "animation_data.hpp"
#include "../native/images.hpp"
#include "../native/physics_asset.hpp"
#include "../native/physics_library.hpp"
#include "../native/scriptstrings.hpp"
#include "../native/sndasset.hpp"
#include "../native/sun_shadow.hpp"
#include "../native/serialization/rawfile.hpp"
#include "../native/serialization/source_state.hpp"
#include <qcodex/asset_readers/iw_fastfile/physics_asset_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/mayhem_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/native_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_debug_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_pipeline_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_shape_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_sfx_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_vfx_data.hpp>
#include "../native/model_record.hpp"
#include <qcodex/asset_readers/iw_fastfile/surface_topology.hpp>
#include <qcodex/asset_readers/model/encoding.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <array>
#include <bit>
#include <climits>
#include <cmath>
#include <format>

namespace qcodex::asset_readers::ff24::catalog_detail {
    namespace {
        using iw_fastfile::SourceWord;
        /// @brief FF24 全局声音表的已核验行。字段编码来自本类型的原始表及对应消费者。
        constexpr SourceWord volume_modifier_row[] = {
            {"lookup_key", 0, 8, "u64 LE", true}, {"source_value", 8, 4, "f32 LE"}};
        constexpr SourceWord entity_channel_row[] = {{"lookup_key", 0, 8, "u64 LE", true},
            {"counter_bound", 8, 4, "u32 LE"},
            {"selector_0c", 12, 1, "u8"},
            {"selector_0d", 13, 1, "u8"},
            {"gate_0e", 14, 1, "u8"},
            {"gate_0f", 15, 1, "u8"}};
        constexpr SourceWord context_type_row[] = {{"lookup_key", 0, 8, "u64 LE", true},
            {"value_count", 8, 1, "u8"},
            {"first_value_index", 9, 1, "u8"},
            {"candidate_group_gate", 10, 1, "u8"},
            {"candidate_group_priority", 11, 1, "u8"},
            {"candidate_collapse_gate", 12, 1, "u8"}};
        constexpr SourceWord context_value_row[] = {{"lookup_key", 0, 8, "u64 LE", true}, {"type_index", 8, 1, "u8"}};
        constexpr SourceWord whizby_row[] = {{"lookup_key", 0, 8, "u64 LE", true},
            {"first_threshold", 8, 4, "f32 LE"},
            {"second_threshold", 12, 4, "f32 LE"},
            {"third_threshold", 16, 4, "f32 LE"},
            {"value_14", 20, 4, "f32 LE"},
            {"value_18", 24, 4, "f32 LE"},
            {"value_1c", 28, 4, "f32 LE"},
            {"secondary_value_24", 36, 4, "f32 LE"},
            {"secondary_value_28", 40, 4, "f32 LE"},
            {"secondary_value_2c", 44, 4, "f32 LE"},
            {"gate_threshold", 48, 4, "f32 LE"},
            {"secondary_threshold_34", 52, 4, "f32 LE"},
            {"secondary_threshold_38", 56, 4, "f32 LE"},
            {"secondary_threshold_3c", 60, 4, "f32 LE"},
            {"divisor", 64, 4, "f32 LE"},
            {"threshold_44", 68, 4, "f32 LE"}};
        constexpr SourceWord bulletcrack_row[] = {{"lookup_key", 0, 8, "u64 LE", true},
            {"threshold", 8, 4, "f32 LE"},
            {"subtracted_value", 12, 4, "f32 LE"},
            {"value_10", 16, 4, "f32 LE"},
            {"value_14", 20, 4, "f32 LE"},
            {"value_18", 24, 4, "f32 LE"}};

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

            bool material_reference(
                std::size_t row, native::ByteSpan wire, asset::DataValue &output, diagnostics::Failure &failure) const {
                return typed_reference(row, wire, 200, 520, 8, "materialsfxtable token", output, failure);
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
                    16,
                    0,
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
                    types[surface_set ? 8 : 11].size,
                    0,
                    surface_set ? "xmodelsurfs token" : "material token",
                    output,
                    failure,
                    true);
            }

            /// @brief Mayhem 的三个模型槽使用 FF24 kind 9 的布局和稳定发生项。
            bool mayhem_model_reference(
                std::size_t row, native::ByteSpan wire, asset::DataValue &output, diagnostics::Failure &failure) const {
                return typed_reference(row, wire, 9, types[9].size, 0, "xmodel token", output, failure, true);
            }

            /// @brief 只解析原生直接引用，按实际种类核验稳定发生项。
            bool native_asset_reference(std::size_t row,
                native::ByteSpan wire,
                std::uint32_t kind,
                const char *encoding,
                asset::DataValue &output,
                diagnostics::Failure &failure) const {
                return typed_reference(
                    row, wire, kind, types[kind].size, types[kind].key_offset, encoding, output, failure);
            }

            /// @brief 读取 kind 10 复用的 32 B 通知和 8 B 脚本属性序列。
            bool mayhem_notification(const iw_fastfile::NativeData<EventAccess, std::size_t> &reader,
                native::ByteSpan wire,
                asset::DataValue &output,
                diagnostics::Failure &failure,
                std::stop_token stop) const {
                using namespace iw_fastfile;
                constexpr SourceWord layout[] = {{"script_string_index", 0, 4, "u32 LE"},
                    {"parameter_count", 16, 4, "u32 LE"},
                    {"parameters", 24, 8, "8 B parameter[] token", true}};
                auto fields = reader.fields(wire, layout);
                const auto count = static_cast<std::size_t>(data_word(wire.subspan(16, 4)));
                if (!reader.array(native_slot(fields, 24),
                        count,
                        8,
                        stop,
                        failure,
                        [](const auto &row, native::ByteSpan raw, asset::DataValue &value, diagnostics::Failure &) {
                    constexpr SourceWord attribute[] = {
                        {"tag", 0, 4, "u32 LE"}, {"script_string_index", 4, 4, "u32 LE"}};
                    const auto visible = data_word(raw.first(4)) == 1 ? 2u : 1u;
                    value.value = row.fields(raw, std::span{attribute}.first(visible));
                    return true;
                })) {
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
                        auto key = types[kind].fixed_key.value_or(0);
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
                                if (std::ranges::find(record.dependencies, ref) == record.dependencies.end()) {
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
        };

        constexpr SourceWord key_layout[] = {{"registered_asset_key", 0, 8, "u64 LE", true}};
        // kind 10 的 80/56 B 范围来自 structured_gameplay_animation。比较阈值由 48DE3E3 核验。
        constexpr SourceWord mayhem_root[] = {key_layout[0],
            {"model_08", 8, 8, "xmodel token", true},
            {"model_10", 16, 8, "xmodel token", true},
            {"model_count", 24, 4, "u32 LE"},
            {"models", 32, 8, "xmodel[] token", true},
            {"animation_count", 40, 4, "u32 LE"},
            {"animations", 48, 8, "56 B record[] token", true},
            {"mapping_count", 56, 4, "u32 LE"},
            {"mapping", 64, 8, "8 B record[] token", true},
            {"model_10_threshold", 72, 4, "f32 LE"}};
        constexpr SourceWord mayhem_animation[] = {{"data", 0, 8, "descriptor token", true},
            {"count_08", 8, 4, "u32 LE"},
            {"count_0c", 12, 4, "u32 LE"},
            {"ratio_divisor", 16, 4, "f32 LE"},
            {"input_multiplier", 20, 4, "f32 LE"},
            {"notification_count", 24, 4, "u32 LE"},
            {"request_gate", 28, 4, "u32 LE"},
            {"math_gate", 32, 1, "u8"},
            {"data_selector", 33, 1, "u8"},
            {"first_stream_selector", 34, 1, "u8"},
            {"record_factor", 35, 1, "u8"},
            {"second_sample_gate", 37, 1, "u8"},
            {"notifications", 40, 8, "notification[] presence", true},
            {"channels", 48, 8, "descriptor token", true}};
        constexpr SourceWord mayhem_mapping[] = {{"model_index", 0, 4, "u32 LE"}, {"animation_index", 4, 4, "u32 LE"}};
        constexpr SourceWord named_layout[] = {key_layout[0], {"name", 8, 8, "CString token", true}};
        constexpr SourceWord material_layout[] = {key_layout[0],
            {"technique_selector", 16, 4, "u32 LE", true},
            {"binding_count", 24, 1, "u8"},
            {"constant_index_count", 25, 1, "u8"},
            {"image_count", 27, 1, "u8"},
            {"value_count", 28, 1, "u8"},
            {"technique", 32, 8, "asset token", true},
            {"image_bindings", 40, 8, "2 B binding[] token", true},
            {"images", 48, 8, "image[] token", true},
            {"constant_indices", 56, 8, "u16[] token", true},
            {"values", 64, 8, "16 B record[] token", true},
            // 572A5F2 的 type 11 分支按原 32 位描述符索引读取。
            {"descriptor_index", 108, 4, "u32 LE"}};
        constexpr SourceWord image_layout[] = {key_layout[0],
            {"flags", 20, 4, "u32 LE", true},
            {"width", 32, 2, "u16 LE"},
            {"height", 34, 2, "u16 LE"},
            {"depth", 36, 2, "u16 LE"},
            {"array_layers", 38, 2, "u16 LE"},
            {"internal_format", 42, 1, "u8"},
            {"mip_count", 44, 1, "u8"}};
        constexpr SourceWord compute_shader_layout[] = {named_layout[0],
            named_layout[1],
            {"variant_10", 16, 8, "80 B record token", true},
            {"variant_18", 24, 8, "80 B record token", true},
            {"variant_count", 32, 4, "u32 LE"},
            {"variants", 40, 8, "80 B record slot[] token", true}};
        constexpr SourceWord library_shader_layout[] = {named_layout[0],
            named_layout[1],
            {"payload", 24, 8, "bytes token", true},
            {"payload_bytes", 32, 4, "u32 LE"},
            {"record_count", 64, 4, "u32 LE"},
            {"records", 72, 8, "72 B record slot[] token", true}};
        constexpr SourceWord physics_layout[] = {key_layout[0],
            {"material", 8, 1, "u8"},
            {"body_quality", 9, 1, "u8"},
            {"motion_properties", 10, 1, "u8"},
            {"reflection_type", 11, 1, "u8"},
            {"payload_bytes", 12, 4, "u32 LE"},
            {"payload", 16, 8, "TAG0 token", true}};
        constexpr SourceWord string_table_layout[] = {key_layout[0],
            {"column_count", 8, 4, "u32 LE"},
            {"row_count", 12, 4, "u32 LE"},
            {"columns", 24, 8, "column[] token", true}};
        constexpr SourceWord physics_asset_layout[] = {key_layout[0],
            {"payload", 8, 8, "TAG0 token", true},
            {"payload_bytes", 16, 4, "u32 LE"},
            // 0297AA37 按 u32 比较类别值；使用偏移描述名，保留未恢复的原符号边界。
            {"category_18", 24, 4, "u32 LE"},
            {"count_1c", 28, 4, "i32 LE"},
            {"array_28", 40, 8, "array token", true},
            {"array_30", 48, 8, "array token", true},
            {"sfx_a_count", 56, 1, "i8"},
            {"vfx_a_count", 57, 1, "i8"},
            {"sfx_b_count", 58, 1, "i8"},
            {"vfx_b_count", 59, 1, "i8"},
            {"sfx_a", 64, 8, "physicssfxeventasset[] token", true},
            {"vfx_a", 72, 8, "physicsvfxeventasset[] token", true},
            {"sfx_b", 80, 8, "physicssfxeventasset[] token", true},
            {"vfx_b", 88, 8, "physicsvfxeventasset[] token", true},
            {"record_count", 96, 4, "i32 LE"},
            {"records", 104, 8, "32 B record[] token", true},
            // 396c88d / 6511e35 / 5395058 等实际实例路径对这些槽递增、递减。
            // 名称描述存储用途和偏移，不宣称已恢复游戏原符号或具体使用方类别。
            {"runtime_counter_70", 112, 4, "u32 LE", true},
            {"runtime_counter_74", 116, 4, "u32 LE", true},
            {"runtime_counter_78", 120, 4, "u32 LE", true}};

        /** @brief 展开 FF24 物理资产的原生槽，目标按自己的计数和步长组织。 */
        bool physics_asset_fields(const EventAccess &access,
            std::size_t header,
            native::ByteSpan original,
            const native::physics_library::Library *reflection,
            asset::DataValue::Object &fields,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using namespace iw_fastfile;
            fields = physics_fields(original, physics_asset_layout);
            locate_fields(fields, access.position(header));
            auto &payload = physics_slot(fields, 8);
            const auto size = static_cast<std::size_t>(data_word(original.subspan(16, 4)));
            asset::DataReadRule payload_rule{.count_offset = 16,
                .count_width = 4,
                .count = size,
                .stride = 1,
                .alignment = 16,
                .condition = "Nonzero presence slot",
                .offset_base = "Local FastFile payload; TAG0 offsets are relative to their source block"};
            if (!data_word(payload.encoding->bytes)) {
                payload.value = std::monostate{};
                payload.state = asset::DataFieldState::empty_reference;
            } else if (size) {
                std::optional<std::size_t> target;
                if (!access.resolve(header, 8, size, target, failure)) {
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
                    auto value = native::physics_asset::payload_fields(bytes, stop);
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
            for (const std::size_t offset : {40, 48}) {
                const auto element =
                    [offset](std::size_t, native::ByteSpan raw, asset::DataValue &value, diagnostics::Failure &) {
                    if (offset == 40) {
                        // 0297AA3E…0297AA4A 读取原 4 B 类别元素，与 8/9 比较。
                        value.value = data_word(raw);
                    } else {
                        value.value = asset::DataRawRange{raw.size()};
                        value.state = asset::DataFieldState::unknown_bytes;
                    }
                    return true;
                };
                if (!physics_array(access,
                        header,
                        physics_slot(fields, offset),
                        physics_i32(original, 28),
                        4,
                        offset == 40 ? "u32 LE category" : "bytes[4]",
                        element,
                        failure,
                        stop,
                        {.count_offset = 28, .count_width = 4, .alignment = 4})) {
                    return false;
                }
            }
            for (std::size_t index = 0; index < 4; ++index) {
                const bool visual = index % 2 != 0;
                const auto event =
                    [&](std::size_t slot, native::ByteSpan raw, asset::DataValue &value, diagnostics::Failure &issue) {
                    return access.physics_event_reference(slot, raw, visual, value, issue);
                };
                if (!physics_array(access,
                        header,
                        physics_slot(fields, 64 + index * 8),
                        std::bit_cast<std::int8_t>(original[56 + index]),
                        8,
                        visual ? "physicsvfxeventasset token" : "physicssfxeventasset token",
                        event,
                        failure,
                        stop,
                        {.count_offset = 56 + index, .count_width = 1, .alignment = 8})) {
                    return false;
                }
            }
            const auto record =
                [&](std::size_t row, native::ByteSpan raw, asset::DataValue &value, diagnostics::Failure &issue) {
                return physics_effect_record(access, row, raw, value, issue, stop);
            };
            return physics_array(access,
                header,
                physics_slot(fields, 104),
                physics_i32(original, 96),
                32,
                "32 B record",
                record,
                failure,
                stop,
                {.count_offset = 96, .count_width = 4, .alignment = 8});
        }

        /// @brief 从已绑定的 FF24 材质原根读取槽、表和数组，不请求 shader 或渲染准备。
        bool material_data(const EventAccess &access,
            std::size_t header,
            native::ByteSpan wire,
            asset::DataValue::Object &fields,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using namespace iw_fastfile;
            const NativeData bound{access, header};
            const auto decal = data_word(wire.subspan(16, 4)) == 0x00800000;
            auto &technique = native_slot(fields, 32);
            asset::DataValue source_reference;
            if (!access.native_asset_reference(header + 32,
                    wire.subspan(32, 8),
                    decal ? 131 : 20,
                    decal ? "decalvolumematerial token" : "techset token",
                    source_reference,
                    failure)) {
                return false;
            }
            technique = located(with_encoding(std::move(source_reference),
                                    32,
                                    decal ? "decalvolumematerial token" : "techset token",
                                    wire.subspan(32, 8)),
                access.position(header + 32));
            technique.read_rule = std::make_shared<const asset::DataReadRule>(asset::DataReadRule{
                .condition = "u32 at +0x10 equals 0x00800000", .branch = decal ? "decalvolumematerial" : "techset"});
            const auto bindings =
                [](const auto &row, native::ByteSpan bytes, asset::DataValue &value, diagnostics::Failure &) {
                constexpr SourceWord layout[] = {{"binding_key", 0, 1, "u8"}, {"image_slot_index", 1, 1, "u8"}};
                value.value = row.fields(bytes, layout);
                return true;
            };
            const auto images =
                [&](const auto &row, native::ByteSpan bytes, asset::DataValue &value, diagnostics::Failure &issue) {
                return access.native_asset_reference(row.base, bytes, 21, "image token", value, issue);
            };
            const auto index =
                [](const auto &, native::ByteSpan bytes, asset::DataValue &value, diagnostics::Failure &) {
                value = with_encoding({data_word(bytes)}, 0, "u16 LE", bytes);
                return true;
            };
            const auto values =
                [](const auto &, native::ByteSpan bytes, asset::DataValue &value, diagnostics::Failure &) {
                value.value = asset::DataRawRange{bytes.size()};
                value.state = asset::DataFieldState::unknown_bytes;
                return true;
            };
            if (!bound.array(native_slot(fields, 40),
                    wire[24],
                    2,
                    stop,
                    failure,
                    bindings,
                    asset::DataReadRule{.count_offset = 24, .count_width = 1, .alignment = 1}) ||
                !bound.array(native_slot(fields, 48),
                    wire[27],
                    8,
                    stop,
                    failure,
                    images,
                    asset::DataReadRule{.count_offset = 27, .count_width = 1, .alignment = 8}) ||
                !bound.array(native_slot(fields, 56),
                    wire[25],
                    2,
                    stop,
                    failure,
                    index,
                    asset::DataReadRule{.count_offset = 25, .count_width = 1, .alignment = 1}) ||
                !bound.array(native_slot(fields, 64),
                    wire[28],
                    16,
                    stop,
                    failure,
                    values,
                    asset::DataReadRule{.count_offset = 28, .count_width = 1, .alignment = 4})) {
                return false;
            }
            return true;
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
            const auto name =
                [&](const Reader &reader, asset::DataValue::Object &members, diagnostics::Failure &issue) {
                std::string text;
                bool present;
                if (!access.string(reader.base, 8, text, present, issue)) {
                    return false;
                }
                auto &slot = native_slot(members, 8);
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
                                     asset::DataValue::Object &members,
                                     native::ByteSpan bytes,
                                     diagnostics::Failure &issue) {
                const auto size = static_cast<std::size_t>(data_word(bytes.subspan(32, 4)));
                auto &slot = native_slot(members, 24);
                asset::DataReadRule rule{.count_offset = 32,
                    .count_width = 4,
                    .count = size,
                    .stride = 1,
                    .alignment = 4,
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
                constexpr SourceWord layout[] = {
                    named_layout[1], {"payload", 24, 8, "bytes token", true}, {"payload_bytes", 32, 4, "u32 LE"}};
                auto members = reader.fields(bytes, layout);
                if (!name(reader, members, issue) || !payload(reader, members, bytes, issue)) {
                    return false;
                }
                value.value = std::move(members);
                return true;
            };
            if (!name(header_reader, fields, failure)) {
                return false;
            }
            if (library) {
                if (!payload(header_reader, fields, wire, failure)) {
                    return false;
                }
            } else {
                for (const auto offset : {16u, 24u}) {
                    if (!header_reader.array(native_slot(fields, offset),
                            1,
                            80,
                            stop,
                            failure,
                            project,
                            asset::DataReadRule{.alignment = 8})) {
                        return false;
                    }
                }
            }
            const auto indirect =
                [&](const Reader &reader, native::ByteSpan bytes, Value &value, diagnostics::Failure &issue) {
                value = with_encoding({asset::DataSymbol{data_word(bytes), {}}}, 0, "record token", bytes);
                return reader.array(
                    value, 1, library ? 72 : 80, stop, issue, project, asset::DataReadRule{.alignment = 8});
            };
            const auto count_offset = library ? 64u : 32u;
            return header_reader.array(native_slot(fields, library ? 72 : 40),
                static_cast<std::size_t>(data_word(wire.subspan(count_offset, 4))),
                8,
                stop,
                failure,
                indirect,
                asset::DataReadRule{.count_offset = count_offset, .count_width = 4, .alignment = 8});
        }

        std::span<const SourceWord> record_layout(std::uint32_t kind) {
            switch (kind) {
            case 0:
                return physics_layout;
            case 3:
                return physics_asset_layout;
            case 9:
                return native::model_record::model_layout;
            case 11:
                return material_layout;
            case 12:
                return compute_shader_layout;
            case 14:
                return library_shader_layout;
            case 21:
                return image_layout;
            case 71:
                return string_table_layout;
            case 193:
                return native::sndasset::fields;
            default:
                return key_layout;
            }
        }

        /** @brief 投影 FF24 字符串表字典和经原生 getter 核对的行索引。 */
        bool string_table_data(const DataAccess &reader,
            std::size_t header,
            asset::DataValue &output,
            bool &partial,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using Span = std::span<const std::uint8_t>;
            using asset::DataValue;
            Span root;
            if (!reader.bytes(header, 0, 40, root, failure)) {
                return false;
            }
            const auto columns = data_word(root.subspan(8, 4));
            const auto rows = data_word(root.subspan(12, 4));
            // Qt 的表格索引为 int；乘积受该格式自身的列头和 u16 行索引限制。
            if (columns > INT_MAX || rows > UINT16_MAX) {
                failure = {"invalid_content", "String table dimensions exceed the native index range"};
                return false;
            }
            auto result = std::make_shared<asset::DataTable>();
            result->rows = static_cast<std::size_t>(rows);
            std::optional<std::size_t> column_storage;
            if (!reader.resolve(header, 24, columns * 40, column_storage, failure)) {
                return false;
            }
            if (columns && !column_storage) {
                failure = {"invalid_content", "String table has no column storage"};
                return false;
            }
            for (std::size_t column = 0; column < columns; ++column) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto head = reader.at(*column_storage, column * 40, 40);
                Span fields;
                if (!reader.bytes(head, 0, 40, fields, failure)) {
                    return false;
                }
                const auto tag = fields[0];
                const auto count = data_word(fields.subspan(2, 2));
                const auto index_count = data_word(fields.subspan(4, 2));
                const bool strings = tag == 1 || tag == 9 || tag == 10;
                const std::size_t width = tag == 4 ? 1 : tag == 3 || tag == 8 ? 4 : 8;
                const bool supported = strings || (tag >= 2 && tag <= 8);
                asset::DataColumn data{std::format("[{}]", column), {}, {}};
                std::optional<std::size_t> indices, values;
                if (rows > index_count) {
                    failure = {"invalid_content", "String table row count exceeds its column index count"};
                    return false;
                }
                if (supported &&
                    (!reader.resolve(head, 16, rows * 2, indices, failure) ||
                        !reader.resolve(head, 32, count * width, values, failure))) {
                    return false;
                }
                if (!supported) {
                    partial = true;
                    result->columns.push_back(std::move(data));
                    continue;
                }
                if ((rows && !indices) || (count && !values)) {
                    failure = {"invalid_content", "String table column is missing its index or value storage"};
                    return false;
                }
                if (rows) {
                    Span row_indices;
                    if (!reader.bytes(*indices, 0, rows * 2, row_indices, failure)) {
                        return false;
                    }
                    data.indices.reserve(static_cast<std::size_t>(rows));
                    for (std::size_t index = 0; index < rows; ++index) {
                        const auto value = data_word(row_indices.subspan(index * 2, 2));
                        if (value >= count) {
                            failure = {"invalid_content", "String table dictionary index is out of range"};
                            return false;
                        }
                        data.indices.push_back(static_cast<std::uint16_t>(value));
                    }
                }
                data.values.reserve(static_cast<std::size_t>(count));
                for (std::size_t index = 0; index < count; ++index) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto offset = index * width;
                    if (strings) {
                        std::string value;
                        bool present;
                        if (!reader.string(*values, offset, value, present, failure)) {
                            return false;
                        }
                        data.values.push_back(present ? DataValue{std::move(value)} : DataValue{});
                        continue;
                    }
                    Span bytes;
                    if (!reader.bytes(*values, offset, width, bytes, failure)) {
                        return false;
                    }
                    const auto word = data_word(bytes);
                    switch (tag) {
                    case 2:
                        data.values.push_back(DataValue{std::bit_cast<std::int64_t>(word)});
                        break;
                    case 3:
                        data.values.push_back(
                            DataValue{double(std::bit_cast<float>(static_cast<std::uint32_t>(word)))});
                        break;
                    case 4:
                        data.values.push_back(word <= 1 ? DataValue{word != 0} : DataValue{word});
                        break;
                    default:
                        data.values.push_back(DataValue{asset::DataSymbol{word, {}}});
                        break;
                    }
                }
                result->columns.push_back(std::move(data));
            }
            output.value = std::shared_ptr<const asset::DataTable>(std::move(result));
            return true;
        }

        namespace physics = native::physics_library;
        namespace tag0 = native::tag0;
        using asset::DataValue;

        DataValue symbol(std::uint64_t number) {
            return {asset::DataSymbol{number, {}}};
        }

        /// @brief 投影 FF24 kind 4 的固定头，使用已核对的粒子积分器消费布局。
        DataValue::Object physics_pipeline_fields(native::ByteSpan root) {
            using iw_fastfile::pipeline_float;
            using iw_fastfile::with_encoding;
            const auto flag = [root](const char *name, std::size_t offset) {
                const auto bytes = root.subspan(offset, 1);
                return asset::DataField{name, with_encoding({std::uint64_t(bytes.front())}, offset, "u8", bytes)};
            };
            const auto key = root.first(8);
            const auto capacity = root.subspan(0x08, 4);
            // FF24 RVA 0x0586B283 比较粒子容量，随后按有符号条件跳转。
            const auto count = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(data_word(capacity)));
            // FF24 的粒子体接触路径在 RVA 0x05EA47A3 和 0x05EA477C 消费摩擦与恢复系数。
            DataValue::Object fields{{"registered_asset_key", with_encoding(symbol(data_word(key)), 0, "u64 LE", key)},
                {"particle_capacity", with_encoding({std::int64_t(count)}, 0x08, "i32 LE", capacity)},
                pipeline_float(root, "friction", 0x0c),
                pipeline_float(root, "restitution", 0x10),
                flag("particle_particle_collider_enabled", 0x14),
                flag("use_custom_body_contact_report_threshold", 0x15),
                iw_fastfile::source_alignment_padding(0x16, root.subspan(0x16, 2)),
                pipeline_float(root, "body_contact_report_threshold", 0x18),
                flag("suppress_rotational_state", 0x1c),
                iw_fastfile::source_alignment_padding(0x1d, root.subspan(0x1d, 3))};
            // FF24 RVA 0x039AC660 按 +0x20 选择原生积分器。
            iw_fastfile::append_pipeline_integrator(fields, root, 0x20);
            return fields;
        }

        /// @brief FF24 从 TAG0 的 TYPE/ITEM 定位已有形状及其原比例。
        bool physics_shape_record(const EventAccess &access,
            std::size_t header,
            native::ByteSpan original,
            asset::DataValue &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using namespace iw_fastfile;
            constexpr SourceWord layout[] = {{"registered_asset_key", 0, 8, "u64 LE", true},
                {"payload_bytes", 8, 4, "u32 LE"},
                // 32 位长度结束后，按 8 B 对齐载荷引用。
                {"", 12, 4, "bytes", false, true},
                {"tag0_payload", 16, 8, "TAG0 token", true},
                {"shape_tuple_cache", 24, 8, "runtime slot", true},
                {"sound_alias_key", 32, 8, "u64 LE", true},
                {"materialsfxtable", 40, 8, "materialsfxtable token", true}};
            auto fields = source_words(original.first(48), layout);
            asset::DataValue material;
            if (!access.material_reference(header + 40, original.subspan(40, 8), material, failure)) {
                return false;
            }
            fields.back().data =
                with_encoding(std::move(material), 40, "materialsfxtable token", original.subspan(40, 8));
            // 0x586bfff 读取 contact.impulse，0x586c2d2 将插值结果交给音频音高参数。
            constexpr std::array floats{
                "event_impulse_min", "event_impulse_max", "pitch_multiplier_min", "pitch_multiplier_max"};
            for (std::size_t i = 0; i < floats.size(); ++i) {
                const auto at = 48 + 4 * i;
                fields.push_back(source_float(floats[i], original.subspan(at, 4), at));
            }
            for (const auto &[name, at] :
                {std::pair{"event_min_interval_ms", 64u}, {"event_trigger_count_limit", 68u}}) {
                const auto raw = original.subspan(at, 4);
                fields.push_back({name,
                    with_encoding({std::int64_t(std::bit_cast<std::int32_t>(std::uint32_t(data_word(raw))))},
                        at,
                        "i32 LE",
                        raw)});
            }
            constexpr std::array direction{"drag_axis_x", "drag_axis_y", "drag_axis_z", "drag_axis_weight"};
            for (std::size_t i = 0; i < direction.size(); ++i) {
                const auto at = 72 + 4 * i;
                fields.push_back(source_float(direction[i], original.subspan(at, 4), at));
            }
            const auto size = data_word(original.subspan(8, 4));
            std::optional<std::size_t> target;
            if (!access.resolve(header, 16, size, target, failure)) {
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
                if (base > doc.data.size() || doc.data.size() - base < 32) {
                    return invalid_shape(failure, "FF24 physics shape tuple array descriptors are truncated");
                }
                std::uint32_t shape_array = 0, scale_array = 0;
                if (!native::tag0::referenced_item(doc, base, shape_array, failure) ||
                    !native::tag0::referenced_item(doc, base + 16, scale_array, failure)) {
                    return false;
                }
                if (!shape_array || !scale_array) {
                    return invalid_shape(failure, "FF24 physics shape tuple has no source arrays");
                }
                const auto &items = doc.items[shape_array];
                const auto &scales = doc.items[scale_array];
                if (items.count != scales.count || native::tag0::type_extent(doc, items.type) != 8 ||
                    native::tag0::type_extent(doc, scales.type) != 4 || doc.types[scales.type].name != "float") {
                    return invalid_shape(failure, "FF24 physics shape ITEM array extents disagree");
                }
                // hkArray 控制字保留盘面值，读取元素仍使用 TAG0 ITEM 的数量和偏移。
                asset::DataValue::Object array_fields;
                for (const auto &[name, at] : {std::pair{"shapes", base + 0x08}, std::pair{"scales", base + 0x18}}) {
                    const auto size_bytes = doc.data.subspan(at, 4);
                    const auto size_word = static_cast<std::uint32_t>(data_word(size_bytes));
                    const auto capacity_bytes = doc.data.subspan(at + 4, 4);
                    array_fields.push_back({std::format("{}.m_size", name),
                        with_encoding(
                            {std::int64_t(std::bit_cast<std::int32_t>(size_word))}, at, "i32 LE · DATA", size_bytes)});
                    array_fields.push_back({std::format("{}.m_capacityAndFlags", name),
                        with_encoding({asset::DataSymbol{data_word(capacity_bytes), {}}},
                            at + 4,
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
                    if (!native::tag0::referenced_item(doc, items.offset + i * 8, id, failure)) {
                        return false;
                    }
                    if (!id || doc.items[id].count != 1) {
                        return invalid_shape(failure, "FF24 physics shape ITEM is not a single object");
                    }
                    const auto &item = doc.items[id];
                    const auto &name = doc.types[item.type].name;
                    const std::uint32_t kind = name == "hknpConvexShape" ? 0
                        : name == "hknpCylinderShape"                    ? 3
                        : name == "hknpBoxShape"                         ? 5
                                                                         : 255;
                    const auto extent = native::tag0::type_extent(doc, item.type);
                    if (!extent || *extent < 120 || doc.data[item.offset + 24] != kind) {
                        return invalid_shape(
                            failure, "FF24 physics shape dynamic type does not match its declared object");
                    }
                    const ShapeObject view{.flag_layout = ShapeFlagLayout::ff24,
                        .kind = kind,
                        .index = i,
                        .offset = item.offset,
                        .extent = *extent,
                        .hull = 0x40,
                        .radius = 0x20,
                        .properties = 0x30,
                        .user_data = 0x28,
                        .penetration = 0x70,
                        .expansion = 0,
                        .mutation_signals = 0,
                        .scale_offset = scales.offset + i * 4};
                    if (!append_physics_shape(doc.data, view, preview, shapes, access.record.data_partial, failure)) {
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
            auto &slot = native_slot(fields, 16);
            asset::DataReadRule rule{.count_offset = 12,
                .count_width = 4,
                .count = static_cast<std::size_t>(data_word(original.subspan(12, 4))),
                .stride = 1,
                .alignment = 16,
                .condition = "TAG0 selectors: first nonzero at +0x09, +0x08, +0x0a, +0x0b",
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
                if (physics::read_source(original, raw, library, issue, stop)) {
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
            // native/xanim.cpp 和 serialization/structured_animation.cpp 共用的原生偏移。
            constexpr SourceWord layout[] = {{"registered_asset_key", 0, 8, "u64 LE", true},
                {"bone_identifiers", 0x08, 8, "u32 identifier[] token", true},
                {"frame_indices", 0x10, 8, "presence token", true},
                {"notifications", 0x18, 8, "notification[32 B] token", true},
                {"delta_tracks", 0x20, 8, "presence token", true},
                {"primary_channels", 0x28, 8, "presence token", true},
                {"channel_mappings", 0x30, 8, "u16[] token", true},
                {"index_count", 0x40, 4, "u32 LE"},
                {"framerate", 0x44, 4, "f32 LE"},
                {"seconds_reciprocal", 0x48, 4, "f32 LE"},
                {"byte_pool_count", 0x4c, 4, "u32 LE"},
                {"short_pool_count", 0x50, 2, "u16 LE"},
                {"int_pool_count", 0x52, 2, "u16 LE"},
                {"numframes", 0x56, 2, "u16 LE"},
                {"channel_count", 0x58, 2, "u16 LE"},
                {"mapping_count", 0x5a, 2, "u16 LE"},
                {"channel_count_class_0", 0x5e, 2, "u16 LE"},
                {"channel_count_class_1", 0x60, 2, "u16 LE"},
                {"channel_count_class_2", 0x62, 2, "u16 LE"},
                {"channel_count_class_3", 0x64, 2, "u16 LE"},
                {"channel_count_class_4", 0x66, 2, "u16 LE"},
                {"channel_count_class_5", 0x68, 2, "u16 LE"},
                {"channel_count_class_6", 0x6a, 2, "u16 LE"},
                {"channel_count_class_7", 0x6c, 2, "u16 LE"},
                {"channel_count_class_8", 0x6e, 2, "u16 LE"},
                {"bone_identifier_count", 0x70, 2, "u16 LE"},
                {"notification_count", 0x72, 1, "u8"},
                {"secondary_identifier_count", 0x76, 2, "u16 LE"},
                {"secondary_identifiers", 0x78, 8, "presence token", true},
                {"secondary_values", 0x80, 8, "presence token", true},
                {"byte_pool_start", 0x88, 4, "u32 LE"},
                {"short_pool_start", 0x8c, 4, "u32 LE"},
                {"int_pool_start", 0x90, 4, "u32 LE"},
                {"short_offsets", 0x98, 8, "u32[] token", true},
                {"byte_offsets", 0xa0, 8, "u32[] token", true},
                {"stream_count", 0xac, 1, "u8"},
                {"channel_bitmap", 0xb0, 8, "u32[] token", true},
                {"bitmap_word_count", 0xb8, 4, "u32 LE"},
                {"bitmap_bit_count", 0xbc, 4, "u32 LE"},
                {"stream_flags", 0xc0, 1, "u8", true},
                {"stream_records", 0xc8, 8, "stream[16 B] token", true}};
            auto fields = iw_fastfile::source_words(root, layout);
            const bool external = (root[0xc0] & 1) != 0;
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
                    if (slot == 0x18) {
                        const auto script_index = data_word(row.first(4));
                        if (script_index < reader.memory.scriptstrings.size() &&
                            reader.memory.scriptstrings[static_cast<std::size_t>(script_index)]) {
                            row_fields[0].data.value = asset::DataSymbol{
                                script_index, *reader.memory.scriptstrings[static_cast<std::size_t>(script_index)]};
                        }
                        auto &parameters = std::ranges::find_if(row_fields, [](const auto &field) {
                            return field.data.encoding->offset == 24;
                        })->data;
                        const auto count = static_cast<std::size_t>(data_word(row.subspan(16, 4)));
                        if (!iw_fastfile::source_array(reader,
                                *rows + index * stride,
                                24,
                                count,
                                8,
                                parameters,
                                failure,
                                stop,
                                [&](std::size_t, auto raw, DataValue &value, diagnostics::Failure &) {
                            constexpr SourceWord layout[] = {
                                {"tag", 0, 4, "u32 LE", true}, {"value", 4, 4, "u32 LE", true}};
                            auto fields = iw_fastfile::source_words(raw, layout);
                            const auto name = data_word(raw.subspan(4, 4));
                            if (data_word(raw.first(4)) == 1 && name < reader.memory.scriptstrings.size() &&
                                reader.memory.scriptstrings[name]) {
                                fields[1].data.value = asset::DataSymbol{name, *reader.memory.scriptstrings[name]};
                            }
                            value.value = std::move(fields);
                            return true;
                        })) {
                            return false;
                        }
                    }
                    if (slot == 0xc8 && !external) {
                        const auto wire = row.first(8);
                        auto &resident = row_fields[0].data;
                        if (!data_word(wire)) {
                            resident.value = std::monostate{};
                        } else {
                            const auto size = static_cast<std::size_t>(data_word(row.subspan(8, 4)));
                            std::optional<std::size_t> data;
                            if (size) {
                                if (!reader.resolve(*rows + index * stride, 0, size, data, failure)) {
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
            constexpr SourceWord notifications[] = {{"script_string_index", 0, 4, "u32 LE"},
                {"normalized_frame", 4, 4, "f32 LE"},
                {"backlink", 8, 4, "u32 LE"},
                {"flags", 12, 4, "u32 LE", true},
                {"parameter_count", 16, 4, "u32 LE"},
                {"parameters", 24, 8, "8 B parameter[] token", true}};
            const SourceWord streams[] = {{external ? "resource_key" : "resident_bytes",
                                              0,
                                              8,
                                              external ? "u64 resource key" : "presence token",
                                              true},
                {external ? "word_08" : "resident_size", 8, 4, "u32 LE"}};
            if (!table(0x08, data_word(root.subspan(0x70, 2)), 4, identifiers) ||
                !table(0x18, root[0x72], 32, notifications) || !table(0xc8, root[0xac], 16, streams)) {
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
        constexpr SourceWord root_layout[] = {{"registered_asset_key", 0, 8, "u64 LE", true},
            {"surfaces", 8, 8, "surface array token", true},
            {"geometry_stream_key", 0x10, 8, "u64 LE", true},
            // 04DB6EB0 将 root+0x10 作为 key_ref；04DB8880 在 key_ref+8 写入 u32/u16/u16 查找缓存。
            {"stream_cache_entry_index", 0x18, 4, "u32 LE"},
            {"stream_cache_archive_slot", 0x1c, 2, "u16 LE"},
            {"stream_cache_registration_tag", 0x1e, 2, "u16 LE"},
            {"shared_buffer", 0x20, 8, "buffer token", true},
            {"surface_count", 0x28, 2, "u16 LE"},
            {"alignment_padding", 0x2a, 2, "bytes", false, true},
            {"bone_mask_0", 0x2c, 4, "u32 LE", true},
            {"bone_mask_1", 0x30, 4, "u32 LE", true},
            {"bone_mask_2", 0x34, 4, "u32 LE", true},
            {"bone_mask_3", 0x38, 4, "u32 LE", true},
            {"bone_mask_4", 0x3c, 4, "u32 LE", true},
            {"bone_mask_5", 0x40, 4, "u32 LE", true},
            {"bone_mask_6", 0x44, 4, "u32 LE", true},
            {"bone_mask_7", 0x48, 4, "u32 LE", true},
            {"alignment_padding", 0x4c, 4, "bytes", false, true}};
        constexpr SourceWord surface_layout[] = {{"flags", 0, 2, "u16 LE", true},
            {"base_triangle_count", 2, 2, "u16 LE"},
            {"base_cluster_count", 4, 2, "u16 LE"},
            {"total_cluster_count", 6, 2, "u16 LE"},
            {"base_vertex_count", 8, 4, "u32 LE"},
            {"index_byte_count", 0x0c, 4, "u32 LE"},
            {"rigid_count", 0x12, 1, "u8"},
            {"subdivision_count", 0x13, 1, "u8"},
            {"runtime_word_0x14", 0x14, 4, "u32 LE", true},
            {"vertex_count", 0x18, 4, "u32 LE"},
            {"triangle_count", 0x1c, 4, "u32 LE"},
            // 03759BF2 读取匹配键低 u32；数量折叠值另占高 u32，不推定键生成算法。
            {"geometry_match_word", 0x20, 4, "u32 LE"},
            {"skin_group_1_vertices", 0x24, 2, "u16 LE"},
            {"skin_group_2_vertices", 0x26, 2, "u16 LE"},
            {"skin_group_3_vertices", 0x28, 2, "u16 LE"},
            {"skin_group_4_vertices", 0x2a, 2, "u16 LE"},
            {"skin_group_5_vertices", 0x2c, 2, "u16 LE"},
            {"skin_group_6_vertices", 0x2e, 2, "u16 LE"},
            {"skin_group_7_vertices", 0x30, 2, "u16 LE"},
            {"skin_group_8_vertices", 0x32, 2, "u16 LE"},
            {"skin_byte_count", 0x34, 4, "u32 LE"},
            {"auxiliary_stream_byte_count", 0x38, 4, "u32 LE"},
            {"position_scale", 0x3c, 4, "f32 LE"},
            {"position_offset", 0x40, 4, "u32 LE"},
            {"uv_offset", 0x44, 4, "u32 LE"},
            {"frame_offset", 0x48, 4, "u32 LE"},
            {"cluster_lookup_offset", 0x4c, 4, "u32 LE"},
            {"cluster_table_offset", 0x50, 4, "u32 LE"},
            {"index_bits_offset", 0x54, 4, "u32 LE"},
            {"color_offset", 0x58, 4, "u32 LE"},
            {"stream_offset_0x5c", 0x5c, 4, "u32 LE", true},
            {"stream_offset_0x60", 0x60, 4, "u32 LE", true},
            {"stream_offset_0x64", 0x64, 4, "u32 LE", true},
            {"stream_offset_0x68", 0x68, 4, "u32 LE", true},
            {"skin_offset", 0x6c, 4, "u32 LE"},
            {"auxiliary_stream_offset", 0x70, 4, "u32 LE", true},
            {"alignment_padding", 0x74, 4, "bytes", false, true},
            {"shared_buffer", 0x78, 8, "buffer token", true},
            {"rigid_groups", 0x80, 8, "array token", true},
            {"subdivision", 0x88, 8, "array token", true},
            {"bone_mask_0", 0x90, 4, "u32 LE", true},
            {"bone_mask_1", 0x94, 4, "u32 LE", true},
            {"bone_mask_2", 0x98, 4, "u32 LE", true},
            {"bone_mask_3", 0x9c, 4, "u32 LE", true},
            {"bone_mask_4", 0xa0, 4, "u32 LE", true},
            {"bone_mask_5", 0xa4, 4, "u32 LE", true},
            {"bone_mask_6", 0xa8, 4, "u32 LE", true},
            {"bone_mask_7", 0xac, 4, "u32 LE", true},
            {"bounds_center_x", 0xb0, 4, "f32 LE"},
            {"bounds_center_y", 0xb4, 4, "f32 LE"},
            {"bounds_center_z", 0xb8, 4, "f32 LE"},
            {"bounds_half_size_x", 0xbc, 4, "f32 LE"},
            {"bounds_half_size_y", 0xc0, 4, "f32 LE"},
            {"bounds_half_size_z", 0xc4, 4, "f32 LE"},
            {"rigid_bounds", 0xc8, 8, "array token", true},
            {"blend_shape", 0xd0, 8, "descriptor token", true},
            {"alignment_padding", 0xd8, 8, "bytes", false, true}};
        constexpr SourceWord buffer_layout[] = {{"inline_data", 0, 8, "buffer token", true},
            {"byte_count", 8, 4, "u32 LE"},
            {"flags", 0x0c, 1, "u8", true},
            {"alignment_padding", 0x0d, 3, "bytes", false, true}};
        constexpr SourceWord rigid_layout[] = {{"joint", 0, 2, "u16 LE"},
            {"vertex_count", 2, 2, "u16 LE"},
            {"triangle_start", 4, 2, "u16 LE"},
            {"triangle_count", 6, 2, "u16 LE"},
            {"cluster_start", 8, 2, "u16 LE"},
            {"cluster_count", 10, 2, "u16 LE"}};
        constexpr SourceWord subdivision_layout[] = {{"additional_vertex_count", 0x0, 4, "u32 LE"},
            {"base_vertex_count", 0x4, 4, "u32 LE"},
            {"additional_triangle_count", 0x8, 4, "u32 LE"},
            {"base_triangle_count", 0xc, 4, "u32 LE"},
            {"additional_cluster_count", 0x10, 2, "u16 LE"},
            {"base_cluster_count", 0x12, 2, "u16 LE"},
            {"face_count", 0x14, 4, "u32 LE"},
            {"quad_count", 0x18, 4, "u32 LE"},
            {"face_points_bytes", 0x1c, 4, "u32 LE"},
            {"edge_count", 0x20, 4, "u32 LE"},
            {"edge_partition_1_end", 0x24, 4, "u32 LE"},
            {"edge_partition_2_end", 0x28, 4, "u32 LE"},
            {"vertex_count", 0x2c, 4, "u32 LE"},
            {"fixed_vertex_record_count", 0x30, 4, "u32 LE"},
            {"vertex_points_bytes", 0x34, 4, "u32 LE"},
            {"normal_count", 0x38, 4, "u32 LE"},
            {"normals_bytes", 0x3c, 4, "u32 LE"},
            {"facePoints", 0x40, 8, "data token", true},
            {"edgePoints", 0x48, 8, "data token", true},
            {"vertexPoints", 0x50, 8, "data token", true},
            {"normals", 0x58, 8, "data token", true},
            {"face_points_runtime_handle", 0x60, 4, "u32 LE", true},
            {"edge_points_runtime_handle", 0x64, 4, "u32 LE", true},
            {"vertex_points_runtime_handle", 0x68, 4, "u32 LE", true},
            {"normals_runtime_handle", 0x6c, 4, "u32 LE", true}};
        constexpr SourceWord blend_layout[] = {{"controls", 0, 8, "array token", true},
            {"buffer_offset", 8, 4, "u32 LE"},
            {"byte_count", 0xc, 4, "u32 LE"},
            {"control_count", 0x10, 2, "u16 LE"},
            {"model_weight_count", 0x12, 2, "u16 LE"},
            {"vertex_count_0", 0x14, 2, "u16 LE"},
            {"vertex_count_1", 0x16, 2, "u16 LE"},
            {"vertex_count_2", 0x18, 2, "u16 LE"},
            {"control_bound", 0x1a, 2, "u16 LE"},
            // 03B25D05 / 03ADFBB0：16 B 对齐、32 B 描述；末个 u16 结束于 0x1c。
            {"alignment_padding", 0x1c, 4, "bytes", false, true}};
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
                std::array<std::uint8_t, 32> wire;
                auto bytes = std::span(wire).first(size);
                if (!reader.original(*target, bytes, failure)) {
                    return false;
                }
                field.value = source_words(bytes, layout);
            } else {
                field.value = std::monostate{};
            }
            return true;
        };
        auto fields = source_words(original, root_layout);
        if (!descriptor(header, 0x20, 16, buffer_layout, slot(fields, "shared_buffer"))) {
            return false;
        }
        const auto count = data_word(original.subspan(0x28, 2));
        std::optional<std::size_t> target;
        if (!reader.resolve(header, 8, count * 224, target, failure)) {
            return false;
        }
        asset::DataValue::Array surfaces;
        for (std::size_t i = 0; target && i < count; ++i) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto at = *target + i * 224;
            std::array<std::uint8_t, 224> wire;
            if (!reader.original(at, wire, failure)) {
                return false;
            }
            auto surface = NativeData{reader, at}.fields(wire, surface_layout);
            if (!descriptor(at, 0x78, 16, buffer_layout, slot(surface, "shared_buffer")) ||
                !descriptor(at, 0xd0, 32, blend_layout, slot(surface, "blend_shape"))) {
                return false;
            }
            for (const auto &[name, offset, stride, length] : {std::tuple{"rigid_groups", 0x80u, 12u, wire[0x12]},
                     std::tuple{"subdivision", 0x88u, 112u, wire[0x13]},
                     std::tuple{"rigid_bounds", 0xc8u, 12u, wire[0x12]}}) {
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
                    std::array<std::uint8_t, 112> row;
                    auto bytes = std::span(row).first(stride);
                    if (!reader.original(*array + n * stride, bytes, failure)) {
                        return false;
                    }
                    if (offset == 0x80) {
                        records.push_back({source_words(bytes, rigid_layout)});
                    } else if (offset == 0x88) {
                        auto values =
                            NativeData{reader, reader.at(*array, n * stride, stride)}.fields(bytes, subdivision_layout);
                        const auto word = [&](std::size_t at) {
                            return data_word(bytes.subspan(at, 4));
                        };
                        const SurfaceTopologyLayout topology{word(4),
                            word(0),
                            word(0x14),
                            word(0x18),
                            word(0x20),
                            word(0x2c),
                            word(0x30),
                            word(0x38),
                            {0x40, 0x40 + 8, 0x40 + 16, 0x40 + 24},
                            {word(0x1c) & ~std::size_t{3},
                                std::size_t(static_cast<std::uint32_t>(word(0x20)) * 2u) * 4,
                                word(0x34) & ~std::size_t{3},
                                word(0x3c) & ~std::size_t{3}}};
                        if (!surface_topology(
                                reader, reader.at(*array, n * stride, stride), topology, values, failure, stop)) {
                            return false;
                        }
                        records.push_back({std::move(values)});
                    } else {
                        asset::DataValue::Object components;
                        for (std::size_t component = 0; component < 6; ++component) {
                            const auto raw = bytes.subspan(component * 2, 2);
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
                            components.push_back({std::format("component_{}", component),
                                with_encoding(std::move(number), component * 2, "binary16 LE", raw)});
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
        if (!reader.bytes(header, 0, types[kind].size, bytes, failure)) {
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
        } else {
            fields = iw_fastfile::NativeData{reader, header}.fields(original, record_layout(kind));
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
            const auto bind = [&access](const Reader &row,
                                  std::size_t offset,
                                  auto wire,
                                  std::uint32_t kind,
                                  asset::DataValue &value,
                                  diagnostics::Failure &issue) {
                constexpr auto &layout = native::model_record::layout;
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
            if (!iw_fastfile::project_model_data(Reader{reader, header},
                    original,
                    native::model_record::layout,
                    bind,
                    result.lease,
                    *data,
                    failure,
                    stop)) {
                return false;
            }
            fields = std::move(std::get<asset::DataValue::Object>(data->value));
            result.record.bytes = original;
        }
        if (kind == 9) {
            std::string name;
            bool present;
            if (!reader.string(header, 8, name, present, failure)) {
                return false;
            }
            fields[1].data.value = present ? asset::DataValue{std::move(name)}.value : asset::DataValue{}.value;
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
            const bool projected = kind == 1
                ? iw_fastfile::physics_sfx_data(
                      access, header, original, true, *data, result.data_partial, failure, stop)
                : iw_fastfile::physics_vfx_data(access, header, original, *data, result.data_partial, failure, stop);
            if (!projected) {
                return false;
            }
        } else if (kind == 4) {
            result.record.bytes = original;
            auto pipeline = physics_pipeline_fields(original);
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
            if (!iw_fastfile::physics_debug_data(reader, header, original, true, *data, failure, stop)) {
                return false;
            }
        } else if (kind == 7) {
            result.record.bytes = original;
            if (!xanim_record_fields(reader, header, original, *data, failure, stop)) {
                return false;
            }
            result.data_partial = true;
        } else if (kind == 10) {
            result.record.bytes = original;
            std::optional<ReferenceCandidates> candidates;
            if (references) {
                candidates.emplace(source, ref, *references, stop);
            }
            const EventAccess access{{source.records}, candidates ? &*candidates : nullptr, result};
            using namespace iw_fastfile;
            constexpr MayhemLayout layout{mayhem_root, mayhem_animation, mayhem_mapping, 32, true, true, 64, 4, 2};
            const MayhemProjection<EventAccess, std::size_t> projection{access, layout, result.lease, stop};
            if (!projection.project({access, header}, original, *data, failure)) {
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
            constexpr std::size_t count = 64, stride = 8;
            const auto wire = native::ByteSpan(original).subspan(8);
            const auto root_position = reader.position(header);
            auto table_position = root_position;
            if (table_position) {
                table_position->offset += 8;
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
            fields.erase(fields.begin() + 1, fields.end());
            auto table = iw_fastfile::with_encoding({std::move(aliases)}, 8, "u64 LE[64]", wire);
            table.read_rule = std::make_shared<const asset::DataReadRule>(asset::DataReadRule{
                .count = count, .stride = stride, .offset_base = "Fixed inline table", .target = table_position});
            fields.push_back({"surface_sound_alias_keys", std::move(table)});
            iw_fastfile::locate_fields(fields, root_position);
            data->value = std::move(fields);
        } else if (kind == 71) {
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
        /// @brief kind 28 的本地96B行。原始成员位于已证对齐范围，偏移来自同一登记对象的消费者。
        constexpr SourceWord occlusion_row[] = {{"f32_at_08", 8, 4, "f32 LE", false, false, true},
            {"f32_at_0c", 12, 4, "f32 LE", false, false, true},
            {"f32_at_10", 16, 4, "f32 LE", false, false, true},
            {"f32_at_14", 20, 4, "f32 LE", false, false, true},
            {"f32_at_18", 24, 4, "f32 LE", false, false, true},
            {"f32_at_1c", 28, 4, "f32 LE", false, false, true},
            {"f32_at_20", 32, 4, "f32 LE", false, false, true},
            {"f32_at_24", 36, 4, "f32 LE", false, false, true},
            {"f32_at_28", 40, 4, "f32 LE", false, false, true},
            {"f32_at_2c", 44, 4, "f32 LE", false, false, true},
            {"f32_at_30", 48, 4, "f32 LE", false, false, true},
            {"f32_at_34", 52, 4, "f32 LE", false, false, true},
            {"f32_at_38", 56, 4, "f32 LE", false, false, true},
            {"f32_at_3c", 60, 4, "f32 LE", false, false, true},
            {"f32_at_40", 64, 4, "f32 LE", false, false, true},
            {"f32_at_44", 68, 4, "f32 LE", false, false, true},
            {"f32_at_48", 72, 4, "f32 LE", false, false, true},
            {"f32_at_4c", 76, 4, "f32 LE", false, false, true},
            {"f32_at_50", 80, 4, "f32 LE", false, false, true},
            {"f32_at_54", 84, 4, "f32 LE", false, false, true},
            {"query_mode", 88, 1, "u8"}};

        std::span<const SourceWord> sound_global_row(std::uint32_t kind, std::size_t slot, std::size_t stride) {
            switch (kind) {
            case 22:
                return slot == 16 && stride == 16 ? std::span{volume_modifier_row} : std::span<const SourceWord>{};
            case 23:
                return slot == 8 && stride == 16 ? std::span{entity_channel_row} : std::span<const SourceWord>{};
            case 24:
                if (stride == 16) {
                    if (slot == 0) {
                        return context_type_row;
                    }
                    if (slot == 8) {
                        return context_value_row;
                    }
                }
                return {};
            case 25:
                return slot == 0 && stride == 72 ? std::span{whizby_row} : std::span<const SourceWord>{};
            case 26:
                return slot == 0 && stride == 32 ? std::span{bulletcrack_row} : std::span<const SourceWord>{};
            case 28:
                return slot == 0 && stride == 96 ? std::span{occlusion_row} : std::span<const SourceWord>{};
            default:
                return {};
            }
        }

        /// @brief kind 29 的独立固定根。0592fef0 路径在同一 singleton 中按24B步长取行。
        asset::DataValue::Object sound_surface_info(
            const EventAccess &access, std::size_t root, native::ByteSpan wire) {
            using namespace iw_fastfile;
            constexpr SourceWord fields[] = {{"interpolation_start", 8, 4, "f32 LE"},
                {"interpolation_end", 12, 4, "f32 LE"},
                {"distance_divisor", 16, 4, "f32 LE"}};
            constexpr std::size_t stride = 24;
            asset::DataValue::Array rows;
            rows.reserve(wire.size() / stride);
            for (std::size_t offset = 0; offset < wire.size(); offset += stride) {
                auto members = source_words(wire.subspan(offset, stride), fields);
                locate_fields(members, access.position(root + offset));
                rows.push_back({std::move(members)});
            }
            auto value = with_encoding({std::move(rows)}, 0, "24 B record[64]", wire);
            const auto position = access.position(root);
            value.read_rule =
                std::make_shared<const asset::DataReadRule>(asset::DataReadRule{.count = wire.size() / stride,
                    .stride = stride,
                    .offset_base = "Inline at root +0x0",
                    .target = position});
            asset::DataValue::Object result{{"records", std::move(value)}};
            locate_fields(result, position);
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

        /// @brief FF24 声道映射的两个原位布局由根 +8 的实际存储字节选择。
        asset::DataValue::Object speaker_map_fields(
            native::ByteSpan wire, std::optional<asset::DataPosition> position) {
            using namespace iw_fastfile;
            constexpr SourceWord gate{"fixed_coefficients_gate", 8, 1, "u8"};
            constexpr SourceWord geometry[] = {key_layout[0],
                gate,
                {"geometric_inputs", 12, 48, "16 B record[3]"},
                {"vector_transform_selector", 60, 1, "u8"}};
            constexpr SourceWord channels[] = {key_layout[0],
                gate,
                {"one_input_two_outputs", 12, 8, "f32 LE[1][2]"},
                {"two_inputs_two_outputs", 20, 16, "f32 LE[2][2]"},
                {"one_input_six_outputs", 36, 24, "f32 LE[1][6]"},
                {"two_inputs_six_outputs", 60, 48, "f32 LE[2][6]"},
                {"one_input_eight_outputs", 108, 32, "f32 LE[1][8]"},
                {"two_inputs_eight_outputs", 140, 64, "f32 LE[2][8]"},
                {"one_input_sixteen_outputs", 204, 64, "f32 LE[1][16]"},
                {"two_inputs_sixteen_outputs", 268, 128, "f32 LE[2][16]"}};
            constexpr SourceWord vector[] = {{"component_0", 0, 4, "f32 LE"},
                {"component_1", 4, 4, "f32 LE"},
                {"component_2", 8, 4, "f32 LE"},
                {"output3_factor", 12, 4, "f32 LE"}};
            constexpr std::string_view coefficient_names[] = {"output_0",
                "output_1",
                "output_2",
                "output_3",
                "output_4",
                "output_5",
                "output_6",
                "output_7",
                "output_8",
                "output_9",
                "output_10",
                "output_11",
                "output_12",
                "output_13",
                "output_14",
                "output_15"};
            if (!wire[8]) {
                auto fields = source_words(wire, geometry);
                native_slot(fields, 12) = inline_rows(wire,
                    12,
                    48,
                    16,
                    vector,
                    position,
                    "16 B record[3]",
                    "+0x08 is zero; one single-input record followed by two paired-input records");
                locate_fields(fields, position);
                return fields;
            }
            std::array<SourceWord, 16> coefficients;
            for (std::size_t i = 0; i < coefficients.size(); ++i) {
                coefficients[i] = SourceWord{coefficient_names[i], i * 4, 4, "f32 LE"};
            }
            auto fields = source_words(wire, channels);
            constexpr std::size_t output_counts[] = {2, 2, 6, 6, 8, 8, 16, 16};
            for (std::size_t i = 0; i < std::size(output_counts); ++i) {
                const auto &layout = channels[i + 2];
                const auto count = output_counts[i];
                native_slot(fields, layout.offset) = inline_rows(wire,
                    layout.offset,
                    layout.width,
                    count * 4,
                    std::span(coefficients).first(count),
                    position,
                    std::string(layout.format),
                    "+0x08 is nonzero");
            }
            locate_fields(fields, position);
            return fields;
        }

        /// @brief FF24 固定对象的已证编码，跳过提交源本身没有布局依据的字节。
        std::optional<asset::DataValue::Object> fixed_root_members(
            std::uint32_t kind, native::ByteSpan wire, std::optional<asset::DataPosition> position) {
            using namespace iw_fastfile;
            constexpr SourceWord rumble_fields[] = {
                key_layout[0], {"points", 8, 128, "8 B record[16]"}, {"point_count", 136, 2, "u16 LE"}};
            constexpr SourceWord point[] = {{"abscissa", 0, 4, "f32 LE"}, {"ordinate", 4, 4, "f32 LE"}};
            constexpr SourceWord sound_event[] = {key_layout[0],
                {"alias_key", 8, 8, "u64 LE", true},
                {"context_hash_selector", 16, 1, "u8"},
                {"byte_11", 17, 1, "u8", false, false, true},
                {"byte_12", 18, 1, "u8", false, false, true},
                {"byte_13", 19, 1, "u8", false, false, true},
                {"byte_14", 20, 1, "u8", false, false, true},
                {"word_18", 24, 8, "u64 LE", true, false, true},
                {"byte_20", 32, 1, "u8", false, false, true}};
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
            constexpr SourceWord sound_preset[] = {key_layout[0], {"submix_lookup_key", 8, 8, "u64 LE", true}};
            asset::DataValue::Object fields;
            switch (kind) {
            case 91:
                fields = source_words(wire, rumble_fields);
                native_slot(fields, 8) = inline_rows(
                    wire, 8, 128, 8, point, position, "8 B record[16]", "The u16 at +0x88 selects the active prefix");
                break;
            case 188:
                fields = source_words(wire, sound_event);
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
                return speaker_map_fields(wire, position);
            case 245:
                fields = source_words(wire, sound_preset);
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

            bool members(std::size_t base,
                native::ByteSpan wire,
                asset::DataValue &output,
                diagnostics::Failure &failure,
                std::optional<std::size_t> key_offset = {}) {
                using namespace iw_fastfile;
                using asset::DataFieldState;
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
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
                if (parents.empty() && kind == 50) {
                    if (auto name = observed.find(8); name != observed.end() && name->second.kind == Kind::cstring) {
                        name->second.name = "name";
                    }
                }
                if (parents.empty() && kind == 22) {
                    observed.insert_or_assign(
                        0, Field{.kind = Kind::floating_point, .width = 4, .name = "ratio_divisor"});
                    observed.insert_or_assign(
                        4, Field{.kind = Kind::floating_point, .width = 4, .name = "ratio_numerator"});
                }
                if (parents.empty() && kind == 55) {
                    observed.insert_or_assign(16, Field{.kind = Kind::floating_point, .width = 4});
                    observed.insert_or_assign(
                        20, Field{.kind = Kind::floating_point, .width = 4, .name = "weighted_divisor_parameter"});
                    observed.insert_or_assign(24, Field{.kind = Kind::floating_point, .width = 4});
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
                    if (offset > end) {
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
                        if (!reference(Reader{access, base}, raw, field, value, issue)) {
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
                if (end < wire.size()) {
                    result.push_back(source_range("Bytes", end, wire.subspan(end)));
                }
                if (!node_variant.empty()) {
                    const auto selector = data_word(wire.subspan(8, 4));
                    asset::DataValue variant;
                    if (!members(base + wire.size(), node_variant, variant, failure)) {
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
                parents.pop_back();
                locate_fields(result, access.position(base));
                output.value = std::move(result);
                return true;
            }

            bool reference(const Reader &reader,
                native::ByteSpan raw,
                const Field &field,
                asset::DataValue &slot,
                diagnostics::Failure &failure) {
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
                if (field.kind == Kind::array) {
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
                    if (!access.native_asset_reference(
                            reader.base + offset, raw, field.asset_kind, "asset token", target, failure)) {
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
                const auto position = access.position(*target);
                if (position && position->stream == 11) {
                    slot.state = DataFieldState::initialization;
                    rule.target = position;
                    rule.stream = position->stream;
                    rule.branch = "Stream 11 initialization";
                    slot.read_rule = std::make_shared<const asset::DataReadRule>(std::move(rule));
                    return true;
                }
                const auto row_layout =
                    parents.size() == 1 ? sound_global_row(kind, offset, field.stride) : std::span<const SourceWord>{};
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
                if (backed && std::ranges::find(parents, *target) == parents.end()) {
                    return reader.array(slot,
                        field.count,
                        field.stride,
                        stop,
                        failure,
                        [&](const Reader &row, native::ByteSpan bytes, asset::DataValue &value, auto &issue) {
                        return members(row.base, bytes, value, issue);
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

        /** @brief 统计原始 World 表面所选的分区，保留空引用对应的使用量。 */
        bool world_partition_declarations(const DataAccess &access,
            std::size_t header,
            native::ByteSpan wire,
            asset::RecordData &record,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            // 原始 World 的 40 B 表面指向 128 B 绘制描述，描述 +16 选择 World 的分区槽。
            constexpr std::size_t maximum_zones = 1536;
            const auto surface_count = static_cast<std::uint32_t>(data_word(wire.subspan(192, 4)));
            const auto draw_count = static_cast<std::uint32_t>(data_word(wire.subspan(200, 4)));
            const auto zone_count = static_cast<std::uint32_t>(data_word(wire.subspan(5660, 4)));
            if (zone_count > maximum_zones) {
                failure = {"invalid_content", "FF24 World zone count exceeds the native slot array"};
                return false;
            }
            if (!surface_count) {
                return true;
            }
            const auto surface_bytes = std::size_t(surface_count) * 40;
            const auto draw_bytes = std::size_t(draw_count) * 128;
            std::optional<std::size_t> surfaces, draws;
            if (!access.resolve(header, 304, surface_bytes, surfaces, failure) ||
                !access.resolve(header, 360, draw_bytes, draws, failure)) {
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
            std::array<std::uint32_t, maximum_zones> uses{};
            for (std::size_t n = 0; n < surface_count; ++n) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto index = data_word(surface_rows.subspan(n * 40 + 12, 4));
                if (index >= draw_count) {
                    failure = {"invalid_content", "FF24 World surface selects an invalid draw index"};
                    return false;
                }
                const auto zone = data_word(draw_rows.subspan(static_cast<std::size_t>(index) * 128 + 16, 4));
                if (zone >= zone_count) {
                    failure = {"invalid_content", "FF24 World draw selects an invalid zone index"};
                    return false;
                }
                ++uses[static_cast<std::size_t>(zone)];
            }
            for (std::uint32_t zone = 0; zone < zone_count; ++zone) {
                if (uses[zone]) {
                    record.fields.push_back({5664 + 8 * zone,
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
            constexpr std::uint32_t slot = 0x1540, header_bytes = 216, tile_slot = 104, tile_bytes = 48;
            const auto token = data_word(wire.subspan(slot, 8));
            std::optional<std::size_t> water;
            const bool resolved = access.memory.resolve_asset(header + slot, 148, header_bytes, water, failure);
            if (!resolved || !water) {
                record.fields.push_back({slot,
                    8,
                    "world_water_system",
                    std::format("token=0x{:016x}, {}", token, !resolved || token ? "unresolved" : "absent")});
                return resolved;
            }
            native::ByteSpan water_header;
            if (!access.bytes(*water, 0, header_bytes, water_header, failure)) {
                return false;
            }
            record.fields.push_back({slot,
                8,
                "world_water_system",
                std::format("token=0x{:016x}, bound_key=0x{:016x}", token, data_word(water_header.first(8)))});
            const auto count = data_word(water_header.subspan(72, 4));
            record.fields.push_back({72, 4, "world_water_tile_count", std::to_string(count)});
            if (!count) {
                return true;
            }
            std::optional<std::size_t> tiles;
            if (!access.resolve(*water, tile_slot, count * tile_bytes, tiles, failure)) {
                return false;
            }
            if (!tiles) {
                failure = {"missing_dependency", "FF24 WaterSystem tile table is unbound"};
                return false;
            }
            native::ByteSpan rows;
            if (!access.bytes(*tiles, 0, count * tile_bytes, rows, failure)) {
                return false;
            }
            std::uint32_t white_count = 0, selector_4000_count = 0;
            for (std::size_t row = 0; row < count; ++row) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto selector = data_word(rows.subspan(row * tile_bytes + 20, 2));
                white_count += selector == UINT16_MAX;
                selector_4000_count += selector == 0x4000u;
            }
            record.fields.push_back({20, 2, "world_water_code_white_coverage_tiles", std::to_string(white_count)});
            record.fields.push_back({20, 2, "world_water_4000_coverage_tiles", std::to_string(selector_4000_count)});
            return true;
        }

        /** @brief 核对普通 World 的原反射探针 SH 记录范围，保留原探针数量及物化字节数。 */
        bool world_reflection_probe_declarations(const DataAccess &access,
            std::size_t header,
            native::ByteSpan wire,
            asset::RecordData &record,
            diagnostics::Failure &failure) {
            constexpr std::uint32_t count_slot = 0x814, rows_slot = 0x888;
            // 055070aa–05507104 将原探针计数乘四，按每行 36 B 提交原记录。
            const auto count = data_word(wire.subspan(count_slot, 4));
            const auto token = data_word(wire.subspan(rows_slot, 8));
            record.fields.push_back({count_slot, 4, "world_reflection_probe_count", std::to_string(count)});
            const auto expected_bytes = count * 4 * 36;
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
        std::string world_image_header_description(native::ByteSpan header) {
            return std::format(", key={:016x}, flags=0x{:08x}, width={}, height={}, layers={}, format={}, mips={}",
                data_word(header.first<8>()),
                data_word(header.subspan(20, 4)),
                data_word(header.subspan(32, 2)),
                data_word(header.subspan(34, 2)),
                data_word(header.subspan(38, 2)),
                header[42],
                header[44]);
        }

        /** @brief 报告原 Scene CB3 使用的天空间接光图像槽及原块图启用值。 */
        bool world_ct_sky_declarations(const DataAccess &access,
            std::size_t header,
            native::ByteSpan wire,
            asset::RecordData &record,
            diagnostics::Failure &failure) {
            constexpr std::uint32_t image_type = 21;
            // 05721251–05721400 以 World 图像槽写入前向 space2 的 t13–t18。
            constexpr std::array images{std::pair{0x640u, "CTSkyLightDetailMask"},
                std::pair{0x648u, "CTSkyLightHeightMap"},
                std::pair{0x650u, "CTSkyLightSVDCoefficient"},
                std::pair{0x658u, "CTSkyLightSVDBasis"},
                std::pair{0x7c8u, "CTSkyLightBlockIndirection"},
                std::pair{0x7d0u, "CTSkyLightBlockAtlas"}};
            for (const auto &[slot, name] : images) {
                const auto token = data_word(wire.subspan(slot, 8));
                std::optional<std::size_t> image;
                diagnostics::Failure problem;
                if (token &&
                    !access.memory.resolve_asset(header + slot, image_type, types[image_type].size, image, problem)) {
                    if (problem.code != "invalid_fastfile" && !asset::isolatable_content_error(problem.code)) {
                        failure = std::move(problem);
                        return false;
                    }
                    record.diagnostics.push_back({problem.code, problem.message});
                }
                auto value = std::format("source={}, token=0x{:016x}", name, token);
                if (image) {
                    native::ByteSpan fields;
                    if (!access.bytes(*image, 0, types[image_type].size, fields, failure)) {
                        return false;
                    }
                    value += world_image_header_description(fields);
                    value += std::format(", depth={}", data_word(fields.subspan(36, 2)));
                } else {
                    value += token ? ", unresolved" : ", absent";
                }
                record.fields.push_back({slot, 8, "world_ct_sky_image_reference", std::move(value)});
            }
            const auto block_enable =
                std::bit_cast<float>(static_cast<std::uint32_t>(data_word(wire.subspan(0x740, 4))));
            record.fields.push_back({0x740,
                4,
                "world_ct_sky_block_enable",
                std::format("value={}, source_state={}", block_enable, block_enable > 0.f ? "enabled" : "disabled")});
            return true;
        }

        /** @brief 按 World 声明的原顺序读取反射探针块中的图像引用和可用图像头。 */
        bool world_reflection_probe_images(const DataAccess &access,
            std::size_t header,
            native::ByteSpan wire,
            std::uint32_t count_slot,
            std::uint32_t table_slot,
            asset::RecordData &record,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            constexpr std::uint32_t image_type = 21, reference_size = 8;
            const auto count = static_cast<std::uint32_t>(data_word(wire.subspan(count_slot, 4)));
            const auto token = data_word(wire.subspan(table_slot, reference_size));
            std::optional<std::size_t> table;
            if (count && !access.resolve(header, table_slot, std::size_t{count} * reference_size, table, failure)) {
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
            if (!access.bytes(*table, 0, std::size_t{count} * reference_size, refs, failure)) {
                return false;
            }
            for (std::uint32_t i = 0; i < count; ++i) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto offset = std::size_t{i} * reference_size;
                const auto image_token = data_word(refs.subspan(offset, reference_size));
                std::optional<std::size_t> image;
                diagnostics::Failure image_failure;
                if (image_token &&
                    !access.memory.resolve_asset(
                        *table + offset, image_type, types[image_type].size, image, image_failure)) {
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
                    if (!access.bytes(*image, 0, types[image_type].size, image_header, failure)) {
                        return false;
                    }
                    value += world_image_header_description(image_header);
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
            constexpr std::size_t probe_stride = 52, descriptor_stride = 244, route_stride = 16, pair_stride = 4;
            const auto split_world = wire[0x810] != 0;
            const auto probe_count = data_word(wire.subspan(0x814, 4));
            const auto descriptor_count = data_word(wire.subspan(0x868, 4));
            const auto route_count = data_word(wire.subspan(0x878, 4));
            record.fields.push_back({0x810,
                1,
                "world_reflection_probe_source_mode",
                std::format("partitioned={}, descriptors={}, candidate_routes={}",
                    split_world,
                    descriptor_count,
                    route_count)});
            std::optional<std::size_t> probes, descriptors, routes;
            native::ByteSpan probe_rows, descriptor_rows, route_rows;
            if (!reflection_probe_rows(access, header, 0x828, probe_count, probe_stride, probes, probe_rows, failure) ||
                !reflection_probe_rows(access,
                    header,
                    0x870,
                    descriptor_count,
                    descriptor_stride,
                    descriptors,
                    descriptor_rows,
                    failure) ||
                !reflection_probe_rows(access, header, 0x880, route_count, route_stride, routes, route_rows, failure)) {
                return false;
            }
            // 056a30da–056a3118 选择原探针 52 B 行，低 16 位用于图像号，分区槽取原字的高 12 位。
            for (std::uint32_t index = 0; index < probe_count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto row = probe_rows.subspan(std::size_t{index} * probe_stride, probe_stride);
                const auto address = static_cast<std::uint32_t>(data_word(row.subspan(0x30, 4)));
                const auto zone = address >> 20;
                record.fields.push_back({0x828,
                    static_cast<std::uint32_t>(probe_stride),
                    "world_reflection_probe_octahedron_address",
                    std::format("probe={}, image={}, partition={}, address=0x{:08x}, multiplier_row={}",
                        index,
                        address & 0xffffu,
                        split_world && zone != 0xfffu ? std::to_string(zone) : "world",
                        address,
                        data_word(row.subspan(0x2c, 2)))});
            }
            // 056a1fa1 和 056a10c8 用候选号选常驻 244 B 描述，再从 +0x20 取所属探针。
            for (std::uint32_t index = 0; index < descriptor_count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto row = descriptor_rows.subspan(std::size_t{index} * descriptor_stride, descriptor_stride);
                const auto half_extent_x =
                    std::bit_cast<float>(static_cast<std::uint32_t>(data_word(row.subspan(0x64, 4))));
                record.fields.push_back({0x870,
                    static_cast<std::uint32_t>(descriptor_stride),
                    "world_reflection_probe_descriptor",
                    std::format("descriptor={}, probe={}, priority={}, flags=0x{:02x}, candidate={}",
                        index,
                        data_word(row.subspan(0x20, 2)),
                        row[0x22],
                        row[0x23],
                        (row[0x23] & 0xa0u) == 0 && half_extent_x > 0.f)});
            }
            // 056a15de–056a162c 从每个 16 B 候选首个配对取得分区与分区内描述号。
            for (std::uint32_t index = 0; index < route_count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto offset = std::size_t{index} * route_stride;
                const auto count = data_word(route_rows.subspan(offset, 2));
                std::optional<std::size_t> pairs;
                native::ByteSpan entries;
                if (!reflection_probe_rows(access, *routes + offset, 8, count, pair_stride, pairs, entries, failure)) {
                    return false;
                }
                auto value = std::format("candidate={}, pairs={}", index, count);
                if (count) {
                    value += std::format(", first_partition={}, first_descriptor={}",
                        data_word(entries.first(2)),
                        data_word(entries.subspan(2, 2)));
                }
                record.fields.push_back({0x880,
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
            std::optional<std::size_t> header;
            if (!access.resolve(zone, 0x88, 32, header, failure)) {
                return false;
            }
            if (!header) {
                record.fields.push_back({0x88, 8, "zone_reflection_probe_source", "absent"});
                return true;
            }
            native::ByteSpan source;
            if (!access.bytes(*header, 0, 32, source, failure)) {
                return false;
            }
            const auto count = data_word(source.first(2));
            const auto image_count = data_word(source.subspan(4, 4));
            record.fields.push_back({0x88,
                8,
                "zone_reflection_probe_source",
                std::format("descriptors={}, images={}", count, image_count)});
            std::optional<std::size_t> ids, descriptors, images;
            native::ByteSpan id_rows, descriptor_rows, image_rows;
            // 056a3c30–056a3c42 读取 +0x08 的候选号；056a3c7b 和 056a3118 分别消费 +0x10 和 +0x18。
            if (!reflection_probe_rows(access, *header, 8, count, 2, ids, id_rows, failure) ||
                !reflection_probe_rows(access, *header, 16, count, 244, descriptors, descriptor_rows, failure) ||
                !reflection_probe_rows(access, *header, 24, image_count, 32, images, image_rows, failure)) {
                return false;
            }
            for (std::size_t index = 0; index < image_count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto row = image_rows.subspan(index * 32, 32);
                const auto length = data_word(row.subspan(16, 4));
                const auto flags = data_word(row.subspan(12, 4));
                if (flags & 0x80000000u) {
                    asset::ImageData image;
                    diagnostics::Failure problem;
                    if (native::read_partition_reflection_probe(
                            access.memory, *images + index * 32, {}, {}, image, problem, stop)) {
                        record.fields.push_back({0x88,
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
                    const auto key = data_word(row.subspan(8, 8));
                    record.fields.push_back({0x88,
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
            constexpr std::uint32_t base_slot = 0x780, count_slot = 0x800, table_slot = 0x808, stride = 64;
            // 056f2538–056f2594：按原 World 状态取 64 B 行，索引越界使用内联 29 个半精度字段。
            record.fields.push_back(iw_fastfile::fallback_probe_field(
                wire.subspan(base_slot).first<58>(), base_slot, "world_fallback_probe_base", "inline"));
            const auto count_bits = static_cast<std::uint32_t>(data_word(wire.subspan(count_slot, 4)));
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
                const auto offset = row * stride;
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
            constexpr std::uint32_t row_extent = 104;
            const auto count = std::uint32_t(wire[32]);
            record.fields.push_back({32, 1, "collision_environment_row_count", std::to_string(count)});
            if (!count) {
                return true;
            }
            std::optional<std::size_t> table;
            if (!access.resolve(header, 24, count * row_extent, table, failure)) {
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
                const auto groups = data_word(row.subspan(52, 2));
                const auto material = data_word(row.subspan(72, 8));
                const auto timeline = data_word(row.subspan(96, 8));
                record.fields.push_back({offset + 52,
                    2,
                    "collision_environment_sky",
                    std::format("row={}, convex_groups={}, material_token=0x{:016x}, timeline_token=0x{:016x}",
                        index,
                        groups,
                        material,
                        timeline)});
                // 05728398 / 02fecd94 从已选环境行消费原一字节主方向光选择器。
                record.fields.push_back({offset + 54,
                    1,
                    "collision_environment_light_selector",
                    std::format("row={}, selector={}", index, std::uint32_t(row[54]))});
            }
            return true;
        }

        /** @brief 报告 FF24 状态体和供原采样着色器读取的十个缓冲范围。 */
        bool world_zone_neural_light_grid(const DataAccess &access,
            std::size_t zone,
            asset::RecordData &record,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            constexpr std::uint32_t slot = 0x60;
            std::optional<std::size_t> root;
            if (!access.resolve(zone, slot, 0x90, root, failure)) {
                return false;
            }
            if (!root) {
                record.fields.push_back({slot, 8, "zone_neural_light_grid", "absent"});
                return true;
            }
            native::ByteSpan fields;
            if (!access.bytes(*root, 0, 0x90, fields, failure)) {
                return false;
            }
            const auto word = [&](std::size_t offset) {
                return static_cast<std::uint32_t>(data_word(fields.subspan(offset, 4)));
            };
            const auto number = [&](std::size_t offset) {
                return std::bit_cast<float>(word(offset));
            };
            // 05482672 / 05481d41–05481d57 从原网格头按光照状态查询指针表。
            const auto count = word(0x80);
            if (count > UINT32_MAX / 8) {
                failure = {"invalid_content", "FF24 neural light grid state count exceeds its source extent"};
                return false;
            }
            record.fields.push_back(
                {slot, 8, "zone_neural_light_grid", std::format("present, declared_states={}", count)});
            if (fields[0]) {
                // 05482715–05482724 使用原网格头的点替代回退探针复制。
                record.fields.push_back({4,
                    12,
                    "zone_neural_light_grid_authored_point",
                    std::format("{}, {}, {}", number(4), number(8), number(12))});
            } else {
                record.fields.push_back({0, 1, "zone_neural_light_grid_authored_point", "author_disabled"});
            }
            if (!count) {
                return true;
            }
            std::optional<std::size_t> states;
            if (!access.resolve(*root, 0x88, std::size_t(count) * 8, states, failure)) {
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
                if (!access.resolve(*states, index * 8, 0x88, state, failure)) {
                    return false;
                }
                if (!state) {
                    record.fields.push_back({index * 8, 8, "zone_neural_light_grid_state", "empty"});
                    continue;
                }
                if (!access.bytes(*state, 0, 0x88, fields, failure)) {
                    return false;
                }
                record.fields.push_back({index * 8,
                    8,
                    "zone_neural_light_grid_state",
                    std::format("state={}, cells={}x{}x{}, cell_shift={}, cb4_reg4_x={}",
                        index,
                        word(0x28),
                        word(0x2c),
                        word(0x30),
                        word(0x34),
                        number(0x24))});
                // 05482a1f–05482ace 选择原组的九个描述，05481f6f 绑定独立的 t9。
                constexpr std::uint32_t descriptor_bytes = 9 * 16;
                const auto payload_size = word(0x50);
                const auto points = word(0x44);
                if (points > UINT32_MAX / 32) {
                    failure = {"invalid_content", "FF24 neural light grid t9 exceeds its source extent"};
                    return false;
                }
                const auto point_bytes = points * 32;
                std::optional<std::size_t> descriptors, payload, probes;
                if (!access.resolve(*state, 0x58, descriptor_bytes, descriptors, failure) ||
                    (payload_size && !access.resolve(*state, 0x60, payload_size, payload, failure)) ||
                    (point_bytes && !access.resolve(*state, 0x78, point_bytes, probes, failure))) {
                    return false;
                }
                if (!descriptors || (payload_size && !payload) || (point_bytes && !probes)) {
                    failure = {"missing_dependency", "FF24 neural light grid has an unbound source buffer"};
                    return false;
                }
                if (!access.bytes(*descriptors, 0, descriptor_bytes, fields, failure)) {
                    return false;
                }
                for (std::uint32_t binding = 0; binding < 9; ++binding) {
                    const auto begin = binding * 16;
                    const auto offset = word(begin + 4);
                    const auto stride = word(begin + 8);
                    const auto elements = word(begin + 12);
                    const auto size = std::uint64_t(stride) * elements;
                    if (offset > payload_size || size > payload_size - offset || (elements && !stride)) {
                        failure = {"invalid_content", "FF24 neural light grid buffer exceeds its source allocation"};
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
                            word(begin))});
                }
                record.fields.push_back({0,
                    point_bytes,
                    "zone_neural_light_grid_buffer",
                    std::format("state={}, t9, stride=32, count={}", index, points)});
            }
            return true;
        }

        /** @brief 报告分区中三个环境子体的存在和原始声明数量。 */
        bool world_zone_environment_declarations(
            const DataAccess &access, std::size_t zone, asset::RecordData &record, diagnostics::Failure &failure) {
            struct Field {
                std::uint32_t slot, extent, count_offset;
                std::string_view role;
            };
            // 03aef120 的分区头和三个内嵌子体。图集遍历由 03aeb900 确认，烘焙表由 03aeb490 确认。
            constexpr Field fields[]{{80, 3856, 0, "zone_surface_lightmaps"},
                {128, 128, 8, "zone_baked_lighting"},
                {144, 96, 0, "zone_static_decals"}};
            for (const auto &field : fields) {
                std::optional<std::size_t> target;
                diagnostics::Failure detail;
                std::string value = "absent";
                if (!access.resolve(zone, field.slot, field.extent, target, detail)) {
                    if (!asset::isolatable_content_error(detail.code)) {
                        failure = std::move(detail);
                        return false;
                    }
                    value = "unresolved";
                    record.diagnostics.push_back({detail.code,
                        localization::Text(std::format("FF24 World zone field 0x{:x}: ", field.slot)) +
                            detail.message});
                } else if (target) {
                    native::ByteSpan bytes;
                    if (!access.bytes(*target, 0, field.extent, bytes, failure)) {
                        return false;
                    }
                    std::uint32_t count = 0;
                    if (field.slot == 80) {
                        for (std::size_t layer = 0; layer < 32; ++layer) {
                            const auto row = 16 + layer * 120;
                            if (bytes[row] == 0 && bytes[row + 40] == 0 && bytes[row + 80] == 0) {
                                continue;
                            }
                            ++count;
                            record.fields.push_back({static_cast<std::uint32_t>(row),
                                120,
                                "zone_surface_lightmap_layer_formats",
                                std::format("layer={}, weight={}, lighting={}, direction={}",
                                    layer,
                                    bytes[row],
                                    bytes[row + 40],
                                    bytes[row + 80])});
                        }
                    } else {
                        count = static_cast<std::uint32_t>(data_word(bytes.subspan(field.count_offset, 4)));
                    }
                    value = count ? std::format("present, declared_count={}", count) : "declared_empty";
                }
                record.fields.push_back({field.slot, 8, std::string(field.role), std::move(value)});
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
        bool world_compressed_sun_shadow_projection(native::ByteSpan header,
            std::uint32_t header_offset,
            asset::RecordData &record,
            diagnostics::Failure &failure) {
            std::array<std::array<float, 4>, 3> projection;
            float span;
            if (!native::sun_shadow_projection(header, projection, span, failure)) {
                return false;
            }
            const auto &[u, v, depth] = projection;
            record.fields.push_back({header_offset + 0x34,
                0x20,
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
                                failure = {"invalid_content", "FF24 compressed sun shadow tree points outside its original buffer"};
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
            record.fields.push_back(
                {8, 4, "world_compressed_sun_shadow_moment_texel_size", std::format("inverse_extent={}", inverse_extent)});
            record.fields.push_back({20,
                8,
                "world_compressed_sun_shadow_moment_depth_range",
                std::format("depth_high={}, inverse_depth_span={}", depth_high, inverse_depth_span)});
            return true;
        }

        /** @brief 展示 036fcfe0 发布的分区静态日光阴影来源。 */
        bool world_zone_compressed_sun_shadow(const DataAccess &access,
            std::size_t zone,
            asset::RecordData &record,
            diagnostics::Failure &failure) {
            std::optional<native::SunShadowZone> shadow;
            if (!native::read_sun_shadow_zone(access.memory, zone, shadow, failure)) {
                return false;
            }
            const auto state = !shadow ? "absent" : !shadow->declared_bytes ? "declared_empty" :
                std::format("present, declared_bytes={}", shadow->declared_bytes);
            record.fields.push_back({0x98, 8, "zone_compressed_sun_shadow", state});
            if (shadow) {
                for (std::size_t row = 0; row < shadow->roots.size(); ++row) {
                    const auto &root = shadow->roots[row];
                    record.fields.push_back({static_cast<std::uint32_t>(row * 4),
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
            if (!(header[0x4764] & 2u)) {
                return true;
            }
            const auto count = static_cast<std::uint32_t>(data_word(header.subspan(5660, 4)));
            if (count > 1536) {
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
                if (!access.memory.resolve_asset(world + 5664 + i * 8, 51, 376, zone, failure)) {
                    return false;
                }
                if (!zone) {
                    continue;
                }
                native::ByteSpan name;
                if (!access.bytes(*zone, 0, 8, name, failure)) {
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
            record.fields.push_back({5660,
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
            constexpr auto count_offset = 0x6cu;
            constexpr auto stride = 200u;
            constexpr auto id_slot = 0xf8u;
            const auto count = static_cast<std::uint32_t>(data_word(wire.subspan(count_offset, 4)));
            if (count > UINT32_MAX / stride) {
                failure = {"resource_limit", "FF24 ComMap light table exceeds native record coordinates"};
                return false;
            }
            data.fields.push_back({count_offset, 4, "com_map_authored_light_count", std::to_string(count)});
            if (count == 0) {
                return true;
            }
            std::optional<std::size_t> ids;
            if (!access.resolve(header, id_slot, count * 2, ids, failure)) {
                return false;
            }
            if (!ids) {
                failure = {"missing_dependency", "FF24 ComMap light IDs are absent"};
                return false;
            }
            for (const auto slot : {0x70u, 0xf0u}) {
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
                data.fields.push_back(iw_fastfile::common_map_light_table_field(rows, slot, stride, 0, 0x18));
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
            const auto &type = types[selected.kind];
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
            std::optional<ReferenceCandidates> candidates;
            if (references) {
                candidates.emplace(source, ref, *references, stop);
            }
            const EventAccess access{{source.records}, candidates ? &*candidates : nullptr, result};
            if (selected.kind == 50) {
                // 02936429 使用 World +0x3b0 作为从 1 开始的主光命名空间长度。
                result.record.fields.push_back({0x3b0,
                    4,
                    "world_directional_light_namespace_count",
                    std::to_string(data_word(native::ByteSpan{wire}.subspan(0x3b0, 4)))});
                // 05723780 读取相机选区的 72 字节行数，056fd48d 核对同索引的 96 字节投影表。
                result.record.fields.push_back({0x898,
                    4,
                    "world_environment_cell_count",
                    std::to_string(data_word(native::ByteSpan{wire}.subspan(0x898, 4)))});
                result.record.fields.push_back({0x8a8,
                    4,
                    "world_projected_weather_depth_count",
                    std::to_string(data_word(native::ByteSpan{wire}.subspan(0x8a8, 4)))});
                // 0550718d 将 World 的内联头交给 036fbeb0，后者以首字为字节数上传 +0x10 指定的载荷。
                constexpr auto shadow_header = 0x4710u;
                constexpr auto shadow_flags = shadow_header + 0x54;
                // 036fbef0 先检查第 0 位，再检查载荷长度及运行时上传句柄。
                result.record.fields.push_back({shadow_flags,
                    1,
                    "world_compressed_sun_shadow_declared_enabled",
                    (wire[shadow_flags] & 1u) != 0 ? "true" : "false"});
                const auto shadow_size =
                    static_cast<std::uint32_t>(data_word(native::ByteSpan{wire}.subspan(shadow_header, 4)));
                std::string shadow_state = "declared_empty";
                if (shadow_size != 0) {
                    diagnostics::Failure shadow_failure;
                    decltype(asset::DataEncoding::read_page) read;
                    const auto bound =
                        open_compressed_sun_shadow(access, header + shadow_header, 0x10, shadow_size, read, shadow_failure);
                    shadow_state = bound ? std::format("present, declared_bytes={}", shadow_size) : "unresolved";
                    if (!bound || !world_compressed_sun_shadow_forest(read, shadow_size, result.record, shadow_failure) ||
                        !world_compressed_sun_shadow_projection(native::ByteSpan{wire}.subspan(shadow_header, 112),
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
                result.record.fields.push_back(
                    {shadow_header, 4, "world_compressed_sun_shadow", std::move(shadow_state)});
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
                constexpr std::array probe_image_tables{std::pair{0x818u, 0x820u}, std::pair{0x858u, 0x860u}};
                for (const auto &[count_slot, table_slot] : probe_image_tables) {
                    diagnostics::Failure image_failure;
                    if (world_reflection_probe_images(
                            access, header, wire, count_slot, table_slot, result.record, image_failure, stop)) {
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
            if (selected.kind == 29) {
                data->value = sound_surface_info(access, header, wire);
            } else if (auto fixed = fixed_root_members(selected.kind, wire, access.position(header))) {
                data->value = std::move(*fixed);
            } else if (!projection.members(header, wire, *data, failure, type.key_offset)) {
                return false;
            }
            result.record.bytes = std::move(wire);
            result.data_partial = selected.kind != 59 ||
                std::ranges::any_of(std::get<asset::DataValue::Object>(data->value), [](const auto &field) {
                return field.native_role() == asset::DataFieldRole::byte_range ||
                    (field.data.state != asset::DataFieldState::decoded &&
                        field.data.state != asset::DataFieldState::empty_reference);
            });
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
            namespace rawfile = native::serialization::rawfile;
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::size_t header;
            std::array<std::uint8_t, 32> wire;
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
            auto fields = reader.fields(wire, rawfile::fields);
            auto &slot = iw_fastfile::native_slot(fields, rawfile::presence);
            const auto compressed =
                static_cast<std::uint32_t>(data_word(native::ByteSpan(wire).subspan(rawfile::compressed_size, 4)));
            const auto plain =
                static_cast<std::uint32_t>(data_word(native::ByteSpan(wire).subspan(rawfile::plain_size, 4)));
            const auto size = rawfile::stored_size(compressed, plain);
            std::optional<std::size_t> target;
            if (!reader.target(slot, size, target, failure)) {
                return false;
            }
            if (target) {
                asset::DataEncoding encoding{0, compressed ? "zlib" : "plain bytes with terminator", {}};
                encoding.position = access.position(*target);
                asset::DataValue payload{asset::DataRawRange{size}};
                if (size) {
                    native::serialization::Memory::OriginalRead read;
                    diagnostics::Failure issue;
                    if (source.records.open_original_payload(*target, size, read, issue)) {
                        encoding.deferred_size = size;
                        encoding.read_page = [lease = source.receipt.lease, read = std::move(read)](
                                                 std::size_t offset, std::span<std::uint8_t> bytes, auto &issue) {
                            return lease->verify(issue) && read(offset, bytes, issue);
                        };
                    } else {
                        payload.state = asset::DataFieldState::read_failed;
                        payload.diagnostic = asset::DataDiagnostic{issue.code, issue.message};
                    }
                }
                payload.encoding = std::make_shared<asset::DataEncoding>(std::move(encoding));
                slot.summary = asset::DataSymbol{data_word(slot.encoding->bytes), {}};
                slot.value = asset::DataValue::Object{{"Stored payload", std::move(payload)}};
            }
            result.data = std::make_shared<asset::DataValue>(asset::DataValue{std::move(fields)});
            result.data_partial = true;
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
            {10, true, project_data_record<10>},
            {11, false, project_data_record<11>},
            {12, true, project_data_record<12>},
            {14, true, project_data_record<14>},
            {21, false, project_data_record<21>},
            {68, true, project_rawfile},
            {71, true, project_data_record<71>},
            {193, false, project_data_record<193>},
            {200, true, project_data_record<200>}};
    }

    bool data_record_type(std::uint32_t kind) {
        return observed_record_type(kind) || std::ranges::find(rules, kind, &DataRule::kind) != std::end(rules);
    }

    bool primary_data_record_type(std::uint32_t kind) {
        const auto rule = std::ranges::find(rules, kind, &DataRule::kind);
        return observed_record_type(kind) || (rule != std::end(rules) && rule->primary);
    }

    bool observed_record_type(std::uint32_t kind) {
        return kind < types.size() && kind != 66 && (types[kind].key_offset || types[kind].fixed_key) &&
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
