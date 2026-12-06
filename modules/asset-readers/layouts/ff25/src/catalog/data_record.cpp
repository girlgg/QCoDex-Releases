#include "record.hpp"
#include "occurrence.hpp"
#include "source_types.hpp"
#include "bounded.hpp"
#include "animation_data.hpp"
#include "../native/material_layout.hpp"
#include "../native/physics_asset.hpp"
#include "../native/physics_library.hpp"
#include "../native/fastfile/zone/tables.hpp"
#include <qcodex/asset_readers/iw_fastfile/physics_asset_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/mayhem_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_debug_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_pipeline_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_shape_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_sfx_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_vfx_data.hpp>
#include "../native/model_record.hpp"
#include <qcodex/asset_readers/iw_fastfile/surface_topology.hpp>
#include <qcodex/asset_readers/model/encoding.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/path.hpp>
#include <algorithm>
#include <array>
#include <bit>
#include <climits>
#include <cmath>
#include <format>

namespace qcodex::asset_readers::ff25::catalog_detail {
    namespace ff = native::fastfile;

    /** @brief 按目标视图匹配物理发生项；同键的另一类型或另一来源不能替代。 */
    bool typed_record_ref(const ff::PackageGraph &graph,
        ff::zone::View target,
        std::uint32_t kind,
        std::uint32_t type,
        const catalog::IReferences &references,
        std::optional<asset::AssetRef> &output,
        diagnostics::Failure &failure) {
        std::optional<asset::AssetRef> selected;
        if (!graph.asset_reference(target, selected, failure)) {
            return false;
        }
        if (selected) {
            if (selected->type_id != std::format("native:25:{:08x}", type)) {
                failure = {"source_changed", "FF25 registered reference has a different native type"};
                return false;
            }
            output = std::move(selected);
            return true;
        }
        const ff::LoadedZone *owner;
        if (!graph.origin(target, owner, failure)) {
            return false;
        }
        const auto records = owner->session->records();
        const auto record = std::ranges::find_if(records, [&](const ff::zone::Record &item) {
            return item.kind == kind && item.type_hash == type && item.header && item.header->owner == target.owner &&
                item.header->allocation == target.allocation && item.header->offset == target.offset;
        });
        if (record == records.end() || !record->name_key) {
            failure = {"dependency_unresolved", "FF25 reference target has no verified native occurrence"};
            return false;
        }
        catalog::CatalogQuery query;
        query.type_ids = {std::format("native:25:{:08x}", type)};
        query.source_paths = {owner->source.path};
        query.name_key =
            catalog::NameKeyFilter{"asset", std::format("{:016x}", *record->name_key & ff::zone::name_mask), 63};
        do {
            catalog::CatalogPage page;
            if (!references.query(page, failure, query)) {
                return false;
            }
            for (const auto &entry : page.entries) {
                const auto &candidate = entry.ref;
                Occurrence occurrence_value;
                if (!occurrence(candidate, occurrence_value, failure)) {
                    return false;
                }
                if (occurrence_value.ordinal != record->ordinal || occurrence_value.region != owner->region ||
                    candidate.source_revision != owner->source.input_sha256 ||
                    candidate.reader_revision != owner->source.reader_revision ||
                    io::path_key(candidate.source_path) != io::path_key(owner->source.path)) {
                    continue;
                }
                if (selected && *selected != candidate) {
                    failure = {"ambiguous_dependency", "FF25 typed target matches multiple directory occurrences"};
                    return false;
                }
                selected = candidate;
            }
            query.cursor = std::move(page.next_cursor);
        } while (query.cursor);
        if (!selected) {
            failure = {"dependency_index_incomplete",
                std::format("No frozen catalog entry matches FF25 target type {:08x}, key {:016x}, ordinal {}",
                    type,
                    *record->name_key,
                    record->ordinal)};
            return false;
        }
        output = std::move(selected);
        return true;
    }

    namespace {
        using View = ff::zone::View;

        /// @brief 复用 FF25 图中的有界视图，保留原绑定和实际提供方来源。
        struct DataAccess {
            const ff::PackageGraph &graph;

            View at(View base, std::size_t offset, std::size_t size) const {
                base.offset += offset;
                base.size = size;
                return base;
            }

            std::optional<asset::DataPosition> position(View at) const {
                const ff::LoadedZone *owner;
                diagnostics::Failure issue;
                if (!graph.origin(at, owner, issue)) {
                    return {};
                }
                const auto &native = owner->session->storage().native;
                if (native) {
                    const auto found = native->by_allocation.find(at.allocation);
                    if (found != native->by_allocation.end()) {
                        for (const auto index : found->second) {
                            const auto &span = native->spans[index];
                            if (span.object && at.offset >= span.object->offset &&
                                at.offset - span.object->offset < span.length) {
                                return asset::DataPosition{
                                    span.stream, span.start + at.offset - span.object->offset, true};
                            }
                        }
                    }
                }
                return {};
            }

            std::vector<std::pair<std::size_t, iw_fastfile::ModelFieldRead>> model_reads(
                View base, std::size_t size) const {
                std::vector<std::pair<std::size_t, iw_fastfile::ModelFieldRead>> result;
                const ff::LoadedZone *owner;
                diagnostics::Failure ignored;
                if (!graph.origin(base, owner, ignored)) {
                    return result;
                }
                const auto &fields = owner->session->storage().model_fields;
                const ff::zone::BindingKey first{base.allocation, base.offset},
                    end{base.allocation, base.offset + size};
                for (auto at = fields.lower_bound(first); at != fields.end() && at->first < end; ++at) {
                    if (at->second.width <= end.second - at->first.second) {
                        result.emplace_back(at->first.second - base.offset, at->second);
                    }
                }
                return result;
            }

            bool bytes(View base,
                std::size_t offset,
                std::size_t count,
                ff::ByteSpan &output,
                diagnostics::Failure &failure) const {
                View range;
                return graph.subview(base, offset, count, range, failure) && graph.bytes(range, output, failure);
            }

            bool resolve(View base,
                std::size_t offset,
                std::size_t size,
                std::optional<View> &output,
                diagnostics::Failure &failure) const {
                if (!graph.resolve(base, offset, output, failure)) {
                    return false;
                }
                if (output && size > output->size) {
                    failure = {"invalid_content", "FF25 data field exceeds its materialized range"};
                    return false;
                }
                return true;
            }

            bool open_original(View at,
                std::size_t size,
                decltype(asset::DataEncoding::read_page) &read,
                diagnostics::Failure &failure) const {
                const ff::LoadedZone *owner;
                if (!graph.origin(at, owner, failure)) {
                    return false;
                }
                if (size > at.size || !owner->session->storage_verified(at)) {
                    failure = {"invalid_content", "FF25 original array has no verified native range"};
                    return false;
                }
                read = [at, size, session = owner->session, lease = owner->source.lease](
                           std::size_t offset, std::span<std::uint8_t> output, diagnostics::Failure &failure) {
                    if (offset > size || output.size() > size - offset) {
                        failure = {"invalid_content", "FF25 byte page exceeds its native field"};
                        return false;
                    }
                    ff::ByteSpan bytes;
                    View view = at;
                    view.offset += offset;
                    view.size = output.size();
                    if (!lease->verify(failure) || !session->bytes(view, bytes, failure)) {
                        return false;
                    }
                    std::ranges::copy(bytes, output.begin());
                    return true;
                };
                return true;
            }

            bool original(View at, std::span<std::uint8_t> output, diagnostics::Failure &failure) const {
                ff::ByteSpan wire;
                if (!bytes(at, 0, output.size(), wire, failure)) {
                    return false;
                }
                std::ranges::copy(wire, output.begin());
                return true;
            }

            bool string(View base,
                std::size_t offset,
                std::string &output,
                bool &present,
                diagnostics::Failure &failure) const {
                std::optional<View> target;
                if (!graph.resolve(base, offset, target, failure)) {
                    return false;
                }
                present = target.has_value();
                if (!present) {
                    return true;
                }
                ff::ByteSpan text;
                if (!graph.bytes(*target, text, failure)) {
                    return false;
                }
                const auto end = std::ranges::find(text, std::uint8_t{});
                if (end == text.end()) {
                    failure = {"invalid_content", "FF25 string-table value is not terminated"};
                    return false;
                }
                output.assign(
                    reinterpret_cast<const char *>(text.data()), static_cast<std::size_t>(end - text.begin()));
                return true;
            }
        };

        /** @brief FF25 物理事件原始字节和 PackageGraph 已核验的目标绑定。 */
        struct EventAccess : DataAccess {
            const catalog::IReferences *references;
            asset::SourceRecord &record;

            /// @brief 三侧字段核对后保留本侧 type358 的真实来源引用。
            bool animation_payload_reference(
                View row, ff::ByteSpan wire, asset::DataValue &output, diagnostics::Failure &failure) const {
                return typed_reference(row, wire, 358, 0x66751994, "xanimpayload token", output, failure);
            }

            /// @brief XAnim 材质数组保持 type10，不与物理材质音效表混用。
            bool animation_material_reference(
                View row, ff::ByteSpan wire, asset::DataValue &output, diagnostics::Failure &failure) const {
                return typed_reference(row, wire, 10, 0xd2e4d060, "material token", output, failure);
            }

            bool material_reference(
                View row, ff::ByteSpan wire, asset::DataValue &output, diagnostics::Failure &failure) const {
                return typed_reference(row, wire, 193, 0x17ff50d1, "materialsfxtable token", output, failure);
            }

            bool effect_reference(
                View row, ff::ByteSpan wire, asset::DataValue &output, diagnostics::Failure &failure) const {
                return typed_reference(row, wire, 58, 0xb10e2d1e, "particlesystem token", output, failure);
            }

            bool physics_event_reference(View row,
                ff::ByteSpan wire,
                bool visual,
                asset::DataValue &output,
                diagnostics::Failure &failure) const {
                return typed_reference(row,
                    wire,
                    visual ? 1 : 0,
                    visual ? 0x8bb5fcdau : 0x35ad7ff9u,
                    visual ? "physicsvfxeventasset token" : "physicssfxeventasset token",
                    output,
                    failure);
            }

            /// @brief 读取物理槽并绑定完整目录身份，保留空槽和未绑定 token。
            bool model_reference(View row,
                ff::ByteSpan wire,
                asset::DataValue &output,
                diagnostics::Failure &failure,
                bool surface_set) const {
                return typed_reference(row,
                    wire,
                    surface_set ? 7 : 10,
                    surface_set ? 0xc69eb639u : 0xd2e4d060u,
                    surface_set ? "xmodelsurfs token" : "material token",
                    output,
                    failure);
            }

