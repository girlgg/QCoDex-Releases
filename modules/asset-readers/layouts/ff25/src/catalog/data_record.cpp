#include <qcodex/asset_readers/iw_fastfile/script_file.hpp>
#include <qcodex/asset_readers/iw_fastfile/script_tree.hpp>
#include <qcodex/asset/script_graph.hpp>
#include <qcodex/asset_readers/iw_fastfile/configuration_data.hpp>
#include "record.hpp"
#include "occurrence.hpp"
#include "source_types.hpp"
#include "bounded.hpp"
#include "../native/fastfile/localized_strings.hpp"
#include <map>
#include "animation_data.hpp"
#include "../native/material_layout.hpp"
#include "../native/materials.hpp"
#include "../native/physics_asset.hpp"
#include "../native/physics_library.hpp"
#include "../native/fastfile/zone/tables.hpp"
#include <qcodex/asset_readers/iw_fastfile/physics_asset_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_debug_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_pipeline_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_shape_data.hpp>
#include <qcodex/asset_readers/iw_fastfile/physics_event_data.hpp>
#include "../native/model_record.hpp"
#include "../native/world_source.hpp"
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

    bool bind_material_images(native::MaterialReader &reader,
        const ff::PackageGraph &graph,
        const catalog::IReferences *references,
        asset::SourceReceipt &source,
        diagnostics::Failure &failure) {
        if (!references) {
            return true;
        }
        return reader.bind_image_references([&](auto view, auto &ref, auto &error) {
            return typed_record_ref(graph, view, 14, 0xb35135fa, *references, ref, error);
        }, source.dependencies, failure);
    }

    namespace {
        using View = ff::zone::View;

        /// @brief 单个配置资产内按来源和原生位置复用编码字符串，保留首次解码诊断。
        struct ConfigurationStrings {
            asset::SourceRecord &record;
            std::string_view encoding;
            std::stop_token stop;
            std::map<View, std::string> values;

            bool decode(ff::ByteSpan raw, std::string &output, diagnostics::Failure &failure) const {
                if (encoding.empty()) {
                    failure = {"unsupported_string_encoding", "Encoded configuration text requires a source codec"};
                    return false;
                }
                native::strings::Codec codec;
                if (!native::strings::codec(encoding, codec, failure)) {
                    return false;
                }
                return native::strings::decode(raw, output, failure, stop, codec);
            }
        };

        /// @brief 复用 FF25 图中的有界视图，保留原绑定和实际提供方来源。
        struct DataAccess {
            const ff::PackageGraph &graph;
            ConfigurationStrings *strings = nullptr;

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
                                return asset::DataPosition{span.stream,
                                    span.start + at.offset - span.object->offset,
                                    true,
                                    owner != &graph.zones().front()};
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

            std::span<const iw_fastfile::SourceWord> model_words(View base) const {
                const ff::LoadedZone *owner;
                diagnostics::Failure ignored;
                if (!graph.origin(base, owner, ignored)) {
                    return {};
                }
                const auto &layouts = owner->session->storage().observed_layouts;
                const auto found = layouts.find(base);
                return found == layouts.end() ? std::span<const iw_fastfile::SourceWord>{} : found->second;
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
                const auto raw = text.first(static_cast<std::size_t>(end - text.begin()));
                if (strings && !raw.empty() && raw.front() >= 0x80 && raw.front() < 0xc0) {
                    if (const auto found = strings->values.find(*target); found != strings->values.end()) {
                        output = found->second;
                        return true;
                    }
                    diagnostics::Failure issue;
                    if (!strings->decode(raw, output, issue)) {
                        if (!native::strings::isolatable_decode_error(issue.code)) {
                            failure = std::move(issue);
                            return false;
                        }
                        strings->record.record.diagnostics.push_back({issue.code, issue.message});
                        output.assign(reinterpret_cast<const char *>(raw.data()), raw.size());
                    }
                    strings->values.emplace(*target, output);
                    return true;
                }
                output.assign(reinterpret_cast<const char *>(text.data()), raw.size());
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

        /** @brief 原 32 B 元素的两个四分量存储，保持每个 f32 的原位置和位模式。
         * @note MP 02A9EB0A/02A9EB15、0AAD45DC 等消费原两个 16 B 向量；没有恢复成员原名。
         */
        DataValue::Object physics_private_vectors(ff::ByteSpan bytes, const iw_fastfile::RecordLayout &layout) {
            using namespace iw_fastfile;
            auto fields = source_words(bytes, layout.words);
            for (const auto name : {"vector_00", "vector_10"}) {
                const auto offset = layout.at(name);
                DataValue::Array components;
                for (std::size_t index = 0; index < 4; ++index) {
                    components.push_back(
                        source_float({}, bytes.subspan(offset + index * 4, 4), offset + index * 4).data);
                }
                const auto field = std::ranges::find(fields, name, &asset::DataField::name);
                field->data = with_encoding({std::move(components)}, offset, "f32[4] LE", bytes.subspan(offset, 16));
            }
            return fields;
        }

        /** @brief FF25 根 +0x28 的 48 B 记录与来源声明的四个数组。 */
        bool physics_private_record(const DataAccess &reader,
            View owner,
            DataValue &slot,
            const iw_fastfile::PhysicsAssetLayouts &layouts,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using namespace iw_fastfile;
            if (!data_word(slot.encoding->bytes)) {
                slot.value = std::monostate{};
                return true;
            }
            const auto &layout = layouts.private_record;
            std::vector<std::uint8_t> bytes(layout.size);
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
            auto fields = physics_fields(bytes, layout.words);
            locate_fields(fields, reader.position(*target));
            for (const auto name : physics_asset_private_children) {
                const auto &array = layouts.private_arrays.find(name)->second;
                const auto element = [&](View, ff::ByteSpan raw, DataValue &value, diagnostics::Failure &) {
                    if (name == "array_10") {
                        value.value = physics_private_vectors(raw, *array.row);
                    } else if (name == "array_20") {
                        // MP 0AAD8147…0AAD8187、SP 0B1856B7…0B1856F7 的原 u32 存储。
                        value.value = asset::DataSymbol{data_word(raw.subspan(array.row->at("index"), 4)), {}};
                    } else {
                        value.value = physics_fields(raw, array.row->words);
                    }
                    return true;
                };
                const std::string_view encoding =
                    name == "array_20" ? array.row->fields.at("index").encoding : "native record";
                if (!physics_array(reader,
                        *target,
                        physics_slot(fields, array.slot),
                        data_word(ff::ByteSpan(bytes).subspan(*array.count_at, 4)),
                        array.row->size,
                        encoding,
                        element,
                        failure,
                        stop,
                        {.count_offset = *array.count_at, .count_width = 4, .alignment = array.alignment})) {
                    return false;
                }
            }
            physics_target(slot, "Record", with_encoding({std::move(fields)}, 0, "Private collision record", bytes));
            return true;
        }

        /** @brief 绑定 FF25 头部现有的原字段，按每个引用自己的边界发布正文。 */
        bool physics_asset_fields(const EventAccess &access,
            View header,
            ff::ByteSpan root,
            const iw_fastfile::PhysicsAssetLayouts &layouts,
            const native::physics_layout::Layouts &tag0,
            DataValue::Object &fields,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using namespace iw_fastfile;
            locate_fields(fields, access.position(header));
            const auto &payload_layout = layouts.array("payload");
            auto &payload = physics_slot(fields, payload_layout.slot);
            const auto size = static_cast<std::size_t>(data_word(root.subspan(*payload_layout.count_at, 4)));
            asset::DataReadRule payload_rule{.count_offset = *payload_layout.count_at,
                .count_width = 4,
                .count = size,
                .stride = 1,
                .stream = layouts.root.child_stream,
                .condition = "Nonzero native binding",
                .offset_base = "FastFile reference binding; TAG0 offsets are relative to their source block"};
            if (!data_word(payload.encoding->bytes)) {
                payload.value = std::monostate{};
                payload.state = asset::DataFieldState::empty_reference;
            } else if (size) {
                std::optional<View> target;
                if (!access.resolve(header, payload_layout.slot, size, target, failure)) {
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
                        tag0,
                        static_cast<std::uint32_t>(data_word(root.subspan(*layouts.array("array_18").count_at, 4))),
                        static_cast<std::uint32_t>(data_word(root.subspan(*layouts.array("array_10").count_at, 4))),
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
            for (const auto name : physics_asset_ff25_arrays) {
                const auto &array = layouts.array(name);
                const bool bytes = name == "array_18";
                const auto raw_field = bytes ? "value" : name == "array_10" ? "key" : "mask";
                const auto &field = array.row->fields.at(raw_field);
                const auto element = [&](View, ff::ByteSpan raw, DataValue &value, diagnostics::Failure &) {
                    const auto word = data_word(raw.subspan(field.offset, field.width));
                    if (bytes) {
                        value.value = word;
                    } else {
                        value.value = asset::DataSymbol{word, {}};
                    }
                    return true;
                };
                if (!physics_array(access,
                        header,
                        physics_slot(fields, array.slot),
                        physics_i32(root, *array.count_at),
                        array.row->size,
                        field.encoding,
                        element,
                        failure,
                        stop,
                        {.count_offset = *array.count_at, .count_width = 4, .stream = layouts.root.child_stream})) {
                    return false;
                }
            }
            if (!physics_private_record(
                    access, header, physics_slot(fields, layouts.array("private_28").slot), layouts, failure, stop)) {
                return false;
            }
            for (const auto name : physics_asset_event_slots) {
                const auto &array = layouts.array(name);
                const auto at = array.row->at("asset");
                const bool visual = name.starts_with("vfx_");
                const auto event = [&](View slot, ff::ByteSpan raw, DataValue &value, diagnostics::Failure &issue) {
                    return access.physics_event_reference(
                        access.at(slot, at, 8), raw.subspan(at, 8), visual, value, issue);
                };
                if (!physics_array(access,
                        header,
                        physics_slot(fields, array.slot),
                        std::bit_cast<std::int8_t>(root[*array.count_at]),
                        array.row->size,
                        visual ? "physicsvfxeventasset token" : "physicssfxeventasset token",
                        event,
                        failure,
                        stop,
                        {.count_offset = *array.count_at, .count_width = 1, .stream = layouts.root.child_stream})) {
                    return false;
                }
            }
            const auto record = [&](View row, ff::ByteSpan raw, DataValue &value, diagnostics::Failure &issue) {
                return physics_effect_record(access, row, raw, layouts, value, issue, stop);
            };
            const auto &records = layouts.array("records");
            return physics_array(access,
                header,
                physics_slot(fields, records.slot),
                physics_i32(root, *records.count_at),
                records.row->size,
                "Effect record",
                record,
                failure,
                stop,
                {.count_offset = *records.count_at, .count_width = 4, .stream = layouts.root.child_stream});
        }

        /// @brief COD26 0x8a23382 依次读取键和值。COD25 0x8cb602b 与 COD26 0x8a22cc0 按标签解释值。
        struct BundleLayout {
            using Wire = iw_fastfile::RecordLayout;
            using Layout = native::FeatureDataLayouts;
            const Layout &source;
            const Wire &dictionary = source.array, &value = source.value, &text = source.string;
            std::string_view keys = "array_00", secondary = "array_08";
            iw_fastfile::ScriptBranch branch(std::uint8_t tag) const {
                using K = iw_fastfile::ScriptKind;
                using T = Layout::Child;
                if (const auto it = source.branches.find(tag); it != source.branches.end()) {
                    switch (it->second.child) {
                    case T::string:
                        return {K::text, &text};
                    case T::array:
                        return {K::dictionary, &dictionary};
                    case T::object:
                        return {K::list, &source.object};
                    case T::string_wrapper:
                        return {K::wrapped, &source.string_wrapper, source.string_wrapper.at("record")};
                    case T::string_wrapper_extended:
                        return {
                            K::wrapped, &source.string_wrapper_extended, source.string_wrapper_extended.at("record")};
                    }
                }
                switch (tag) {
                case 1:
                    return {K::boolean};
                case 2:
                    return {K::integer};
                case 3:
                    return {K::real};
                case 12:
                    return {K::symbol32};
                case 4:
                case 11:
                case 13:
                case 14:
                case 15:
                case 16:
                case 17:
                    return {K::symbol};
                default:
                    return {};
                }
            }
            using V = asset::ScriptValue;
            asset::ScriptGraph &graph;
            /// @brief 分配、偏移、大小和对象类型共同确定身份，不能按内容或哈希合并实例。
            struct Node {
                std::size_t index;
                bool active;
            };
            mutable std::map<std::pair<View, bool>, Node> visited;

            bool reserve(std::size_t count, std::size_t stride, diagnostics::Failure &failure) const {
                constexpr std::size_t maximum = 1024ull * 1024 * 1024;
                if (count > (maximum - graph.bytes) / stride) {
                    failure = {"resource_limit", "ScriptBundle graph exceeds its storage budget"};
                    return false;
                }
                graph.bytes += count * stride;
                return true;
            }
            bool visit(auto &tree, View base, V &out, std::size_t depth, bool dictionary_node) const {
                if (tree.stop.stop_requested()) {
                    tree.failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto [it, inserted] =
                    visited.try_emplace(std::pair{base, dictionary_node}, Node{graph.nodes.size(), true});
                out.value = asset::ScriptReference{it->second.index};
                if (depth) {
                    ++graph.edges;
                }
                if (!inserted) {
                    ++graph.shared;
                    graph.cycles += it->second.active;
                    return true;
                }
                graph.depth = std::max(graph.depth, depth);
                if (depth > 64 || !reserve(1, sizeof(V) + sizeof(Node) + sizeof(View) + 96, tree.failure)) {
                    if (depth > 64) {
                        tree.failure = {"resource_limit", "ScriptBundle object depth exceeds 64"};
                    }
                    return false;
                }
                auto &node = graph.nodes.emplace_back();
                if (!(dictionary_node ? tree.dictionary_fields(base, node, depth) : list(tree, base, node, depth))) {
                    return false;
                }
                it->second.active = false;
                return true;
            }
            bool list(auto &tree, View base, V &out, std::size_t depth) const {
                auto &fields = out.value.emplace<V::Object>();
                ff::ByteSpan bytes;
                if (!tree.reader.bytes(base, source.object.at("tag"), 1, bytes, tree.failure)) {
                    return false;
                }
                const auto tag = bytes[0];
                fields.push_back({"elementTag", {std::uint64_t(tag)}});
                if (!tree.array(base,
                        source.object,
                        "arrays",
                        source.pointer.size,
                        fields.emplace_back("arrays", V{}).data,
                        [&](View slot, V &element) {
                    auto offset = source.pointer.at("record");
                    if (tag != source.nested_array_tag) {
                        if (!tree.word(slot, offset, 8, element)) {
                            return false;
                        }
                        const auto raw = std::get<asset::DataSymbol>(element.value).number;
                        const auto low = static_cast<std::uint32_t>(raw);
                        if (tag == 1) {
                            element.value = low != 0;
                        } else if (tag == 2) {
                            element.value = std::int64_t(std::bit_cast<std::int32_t>(low));
                        } else if (tag == 3 && std::isfinite(std::bit_cast<float>(low))) {
                            element.value = double(std::bit_cast<float>(low));
                        } else if (tag == 12) {
                            element.value = asset::DataSymbol{low, {}};
                        } else if (branch(tag).kind != iw_fastfile::ScriptKind::symbol) {
                            tree.partial = true;
                        }
                        return true;
                    }
                    std::optional<View> child;
                    if (!tree.reader.resolve(slot, offset, dictionary.size, child, tree.failure)) {
                        return false;
                    }
                    return !child || tree.dictionary(*child, element, depth);
                })) {
                    return false;
                }
                return tree.array(base,
                    source.object,
                    "lists",
                    source.entry_list.size,
                    fields.emplace_back("lists", V{}).data,
                    [&](View list, V &item) {
                    auto &row = item.value.emplace<V::Object>();
                    return tree.word(list, 0, 8, row.emplace_back("word_00", V{}).data) &&
                        tree.array(list,
                            source.entry_list,
                            "entries",
                            source.entry.size,
                            row.emplace_back("entries", V{}).data,
                            [&](View entry, V &element) {
                        auto &parts = element.value.emplace<V::Object>();
                        for (auto name : {"array_00", "array_10"}) {
                            const auto size =
                                std::string_view(name) == "array_00" ? source.index.size : source.word.size;
                            if (!tree.array(entry,
                                    source.entry,
                                    name,
                                    size,
                                    parts.emplace_back(name, V{}).data,
                                    [&](View at, V &v) {
                                return tree.word(at, 0, size, v);
                            })) {
                                return false;
                            }
                        }
                        return tree.array(entry,
                                   source.entry,
                                   "values",
                                   value.size,
                                   parts.emplace_back("values", V{}).data,
                                   [&](View at, V &v) {
                            return tree.variant(at, value, v.value.emplace<V::Object>(), depth);
                        }) &&
                            tree.variant(entry, source.entry, parts, depth);
                    });
                });
            }
        };

        /** @brief COD25 0xa8bf710 与 COD26 0xade0440 按列访问，第二组 u16 索引取值。 */
        bool string_table_data(const DataAccess &reader,
            View header,
            DataValue &output,
            asset::SourceRecord &record,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &layouts = reader.graph.model_layouts();
            const auto &root = layouts.string_table;
            DataValue rows;
            if (!iw_fastfile::read_table(reader,
                    header,
                    root,
                    layouts.string_table_row,
                    "records",
                    "indices_1",
                    layouts.string_table_index_stride,
                    layouts.string_table_aux_stride,
                    [&](std::uint8_t tag) {
                const auto &v = layouts.string_table_values[tag];
                return iw_fastfile::CellLayout{v.stride,
                    tag == 0 || tag > 11 ? "unknown"
                        : v.string       ? "string"
                        : tag == 2       ? "i64"
                        : tag == 3       ? "f32"
                        : tag == 4       ? "bool"
                                         : "symbol"};
            },
                    rows,
                    record.data_partial,
                    failure,
                    stop)) {
                return false;
            }
            ff::ByteSpan bytes;
            if (!reader.bytes(header, 0, root.size, bytes, failure)) {
                return false;
            }
            auto fields = iw_fastfile::source_words(bytes, root.words);
            record.configuration_field = fields.size();
            fields.push_back({"Rows", std::move(rows)});
            output.value = std::move(fields);
            return true;
        }

        /// @brief 读取 FF25 MP / SP 的原生相对 DATA 数组。各侧都没有 TYPE/ITEM 索引。
        bool physics_shape_record(const EventAccess &access,
            View header,
            ff::ByteSpan root,
            const iw_fastfile::PhysicsFxLayouts &layouts,
            DataValue &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using namespace iw_fastfile;
            const auto &layout = layouts.shape;
            const auto &wire = layouts.payload;
            auto fields = source_words(root, layout.words);
            const auto sound = layout.at("materialsfxtable");
            const auto sound_raw = root.subspan(sound, 8);
            DataValue material;
            if (!access.material_reference(access.at(header, sound, 8), sound_raw, material, failure)) {
                return false;
            }
            const auto field = std::ranges::find(fields, "materialsfxtable", &asset::DataField::name);
            field->data = with_encoding(std::move(material), sound, "materialsfxtable token", sound_raw);
            const auto size = data_word(root.subspan(layout.count_at("tag0_payload"), 4));
            std::optional<View> target;
            if (!access.resolve(header, layout.at("tag0_payload"), size, target, failure)) {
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
                const auto &inline_tag0 = wire.inline_tag0;
                const auto data_length = inline_tag0.at("data_length"), sdk_length = inline_tag0.at("sdk_length");
                if (blob.size() < inline_tag0.size + wire.shapes.size ||
                    length(inline_tag0.at("outer_length")) != blob.size() ||
                    text(inline_tag0.at("outer_marker"), 4) != "TAG0" ||
                    length(sdk_length) != data_length - sdk_length ||
                    text(inline_tag0.at("sdk_marker"), wire.inline_sdk_marker.size()) != wire.inline_sdk_marker ||
                    length(data_length) != blob.size() - data_length ||
                    text(inline_tag0.at("data_marker"), 4) != "DATA") {
                    return invalid_shape(failure, "FF25 physics shape blob differs from its TAG0/SDKV/DATA layout");
                }
                const auto data = blob.subspan(inline_tag0.size);
                const auto displacement = [&](std::size_t at) {
                    return std::bit_cast<std::int64_t>(data_word(data.subspan(at, 8)));
                };
                const auto shape_descriptor = wire.shapes.at("shapes");
                const auto scale_descriptor = wire.shapes.at("scales");
                const auto count_at = wire.relative64.at("count");
                const auto pointer_at = wire.relative64.at("displacement");
                const auto count = data_word(data.subspan(shape_descriptor + count_at, 4));
                const auto shape_ptr = shape_descriptor + pointer_at, scale_ptr = scale_descriptor + pointer_at;
                const auto shape_rel = displacement(shape_ptr), scale_rel = displacement(scale_ptr);
                std::size_t shape_array = 0, scale_array = 0;
                if (count != data_word(data.subspan(scale_descriptor + count_at, 4)) ||
                    count > data.size() / wire.relative_slot.size || count > data.size() / wire.scale.size ||
                    (count && (!shape_rel || !scale_rel)) ||
                    !shape_relative(data, shape_ptr, shape_rel, count * wire.relative_slot.size, shape_array) ||
                    !shape_relative(data, scale_ptr, scale_rel, count * wire.scale.size, scale_array)) {
                    return invalid_shape(failure, "FF25 physics shape DATA arrays disagree or exceed the payload");
                }
                // 按两侧匹配的 hkRelArray 原生声明展示容量字，实际读取范围仍由元素数决定。
                DataValue::Object array_fields;
                for (const auto &[name, descriptor] : {std::pair{"shapes.capacityAndFlags", shape_descriptor},
                         std::pair{"scales.capacityAndFlags", scale_descriptor}}) {
                    const auto at = descriptor + wire.relative64.at("capacityAndFlags");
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
                    const auto slot = shape_array + i * wire.relative_slot.size + wire.relative_slot.at("displacement");
                    const auto relative = displacement(slot);
                    if (!relative || !shape_relative(data, slot, relative, wire.object.size, object)) {
                        return invalid_shape(failure, "FF25 physics shape pointer is outside DATA");
                    }
                    const auto code = data[object + wire.object.at("type")];
                    const auto variant = std::ranges::find(wire.variants, code, &PhysicsShapeVariant::code);
                    if (variant == wire.variants.end()) {
                        failure = {"unsupported_content", "FF25 physics shape dynamic type has no verified layout"};
                        return false;
                    }
                    const auto extent = variant->kind == PhysicsShapeKind::box ? wire.box.size
                        : variant->kind == PhysicsShapeKind::cylinder          ? wire.cylinder.size
                                                                               : wire.object.size;
                    const ShapeObject view{.variant = *variant,
                        .index = i,
                        .offset = object,
                        .extent = extent,
                        .scale_offset = scale_array + i * wire.scale.size};
                    if (!append_physics_shape(data, view, wire, preview, shapes, access.record.data_partial, failure)) {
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
    }

    /// @brief 投影表面头、共享描述和有界子记录。读取外部几何由渲染入口负责。
    static bool surface_set_fields(const DataAccess &reader,
        View header,
        ff::ByteSpan root,
        DataValue &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        using namespace iw_fastfile;
        const auto &layouts = reader.graph.model_layouts();
        const auto &set_layout = layouts.surface_set;
        const auto &surface_layout = layouts.surface;
        const auto &shared = layouts.shared_buffer;
        const auto &subdivision = layouts.subdivision;
        const auto slot = [](DataValue::Object &fields, std::string_view name) -> DataValue & {
            return std::ranges::find(fields, name, &asset::DataField::name)->data;
        };
        const auto &external_words = shared.projections.at("geometry_stream_key");
        const auto buffers = [&](View owner, const ModelRecordLayout &layout, DataValue::Object &fields) {
            for (const auto name : {"geometry_buffer", "instance_buffer"}) {
                const auto at = layout.at(name);
                std::optional<View> target;
                if (!reader.resolve(owner, at, shared.size, target, failure)) {
                    return false;
                }
                auto &field = slot(fields, name);
                if (!target) {
                    field.value = std::monostate{};
                    continue;
                }
                ff::ByteSpan bytes;
                if (!reader.bytes(*target, 0, shared.size, bytes, failure)) {
                    return false;
                }
                const bool resident = data_word(bytes.subspan(shared.at("inline_data"), 8)) != 0;
                field.value = source_words(bytes, resident ? shared.words : external_words);
            }
            return true;
        };
        auto fields = NativeData{reader, header}.fields(root, set_layout.words);
        if (!buffers(header, set_layout, fields)) {
            return false;
        }
        const auto count = data_word(root.subspan(set_layout.count_at("surfaces"), 2));
        std::optional<View> array;
        if (!reader.resolve(header, set_layout.at("surfaces"), count * surface_layout.size, array, failure)) {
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
            const auto owner = reader.at(*array, i * surface_layout.size, surface_layout.size);
            ff::ByteSpan bytes;
            if (!reader.bytes(owner, 0, surface_layout.size, bytes, failure)) {
                return false;
            }
            auto surface = source_words(bytes, surface_layout.words);
            if (!buffers(owner, surface_layout, surface)) {
                return false;
            }
            const auto rigid_count = bytes[surface_layout.count_at("rigid_groups")];
            const auto subdivision_count = bytes[surface_layout.count_at("subdivision")];
            for (const auto &[name, stride, length] :
                {std::tuple{"rigid_groups", layouts.rigid_group.size, rigid_count},
                    std::tuple{"subdivision", subdivision.size, subdivision_count},
                    std::tuple{"rigid_auxiliary", layouts.rigid_auxiliary.size, rigid_count}}) {
                const auto offset = surface_layout.at(name);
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
                    if (std::string_view(name) == "rigid_groups") {
                        records.push_back({source_words(wire, layouts.rigid_group.words)});
                    } else if (std::string_view(name) == "subdivision") {
                        auto values = source_words(wire, subdivision.words);
                        const auto word = [&](std::string_view field) {
                            return data_word(wire.subspan(subdivision.at(field), 4));
                        };
                        std::array<std::size_t, 4> slots, lengths;
                        for (std::size_t channel = 0; channel < slots.size(); ++channel) {
                            const auto &input = layouts.subdivision_inputs[channel];
                            slots[channel] = input.slot;
                            lengths[channel] =
                                input.bytes(static_cast<std::uint32_t>(data_word(wire.subspan(input.count_slot, 4))));
                        }
                        const SurfaceTopologyLayout topology{word("base_vertex_count"),
                            word("additional_vertex_count"),
                            word("face_count"),
                            word("quad_count"),
                            word("edge_count"),
                            word("vertex_count"),
                            word("fixed_vertex_record_count"),
                            word("normal_count"),
                            slots,
                            lengths};
                        if (!surface_topology(
                                reader, reader.at(*target, n * stride, stride), topology, values, failure, stop)) {
                            return false;
                        }
                        records.push_back({std::move(values)});
                    } else {
                        asset::DataValue::Object components;
                        for (std::size_t component = 0; component < 6; ++component) {
                            const auto name = std::format("component_{}", component);
                            const auto offset = layouts.rigid_auxiliary.at(name);
                            const auto raw = wire.subspan(offset, 2);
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
                            components.push_back({name, with_encoding(std::move(number), offset, "binary16 LE", raw)});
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
        /// @brief FF25 material 原始字段直接消费 1E6B4D0 所物化的槽和目标。
        bool material_data(const EventAccess &access,
            View header,
            ff::ByteSpan root,
            const native::MaterialLayout &material_root,
            const native::MaterialLayouts &layouts,
            DataValue &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            using namespace iw_fastfile;
            const NativeData reader{access, header};
            auto fields = reader.fields(root, material_root.words);
            const auto discriminator_field = material_root.at("technique_discriminator");
            const auto technique_field = material_root.at("technique");
            const auto decal = data_word(root.subspan(discriminator_field, 8)) == layouts.decal_discriminator;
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
                !bind(material_root.at("movie"), 171, 0xaef39ccf, "movie token")) {
                return false;
            }
            native_slot(fields, technique_field).read_rule =
                std::make_shared<const asset::DataReadRule>(asset::DataReadRule{
                    .condition =
                        std::format("u64 at +{:#x} equals {:#010x}", discriminator_field, layouts.decal_discriminator),
                    .branch = decal ? "decalvolumematerial" : "techset"});
            const auto binding = [&](const auto &row, ff::ByteSpan wire, DataValue &value, diagnostics::Failure &) {
                auto fields = source_words(wire, layouts.binding.words);
                locate_fields(fields, access.position(row.base));
                value.value = std::move(fields);
                return true;
            };
            const auto image = [&](const auto &row, ff::ByteSpan wire, DataValue &value, diagnostics::Failure &issue) {
                const auto field = layouts.image.at("asset");
                return access.material_input_reference(
                    access.at(row.base, field, 8), wire.subspan(field, 8), 14, 0xb35135fa, "image token", value, issue);
            };
            const auto project = [&](const native::MaterialLayout &layout) {
                return
                    [&access, &layout](const auto &row, ff::ByteSpan wire, DataValue &value, diagnostics::Failure &) {
                    if (layout.words.empty()) {
                        value.state = asset::DataFieldState::unknown_bytes;
                        value.value = asset::DataRawRange{wire.size()};
                    } else {
                        auto members = source_words(wire, layout.words);
                        locate_fields(members, access.position(row.base));
                        value.value = std::move(members);
                    }
                    return true;
                };
            };
            const auto texture_count = material_root.count_at("table_28");
            const auto image_count = material_root.count_at("images");
            const auto constant_count = material_root.count_at("table_38");
            const auto value_count = material_root.count_at("values");
            if (!reader.array(native_slot(fields, material_root.at("table_28")),
                    root[texture_count],
                    layouts.binding.size,
                    stop,
                    failure,
                    binding,
                    asset::DataReadRule{.count_offset = texture_count, .count_width = 1}) ||
                !reader.array(native_slot(fields, material_root.at("images")),
                    root[image_count],
                    layouts.image.size,
                    stop,
                    failure,
                    image,
                    asset::DataReadRule{.count_offset = image_count, .count_width = 1}) ||
                !reader.array(native_slot(fields, material_root.at("table_38")),
                    root[constant_count],
                    layouts.binding.size,
                    stop,
                    failure,
                    binding,
                    asset::DataReadRule{.count_offset = constant_count, .count_width = 1}) ||
                !reader.array(native_slot(fields, material_root.at("values")),
                    root[value_count],
                    layouts.value.size,
                    stop,
                    failure,
                    project(layouts.value),
                    asset::DataReadRule{.count_offset = value_count, .count_width = 1}) ||
                !reader.array(native_slot(fields, material_root.at("record_48")),
                    1,
                    layouts.state.size,
                    stop,
                    failure,
                    project(layouts.state),
                    asset::DataReadRule{.stream = layouts.state_stream})) {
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
        const auto *profile = graph.model_layouts(header, failure);
        if (!profile) {
            return false;
        }
        if (!profile->feature_failure.code.empty()) {
            failure = profile->feature_failure;
            return false;
        }
        const auto *layout = profile->features.root_for_extent(27, header.size);
        if (!layout) {
            failure = {"invalid_content", "FF25 sound bank root does not match its source layout"};
            return false;
        }
        if (!graph.bytes(header, root, failure)) {
            return false;
        }
        const auto &aliases = *layout->child("aliases");
        const auto &variants = *aliases.element->child("variants");
        const auto &sample = *variants.element->child("sample");
        const auto alias_key = aliases.element->wire.at("key");
        const auto count = ff::zone::decode<std::uint32_t>(root.subspan(aliases.count_offset, aliases.count_width));
        std::optional<View> rows;
        if (!access.resolve(header, aliases.offset, std::size_t(count) * aliases.stride, rows, failure)) {
            return false;
        }
        const auto type = std::ranges::find(ff::zone::native_types, sample.kind, &ff::zone::NativeType::kind);
        asset::SourceRecord::SoundBank bank{std::format("native:25:{:08x}", type->hash)};
        for (std::size_t index = 0; rows && index < count; ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto row = access.at(*rows, index * aliases.stride, aliases.stride);
            ff::ByteSpan wire;
            if (!graph.bytes(row, wire, failure)) {
                return false;
            }
            const auto key = ff::zone::decode<std::uint64_t>(wire.subspan(alias_key, sizeof(std::uint64_t)));
            const auto variant_count =
                ff::zone::decode<std::uint16_t>(wire.subspan(variants.count_offset, variants.count_width));
            std::optional<View> entries;
            if (!access.resolve(row, variants.offset, std::size_t(variant_count) * variants.stride, entries, failure)) {
                return false;
            }
            auto &samples = bank.aliases[key];
            if (!entries && variant_count) {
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
            for (std::size_t variant = 0; variant < variant_count; ++variant) {
                const auto found =
                    refs.find({entries->allocation, entries->offset + variant * variants.stride + sample.offset});
                if (found == refs.end() || found->second.kind != sample.kind || !found->second.key ||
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
        const catalog::IReferences *references,
        std::string_view text_encoding) {
        const DataAccess reader{graph};
        auto data = std::make_shared<asset::DataValue>();
        if (type == 0xddc67364) {
            const ff::LoadedZone *owner;
            if (!graph.origin(header, owner, failure)) {
                return false;
            }
            const auto &layouts = *owner->session->wire_body().model_layouts;
            if (!layouts.physics_asset_failure.code.empty()) {
                failure = layouts.physics_asset_failure;
                return false;
            }
            ff::ByteSpan root;
            if (!reader.bytes(header, 0, layouts.model.size, root, failure)) {
                return false;
            }
            const EventAccess access{{graph}, references, result};
            using Reader = iw_fastfile::NativeData<DataAccess, View>;
            const auto bind = [&access, &layouts](const Reader &row,
                                  std::size_t offset,
                                  auto wire,
                                  std::uint32_t kind,
                                  asset::DataValue &value,
                                  diagnostics::Failure &issue) {
                const auto &layout = layouts.model_projection;
                if (kind == layout.surface_kind || kind == layout.material_kind) {
                    return access.model_reference(
                        row.source.at(row.base, offset, 8), wire, value, issue, kind == layout.surface_kind);
                }
                const auto type = std::ranges::find(ff::zone::native_types, kind, &ff::zone::NativeType::kind);
                const auto source_type = type == std::end(ff::zone::native_types)
                    ? std::end(source_types)
                    : std::ranges::find(source_types, type->hash, &SourceType::hash);
                if (source_type != std::end(source_types)) {
                    return access.material_input_reference(row.source.at(row.base, offset, sizeof(std::uint64_t)),
                        wire,
                        kind,
                        type->hash,
                        "asset token",
                        value,
                        issue);
                }
                const auto token = data_word(wire);
                value.value = token ? asset::DataValue{asset::DataSymbol{token, {}}}.value : asset::DataValue{}.value;
                value.state = token ? asset::DataFieldState::unbound_reference : asset::DataFieldState::empty_reference;
                return true;
            };
            const auto &collision = layouts.physics_asset.model_collision;
            auto projection = layouts.model_projection;
            projection.physics_slot = layouts.model.at("physics");
            projection.collision_dependencies = collision.record.at("dependencies");
            projection.collision = collision.record.words;
            projection.collision_dependency = collision.dependency.words;
            if (!iw_fastfile::project_model_data(
                    Reader{reader, header}, root, projection, bind, result.lease, *data, failure, stop)) {
                return false;
            }
            std::string name;
            bool present;
            if (!reader.string(header, layouts.model.at("name"), name, present, failure)) {
                return false;
            }
            if (present) {
                iw_fastfile::native_slot(std::get<asset::DataValue::Object>(data->value), layouts.model.at("name"))
                    .value = std::move(name);
            }
            result.record.record_size = static_cast<std::uint32_t>(layouts.model.size);
            result.record.bytes.assign(root.begin(), root.end());
            result.data_partial = true;
        } else if (type == 0xd2e4d060) {
            const native::MaterialLayouts *layouts;
            if (!native::material_layouts(graph, header, layouts, failure)) {
                return false;
            }
            const auto *material_root = layouts->for_size(header.size);
            if (!material_root) {
                failure = {"unsupported_layout", "Unrecognized FF25 material header size"};
                return false;
            }
            ff::ByteSpan root;
            if (!reader.bytes(header, 0, material_root->size, root, failure) ||
                !material_data(EventAccess{{graph}, references, result},
                    header,
                    root,
                    *material_root,
                    *layouts,
                    *data,
                    failure,
                    stop)) {
                return false;
            }
            result.record.record_size = material_root->size;
            result.record.bytes.assign(root.begin(), root.end());
            result.data_partial = true;
        } else if (type == 0x622d3ebe) {
            const ff::LoadedZone *owner;
            if (!graph.origin(header, owner, failure)) {
                return false;
            }
            const auto &layouts = *owner->session->wire_body().model_layouts;
            if (!layouts.animation_failure.code.empty()) {
                failure = layouts.animation_failure;
                return false;
            }
            const auto &layout = layouts.animation_for(owner->session->wire_body().source_changelist);
            ff::ByteSpan root;
            if (!reader.bytes(header, 0, layout.root.size, root, failure) ||
                !animation_data(EventAccess{{graph}, references, result}, header, root, layout, *data, failure, stop)) {
                return false;
            }
            result.record.record_size = layout.root.size;
            result.record.bytes.assign(root.begin(), root.end());
            result.data_partial = true;
        } else if (type == 0x35ad7ff9 || type == 0x8bb5fcda) {
            const auto &layouts = graph.model_layouts();
            if (!layouts.physics_events_failure.code.empty()) {
                failure = layouts.physics_events_failure;
                return false;
            }
            ff::ByteSpan root;
            if (!reader.bytes(header, 0, layouts.physics_events.root.size, root, failure)) {
                return false;
            }
            const EventAccess access{{graph}, references, result};
            const bool projected = iw_fastfile::physics_event_data(access,
                header,
                root,
                layouts.physics_events,
                type == 0x8bb5fcda,
                *data,
                result.data_partial,
                failure,
                stop);
            if (!projected) {
                return false;
            }
            result.record.record_size = static_cast<std::uint32_t>(root.size());
        } else if (type == 0x0aa295d1 || type == 0x2a8801fa) {
            const ff::LoadedZone *owner;
            if (!graph.origin(header, owner, failure)) {
                return false;
            }
            const auto &profile = *owner->session->wire_body().model_layouts;
            if (!profile.physics_fx_failure.code.empty()) {
                failure = profile.physics_fx_failure;
                return false;
            }
            const auto &layouts = profile.physics_fx;
            const auto &layout = type == 0x0aa295d1 ? layouts.shape : layouts.pipeline;
            ff::ByteSpan root;
            if (!reader.bytes(header, 0, layout.size, root, failure)) {
                return false;
            }
            if (type == 0x0aa295d1) {
                if (!physics_shape_record(
                        EventAccess{{graph}, references, result}, header, root, layouts, *data, failure, stop)) {
                    return false;
                }
            } else {
                auto fields = iw_fastfile::physics_pipeline_fields(root, layouts);
                result.data_partial = iw_fastfile::pipeline_has_raw_fields(fields);
                data->value = std::move(fields);
            }
        } else if (type == 0xfc868746) {
            const ff::LoadedZone *owner;
            if (!graph.origin(header, owner, failure)) {
                return false;
            }
            const auto &profile = *owner->session->wire_body().model_layouts;
            if (!profile.physics_asset_failure.code.empty()) {
                failure = profile.physics_asset_failure;
                return false;
            }
            const auto &layouts = profile.physics_asset;
            ff::ByteSpan root;
            if (!reader.bytes(header, 0, layouts.root.size, root, failure)) {
                return false;
            }
            auto fields = iw_fastfile::physics_fields(root, layouts.root.words);
            if (!physics_asset_fields(EventAccess{{graph}, references, result},
                    header,
                    root,
                    layouts,
                    profile.physics_tag0,
                    fields,
                    failure,
                    stop)) {
                return false;
            }
            data->value = std::move(fields);
            result.data_partial = true;
        } else if (type == 0x60e3b3c5) {
            ff::ByteSpan root;
            const ff::LoadedZone *owner;
            if (!graph.origin(header, owner, failure)) {
                return false;
            }
            const auto &configuration = *owner->session->wire_body().model_layouts;
            if (!configuration.physics_debug_failure.code.empty()) {
                failure = configuration.physics_debug_failure;
                return false;
            }
            const auto &layout = configuration.physics_debug;
            if (!reader.bytes(header, 0, layout.root.size, root, failure) ||
                !iw_fastfile::physics_debug_data(reader, header, root, layout, *data, failure, stop)) {
                return false;
            }
        } else if (type == 0xc69eb639) {
            ff::ByteSpan root;
            if (!reader.bytes(header, 0, graph.model_layouts().surface_set.size, root, failure) ||
                !surface_set_fields(reader, header, root, *data, failure, stop)) {
                return false;
            }
            result.data_partial = iw_fastfile::surface_has_raw_fields(*data);
        } else if (type == 0x0121073c) {
            ConfigurationStrings strings{result, text_encoding, stop, {}};
            if (!string_table_data(DataAccess{graph, &strings}, header, *data, result, failure, stop)) {
                return false;
            }
        } else if constexpr (type == 0x4e83dd5a || type == 0x38b44e16 || type == 0xdce66ab8) {
            using namespace iw_fastfile;
            const ff::LoadedZone *owner;
            if (!graph.origin(header, owner, failure)) {
                return false;
            }
            const auto &profile = *owner->session->wire_body().model_layouts;
            if (!profile.array_roots_failure.code.empty()) {
                failure = profile.array_roots_failure;
                return false;
            }
            const auto &source_layout = profile.array_roots.at(*ff::zone::type_kind(type));
            const auto &array = source_layout.arrays.front();
            const SourceWord layout[] = {{"registered_asset_key", 0, 8, "u64 LE", true},
                {"payload_bytes", array.count_at, 4, "u32 LE"},
                {"payload", array.slot, 8, "TAG0 token", true}};
            ff::ByteSpan root;
            if (!reader.bytes(header, 0, source_layout.size, root, failure)) {
                return false;
            }
            result.record.record_size = static_cast<std::uint32_t>(root.size());
            result.record.bytes.assign(root.begin(), root.end());
            const NativeData bound{reader, header};
            auto fields = bound.fields(root, layout);
            auto &slot = native_slot(fields, array.slot);
            const auto &root_type = source_layout.tag0_payload_type;
            asset::DataReadRule rule{.count_offset = array.count_at,
                .count_width = 4,
                .count = static_cast<std::size_t>(data_word(root.subspan(array.count_at, 4))),
                .stride = array.stride,
                .stream = source_layout.stream,
                .alignment = source_layout.tag0_data_alignment,
                .condition = "Read the TAG0 extent for a nonzero owner token",
                .branch = root_type,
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
                slot.summary = asset::DataSymbol{data_word(root.subspan(array.slot, 8)), {}};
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
            {0xc69eb639, false, project_native_record<0xc69eb639>},
            {0xddc67364, true, project_native_record<0xddc67364>},
            {0xd2e4d060, false, project_native_record<0xd2e4d060>}};
    }

    bool data_record_type(std::uint32_t type) {
        return std::ranges::find(rules, type, &DataRule::type) != std::end(rules);
    }

    bool data_record_resolves_references(std::uint32_t type) {
        if (type == 0x523e0214u || type == 0xf4a4eb62u || type == 0xb6e10510u || type == 0x0129fd46u) {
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
            const ff::zone::ObservedLayouts &layouts;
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

            /// @brief 展开实际遍历的内嵌行，保留表的原始范围及行步长。
            bool inline_array(const ff::zone::ObservedStructure &structure,
                View owner,
                ff::ByteSpan raw,
                asset::DataValue &output,
                diagnostics::Failure &failure) {
                using iw_fastfile::with_encoding;
                asset::DataValue::Array rows;
                const auto stride = structure.array_stride;
                const auto count = structure.child.size / stride;
                rows.reserve(count);
                for (std::size_t offset = 0; offset < structure.child.size; offset += stride) {
                    auto row = structure.child;
                    row.offset += offset;
                    row.size = stride;
                    asset::DataValue value;
                    if (!object(row, value, failure, row == owner ? &structure : nullptr)) {
                        return false;
                    }
                    rows.push_back(
                        with_encoding(std::move(value), offset, "inline structure", raw.subspan(offset, stride)));
                }
                output = with_encoding({std::move(rows)}, structure.child.offset - owner.offset, "inline array", raw);
                output.read_rule =
                    std::make_shared<const asset::DataReadRule>(asset::DataReadRule{.count = count, .stride = stride});
                return true;
            }

            bool object(View view,
                asset::DataValue &output,
                diagnostics::Failure &failure,
                const ff::zone::ObservedStructure *enclosing_array = nullptr) {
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
                const auto observed_layout = layouts.find(view);
                const std::map<std::size_t, ff::zone::ObservedStructure> no_embedded;
                const auto &children = embedded == structures.end() ? no_embedded : embedded->second;
                const auto first_child = children.find(0);
                const auto words = !enclosing_array && first_child != children.end() &&
                        first_child->second.child == view && first_child->second.array_stride
                    ? first_child->second.parent_words
                    : observed_layout == layouts.end() ? std::span<const SourceWord>{}
                                                       : observed_layout->second;
                if (((at == observations.end() || at->first >= last) && children.empty() && words.empty()) ||
                    (!enclosing_array && std::ranges::find(parents, view) != parents.end())) {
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
                        const auto &[offset, structure] = *child++;
                        if (offset < end || &structure == enclosing_array) {
                            continue;
                        }
                        if (end < offset) {
                            fields.push_back(source_range("Bytes", end, wire.subspan(end, offset - end)));
                        }
                        asset::DataValue value;
                        const auto raw_bytes = wire.subspan(offset, structure.child.size);
                        if (structure.array_stride) {
                            if (!inline_array(structure, view, raw_bytes, value, failure)) {
                                parents.pop_back();
                                return false;
                            }
                        } else {
                            if (!object(structure.child, value, failure)) {
                                parents.pop_back();
                                return false;
                            }
                            if (!std::holds_alternative<asset::DataValue::Object>(value.value)) {
                                value = asset::DataValue{asset::DataValue::Object{
                                    {"Bytes", std::move(value), {}, asset::DataFieldRole::byte_range}}};
                            }
                            value = with_encoding(std::move(value), offset, "inline structure", raw_bytes);
                        }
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
                if (!words.empty()) {
                    auto declared = source_words(wire, words);
                    for (auto &field : declared) {
                        if (!field.data.encoding || field.native_role() != asset::DataFieldRole::member) {
                            continue;
                        }
                        const auto offset = field.data.encoding->offset;
                        if (!offset) {
                            continue;
                        }
                        const auto size = field.data.encoding->size();
                        const auto structure = children.find(*offset);
                        const bool observed_structure = structure != children.end() &&
                            &structure->second != enclosing_array && structure->second.child.size == size;
                        const auto actual = observations.find({view.allocation, view.offset + *offset});
                        const bool observed_reference = actual != observations.end() &&
                            actual->second.kind >= Kind::reference && actual->second.width == size;
                        if (!observed_structure && !observed_reference) {
                            continue;
                        }
                        const auto decoded = std::ranges::find_if(fields, [&](const auto &item) {
                            return item.data.encoding && item.data.encoding->offset == offset;
                        });
                        if (decoded != fields.end()) {
                            field.data = std::move(decoded->data);
                        }
                    }
                    fields = std::move(declared);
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
                    const ff::zone::BindingKey start{target.allocation, target.offset};
                    const auto first = observations.lower_bound(start);
                    const ff::zone::BindingKey last{target.allocation, target.offset + target.size};
                    auto first_row = target;
                    first_row.size = field.stride;
                    if ((first != observations.end() && first->first < last) ||
                        (field.count && layouts.contains(first_row))) {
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
        const auto *layout = native::collision_map_layout(graph, root, failure);
        if (!layout) {
            return false;
        }
        const auto &environment = *layout->child("collision_objects");
        const auto row_extent = static_cast<std::uint32_t>(environment.stride);
        const auto regular_slot = static_cast<std::uint32_t>(layout->wire.at("environment_count"));
        const auto alternate_slot = static_cast<std::uint32_t>(layout->wire.at("alternate_environment_count"));
        const auto selector_slot = static_cast<std::uint32_t>(layout->wire.at("alternate_selector_limit"));
        const auto regular = native::collision_environment_count(*layout, header);
        const auto regular_width = static_cast<std::uint32_t>(environment.count_terms.front().width);
        const auto alternate = std::uint32_t(header[alternate_slot]);
        const auto count = regular + alternate;
        record.fields.push_back(
            {regular_slot, regular_width, "collision_environment_row_count", std::to_string(regular)});
        record.fields.push_back(
            {alternate_slot, 1, "collision_environment_alternate_row_count", std::to_string(alternate)});
        // MP 087f60f7 / SP 08668e17 将此原字段作为运行时备用状态索引的上界。
        record.fields.push_back({selector_slot,
            1,
            "collision_environment_alternate_selector_limit",
            std::to_string(header[selector_slot])});
        if (!count) {
            return true;
        }
        std::optional<View> table;
        if (!graph.resolve(root, environment.offset, table, failure)) {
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
        const auto &wire = environment.element->wire;
        const auto group_slot = static_cast<std::uint32_t>(wire.at("group_count"));
        const auto light_slot = static_cast<std::uint32_t>(wire.at("light_selector"));
        const auto angle_slot = static_cast<std::uint32_t>(wire.at("sun_angle_degrees"));
        for (std::uint32_t index = 0; index < count; ++index) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto offset = index * row_extent;
            const auto row = rows.subspan(offset, row_extent);
            // MP 087f5f50 和 SP 08668c70 均使用 +62 的凸体组计数及 +96 的组指针。
            const auto groups = ff::zone::decode<std::uint16_t>(row.subspan(group_slot, 2));
            const auto material = ff::zone::decode<std::uint64_t>(row.subspan(wire.at("material_0"), 8));
            const auto second = ff::zone::decode<std::uint64_t>(row.subspan(wire.at("material_1"), 8));
            const auto timeline = ff::zone::decode<std::uint64_t>(row.subspan(wire.at("time_lapse_sky"), 8));
            record.fields.push_back({offset + group_slot,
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
            record.fields.push_back({offset + light_slot,
                2,
                "collision_environment_light_selector",
                std::format(
                    "row={}, selector={}", index, ff::zone::decode<std::uint16_t>(row.subspan(light_slot, 2)))});
            // MP 087f62b7 / SP 08668fd7 复制原行，分别在 086de6ca / 08557f6b 提交 +0x68 的角宽。
            // 原主光生产者再将该度数折半转为弧度，用于正弦、余弦及正切参数。
            record.fields.push_back({offset + angle_slot,
                4,
                "collision_environment_sun_angle_degrees",
                std::format("row={}, degrees={:.9g}", index, ff::zone::decode<float>(row.subspan(angle_slot, 4)))});
        }
        return true;
    }

    bool project_observed_record(const ff::PackageGraph &graph,
        View root,
        asset::SourceRecord &record,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const catalog::IReferences *references,
        std::string_view text_encoding) {
        const ff::LoadedZone *owner;
        if (!graph.origin(root, owner, failure)) {
            return false;
        }
        const auto kind = record.record.pool_enum.value_or(0);
        if (kind == 64 || kind == 65 || kind == 71) {
            using Kind = iw_fastfile::FileStorage::Kind;
            const auto &layouts = *owner->session->wire_body().model_layouts;
            ff::ByteSpan bytes, stored;
            if (!graph.bytes(root, bytes, failure)) {
                return false;
            }
            iw_fastfile::FileStorage storage{};
            std::size_t slot, size;
            std::uint32_t count;
            if (kind == 71) {
                const auto *layout = layouts.features.root_for_extent(kind, bytes.size());
                const auto *field = layout ? layout->child("bytes") : nullptr;
                if (!field) {
                    failure = {"unsupported_layout", "LuaFile bytes field is missing"};
                    return false;
                }
                if (!ff::u32(bytes, field->count_offset, count, failure)) {
                    return false;
                }
                slot = field->offset;
                size = std::size_t(count) * field->stride;
                storage.kind = Kind::lua;
            } else {
                const auto &field = layouts.array_roots.at(kind).arrays.front();
                if (!ff::u32(bytes, field.count_at, count, failure)) {
                    return false;
                }
                slot = field.slot;
                size = std::size_t(count) * field.stride;
                storage.kind = kind == 64 ? Kind::gsc : Kind::debug;
            }
            if (size) {
                std::optional<View> target;
                if (!graph.resolve(root, slot, target, failure)) {
                    return false;
                }
                if (!target) {
                    failure = {"input_missing", "Missing FF25 file binding"};
                    return false;
                }
                View payload;
                if (!graph.subview(*target, 0, size, payload, failure) || !graph.bytes(payload, stored, failure)) {
                    return false;
                }
            }
            return iw_fastfile::project_file(record, storage, stored, failure, stop);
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
        ConfigurationStrings strings{record, text_encoding, stop, {}};
        const DataAccess access{graph, record.record.pool_enum == 110 ? &strings : nullptr};
        // 先核验配置树的展开预算，避免为注定失败的发生项再构造整套观察字段。
        std::shared_ptr<asset::ScriptGraph> script;
        bool partial = false;
        if (record.record.pool_enum == 110) {
            const auto &features = owner->session->wire_body().model_layouts->features;
            const auto *descriptor = features.root_for_extent(110, root.size);
            if (!descriptor || !descriptor->child("data_descriptor")) {
                failure = {"unsupported_layout", "ScriptBundle data descriptor is unavailable"};
                return false;
            }
            script = std::make_shared<asset::ScriptGraph>();
            const BundleLayout layout{features.data,
                features.data.array,
                features.data.value,
                features.data.string,
                "array_00",
                "array_08",
                *script,
                {}};
            asset::ScriptValue body;
            constexpr std::size_t element_budget = 8000000;
            iw_fastfile::ScriptTree<DataAccess, View, BundleLayout, asset::ScriptValue> tree{
                access, layout, failure, stop, element_budget};
            if (!tree.dictionary(
                    access.at(root, descriptor->child("data_descriptor")->offset, layout.dictionary.size), body, 0)) {
                return false;
            }
            script->elements = element_budget - tree.remaining;
            partial = tree.partial;
        }
        const auto &storage = owner->session->storage();
        ObservedRecord projection{access,
            storage.observed_fields,
            storage.observed_structures,
            storage.observed_layouts,
            storage.observed_initializations,
            record,
            stop,
            references};
        asset::DataValue output;
        // 大型图的结构页保留原生根范围。逐字段递归复制会再次展开已经编号的对象。
        if (script && (script->elements > 100000 || script->shared)) {
            if (!projection.raw(root, output, failure)) {
                return false;
            }
        } else if (!projection.object(root, output, failure)) {
            return false;
        }
        if (!std::holds_alternative<asset::DataValue::Object>(output.value)) {
            asset::DataValue::Object ranges;
            ranges.push_back({"Bytes", std::move(output), {}, asset::DataFieldRole::byte_range});
            output = asset::DataValue{std::move(ranges)};
        }
        if (script) {
            record.data_partial = partial;
            record.script_graph = std::move(script);
        }
        record.data = std::make_shared<const asset::DataValue>(std::move(output));
        if (record.record.pool_enum != 110) {
            record.data_partial = true;
        }
        return true;
    }

    bool project_record_data(const ff::PackageGraph &graph,
        View header,
        std::uint32_t type,
        asset::SourceRecord &result,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const catalog::IReferences *references,
        std::string_view text_encoding) {
        const auto rule = std::ranges::find(rules, type, &DataRule::type);
        if (rule == std::end(rules)) {
            failure = {"unsupported_asset", "FF25 native type has no raw asset rule"};
            return false;
        }
        return rule->read(graph, header, result, failure, stop, references, text_encoding);
    }
}