            /// @brief Mayhem 的模型引用使用 FF25 原生 kind 8，不经模型预览转换。
            bool mayhem_model_reference(
                View row, ff::ByteSpan wire, asset::DataValue &output, diagnostics::Failure &failure) const {
                return typed_reference(row, wire, 8, 0xddc67364, "xmodel token", output, failure);
            }

            /// @brief 解析材质直接引用，保留原 asset token 和能够核验的物理发生项。
            bool material_input_reference(View row,
                ff::ByteSpan wire,
                std::uint32_t kind,
                std::uint32_t type,
                const char *encoding,
                asset::DataValue &output,
                diagnostics::Failure &failure) const {
                return typed_reference(row, wire, kind, type, encoding, output, failure);
            }

            /// @brief 24 B 通知携带另读的脚本字；内联属性按真实 u8 数量和选择值查看。
            bool mayhem_notification(const iw_fastfile::NativeData<EventAccess, View> &reader,
                ff::ByteSpan wire,
                asset::DataValue &output,
                diagnostics::Failure &failure,
                std::stop_token stop) const {
                using namespace iw_fastfile;
                constexpr SourceWord layout[] = {
                    {"parameter_count", 15, 1, "u8"}, {"parameters", 16, 8, "16 B parameter[] token", true}};
                auto fields = reader.fields(wire, layout);
                auto &slot = native_slot(fields, 16);
                if (!reader.array(slot,
                        wire[15],
                        16,
                        stop,
                        failure,
                        [](const auto &row, ff::ByteSpan raw, asset::DataValue &value, diagnostics::Failure &) {
                    constexpr SourceWord attribute[] = {{"tag", 0, 4, "i32 LE"}};
                    auto fields = row.fields(raw, attribute);
                    if (data_word(raw.first(4)) == 1) {
                        fields.front().data.read_rule = std::make_shared<const asset::DataReadRule>(asset::DataReadRule{
                            .count = 1, .stride = 4, .condition = "Tag 1 reads a separate script word"});
                    }
                    value.value = std::move(fields);
                    return true;
                })) {
                    return false;
                }
                slot.read_rule = std::make_shared<const asset::DataReadRule>(asset::DataReadRule{.count_offset = 15,
                    .count_width = 1,
                    .count = wire[15],
                    .stride = 16,
                    .condition = "A separate script word precedes the parameter binding"});
                output.value = std::move(fields);
                return true;
            }

            static const char *target_type() {
                return "particlesystem";
            }

        private:
            bool typed_reference(View row,
                ff::ByteSpan wire,
                std::uint32_t kind,
                std::uint32_t type,
                const char *encoding,
                asset::DataValue &output,
                diagnostics::Failure &failure) const {
                const auto token = iw_fastfile::data_word(wire);
                asset::DataValue value;
                if (token) {
                    value.value = asset::DataSymbol{token, {}};
                }
                if (token && !references) {
                    value.diagnostic = asset::DataDiagnostic{
                        "dependency_index_pending", "FF25 typed reference has no catalog read session"};
                } else if (token) {
                    std::optional<View> target;
                    std::optional<asset::AssetRef> ref;
                    diagnostics::Failure binding_failure;
                    if (!graph.asset_field(row, 0, kind, target, binding_failure) ||
                        (target && !typed_record_ref(graph, *target, kind, type, *references, ref, binding_failure))) {
                        if (binding_failure.kind == diagnostics::FailureKind::cancelled) {
                            failure = std::move(binding_failure);
                            return false;
                        }
                        value.diagnostic = asset::DataDiagnostic{binding_failure.code, binding_failure.message};
                        record.record.diagnostics.push_back({binding_failure.code, binding_failure.message});
                    } else if (ref) {
                        value.value = std::make_shared<const asset::AssetRef>(*ref);
                        if (std::ranges::find(record.dependencies, *ref) == record.dependencies.end()) {
                            record.dependencies.push_back(std::move(*ref));
                        }
                    } else {
                        value.diagnostic = asset::DataDiagnostic{"dependency_unresolved",
                            "The native reader did not assign an asset to this nonempty FF25 slot"};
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

        using asset::DataValue;
        using iw_fastfile::data_word;

        // MP 1CD2C70 / SP 1E174B0 的独立字段证据；私有描述符由 zone/mayhem.cpp 读取。
        constexpr iw_fastfile::SourceWord mayhem_root[] = {{"registered_asset_key", 0, 8, "u64 LE", true},
            {"model_08", 8, 8, "xmodel token", true},
            {"model_10", 16, 8, "xmodel token", true},
            {"model_count", 24, 4, "u32 LE"},
            {"models", 32, 8, "xmodel[] token", true},
            {"animation_count", 40, 4, "u32 LE"},
            {"animations", 48, 8, "56 B record[] token", true},
            {"mapping_count", 56, 4, "u32 LE"},
            {"mapping", 64, 8, "8 B record[] token", true}};
        constexpr iw_fastfile::SourceWord mayhem_animation[] = {{"data", 0, 8, "descriptor token", true},
            {"count_08", 8, 4, "u32 LE"},
            {"count_0c", 12, 4, "u32 LE"},
            {"notification_count", 24, 4, "u32 LE"},
            {"data_selector", 33, 1, "u8"},
            {"record_factor", 35, 1, "u8"},
            {"notifications", 40, 8, "notification[] token", true},
            {"channels", 48, 8, "descriptor token", true}};

        /** @brief 原 32 B 元素的两个四分量存储，保持每个 f32 的原位置和位模式。
         * @note MP 02A9EB0A/02A9EB15、0AAD45DC 等消费原两个 16 B 向量；没有恢复成员原名。
         */
        DataValue::Object physics_private_vectors(ff::ByteSpan bytes) {
            using namespace iw_fastfile;
            DataValue::Object fields;
            for (const std::size_t offset : {0, 16}) {
                DataValue::Array components;
                for (std::size_t index = 0; index < 4; ++index) {
                    components.push_back(
                        source_float({}, bytes.subspan(offset + index * 4, 4), offset + index * 4).data);
                }
                fields.push_back({std::format("vector_{:02x}", offset),
                    with_encoding({std::move(components)}, offset, "f32[4] LE", bytes.subspan(offset, 16))});
            }
            return fields;
        }

        /** @brief 私有 u16 浮点的原位编码；MP 0AAD7BA6、SP 0B1851A6 采用相同位运算。
         * @note 仅全零字返回零，其余按 S1E5M10/bias 15 展开；不是 IEEE binary16 的特殊值规则。
         * 产品保留原 u16，不将消费方的浮点转换结果替换为源值。
         */
        constexpr std::string_view private_float_encoding = "u16 LE packed S1E5M10, bias 15, 0=zero";

        /** @brief 已核验消费路径的私有元素布局；偏移名不冒充游戏原字段名。
         * @note MP 0AACB550 与 SP 0B178BA0 以 12 B 寻址；消费方分别读取 f32、u16、u8 和掩码。
         */
        DataValue::Object physics_private_info(ff::ByteSpan bytes) {
            constexpr iw_fastfile::SourceWord layout[] = {{"value_00", 0, 4, "f32 LE"},
                {"packed_04", 4, 2, private_float_encoding, true},
                {"value_06", 6, 1, "u8"},
                {"value_07", 7, 1, "u8"},
                {"mask_08", 8, 4, "u32 LE mask", true}};
            return iw_fastfile::physics_fields(bytes, layout);
        }

        /** @brief 原 12 B 关联记录；保留打包数值和源索引位模式，不转换物理量。
         * @note MP 0AAD8203、SP 0B185773 取得元素，随后读取 +0/+2/+8/+A 的 u16 与 +4 的 u32。
         * 0AACB0B0/0B178700 将原索引高 12 位用于备用表查找；元素寻址单独使用低 20 位。
         */
        DataValue::Object physics_private_link(ff::ByteSpan bytes) {
            constexpr iw_fastfile::SourceWord layout[] = {{"packed_00", 0, 2, private_float_encoding, true},
                {"packed_02", 2, 2, private_float_encoding, true},
                {"index_04", 4, 4, "u32 LE packed index: element[0:19], fallback_table[20:31]", true},
                {"packed_08", 8, 2, private_float_encoding, true},
                {"packed_0a", 10, 2, private_float_encoding, true}};
            return iw_fastfile::physics_fields(bytes, layout);
        }

        /** @brief FF25 根 +0x28 的 48 B 记录与来源声明的四个数组。 */
        bool physics_private_record(const DataAccess &reader,
            View owner,
            DataValue &slot,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using namespace iw_fastfile;
            if (!data_word(slot.encoding->bytes)) {
                slot.value = std::monostate{};
                return true;
            }
            std::array<std::uint8_t, 48> bytes;
            std::optional<View> target;
            if (!reader.resolve(owner, *slot.encoding->offset, bytes.size(), target, failure)) {
                return false;
            }
            if (!target) {
                return true;
            }
            if (!reader.original(*target, bytes, failure)) {
                return false;
            }
            constexpr SourceWord layout[] = {{"count_00", 0, 4, "u32 LE"},
                {"count_04", 4, 4, "u32 LE"},
                {"count_08", 8, 4, "u32 LE"},
                {"array_10", 16, 8, "array token", true},
                {"array_18", 24, 8, "array token", true},
                {"array_20", 32, 8, "array token", true},
                {"array_28", 40, 8, "array token", true}};
            struct Array {
                std::size_t offset, count, stride;
                std::string_view encoding;
            };
            constexpr Array arrays[] = {{16, 0, 32, "f32[4] + f32[4] LE"},
                {24, 0, 12, "f32/u16/u8/u8/u32 LE"},
                {32, 4, 4, "u32 LE packed: index[0:22], count_a[23:24], count_b[25:26], unknown[27:31]"},
                {40, 8, 12, "u16/u16/u32/u16/u16 LE"}};
            auto fields = physics_fields(bytes, layout);
            locate_fields(fields, reader.position(*target));
            for (const auto &[offset, count, stride, encoding] : arrays) {
                const auto element = [offset](View, ff::ByteSpan raw, DataValue &value, diagnostics::Failure &) {
                    if (offset == 16) {
                        value.value = physics_private_vectors(raw);
                    } else if (offset == 24) {
                        value.value = physics_private_info(raw);
                    } else if (offset == 40) {
                        value.value = physics_private_link(raw);
                    } else {
                        // MP 0AAD8147…0AAD8187、SP 0B1856B7…0B1856F7 的原 u32 存储。
                        value.value = asset::DataSymbol{data_word(raw), {}};
                    }
                    return true;
                };
                if (!physics_array(reader,
                        *target,
                        physics_slot(fields, offset),
                        data_word(ff::ByteSpan(bytes).subspan(count, 4)),
                        stride,
                        encoding,
                        element,
                        failure,
                        stop,
                        {.count_offset = count, .count_width = 4})) {
                    return false;
                }
            }
            physics_target(slot, "Record", with_encoding({std::move(fields)}, 0, "48 B record", bytes));
            return true;
        }

        /** @brief 绑定 FF25 头部现有的原字段，按每个引用自己的边界发布正文。 */
        bool physics_asset_fields(const EventAccess &access,
            View header,
            ff::ByteSpan root,
            DataValue::Object &fields,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using namespace iw_fastfile;
            locate_fields(fields, access.position(header));
            auto &payload = physics_slot(fields, 8);
            const auto size = static_cast<std::size_t>(data_word(root.subspan(48, 4)));
            asset::DataReadRule payload_rule{.count_offset = 48,
                .count_width = 4,
                .count = size,
                .stride = 1,
                .stream = 15,
                .condition = "Nonzero native binding",
                .offset_base = "FastFile reference binding; TAG0 offsets are relative to their source block"};
            if (!data_word(payload.encoding->bytes)) {
                payload.value = std::monostate{};
                payload.state = asset::DataFieldState::empty_reference;
            } else if (size) {
                std::optional<View> target;
                if (!access.resolve(header, 8, size, target, failure)) {
                    return false;
                }
                if (target) {
                    payload_rule.target = access.position(*target);
                    ff::ByteSpan bytes;
                    if (!access.bytes(*target, 0, size, bytes, failure)) {
                        return false;
                    }
                    diagnostics::Failure issue;
                    auto value = native::physics_payload_fields(bytes,
                        static_cast<std::uint32_t>(data_word(root.subspan(52, 4))),
                        static_cast<std::uint32_t>(data_word(root.subspan(56, 4))),
                        issue,
                        stop);
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (!issue.code.empty()) {
                        access.record.record.diagnostics.push_back({std::move(issue.code), std::move(issue.message)});
                    }
                    physics_target(payload, "Payload bytes", std::move(value));
                }
            }
            payload.read_rule = std::make_shared<const asset::DataReadRule>(std::move(payload_rule));
            const auto byte = [](View, ff::ByteSpan raw, DataValue &value, diagnostics::Failure &) {
                value.value = std::uint64_t(raw.front());
                return true;
            };
            // MP 02519962 / SP 02638342 按 8 B 步长比较完整源字，不将其解释成资产引用。
            const auto word = [](View, ff::ByteSpan raw, DataValue &value, diagnostics::Failure &) {
                value.value = asset::DataSymbol{data_word(raw), {}};
                return true;
            };
            if (!physics_array(access,
                    header,
                    physics_slot(fields, 16),
                    physics_i32(root, 56),
                    8,
                    "u64 LE",
                    word,
                    failure,
                    stop,
                    {.count_offset = 56, .count_width = 4, .stream = 15}) ||
                !physics_array(access,
                    header,
                    physics_slot(fields, 24),
                    physics_i32(root, 52),
                    1,
                    "u8",
                    byte,
                    failure,
                    stop,
                    {.count_offset = 52, .count_width = 4, .stream = 15}) ||
                !physics_array(access,
                    header,
                    physics_slot(fields, 32),
                    physics_i32(root, 52),
                    4,
                    // MP 捕获版 0A54F732 / SP 当前版 0A2FA362 均完整读取原 u32 掩码。
                    "u32 LE",
                    word,
                    failure,
                    stop,
                    {.count_offset = 52, .count_width = 4, .stream = 15}) ||
                !physics_private_record(access, header, physics_slot(fields, 40), failure, stop)) {
                return false;
            }
            for (std::size_t index = 0; index < 4; ++index) {
                const bool visual = index % 2 != 0;
                const auto event = [&](View slot, ff::ByteSpan raw, DataValue &value, diagnostics::Failure &issue) {
                    return access.physics_event_reference(slot, raw, visual, value, issue);
                };
                if (!physics_array(access,
                        header,
                        physics_slot(fields, 64 + index * 8),
                        std::bit_cast<std::int8_t>(root[104 + index]),
                        8,
                        visual ? "physicsvfxeventasset token" : "physicssfxeventasset token",
                        event,
                        failure,
                        stop,
                        {.count_offset = 104 + index, .count_width = 1, .stream = 15})) {
                    return false;
                }
            }
            const auto record = [&](View row, ff::ByteSpan raw, DataValue &value, diagnostics::Failure &issue) {
                return physics_effect_record(access, row, raw, value, issue, stop);
            };
            return physics_array(access,
                header,
                physics_slot(fields, 96),
                physics_i32(root, 108),
                32,
                "32 B record",
                record,
                failure,
                stop,
                {.count_offset = 108, .count_width = 4, .stream = 15});
        }

        /** @brief 读取一个有界数组，保留 NULL 和空数组的区别。 */
        bool table_values(const DataAccess &reader,
            View record,
            std::size_t slot,
            std::size_t count,
            std::size_t width,
            bool strings,
            DataValue &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::optional<View> target;
            if (!reader.resolve(record, slot, count * width, target, failure)) {
                return false;
            }
            if (!target) {
                output = {};
                return true;
            }
            DataValue::Array values;
            values.reserve(count);
            ff::ByteSpan raw;
            if (!reader.bytes(*target, 0, count * width, raw, failure)) {
                return false;
            }
            for (std::size_t index = 0; index < count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (strings) {
                    std::string value;
                    bool present;
                    if (!reader.string(*target, index * width, value, present, failure)) {
                        return false;
                    }
                    values.push_back(present ? DataValue{std::move(value)} : DataValue{});
                } else {
                    values.push_back(DataValue{asset::DataSymbol{data_word(raw.subspan(index * width, width)), {}}});
                }
            }
            output.value = std::move(values);
            return true;
        }

        /** @brief 保留 FF25 的真实 40B 记录与数组；字段的业务对应关系仍使用原坐标。 */
        bool string_table_data(const DataAccess &reader,
            View header,
            DataValue &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            ff::ByteSpan bytes;
            if (!reader.bytes(header, 0, 40, bytes, failure)) {
                return false;
            }
            const auto count = data_word(bytes.subspan(8, 4));
            if (count > INT_MAX) {
                failure = {"invalid_content", "FF25 string table has an invalid record count"};
                return false;
            }
            std::optional<View> records;
            if (!reader.resolve(header, 24, count * 40, records, failure)) {
                return false;
            }
            if (count && !records) {
                failure = {"invalid_content", "FF25 string table has no record storage"};
                return false;
            }
            auto table = std::make_shared<asset::DataTable>();
            table->rows = static_cast<std::size_t>(count);
            table->columns = {{"Record", {}, {}},
                {"Tag", {}, {}},
                {"+0x08", {}, {}},
                {"+0x10", {}, {}},
                {"+0x18", {}, {}},
                {"Values", {}, {}}};
            for (std::size_t index = 0; index < count; ++index) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto row = reader.at(*records, index * 40, 40);
                if (!reader.bytes(row, 0, 40, bytes, failure)) {
                    return false;
                }
                const auto tag = bytes[0];
                const auto elements = data_word(bytes.subspan(2, 2));
                const auto indices = data_word(bytes.subspan(4, 2));
                const bool strings = tag < 2 || tag > 11;
                const std::size_t width = tag == 4 ? 1 : tag == 3 || tag == 9 ? 4 : 8;
                table->columns[0].values.push_back(DataValue{static_cast<std::uint64_t>(index)});
                table->columns[1].values.push_back(DataValue{static_cast<std::uint64_t>(tag)});
                for (std::size_t array = 0; array < 3; ++array) {
                    DataValue values;
                    if (!table_values(reader, row, 8 + 8 * array, indices, 2, false, values, failure, stop)) {
                        return false;
                    }
                    table->columns[2 + array].values.push_back(std::move(values));
                }
                DataValue values;
                if (!table_values(reader, row, 32, elements, width, strings, values, failure, stop)) {
                    return false;
                }
                table->columns[5].values.push_back(std::move(values));
            }
            if (!reader.bytes(header, 0, 40, bytes, failure)) {
                return false;
            }
            constexpr iw_fastfile::SourceWord layout[] = {{"registered_asset_key", 0, 8, "u64 LE", true},
                {"record_count", 8, 4, "u32 LE"},
                {"records", 24, 8, "record[] token", true}};
            auto fields = iw_fastfile::source_words(bytes, layout);
            fields.push_back({"Records", {std::shared_ptr<const asset::DataTable>(std::move(table))}});
            output.value = std::move(fields);
            return true;
        }

        /// @brief 读取 FF25 MP / SP 的原生相对 DATA 数组。各侧都没有 TYPE/ITEM 索引。
        bool physics_shape_record(const EventAccess &access,
            View header,
            ff::ByteSpan root,
            DataValue &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using namespace iw_fastfile;
            constexpr SourceWord layout[] = {{"registered_asset_key", 0, 8, "u64 LE", true},
                {"tag0_payload", 8, 8, "TAG0 token", true},
                {"shape_data_cache", 16, 8, "runtime slot", true},
                {"sound_event_key", 24, 8, "u64 LE", true},
                {"materialsfxtable", 32, 8, "materialsfxtable token", true}};
            auto fields = source_words(root.first(40), layout);
            DataValue material;
            if (!access.material_reference(access.at(header, 32, 8), root.subspan(32, 8), material, failure)) {
                return false;
            }
            fields.back().data = with_encoding(std::move(material), 32, "materialsfxtable token", root.subspan(32, 8));
            // MP 0x0A53EDBB / SP 0x0A3C6F9B 读取 contact.impulse；音频准备使用插值增益。
            constexpr std::array floats{
                "event_impulse_min", "event_impulse_max", "event_gain_at_min_impulse", "event_gain_at_max_impulse"};
            for (std::size_t i = 0; i < floats.size(); ++i) {
                const auto at = 40 + 4 * i;
                fields.push_back(source_float(floats[i], root.subspan(at, 4), at));
            }
            for (const auto &[name, at] :
                {std::pair{"event_min_interval_ms", 56u}, {"event_trigger_count_limit", 60u}}) {
                const auto raw = root.subspan(at, 4);
                fields.push_back({name,
                    with_encoding({std::int64_t(std::bit_cast<std::int32_t>(std::uint32_t(data_word(raw))))},
                        at,
                        "i32 LE",
                        raw)});
            }
            const auto size_bytes = root.subspan(64, 4);
            const auto size = data_word(size_bytes);
            fields.push_back({"payload_bytes", with_encoding({size}, 64, "u32 LE", size_bytes)});
            constexpr std::array direction{"drag_axis_x", "drag_axis_y", "drag_axis_z", "drag_axis_weight"};
            for (std::size_t i = 0; i < direction.size(); ++i) {
                const auto at = 68 + 4 * i;
                fields.push_back(source_float(direction[i], root.subspan(at, 4), at));
            }
            // 已确认的字段止于 0x54，根记录按 8 B 对齐到 0x58。
            fields.push_back(source_alignment_padding(0x54, root.subspan(0x54, 4)));
            std::optional<View> target;
            if (!access.resolve(header, 8, size, target, failure)) {
                return false;
            }
            if (target) {
                ff::ByteSpan blob;
                if (!access.bytes(*target, 0, size, blob, failure)) {
                    return false;
                }
                const auto length = [&](std::size_t at) {
                    auto bytes = blob.subspan(at, 4);
                    return ((std::uint32_t(bytes[0]) << 24) | (std::uint32_t(bytes[1]) << 16) |
                               (std::uint32_t(bytes[2]) << 8) | std::uint32_t(bytes[3])) &
                        0x3fffffffu;
                };
                const auto text = [&](std::size_t at, std::size_t count) {
                    return std::string_view(reinterpret_cast<const char *>(blob.data() + at), count);
                };
                if (blob.size() < 64 || length(0) != blob.size() || text(4, 4) != "TAG0" || length(8) != 16 ||
                    text(12, 12) != "SDKV20240200" || length(24) != blob.size() - 24 || text(28, 4) != "DATA") {
                    return invalid_shape(
                        failure, "FF25 physics shape blob differs from the TAG0/SDKV 20240200/DATA layout");
                }
                const auto data = blob.subspan(32);
                const auto displacement = [&](std::size_t at) {
                    return std::bit_cast<std::int64_t>(data_word(data.subspan(at, 8)));
                };
                const auto count = data_word(data.subspan(8, 4));
                const auto shape_rel = displacement(0), scale_rel = displacement(16);
                std::size_t shape_array = 0, scale_array = 0;
                if (count != data_word(data.subspan(24, 4)) || count > data.size() / 8 ||
                    (count && (!shape_rel || !scale_rel)) ||
                    !shape_relative(data, 0, shape_rel, count * 8, shape_array) ||
                    !shape_relative(data, 16, scale_rel, count * 4, scale_array)) {
                    return invalid_shape(failure, "FF25 physics shape DATA arrays disagree or exceed the payload");
                }
                // 按两侧匹配的 hkRelArray 原生声明展示容量字，实际读取范围仍由元素数决定。
                DataValue::Object array_fields;
                for (const auto &[name, at] :
                    {std::pair{"shapes.capacityAndFlags", 0x0cu}, std::pair{"scales.capacityAndFlags", 0x1cu}}) {
                    const auto raw = data.subspan(at, 4);
                    array_fields.push_back(
                        {name, with_encoding({asset::DataSymbol{data_word(raw), {}}}, at, "u32 LE · DATA", raw)});
                }
                fields.push_back({"TAG0 array descriptors", {std::move(array_fields)}});
                auto preview = physics_shape_preview(access.record);
                DataValue::Array shapes;
                for (std::uint32_t i = 0; i < count; ++i) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    std::size_t object = 0;
                    const auto slot = shape_array + i * 8;
                    const auto relative = displacement(slot);
                    if (!relative || !shape_relative(data, slot, relative, 120, object)) {
                        return invalid_shape(failure, "FF25 physics shape pointer is outside DATA");
                    }
                    const auto kind = data[object + 24];
                    const auto extent = kind == 5 ? 192u : kind == 3 ? 160u : 120u;
                    if (kind != 0 && kind != 1 && kind != 3 && kind != 5) {
                        failure = {"unsupported_content", "FF25 physics shape dynamic type has no verified layout"};
                        return false;
                    }
                    const ShapeObject view{.flag_layout = ShapeFlagLayout::ff25,
                        .kind = kind,
                        .index = i,
                        .offset = object,
                        .extent = extent,
                        .hull = 0x38,
                        .radius = 0x68,
                        .properties = 0x20,
                        .user_data = 0x30,
                        .penetration = 0x6e,
                        .expansion = 0x6c,
                        .mutation_signals = 0x70,
                        .scale_offset = scale_array + i * 4};
                    if (!append_physics_shape(data, view, preview, shapes, access.record.data_partial, failure)) {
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

        /// @brief 投影 FF25 MP / SP 分别核对过的 56 B 物理特效管线。
        DataValue::Object physics_pipeline_fields(ff::ByteSpan root) {
            using iw_fastfile::with_encoding;
            const auto flag = [root](const char *name, std::size_t offset) {
                const auto bytes = root.subspan(offset, 1);
                return asset::DataField{name, with_encoding({std::uint64_t(bytes.front())}, offset, "u8", bytes)};
            };
            const auto key = root.first(8);
            const auto capacity = root.subspan(0x08, 4);
            const auto count = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(data_word(capacity)));
            // MP RVA 0x0BFFACE0 与 SP RVA 0x0BE777F0 将这些参数写到各自的 hknpStorageParticleSystem 反射成员。
            DataValue::Object fields{
                {"registered_asset_key", with_encoding({asset::DataSymbol{data_word(key), {}}}, 0, "u64 LE", key)},
                {"particle_capacity", with_encoding({std::int64_t(count)}, 0x08, "i32 LE", capacity)},
                iw_fastfile::pipeline_float(root, "friction", 0x0c),
                iw_fastfile::pipeline_float(root, "restitution", 0x10),
                iw_fastfile::pipeline_float(root, "callback_impulse_threshold", 0x14)};
            // MP RVA 0x0A544E1D 与 SP RVA 0x0A3CCFFD 分别读取 +0x18 的积分器选择。
            iw_fastfile::append_pipeline_integrator(fields, root, 0x18);
            fields.push_back(flag("enable_particle_particle_collisions", 0x30));
            fields.push_back(flag("raise_particle_body_impulse_applied_events", 0x31));
            fields.push_back(flag("suppress_rotational_state", 0x32));
            fields.push_back(iw_fastfile::source_alignment_padding(0x33, root.subspan(0x33)));
            return fields;
        }
    }

    /// @brief 投影表面头、共享描述和有界子记录。读取外部几何由渲染入口负责。
    static bool surface_set_fields(const DataAccess &reader,
        View header,
        ff::ByteSpan root,
        DataValue &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        using namespace iw_fastfile;
        constexpr SourceWord root_layout[] = {{"registered_asset_key", 0, 8, "u64 LE", true},
            {"surfaces", 8, 8, "surface array token", true},
            {"geometry_buffer", 0x10, 8, "buffer token", true},
            {"instance_buffer", 0x18, 8, "buffer token", true},
            {"surface_count", 0x20, 2, "u16 LE"},
            {"alignment_padding", 0x22, 2, "bytes", false, true},
            {"bone_mask_0", 0x24, 4, "u32 LE", true},
            {"bone_mask_1", 0x28, 4, "u32 LE", true},
            {"bone_mask_2", 0x2c, 4, "u32 LE", true},
            {"bone_mask_3", 0x30, 4, "u32 LE", true},
            {"bone_mask_4", 0x34, 4, "u32 LE", true},
            {"bone_mask_5", 0x38, 4, "u32 LE", true},
            {"bone_mask_6", 0x3c, 4, "u32 LE", true},
            {"bone_mask_7", 0x40, 4, "u32 LE", true},
            {"alignment_padding", 0x44, 4, "bytes", false, true}};
        constexpr SourceWord surface_layout[] = {{"flags", 0, 2, "u16 LE", true},
            {"vertex_count", 2, 2, "u16 LE"},
            {"triangle_count", 4, 2, "u16 LE"},
            {"meshlet_count", 6, 2, "u16 LE"},
            {"index_byte_count", 8, 4, "u32 LE"},
            {"rigid_count", 0x0c, 1, "u8"},
            {"subdivision_count", 0x0d, 1, "u8"},
            {"alignment_padding", 0x0e, 2, "bytes", false, true},
            {"resource_query_word", 0x10, 4, "u32 LE", true},
            {"expanded_vertex_count", 0x14, 4, "u32 LE"},
            {"expanded_triangle_count", 0x18, 4, "u32 LE"},
            {"expanded_meshlet_count", 0x1c, 4, "u32 LE"},
            // MP 089885D1 / SP 087F9EE1：数量原字与此 u32 组成资源匹配键。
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
            {"remap_offset", 0x4c, 4, "u32 LE"},
            {"meshlet_offset", 0x50, 4, "u32 LE"},
            {"index_bits_offset", 0x54, 4, "u32 LE"},
            {"self_visibility_offset", 0x58, 4, "u32 LE", true},
            {"vertex_color_offset", 0x5c, 4, "u32 LE", true},
            {"secondary_attributes_offset", 0x60, 4, "u32 LE", true},
            {"secondary_frame_offset", 0x64, 4, "u32 LE", true},
            {"normal_transform_0_offset", 0x68, 4, "u32 LE", true},
            {"normal_transform_1_offset", 0x6c, 4, "u32 LE", true},
            {"stream_offset_0x70", 0x70, 4, "u32 LE", true},
            {"lightmap_uv_offset", 0x74, 4, "u32 LE", true},
            {"skin_offset", 0x78, 4, "u32 LE"},
            {"auxiliary_stream_offset", 0x7c, 4, "u32 LE", true},
            {"geometry_buffer", 0x80, 8, "buffer token", true},
            {"instance_buffer", 0x88, 8, "buffer token", true},
            {"rigid_groups", 0x90, 8, "array token", true},
            {"subdivision", 0x98, 8, "array token", true},
            {"bone_mask_0", 0xa0, 4, "u32 LE", true},
            {"bone_mask_1", 0xa4, 4, "u32 LE", true},
            {"bone_mask_2", 0xa8, 4, "u32 LE", true},
            {"bone_mask_3", 0xac, 4, "u32 LE", true},
            {"bone_mask_4", 0xb0, 4, "u32 LE", true},
            {"bone_mask_5", 0xb4, 4, "u32 LE", true},
            {"bone_mask_6", 0xb8, 4, "u32 LE", true},
            {"bone_mask_7", 0xbc, 4, "u32 LE", true},
            {"bounds_center_x", 0xc0, 4, "f32 LE"},
            {"bounds_center_y", 0xc4, 4, "f32 LE"},
            {"bounds_center_z", 0xc8, 4, "f32 LE"},
            {"bounds_half_size_x", 0xcc, 4, "f32 LE"},
            {"bounds_half_size_y", 0xd0, 4, "f32 LE"},
            {"bounds_half_size_z", 0xd4, 4, "f32 LE"},
            {"rigid_auxiliary", 0xd8, 8, "array token", true},
            {"uv_set_count", 0xe2, 1, "u8"},
            // MP 01FA5380 / SP 01F7A530：末个 u8 后补齐至 16 B 对齐的 240 B 步长。
            {"alignment_padding", 0xe3, 13, "bytes", false, true}};
        constexpr SourceWord inline_layout[] = {{"inline_data", 0, 8, "buffer token", true},
            {"inline_byte_count", 8, 4, "u32 LE"},
            {"inline_word", 0x0c, 4, "i32 LE"},
            {"buffer_byte_count", 0x10, 4, "u32 LE"}};
        constexpr SourceWord external_layout[] = {{"inline_data", 0, 8, "buffer token", true},
            {"geometry_stream_key", 8, 8, "u64 LE", true},
            {"buffer_byte_count", 0x10, 4, "u32 LE"}};
        constexpr SourceWord rigid_layout[] = {{"joint", 0, 2, "u16 LE"},
            {"vertex_start", 4, 2, "u16 LE"},
            {"vertex_count", 6, 2, "u16 LE"},
            {"triangle_start", 8, 2, "u16 LE"},
            {"triangle_count", 10, 2, "u16 LE"},
            {"meshlet_start", 12, 2, "u16 LE"},
            {"meshlet_count", 14, 2, "u16 LE"}};
        constexpr SourceWord subdivision_layout[] = {{"additional_vertex_count", 0x0, 4, "u32 LE"},
            {"base_vertex_count", 0x4, 4, "u32 LE"},
            {"additional_triangle_count", 0x8, 4, "u32 LE"},
            {"base_triangle_count", 0xc, 4, "u32 LE"},
            {"additional_cluster_count", 0x10, 4, "u32 LE"},
            {"base_cluster_count", 0x14, 4, "u32 LE"},
            {"face_count", 0x18, 4, "u32 LE"},
            {"quad_count", 0x1c, 4, "u32 LE"},
            {"face_points_bytes", 0x20, 4, "u32 LE"},
            {"edge_count", 0x24, 4, "u32 LE"},
            {"edge_partition_1_end", 0x28, 4, "u32 LE"},
            {"edge_partition_2_end", 0x2c, 4, "u32 LE"},
            {"vertex_count", 0x30, 4, "u32 LE"},
            {"fixed_vertex_record_count", 0x34, 4, "u32 LE"},
            {"vertex_points_bytes", 0x38, 4, "u32 LE"},
            {"normal_count", 0x3c, 4, "u32 LE"},
            {"normals_bytes", 0x40, 4, "u32 LE"},
            {"alignment_padding", 0x44, 4, "bytes", false, true},
            {"facePoints", 0x48, 8, "data token", true},
            {"edgePoints", 0x50, 8, "data token", true},
            {"vertexPoints", 0x58, 8, "data token", true},
            {"normals", 0x60, 8, "data token", true},
            {"face_points_runtime_handle", 0x68, 4, "u32 LE", true},
            {"edge_points_runtime_handle", 0x6c, 4, "u32 LE", true},
            {"vertex_points_runtime_handle", 0x70, 4, "u32 LE", true},
            {"normals_runtime_handle", 0x74, 4, "u32 LE", true}};
        const auto slot = [](DataValue::Object &fields, std::string_view name) -> DataValue & {
            return std::ranges::find(fields, name, &asset::DataField::name)->data;
        };
        const auto buffers = [&](View owner, std::size_t offset, DataValue::Object &fields) {
            for (const auto &[name, at] :
                {std::pair{"geometry_buffer", offset}, std::pair{"instance_buffer", offset + 8}}) {
                std::optional<View> target;
                if (!reader.resolve(owner, at, 24, target, failure)) {
                    return false;
                }
                auto &field = slot(fields, name);
                if (!target) {
                    field.value = std::monostate{};
                    continue;
                }
                ff::ByteSpan bytes;
                if (!reader.bytes(*target, 0, 24, bytes, failure)) {
                    return false;
                }
                const bool resident = data_word(bytes.first(8)) != 0;
                field.value = source_words(bytes,
                    resident ? std::span<const SourceWord>(inline_layout)
                             : std::span<const SourceWord>(external_layout));
            }
            return true;
        };
        auto fields = NativeData{reader, header}.fields(root, root_layout);
        if (!buffers(header, 0x10, fields)) {
            return false;
        }
        const auto count = data_word(root.subspan(0x20, 2));
        std::optional<View> array;
        if (!reader.resolve(header, 8, count * 240, array, failure)) {
            return false;
        }
        if (!array && count) {
            failure = {"invalid_content", "FF25 surface array is missing"};
            return false;
        }
        DataValue::Array surfaces;
        for (std::size_t i = 0; i < count; ++i) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto owner = reader.at(*array, i * 240, 240);
            ff::ByteSpan bytes;
            if (!reader.bytes(owner, 0, 240, bytes, failure)) {
                return false;
            }
            auto surface = source_words(bytes, surface_layout);
            if (!buffers(owner, 0x80, surface)) {
                return false;
            }
            for (const auto &[name, offset, stride, length] : {std::tuple{"rigid_groups", 0x90u, 16u, bytes[0x0c]},
                     std::tuple{"subdivision", 0x98u, 120u, bytes[0x0d]},
                     std::tuple{"rigid_auxiliary", 0xd8u, 12u, bytes[0x0c]}}) {
                std::optional<View> target;
                if (!reader.resolve(owner, offset, static_cast<std::size_t>(stride) * length, target, failure)) {
                    return false;
                }
                auto &field = slot(surface, name);
                if (!target) {
                    field.value = std::monostate{};
                    continue;
                }
                DataValue::Array records;
                for (std::size_t n = 0; n < length; ++n) {
                    ff::ByteSpan wire;
                    if (!reader.bytes(*target, n * stride, stride, wire, failure)) {
                        return false;
                    }
                    if (offset == 0x90) {
                        records.push_back({source_words(wire, rigid_layout)});
                    } else if (offset == 0x98) {
                        auto values = source_words(wire, subdivision_layout);
                        const auto word = [&](std::size_t at) {
                            return data_word(wire.subspan(at, 4));
                        };
                        const SurfaceTopologyLayout topology{word(4),
                            word(0),
                            word(0x18),
                            word(0x1c),
                            word(0x24),
                            word(0x30),
                            word(0x34),
                            word(0x3c),
                            {0x48, 0x48 + 8, 0x48 + 16, 0x48 + 24},
                            {word(0x20) & ~std::size_t{3},
                                std::size_t(static_cast<std::uint32_t>(word(0x24)) * 2u) * 4,
                                word(0x38) & ~std::size_t{3},
                                word(0x40) & ~std::size_t{3}}};
                        if (!surface_topology(
                                reader, reader.at(*target, n * stride, stride), topology, values, failure, stop)) {
                            return false;
                        }
                        records.push_back({std::move(values)});
                    } else {
                        asset::DataValue::Object components;
                        for (std::size_t component = 0; component < 6; ++component) {
                            const auto raw = wire.subspan(component * 2, 2);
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
        if (array) {
            slot(fields, "surfaces").value = std::move(surfaces);
        } else {
            slot(fields, "surfaces").value = std::monostate{};
        }
        output.value = std::move(fields);
        return true;
    }

    namespace {
        constexpr iw_fastfile::SourceWord material_words120[] = {{"registered_asset_key", 0, 8, "u64 LE", true},
            {"technique_discriminator", 24, 8, "u64 LE", true},
            {"technique", 32, 8, "asset token", true},
            {"table_28", 40, 8, "u16[] token", true},
            {"images", 48, 8, "image[] token", true},
            {"table_38", 56, 8, "u16[] token", true},
            {"values", 64, 8, "16 B record[] token", true},
            {"record_48", 72, 8, "32 B record token", true},
            {"movie", 80, 8, "movie token", true},
            {"table_28_count", 104, 1, "u8"},
            {"table_38_count", 105, 1, "u8"},
            {"image_count", 109, 1, "u8"},
            {"value_count", 110, 1, "u8"}};
        constexpr auto material_words112 = [] {
            auto words = std::to_array(material_words120);
            for (auto &word : words) {
                word.offset = native::material_root112.offset(word.offset);
            }
            return words;
        }();

        /// @brief FF25 material 原始字段直接消费 1E6B4D0 所物化的槽和目标。
        bool material_data(const EventAccess &access,
            View header,
            ff::ByteSpan root,
            native::MaterialLayout material_root,
            DataValue &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using namespace iw_fastfile;
            const NativeData reader{access, header};
            auto fields = reader.fields(root,
                material_root.root_size == native::material_root112.root_size
                    ? std::span<const SourceWord>{material_words112}
                    : std::span<const SourceWord>{material_words120});
            const auto discriminator_field = material_root.offset(0x18);
            const auto technique_field = material_root.offset(0x20);
            const auto decal = data_word(root.subspan(discriminator_field, 8)) == 0x1000000;
            const auto bind = [&](std::size_t offset, std::uint32_t kind, std::uint32_t type, const char *encoding) {
                auto &slot = native_slot(fields, offset);
                const auto row = access.at(header, offset, 8);
                const auto wire = root.subspan(offset, 8);
                DataValue value;
                if (!access.material_input_reference(row, wire, kind, type, encoding, value, failure)) {
                    return false;
                }
                slot = located(with_encoding(std::move(value), offset, encoding, wire), access.position(row));
                return true;
            };
            if (!bind(technique_field,
                    decal ? 125 : 13,
                    decal ? 0x92fcdf29 : 0x6bbae577,
                    decal ? "decalvolumematerial token" : "techset token") ||
                !bind(material_root.offset(0x50), 171, 0xaef39ccf, "movie token")) {
                return false;
            }
            native_slot(fields, technique_field).read_rule = std::make_shared<const asset::DataReadRule>(
                asset::DataReadRule{.condition = std::format("u64 at +{:#x} equals 0x01000000", discriminator_field),
                    .branch = decal ? "decalvolumematerial" : "techset"});
            const auto word = [](const auto &, ff::ByteSpan wire, DataValue &value, diagnostics::Failure &) {
                value = with_encoding({data_word(wire)}, 0, "u16 LE", wire);
                value.state = asset::DataFieldState::unknown_use;
                return true;
            };
            const auto image = [&](const auto &row, ff::ByteSpan wire, DataValue &value, diagnostics::Failure &issue) {
                return access.material_input_reference(row.base, wire, 14, 0xb35135fa, "image token", value, issue);
            };
            const auto raw = [](const auto &, ff::ByteSpan wire, DataValue &value, diagnostics::Failure &) {
                value.state = asset::DataFieldState::unknown_bytes;
                value.value = asset::DataRawRange{wire.size()};
                return true;
            };
            const auto texture_count = material_root.offset(0x68);
            const auto image_count = material_root.offset(0x6d);
            const auto constant_count = material_root.offset(0x69);
            const auto value_count = material_root.offset(0x6e);
            if (!reader.array(native_slot(fields, material_root.offset(0x28)),
                    root[texture_count],
                    2,
                    stop,
                    failure,
                    word,
                    asset::DataReadRule{.count_offset = texture_count, .count_width = 1}) ||
                !reader.array(native_slot(fields, material_root.offset(0x30)),
                    root[image_count],
                    8,
                    stop,
                    failure,
                    image,
                    asset::DataReadRule{.count_offset = image_count, .count_width = 1}) ||
                !reader.array(native_slot(fields, material_root.offset(0x38)),
                    root[constant_count],
                    2,
                    stop,
                    failure,
                    word,
                    asset::DataReadRule{.count_offset = constant_count, .count_width = 1}) ||
                !reader.array(native_slot(fields, material_root.offset(0x40)),
                    root[value_count],
                    16,
                    stop,
                    failure,
                    raw,
                    asset::DataReadRule{.count_offset = value_count, .count_width = 1}) ||
                !reader.array(native_slot(fields, material_root.offset(0x48)),
                    1,
                    32,
                    stop,
                    failure,
                    raw,
                    asset::DataReadRule{.stream = 3})) {
                return false;
            }
            output.value = std::move(fields);
            return true;
        }
    }

    bool project_sound_bank(const ff::PackageGraph &graph,
        View header,
        asset::SourceRecord &result,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        const DataAccess access{graph};
        ff::ByteSpan root;
        if ((header.size != 64 && header.size != 72) || !graph.bytes(header, root, failure)) {
            if (failure.code.empty()) {
                failure = {"invalid_content", "FF25 sound bank root has an unexpected size"};
            }
            return false;
        }
        // 与 zone/structured.cpp 的 soundbank、sound_1dffaa0、sound_1ebbba0 使用同一绑定。
        const auto count = ff::zone::decode<std::uint32_t>(root.subspan(header.size == 72 ? 0x38 : 0x34, 4));
        std::optional<View> rows;
        if (!access.resolve(header, 0x20, std::size_t(count) * 72, rows, failure)) {
            return false;
        }
        asset::SourceRecord::SoundBank bank{"native:25:91df41b0"};
        for (std::size_t index = 0; rows && index < count; ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto row = access.at(*rows, index * 72, 72);
            ff::ByteSpan wire;
            if (!graph.bytes(row, wire, failure)) {
                return false;
            }
            const auto key = ff::zone::decode<std::uint64_t>(wire.subspan(0x18, 8));
            const ff::LoadedZone *alias_owner;
            if (!graph.origin(row, alias_owner, failure)) {
                return false;
            }
            std::string alias_name;
            diagnostics::Failure alias_failure;
            if (graph.script_string(*alias_owner, key, alias_name, alias_failure, true)) {
                bank.alias_names.emplace(key, std::move(alias_name));
            } else if (alias_failure.code != "script_string_missing") {
                failure = std::move(alias_failure);
                return false;
            }
            const auto variants = ff::zone::decode<std::uint16_t>(wire.subspan(0x34, 2));
            std::optional<View> entries;
            if (!access.resolve(row, 0x10, std::size_t(variants) * 48, entries, failure)) {
                return false;
            }
            auto &samples = bank.aliases[key];
            if (!entries && variants) {
                samples.emplace_back();
                continue;
            }
            if (!entries) {
                continue;
            }
            const ff::LoadedZone *owner;
            if (!graph.origin(*entries, owner, failure)) {
                return false;
            }
            const auto &refs = owner->session->storage().asset_references;
            for (std::size_t variant = 0; variant < variants; ++variant) {
                const auto found = refs.find({entries->allocation, entries->offset + variant * 48 + 0x20});
                if (found == refs.end() || found->second.kind != 186 || !found->second.key ||
                    found->second.address_query || found->second.unresolved) {
                    samples.emplace_back();
                } else {
                    samples.emplace_back(std::format("{:016x}", found->second.key & ff::zone::name_mask));
                }
            }
        }
        result.sound_bank = std::move(bank);
        return true;
    }

    template<std::uint32_t type>
    bool project_native_record(const ff::PackageGraph &graph,
        View header,
        asset::SourceRecord &result,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const catalog::IReferences *references) {
        const DataAccess reader{graph};
        auto data = std::make_shared<asset::DataValue>();
        if (type == 0xddc67364) {
            ff::ByteSpan root;
            if (!reader.bytes(header, 0, native::model_record::root_size, root, failure)) {
                return false;
            }
            const EventAccess access{{graph}, references, result};
            using Reader = iw_fastfile::NativeData<DataAccess, View>;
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
                const auto type = std::ranges::find(ff::zone::native_types, kind, &ff::zone::NativeType::kind);
                const auto source_type = type == std::end(ff::zone::native_types)
                    ? std::end(source_types)
                    : std::ranges::find(source_types, type->hash, &SourceType::hash);
                const auto name =
                    source_type == std::end(source_types) ? std::string{} : std::string(source_type->name);
                const auto token = data_word(wire);
                value.value = token ? asset::DataValue{asset::DataSymbol{token, name}}.value : asset::DataValue{}.value;
                value.state = token ? asset::DataFieldState::unbound_reference : asset::DataFieldState::empty_reference;
                return true;
            };
            if (!iw_fastfile::project_model_data(Reader{reader, header},
                    root,
                    native::model_record::layout,
                    bind,
                    result.lease,
                    *data,
                    failure,
                    stop)) {
                return false;
            }
            std::string name;
            bool present;
            if (!reader.string(header, 8, name, present, failure)) {
                return false;
            }
            if (present) {
                iw_fastfile::native_slot(std::get<asset::DataValue::Object>(data->value), 8).value = std::move(name);
            }
            result.record.record_size = native::model_record::root_size;
            result.record.bytes.assign(root.begin(), root.end());
            result.data_partial = true;
        } else if (type == 0xd2e4d060) {
            const auto *material_root = native::material_layout(header.size);
            if (!material_root) {
                failure = {"unsupported_layout", "Unrecognized FF25 material header size"};
                return false;
            }
            ff::ByteSpan root;
            if (!reader.bytes(header, 0, material_root->root_size, root, failure) ||
                !material_data(
                    EventAccess{{graph}, references, result}, header, root, *material_root, *data, failure, stop)) {
                return false;
            }
            result.record.record_size = material_root->root_size;
            result.record.bytes.assign(root.begin(), root.end());
            result.data_partial = true;
        } else if (type == 0x622d3ebe) {
            ff::ByteSpan root;
            if (!reader.bytes(header, 0, 144, root, failure) ||
                !animation_data(EventAccess{{graph}, references, result}, header, root, *data, failure, stop)) {
                return false;
            }
            result.record.record_size = 144;
            result.record.bytes.assign(root.begin(), root.end());
            result.data_partial = true;
        } else if (type == 0x35ad7ff9 || type == 0x8bb5fcda) {
            ff::ByteSpan root;
            if (!reader.bytes(header, 0, 16, root, failure)) {
                return false;
            }
            const EventAccess access{{graph}, references, result};
            const bool projected = type == 0x35ad7ff9
                ? iw_fastfile::physics_sfx_data(access, header, root, false, *data, result.data_partial, failure, stop)
                : iw_fastfile::physics_vfx_data(access, header, root, *data, result.data_partial, failure, stop);
            if (!projected) {
                return false;
            }
        } else if (type == 0x0aa295d1) {
            ff::ByteSpan root;
            if (!reader.bytes(header, 0, 88, root, failure) ||
                !physics_shape_record(EventAccess{{graph}, references, result}, header, root, *data, failure, stop)) {
                return false;
            }
        } else if (type == 0x2a8801fa) {
            ff::ByteSpan root;
            if (!reader.bytes(header, 0, 56, root, failure)) {
                return false;
            }
            auto fields = physics_pipeline_fields(root);
            result.data_partial = iw_fastfile::pipeline_has_raw_fields(fields);
            data->value = std::move(fields);
        } else if (type == 0xfc868746) {
            constexpr iw_fastfile::SourceWord layout[] = {{"registered_asset_key", 0, 8, "u64 LE", true},
                {"payload", 8, 8, "bytes token", true},
                {"array_10", 16, 8, "array token", true},
                {"array_18", 24, 8, "bytes token", true},
                {"array_20", 32, 8, "array token", true},
                {"private_28", 40, 8, "record token", true},
                {"payload_bytes", 48, 4, "u32 LE"},
                {"count_34", 52, 4, "i32 LE"},
                {"count_38", 56, 4, "i32 LE"},
                {"sfx_a", 64, 8, "physicssfxeventasset[] token", true},
                {"vfx_a", 72, 8, "physicsvfxeventasset[] token", true},
                {"sfx_b", 80, 8, "physicssfxeventasset[] token", true},
                {"vfx_b", 88, 8, "physicsvfxeventasset[] token", true},
                {"records", 96, 8, "32 B record[] token", true},
                {"sfx_a_count", 104, 1, "i8"},
                {"vfx_a_count", 105, 1, "i8"},
                {"sfx_b_count", 106, 1, "i8"},
                {"vfx_b_count", 107, 1, "i8"},
                {"record_count", 108, 4, "i32 LE"},
                // MP 09DB1F84 / SP 0A328684 均按 u8 比较；名称只描述用途与源偏移。
                {"category_74", 116, 1, "u8"}};
            ff::ByteSpan root;
            if (!reader.bytes(header, 0, 120, root, failure)) {
                return false;
            }
            auto fields = iw_fastfile::physics_fields(root, layout);
            if (!physics_asset_fields(EventAccess{{graph}, references, result}, header, root, fields, failure, stop)) {
                return false;
            }
            data->value = std::move(fields);
            result.data_partial = true;
        } else if (type == 0x60e3b3c5) {
            ff::ByteSpan root;
            if (!reader.bytes(header, 0, 136, root, failure) ||
                !iw_fastfile::physics_debug_data(reader, header, root, false, *data, failure, stop)) {
                return false;
            }
        } else if (type == 0xb6e10510) {
            ff::ByteSpan root;
            if (!reader.bytes(header, 0, 80, root, failure)) {
                return false;
            }
            result.record.record_size = static_cast<std::uint32_t>(root.size());
            result.record.bytes.assign(root.begin(), root.end());
            const EventAccess access{{graph}, references, result};
            using namespace iw_fastfile;
            constexpr MayhemLayout layout{mayhem_root, mayhem_animation, {}, 24, false, false};
            const MayhemProjection<EventAccess, View> projection{access, layout, result.lease, stop};
            if (!projection.project({access, header}, root, *data, failure)) {
                return false;
            }
            result.data_partial = true;
        } else if (type == 0xc69eb639) {
            ff::ByteSpan root;
            if (!reader.bytes(header, 0, 72, root, failure) ||
                !surface_set_fields(reader, header, root, *data, failure, stop)) {
                return false;
            }
            result.data_partial = iw_fastfile::surface_has_raw_fields(*data);
        } else if (type == 0x0121073c) {
            if (!string_table_data(reader, header, *data, failure, stop)) {
                return false;
            }
            result.data_partial = true;
        } else if constexpr (type == 0x4e83dd5a || type == 0x38b44e16 || type == 0xdce66ab8) {
            constexpr std::string_view root_type = type == 0x4e83dd5a ? "HavokPhysicsMaterialList"
                : type == 0x38b44e16                                  ? "HavokPhysicsBodyQualityList"
                                                                      : "HavokPhysicsMotionPropertiesList";
            using namespace iw_fastfile;
            constexpr SourceWord layout[] = {{"registered_asset_key", 0, 8, "u64 LE", true},
                {"payload_bytes", 8, 4, "u32 LE"},
                {"payload", 16, 8, "TAG0 token", true}};
            ff::ByteSpan root;
            if (!reader.bytes(header, 0, 24, root, failure)) {
                return false;
            }
            result.record.record_size = static_cast<std::uint32_t>(root.size());
            result.record.bytes.assign(root.begin(), root.end());
            const NativeData bound{reader, header};
            auto fields = bound.fields(root, layout);
            auto &slot = native_slot(fields, 16);
            asset::DataReadRule rule{.count_offset = 8,
                .count_width = 4,
                .count = static_cast<std::size_t>(data_word(root.subspan(8, 4))),
                .stride = 1,
                .stream = 15,
                .alignment = 16,
                .condition = "Read the TAG0 extent for a nonzero owner token",
                .branch = std::string(root_type),
                .offset_base = "FastFile reference binding; TAG0 ITEM offsets are relative to DATA"};
            std::optional<View> target;
            if (!bound.target(slot, rule.count, target, failure)) {
                return false;
            }
            if (target) {
                rule.target = reader.position(*target);
                ff::ByteSpan raw;
                if (!reader.bytes(*target, 0, rule.count, raw, failure)) {
                    return false;
                }
                asset::DataValue payload;
                diagnostics::Failure issue;
                if (native::physics_library_payload(raw, root_type, rule.target, payload, issue, stop)) {
                    slot.value = std::move(payload.value);
                    slot.local_targets = std::move(payload.local_targets);
                    slot.state = payload.state;
                    slot.diagnostic = std::move(payload.diagnostic);
                } else if (issue.kind == diagnostics::FailureKind::cancelled) {
                    failure = std::move(issue);
                    return false;
                } else {
                    slot.value = asset::DataValue::Object{source_range("Bytes", 0, raw)};
                    slot.state = asset::DataFieldState::read_failed;
                    slot.diagnostic = asset::DataDiagnostic{issue.code, issue.message};
                }
                slot.summary = asset::DataSymbol{data_word(root.last(8)), {}};
            }
            slot.read_rule = std::make_shared<const asset::DataReadRule>(std::move(rule));
            data->value = std::move(fields);
            // 根 +0x0c 与未声明的 DATA 范围原样保留。
            result.data_partial = true;
        }
        result.data = std::move(data);
        return true;
    }

    namespace {
        struct DataRule {
            std::uint32_t type;
            bool resolve_references;
            decltype(&project_native_record<0xddc67364>) read;
            bool capture_positions = false;
        };

        constexpr DataRule rules[] = {{0x622d3ebe, true, project_native_record<0x622d3ebe>},
            {0x0121073c, false, project_native_record<0x0121073c>},
            {0x4e83dd5a, false, project_native_record<0x4e83dd5a>, true},
            {0x38b44e16, false, project_native_record<0x38b44e16>, true},
            {0xdce66ab8, false, project_native_record<0xdce66ab8>, true},
            {0x35ad7ff9, true, project_native_record<0x35ad7ff9>},
            {0x8bb5fcda, true, project_native_record<0x8bb5fcda>},
            {0x2a8801fa, false, project_native_record<0x2a8801fa>},
            {0xfc868746, false, project_native_record<0xfc868746>, true},
            {0x0aa295d1, false, project_native_record<0x0aa295d1>},
            {0x60e3b3c5, false, project_native_record<0x60e3b3c5>},
            {0xb6e10510, true, project_native_record<0xb6e10510>, true},
            {0xc69eb639, false, project_native_record<0xc69eb639>},
            {0xddc67364, true, project_native_record<0xddc67364>},
            {0xd2e4d060, false, project_native_record<0xd2e4d060>}};
    }

    bool data_record_type(std::uint32_t type) {
        return std::ranges::find(rules, type, &DataRule::type) != std::end(rules);
    }

    bool data_record_resolves_references(std::uint32_t type) {
        if (type == 0x523e0214u || type == 0xf4a4eb62u) {
            return true;
        }
        const auto rule = std::ranges::find(rules, type, &DataRule::type);
        return rule != std::end(rules) && rule->resolve_references;
    }

    bool data_record_captures_positions(std::uint32_t type) {
        const auto rule = std::ranges::find(rules, type, &DataRule::type);
        return rule != std::end(rules) && rule->capture_positions;
    }

    bool observed_record_type(std::uint32_t type) {
        const auto kind = ff::zone::type_kind(type);
        return kind && *kind != 63 && *kind != 186 && !data_record_type(type) && !localized_type(type) &&
            ff::zone::supports_observation(*kind);
    }

    namespace {
        /// @brief 以成功提交的读取观察为布局依据，不从源字值推断未读字段。
        struct ObservedRecord {
            using Field = ff::zone::ObservedField;
            using Kind = Field::Kind;
            const DataAccess &access;
            const ff::zone::ObservedFields &observations;
            const ff::zone::ObservedStructures &structures;
            const std::set<std::size_t> &initializations;
            asset::SourceRecord &record;
            std::stop_token stop;
            const catalog::IReferences *references;
            std::vector<View> parents;

            bool raw(View view, asset::DataValue &output, diagnostics::Failure &failure) const {
                asset::DataEncoding encoding{0, "bytes", {}, access.position(view)};
                if (view.size) {
                    if (!access.open_original(view, view.size, encoding.read_page, failure)) {
                        return false;
                    }
                    encoding.deferred_size = view.size;
                }
                output = {
                    asset::DataRawRange{view.size}, std::make_shared<const asset::DataEncoding>(std::move(encoding))};
                output.state = asset::DataFieldState::unknown_bytes;
                return true;
            }

            bool object(View view, asset::DataValue &output, diagnostics::Failure &failure) {
                using namespace iw_fastfile;
                using asset::DataFieldState;
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const ff::zone::BindingKey first{view.allocation, view.offset};
                const ff::zone::BindingKey last{view.allocation, view.offset + view.size};
                auto at = observations.lower_bound(first);
                const auto embedded = structures.find(view);
                const std::map<std::size_t, ff::zone::ObservedStructure> no_embedded;
                const auto &children = embedded == structures.end() ? no_embedded : embedded->second;
                if (((at == observations.end() || at->first >= last) && children.empty()) ||
                    std::ranges::find(parents, view) != parents.end()) {
                    return raw(view, output, failure);
                }
                ff::ByteSpan wire;
                if (!access.bytes(view, 0, view.size, wire, failure)) {
                    return false;
                }
                parents.push_back(view);
                asset::DataValue::Object fields;
                std::size_t end = 0;
                for (auto child = children.begin();
                    child != children.end() || (at != observations.end() && at->first < last);) {
                    const bool has_field = at != observations.end() && at->first < last;
                    const auto field_offset = has_field ? at->first.second - view.offset : view.size;
                    if (child != children.end() && child->first <= field_offset) {
                        const auto [offset, structure] = *child++;
                        if (offset < end) {
                            continue;
                        }
                        if (end < offset) {
                            fields.push_back(source_range("Bytes", end, wire.subspan(end, offset - end)));
                        }
                        asset::DataValue value;
                        if (!object(structure.child, value, failure)) {
                            parents.pop_back();
                            return false;
                        }
                        if (!std::holds_alternative<asset::DataValue::Object>(value.value)) {
                            value = asset::DataValue{asset::DataValue::Object{
                                {"Bytes", std::move(value), {}, asset::DataFieldRole::byte_range}}};
                        }
                        value = with_encoding(
                            std::move(value), offset, "inline structure", wire.subspan(offset, structure.child.size));
                        fields.push_back(
                            {std::string(structure.name), std::move(value), {}, asset::DataFieldRole::member});
                        end = offset + structure.child.size;
                        continue;
                    }
                    const auto offset = field_offset;
                    const auto &field = (at++)->second;
                    if (offset < end || field.width > view.size - offset) {
                        continue;
                    }
                    if (end < offset) {
                        fields.push_back(source_range("Bytes", end, wire.subspan(end, offset - end)));
                    }
                    const auto bytes = wire.subspan(offset, field.width);
                    const auto word = data_word(bytes);
                    asset::DataValue value;
                    std::string encoding;
                    if (field.kind <= Kind::floating_point) {
                        if (field.kind == Kind::signed_integer) {
                            const auto sign = std::uint64_t{1} << (field.width * 8 - 1);
                            value.value = std::bit_cast<std::int64_t>((word ^ sign) - sign);
                            encoding = std::format("i{} LE", field.width * 8);
                        } else if (field.kind == Kind::floating_point) {
                            value.value = field.width == 4 ? double(std::bit_cast<float>(std::uint32_t(word)))
                                                           : std::bit_cast<double>(word);
                            encoding = std::format("f{} LE", field.width * 8);
                        } else {
                            value.value = word;
                            encoding = std::format("u{} LE", field.width * 8);
                        }
                        if (field.name.empty()) {
                            value.state = DataFieldState::unknown_use;
                        } else if (field.name == "registered_asset_key") {
                            value.value = asset::DataSymbol{word, {}};
                        }
                        value = with_encoding(std::move(value), offset, std::move(encoding), bytes);
                    } else {
                        value = with_encoding({asset::DataSymbol{word, {}}},
                            offset,
                            field.kind == Kind::asset         ? "asset token"
                                : field.kind == Kind::cstring ? "CString token"
                                                              : "FastFile token",
                            bytes);
                        diagnostics::Failure issue;
                        if (!reference(view, value, field, word, issue)) {
                            if (issue.kind == diagnostics::FailureKind::cancelled) {
                                failure = std::move(issue);
                                return false;
                            }
                            value.state = DataFieldState::read_failed;
                            value.diagnostic = asset::DataDiagnostic{issue.code, issue.message};
                        }
                    }
                    fields.push_back(
                        {field.name.empty() ? std::format("field_{:02x}", offset) : std::string(field.name),
                            std::move(value)});
                    end = offset + field.width;
                }
                if (end < view.size) {
                    fields.push_back(source_range("Bytes", end, wire.subspan(end)));
                }
                parents.pop_back();
                locate_fields(fields, access.position(view));
                output.value = std::move(fields);
                return true;
            }

            bool reference(View owner,
                asset::DataValue &slot,
                const Field &field,
                std::uint64_t word,
                diagnostics::Failure &failure) {
                using namespace iw_fastfile;
                using asset::DataFieldState;
                const auto count_at = field.count_offset && *field.count_offset >= owner.offset &&
                        *field.count_offset - owner.offset < owner.size
                    ? std::optional{*field.count_offset - owner.offset}
                    : std::nullopt;
                asset::DataReadRule rule{.count_offset = count_at,
                    .count_width = field.count_width,
                    .count = field.count,
                    .stride = field.stride,
                    .alignment = field.alignment,
                    .condition = std::string(field.count_expression),
                    .branch = std::string(field.branch)};
                if (field.kind == Kind::array || count_at || !field.count_expression.empty() || !field.branch.empty()) {
                    rule.offset_base = "Bound FastFile reference";
                    slot.read_rule = std::make_shared<const asset::DataReadRule>(rule);
                }
                if (!word) {
                    slot.value = std::monostate{};
                    slot.state = DataFieldState::empty_reference;
                    return true;
                }
                const auto offset = *slot.encoding->offset;
                if (field.kind == Kind::asset) {
                    auto &symbol = std::get<asset::DataSymbol>(slot.value);
                    const auto format_type =
                        std::ranges::find(ff::zone::native_types, field.asset_kind, &ff::zone::NativeType::kind);
                    if (format_type != std::end(ff::zone::native_types)) {
                        const auto declared = std::ranges::find(source_types, format_type->hash, &SourceType::hash);
                        if (declared != std::end(source_types)) {
                            symbol.name = declared->name;
                        }
                    }
                    std::optional<View> native;
                    std::optional<asset::AssetRef> target;
                    diagnostics::Failure issue;
                    const bool bound = access.graph.asset_field(owner, offset, field.asset_kind, native, issue) &&
                        (!native ||
                            (references && format_type != std::end(ff::zone::native_types)
                                    ? typed_record_ref(access.graph,
                                          *native,
                                          field.asset_kind,
                                          format_type->hash,
                                          *references,
                                          target,
                                          issue)
                                    : access.graph.asset_reference(*native, target, issue)));
                    if (!bound) {
                        target.reset();
                        if (issue.kind == diagnostics::FailureKind::cancelled) {
                            failure = std::move(issue);
                            return false;
                        }
                        slot.diagnostic = asset::DataDiagnostic{issue.code, issue.message};
                    }
                    if (target) {
                        slot.summary = symbol;
                        slot.value = std::make_shared<const asset::AssetRef>(*target);
                        if (std::ranges::find(record.dependencies, *target) == record.dependencies.end()) {
                            record.dependencies.push_back(std::move(*target));
                        }
                    } else {
                        slot.state = DataFieldState::unbound_reference;
                    }
                    return true;
                }
                const NativeData reader{access, owner};
                std::optional<View> bound;
                if (field.stride && field.count > SIZE_MAX / field.stride) {
                    failure = {"invalid_content", "Observed array extent exceeds source coordinates"};
                    return false;
                }
                const auto extent = field.stride * field.count;
                if (!reader.target(slot, extent, bound, failure)) {
                    return false;
                }
                if (!bound) {
                    return true;
                }
                auto target = *bound;
                if (field.kind == Kind::cstring) {
                    bool present;
                    std::string text;
                    if (!access.string(owner, offset, text, present, failure)) {
                        return false;
                    }
                    if (present) {
                        slot.summary = std::get<asset::DataSymbol>(slot.value);
                        slot.value = std::move(text);
                    }
                    return true;
                }
                if (field.kind == Kind::array) {
                    target.size = extent;
                }
                asset::DataValue payload;
                if (target.owner != owner.owner) {
                    slot.state = DataFieldState::unbound_reference;
                    return true;
                }
                if (initializations.contains(target.allocation)) {
                    slot.state = DataFieldState::initialization;
                    rule.stream = 11;
                    rule.branch = "Stream 11 initialization";
                    slot.read_rule = std::make_shared<const asset::DataReadRule>(std::move(rule));
                    return true;
                }
                if (field.kind == Kind::array && field.stride) {
                    const auto first = observations.lower_bound({target.allocation, target.offset});
                    const ff::zone::BindingKey last{target.allocation, target.offset + target.size};
                    if (first != observations.end() && first->first < last) {
                        return reader.array(slot,
                            field.count,
                            field.stride,
                            stop,
                            failure,
                            [&](const auto &row, ff::ByteSpan, asset::DataValue &value, diagnostics::Failure &issue) {
                            return object(row.base, value, issue);
                        },
                            rule);
                    }
                }
                if (!object(target, payload, failure)) {
                    return false;
                }
                slot.summary = std::get<asset::DataSymbol>(slot.value);
                slot.value = asset::DataValue::Object{{"Contents", std::move(payload), {}, asset::DataFieldRole::view}};
                slot.navigation_field = 0;
                rule.target = access.position(target);
                rule.target_size = target.size;
                if (rule.target) {
                    rule.stream = rule.target->stream;
                }
                slot.read_rule = std::make_shared<const asset::DataReadRule>(std::move(rule));
                return true;
            }
        };
    }

    /** @brief 读取碰撞图环境区的原始计数、天空材质及序列声明。 */
    static bool collision_environment_declarations(const ff::PackageGraph &graph,
        View root,
        asset::RecordData &record,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        ff::ByteSpan header;
        if (!graph.bytes(root, header, failure)) {
            return false;
        }
        if (header.size() != 0x2220) {
            failure = {"unsupported_layout", "FF25 collision environment has an unverified root"};
            return false;
        }
        constexpr std::uint32_t row_extent = 128;
        const auto regular = std::uint32_t(ff::zone::decode<std::uint16_t>(header.subspan(0x220c, 2)));
        const auto alternate = std::uint32_t(header[0x220f]);
        const auto count = regular + alternate;
        record.fields.push_back({0x220c, 2, "collision_environment_row_count", std::to_string(regular)});
        record.fields.push_back({0x220f, 1, "collision_environment_alternate_row_count", std::to_string(alternate)});
        // MP 087f60f7 / SP 08668e17 将此原字段作为运行时备用状态索引的上界。
        record.fields.push_back(
            {0x2210, 1, "collision_environment_alternate_selector_limit", std::to_string(header[0x2210])});
        if (!count) {
            return true;
        }
        std::optional<View> table;
        if (!graph.resolve(root, 16, table, failure)) {
            return false;
        }
        if (!table || table->size != count * row_extent) {
            failure = {"missing_dependency", "FF25 collision environment rows differ from the original count"};
            return false;
        }
        ff::ByteSpan rows;
        if (!graph.bytes(*table, rows, failure)) {
            return false;
        }
        for (std::uint32_t index = 0; index < count; ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto offset = index * row_extent;
            const auto row = rows.subspan(offset, row_extent);
            // MP 087f5f50 和 SP 08668c70 均使用 +62 的凸体组计数及 +96 的组指针。
            const auto groups = ff::zone::decode<std::uint16_t>(row.subspan(62, 2));
            const auto material = ff::zone::decode<std::uint64_t>(row.subspan(80, 8));
            const auto second = ff::zone::decode<std::uint64_t>(row.subspan(88, 8));
            const auto timeline = ff::zone::decode<std::uint64_t>(row.subspan(112, 8));
            record.fields.push_back({offset + 62,
                2,
                "collision_environment_sky",
                std::format(
                    "row={}, convex_groups={}, material_token=0x{:016x}, second_token=0x{:016x}, timeline_token=0x{:016x}",
                    index,
                    groups,
                    material,
                    second,
                    timeline)});
            // MP 0880be44 / SP 0867ed84 在选定环境行中读取同一个原 u16 选择器。
            record.fields.push_back({offset + 64,
                2,
                "collision_environment_light_selector",
                std::format("row={}, selector={}", index, ff::zone::decode<std::uint16_t>(row.subspan(64, 2)))});
            // MP 087f62b7 / SP 08668fd7 复制原行，分别在 086de6ca / 08557f6b 提交 +0x68 的角宽。
            // 原主光生产者再将该度数折半转为弧度，用于正弦、余弦及正切参数。
            record.fields.push_back({offset + 0x68,
                4,
                "collision_environment_sun_angle_degrees",
                std::format("row={}, degrees={:.9g}", index, ff::zone::decode<float>(row.subspan(0x68, 4)))});
        }
        return true;
    }

    bool project_observed_record(const ff::PackageGraph &graph,
        View root,
        asset::SourceRecord &record,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const catalog::IReferences *references) {
        const ff::LoadedZone *owner;
        if (!graph.origin(root, owner, failure)) {
            return false;
        }
        if (record.record.pool_enum == 28) {
            diagnostics::Failure sky_failure;
            if (!collision_environment_declarations(graph, root, record.record, sky_failure, stop)) {
                if (!asset::isolatable_content_error(sky_failure.code)) {
                    failure = std::move(sky_failure);
                    return false;
                }
                record.record.diagnostics.push_back({sky_failure.code, sky_failure.message});
            }
        }
        const DataAccess access{graph};
        const auto &storage = owner->session->storage();
        ObservedRecord projection{access,
            storage.observed_fields,
            storage.observed_structures,
            storage.observed_initializations,
            record,
            stop,
            references};
        asset::DataValue output;
        if (!projection.object(root, output, failure)) {
            return false;
        }
        if (!std::holds_alternative<asset::DataValue::Object>(output.value)) {
            asset::DataValue::Object ranges;
            ranges.push_back({"Bytes", std::move(output), {}, asset::DataFieldRole::byte_range});
            output = asset::DataValue{std::move(ranges)};
        }
        record.data = std::make_shared<const asset::DataValue>(std::move(output));
        record.data_partial = true;
        return true;
    }

    bool project_record_data(const ff::PackageGraph &graph,
        View header,
        std::uint32_t type,
        asset::SourceRecord &result,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const catalog::IReferences *references) {
        const auto rule = std::ranges::find(rules, type, &DataRule::type);
        if (rule == std::end(rules)) {
            failure = {"unsupported_asset", "FF25 native type has no raw asset rule"};
            return false;
        }
        return rule->read(graph, header, result, failure, stop, references);
    }
}
