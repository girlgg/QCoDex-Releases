#include <qcodex/localization/message.hpp>
#include "weapons.hpp"
#include "../name_exchange_rules.hpp"
#include "../catalog/occurrence.hpp"
#include "../native/model_record.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/measurement/scope.hpp>
#include <format>
#include <charconv>
#include <system_error>

namespace qcodex::asset_readers::ff25::weapons {
    std::optional<std::uint64_t> raw(const std::optional<std::string> &value) {
        if (!value) {
            return {};
        }
        const auto &text = *value;
        std::uint64_t result = 0;
        const auto parsed = std::from_chars(text.data(), text.data() + text.size(), result, 16);
        if (text.empty() || parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size()) {
            return {};
        }
        return result;
    }
    bool zero(const std::optional<std::string> &value) {
        return raw(value) == std::optional<std::uint64_t>{0};
    }
    bool read_assembly_source(
        std::span<const std::uint8_t> bytes, AssemblySource &output, diagnostics::Failure &failure) {
        AssemblySource candidate;
        if (const auto error = glz::read<qcodex::serialization::JsonReadOptions{}>(candidate, bytes)) {
            failure = {"invalid_input", "Invalid weapon slot source"};
            return false;
        }
        output = std::move(candidate);
        return true;
    }
    diagnostics::Failure invalid(localization::Text message) {
        return diagnostics::Failure{"weapon_preview_unresolved", std::move(message)};
    }

    namespace {
        using Record = SnapshotIndex::Record;
        /** @brief 借用蓝图实际来源中的根布局，供槽遍历和模型组装使用。 */
        const native::FeatureRecord *blueprint_layout(
            const ff::PackageGraph &graph, ff::zone::View header, diagnostics::Failure &failure) {
            const auto *layouts = graph.model_layouts(header, failure);
            if (!layouts) {
                return nullptr;
            }
            if (!layouts->feature_failure.code.empty()) {
                failure = layouts->feature_failure;
                return nullptr;
            }
            const auto *record = layouts->features.root_for_extent(157, header.size);
            if (!record) {
                failure = {"unsupported_layout",
                    localization::message("message.weapon-snapshot.weapon_blueprint_body_incomplete")};
            }
            return record;
        }

        /** @brief 以声明顺序访问蓝图中的普通部件和覆盖槽，各自按原位置编号。 */
        template<class Visitor> bool visit_blueprint_slots(const native::FeatureRecord &layout, const Visitor &visit) {
            for (const auto &field : layout.fields) {
                if (field.name != "attachments" && field.name != "overrides") {
                    continue;
                }
                const auto &target = *field.element->child("asset_00");
                for (std::size_t index = 0; index < *field.fixed_count; ++index) {
                    if (!visit(field.offset + index * field.stride + target.offset, target.kind, index)) {
                        return false;
                    }
                }
            }
            return true;
        }
        /// @brief 按本次绑定记录的来源和实际根尺寸取得已核验的配装字段。
        const native::WeaponProjection *weapon_layout(
            const ff::PackageGraph &graph, ff::zone::View header, diagnostics::Failure &failure) {
            const auto *profile = graph.model_layouts(header, failure);
            if (!profile) {
                return nullptr;
            }
            if (!profile->feature_failure.code.empty()) {
                failure = profile->feature_failure;
                return nullptr;
            }
            const auto found = profile->features.weapons.find(header.size);
            if (found == profile->features.weapons.end()) {
                failure = {"unsupported_layout",
                    localization::message("message.weapon-snapshot.weapon_field_layout_is_not_supported")};
                return nullptr;
            }
            return &found->second;
        }
        const native::FeatureRecord *attachment_layout(
            const ff::PackageGraph &graph, ff::zone::View header, diagnostics::Failure &failure) {
            const auto *profile = graph.model_layouts(header, failure);
            if (!profile) {
                return nullptr;
            }
            if (!profile->feature_failure.code.empty()) {
                failure = profile->feature_failure;
                return nullptr;
            }
            const auto *record = profile->features.root_for_extent(56, header.size);
            if (!record) {
                failure = {"unsupported_layout",
                    localization::message("message.weapon-snapshot.attachment_field_layout_is_not_supported")};
            }
            return record;
        }
        ReferenceDiagnostic error(const diagnostics::Failure &failure) {
            return {failure.code, localization::render(failure.message, "en")};
        }
        bool word(ff::ByteSpan bytes,
            std::size_t at,
            std::optional<std::string> &operation_output,
            diagnostics::Failure &operation_failure) {
            if (at > bytes.size() || 8 > bytes.size() - at) {
                operation_output.reset();
                return true;
            }
            std::uint64_t read_1;
            if (!ff::u64(bytes, at, read_1, operation_failure)) {
                return false;
            }
            operation_output = std::format("{:016x}", read_1);
            return true;
        }
        bool targets(const ff::PackageGraph &graph,
            ff::zone::View parent,
            std::size_t slot,
            std::uint32_t kind,
            std::span<const Record> records,
            std::vector<TargetOccurrence> &operation_output,
            diagnostics::Failure &operation_failure) {
            std::vector<TargetOccurrence> rows;
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> view;
            if (!graph.asset_field(parent, slot, kind, view, operation_failure)) {
                return false;
            }
            if (!view) {
                operation_output = std::move(rows);
                return true;
            }
            for (const auto &r : records) {
                if (r.record->kind == kind && r.header == *view) {
                    if (!r.record->name_key) {
                        operation_failure = diagnostics::Failure{"semantic_unknown",
                            qcodex::localization::message(
                                "message.weapon-snapshot.asset_registration_key_not_recovered")};
                        return false;
                    }
                    rows.push_back({kind, r.id, r.object, std::format("{:016x}", *r.record->name_key)});
                }
            }
            if (rows.empty()) {
                operation_failure = diagnostics::Failure{"semantic_unknown",
                    qcodex::localization::message(
                        "message.weapon-snapshot.referenced_asset_is_materialized_but_lacks_a_reconcilable_catalog_identity")};
                return false;
            }
            operation_output = std::move(rows);
            return true;
        }
        bool reference_row(const ff::PackageGraph &graph,
            ff::zone::View parent,
            std::size_t slot,
            std::uint32_t kind,
            std::span<const Record> records,
            SlotReference row,
            SlotReference &operation_output,
            diagnostics::Failure &operation_failure) {
            row.target_occurrences.clear();
            if (diagnostics::Failure read_attempt_6_failure; ![&]() -> bool {
                std::vector<TargetOccurrence> read_1;
                if (!targets(graph, parent, slot, kind, records, read_1, read_attempt_6_failure)) {
                    return false;
                }
                row.target_occurrences = std::move(read_1);
                return true;
            }()) {
                const auto &e = read_attempt_6_failure;
                if (e.kind == diagnostics::FailureKind::cancelled || e.code == "source_changed") {
                    operation_failure = diagnostics::Failure(e);
                    return false;
                }
                if (!asset::isolatable_content_error(e.code)) {
                    operation_failure = diagnostics::Failure(e);
                    return false;
                }
                row.error = error(e);
            }
            operation_output = row;
            return true;
        }
        bool model(const ff::PackageGraph &graph,
            ff::zone::View parent,
            std::size_t offset,
            ModelNames &names,
            const asset::AssetRef &,
            const catalog::ReadSession *catalog,
            const SnapshotIndex &source_index,
            ModelReference &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
            if (!graph.bytes(parent, bytes, operation_failure)) {
                return false;
            }
            std::optional<std::string> value;
            if (!word(bytes, offset, value, operation_failure)) {
                return false;
            }
            if (!value.has_value()) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.weapon-snapshot.model_field_exceeds_the_record_body")};
                return false;
            }
            auto key = *raw(value) & mask;
            ModelReference out;
            out.offset = std::format("0x{:x}", offset);
            out.raw = value;
            if (!key) {
                operation_output = std::move(out);
                return true;
            }
            if (diagnostics::Failure read_attempt_5_failure; ![&]() -> bool {
                const qcodex::asset_readers::ff25::native::fastfile::LoadedZone *read_1;
                if (!graph.origin(parent, read_1, read_attempt_5_failure)) {
                    return false;
                }
                const auto &refs = (*read_1).session->storage().asset_references;
                const auto direct = refs.find({parent.allocation, parent.offset + offset});
                std::optional<ff::zone::View> selected;
                if (direct != refs.end()) {
                    out.reference_kind = "typed_pointer";
                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> read_2;
                    if (!graph.asset_field(parent, offset, 8, read_2, read_attempt_5_failure)) {
                        return false;
                    }
                    selected = std::move(read_2);
                    if (selected) {
                        qcodex::asset_readers::ff25::native::fastfile::ByteSpan read_3;
                        if (!graph.bytes(*selected, read_3, read_attempt_5_failure)) {
                            return false;
                        }
                        std::uint64_t read_4;
                        const auto *layout = graph.model_layouts(*selected, read_attempt_5_failure);
                        if (!layout || !ff::zone::asset_identity(8, read_3, layout, read_4, read_attempt_5_failure)) {
                            return false;
                        }
                        key = read_4 & mask;
                    }
                } else {
                    // These declared projection fields are model name keys. Their
                    // targets can be external, and need not be pointers in this body.
                    out.reference_kind = "name_key";
                }
                out.raw = std::format("{:016x}", key);
                out.source_raw = value;
                if (selected) {
                    out.reference_offset = std::format("0x{:x}", offset);
                    out.resolved_in_graph = true;
                    const qcodex::asset_readers::ff25::native::fastfile::LoadedZone *read_5;
                    if (!graph.origin(*selected, read_5, read_attempt_5_failure)) {
                        return false;
                    }
                    if (const auto found = source_index.model_origins.find(*selected);
                        found != source_index.model_origins.end()) {
                        const auto &[zone, ordinal] = found->second;
                        const auto &owner = graph.zones()[zone];
                        std::optional<std::string> region;
                        if (owner.region) {
                            region = std::format("{:016x}:{}", owner.region->key, owner.region->ordinal);
                        }
                        std::string path;
                        if (!io::encode_path(owner.source.path, path, read_attempt_5_failure)) {
                            return false;
                        }
                        out.resolved_origin =
                            ModelOrigin{std::move(path), std::move(region), ordinal, owner.source.input_sha256};
                    } else {
                        std::optional<asset::AssetRef> reference;
                        if (!graph.asset_reference(*selected, reference, read_attempt_5_failure)) {
                            return false;
                        }
                        if (reference) {
                            catalog_detail::Occurrence occurrence;
                            std::string path;
                            if (!catalog_detail::occurrence(*reference, occurrence, read_attempt_5_failure) ||
                                !io::encode_path(reference->source_path, path, read_attempt_5_failure)) {
                                return false;
                            }
                            out.resolved_origin = ModelOrigin{
                                std::move(path), reference->object_key, occurrence.ordinal, reference->source_revision};
                        }
                    }
                }
                if (catalog && !names.contains(key)) {
                    std::vector<ModelCandidate> values;
                    catalog::CatalogQuery query;
                    query.type_ids = {"native:25:ddc67364"};
                    query.name_key = catalog::NameKeyFilter{"asset", std::format("{:016x}", key), 63};
                    query.limit = 500;
                    do {
                        catalog::CatalogPage page;
                        if (!catalog->query(page, read_attempt_5_failure, query)) {
                            return false;
                        }
                        for (const auto &entry : page.entries) {
                            if ((stop).stop_requested()) {
                                read_attempt_5_failure = diagnostics::cancellation_failure();
                                return false;
                            }

                            values.push_back({entry.name,
                                entry.ref.asset_id,
                                source_index.budget ? std::make_shared<const asset::AssetRef>(entry.ref) : nullptr});
                        }
                        query.cursor = page.next_cursor;
                    } while (query.cursor);
                    if (source_index.budget && &names == &source_index.candidates) {
                        const auto bytes = source_index.projection_charge.bytes() + candidate_cost(values);
                        diagnostics::Failure pressure;
                        if (!source_index.budget->grow(source_index.projection_charge, bytes, pressure)) {
                            out.catalog_candidates = std::move(values);
                            return true;
                        }
                    }
                    names.emplace(key, std::move(values));
                }
                if (const auto candidates = names.find(key); candidates != names.end()) {
                    out.catalog_candidates = candidates->second;
                }

                return true;
            }()) {
                const auto &e = read_attempt_5_failure;
                if (e.kind == diagnostics::FailureKind::cancelled || e.code == "source_changed") {
                    operation_failure = diagnostics::Failure(e);
                    return false;
                }
                if (!asset::isolatable_content_error(e.code)) {
                    operation_failure = diagnostics::Failure(e);
                    return false;
                }
                out.resolution_error = error(e);
            }

            operation_output = std::move(out);
            return true;
        }
        /** @brief 读取附件自己的覆盖列表，保留空位。蓝图中的全局引用不能绕过这张表。 */
        bool appearance_keys(const ff::PackageGraph &graph,
            ff::zone::View parent,
            ff::ByteSpan bytes,
            const native::FeatureField &list,
            std::vector<std::uint64_t> &keys,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto *rows = list.element->child("rows_00");
            if (!rows || rows->stride != 8 || rows->count_width != 4) {
                failure = invalid(localization::message("message.weapon-components.invalid_appearance_list"));
                return false;
            }
            std::uint32_t count;
            if (!ff::u32(bytes, list.offset + rows->count_offset, count, failure)) {
                return false;
            }
            if (!count) {
                return true;
            }
            std::optional<ff::zone::View> table;
            if (!graph.resolve(parent, list.offset + rows->offset, table, failure)) {
                return false;
            }
            if (!table || count > table->size / 8) {
                failure = invalid(localization::message("message.weapon-components.invalid_appearance_list"));
                return false;
            }
            for (std::size_t i = 0; i < count; ++i) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::optional<ff::zone::View> target;
                if (!graph.asset_field(*table, i * 8, 158, target, failure)) {
                    return false;
                }
                std::uint64_t key = 0;
                if (target) {
                    ff::ByteSpan body;
                    const auto *profile = graph.model_layouts(*target, failure);
                    if (!profile || !graph.bytes(*target, body, failure) ||
                        !ff::zone::asset_identity(158, body, profile, key, failure)) {
                        return false;
                    }
                }
                keys.push_back(key & mask);
            }
            return true;
        }
        bool entries(const ff::PackageGraph &graph,
            ff::zone::View parent,
            const native::WeaponReferenceArray &layout,
            std::size_t count,
            std::span<const Record> records,
            std::vector<SlotReference> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            std::vector<SlotReference> rows;
            if (!count) {
                operation_output = std::move(rows);
                return true;
            }
            if (count > SIZE_MAX / layout.stride) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.weapon-snapshot.reference_array_length_overflow")};
                return false;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> data;
            if (!graph.resolve(parent, layout.slot, data, operation_failure)) {
                return false;
            }
            if (!data) {
                operation_failure = diagnostics::Failure{"input_missing",
                    qcodex::localization::message(
                        "message.weapon-snapshot.declared_nonempty_reference_array_is_not_materialized")};
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!graph.subview(*data, 0, count * layout.stride, read_1, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
            if (!graph.bytes(std::move(read_1), bytes, operation_failure)) {
                return false;
            }
            for (std::size_t i = 0; i < count; ++i) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto slot = i * layout.stride + layout.entry;
                std::optional<std::string> read_2;
                if (!word(bytes, slot, read_2, operation_failure)) {
                    return false;
                }
                SlotReference read_3;
                if (!reference_row(graph,
                        *data,
                        slot,
                        layout.kind,
                        records,
                        SlotReference{.index = i, .raw = std::move(read_2)},
                        read_3,
                        operation_failure)) {
                    return false;
                }
                rows.push_back(std::move(read_3));
            }
            operation_output = std::move(rows);
            return true;
        }
        bool cstring(const ff::PackageGraph &graph,
            ff::zone::View parent,
            std::size_t slot,
            std::optional<std::string> &operation_output,
            diagnostics::Failure &operation_failure) {
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> view;
            if (!graph.resolve(parent, slot, view, operation_failure)) {
                return false;
            }
            if (!view) {
                operation_output = std::optional<std::string>{};
                return true;
            }
            qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
            if (!graph.bytes(*view, bytes, operation_failure)) {
                return false;
            }
            if (bytes.empty() || bytes.back() != 0 || bytes.size() > 8192 ||
                std::ranges::find(bytes.first(bytes.size() - 1), 0) != bytes.end() - 1) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.weapon-snapshot.invalid_weapon_string_range_or_terminator")};
                return false;
            }
            std::string text(bytes.begin(), bytes.end() - 1);
            if (!io::valid_utf8(text)) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.weapon-snapshot.weapon_string_is_not_utf_8")};
                return false;
            }
            operation_output = std::move(text);
            return true;
        }
    } // namespace
    bool require_slot_reference(const SlotReference &row, diagnostics::Failure &failure) {
        if (row.error) {
            failure = {row.error->code, row.error->message};
            return false;
        }
        return true;
    }
    bool require_slot_reference(const ModelReference &row, diagnostics::Failure &failure) {
        if (row.resolution_error) {
            failure = {row.resolution_error->code, row.resolution_error->message};
            return false;
        }
        return true;
    }
    bool name_key(const ff::PackageGraph &graph,
        ff::zone::View header,
        std::uint64_t &operation_output,
        std::size_t &internal_name_slot,
        diagnostics::Failure &operation_failure) {
        const auto *layout = weapon_layout(graph, header, operation_failure);
        ff::ByteSpan bytes;
        if (!layout || !graph.bytes(header, bytes, operation_failure) ||
            !ff::u64(bytes, layout->label, operation_output, operation_failure)) {
            return false;
        }
        internal_name_slot = layout->internal_name;
        return true;
    }
    void index_snapshot(const ff::PackageGraph &graph, SnapshotIndex &output) {
        QCODEX_MEASURE_SCOPE(Ff25::IndexWeaponRecords);
        SnapshotIndex index;
        std::map<ff::zone::View, std::size_t> objects;
        std::size_t next = graph.zones()[0].session->records().size();
        for (std::size_t n = 0; n < graph.zones().size(); ++n) {
            for (const auto &record : graph.zones()[n].session->records()) {
                if (record.kind == 8 && record.header && graph.zones()[n].session->owns(*record.header)) {
                    index.model_origins.emplace(*record.header, std::pair{n, record.ordinal});
                }
                if ((record.kind == 56 || record.kind == 157 || record.kind == 158 || (n == 0 && record.kind == 57)) &&
                    record.header) {
                    const auto [object, inserted] = objects.emplace(*record.header, objects.size());
                    index.by_header[*record.header].push_back(index.records.size());
                    index.records.push_back({n == 0 ? record.ordinal : next++,
                        "object:" + std::to_string(object->second),
                        &record,
                        *record.header,
                        n == 0});
                    if (n == 0 && record.kind == 57) {
                        index.weapons.emplace(record.ordinal, *record.header);
                    }
                }
            }
        }
        output = std::move(index);
    }
    bool snapshot(const ff::PackageGraph &graph,
        const catalog::CatalogEntry &anchor,
        const ModelNames &input_names,
        Snapshot &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const catalog::ReadSession *catalog,
        bool selected_only,
        const SnapshotIndex *source_index) {
        ModelNames local_names = input_names;
        auto &names = source_index && input_names.empty() ? source_index->candidates : local_names;
        const bool defer_verification = source_index != nullptr;
        std::vector<Record> records;
        const auto primary = graph.zones()[0].session->records();
        qcodex::asset_readers::ff25::catalog_detail::Occurrence read_1;
        if (!catalog_detail::occurrence(anchor.ref, read_1, operation_failure)) {
            return false;
        }
        const auto selected = std::move(read_1).ordinal;
        std::size_t expected = selected_only ? 1 : 0, loaded = 0;
        if (selected_only) {
            const ff::zone::Record *record = nullptr;
            diagnostics::Failure missing;
            if (graph.zones()[0].session->record(selected, record, missing)) {
                if (record->diagnostic) {
                    operation_failure = {record->diagnostic->code, record->diagnostic->message};
                    return false;
                }
                loaded = record->kind == 57 && record->header.has_value();
            }
        } else {
            for (const auto &record : primary) {
                expected += record.type_hash == 0x6f332041;
                loaded += record.kind == 57 && record.header.has_value();
            }
        }
        if (expected != loaded) {
            operation_failure = diagnostics::Failure{"weapon_roster_incomplete",
                qcodex::localization::message(
                    "message.weapon-snapshot.weapon_record_is_not_fully_materialized", {loaded, expected})};
            return false;
        }
        SnapshotIndex local_index;
        if (!source_index) {
            index_snapshot(graph, local_index);
            source_index = &local_index;
        }
        if (selected_only) {
            std::set<ff::zone::View> required;
            std::vector<std::pair<ff::zone::View, std::uint32_t>> pending;
            if (const auto root = source_index->weapons.find(selected); root != source_index->weapons.end()) {
                required.insert(root->second);
                pending.push_back({root->second, 57});
            }
            const auto add = [&](ff::zone::View parent,
                                 std::size_t slot,
                                 std::uint32_t kind,
                                 diagnostics::Failure &operation_failure) -> bool {
                if (diagnostics::Failure read_attempt_4_failure; ![&]() -> bool {
                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> read_1;
                    if (!graph.asset_field(parent, slot, kind, read_1, read_attempt_4_failure)) {
                        return false;
                    }
                    if (const auto target = std::move(read_1)) {
                        if (required.insert(*target).second) {
                            pending.push_back({*target, kind});
                        }
                    }

                    return true;
                }()) {
                    const auto &issue = read_attempt_4_failure;
                    if (issue.kind == diagnostics::FailureKind::cancelled || issue.code == "source_changed") {
                        operation_failure = diagnostics::Failure(issue);
                        return false;
                    } /* Projection below preserves the field's original diagnostic. */
                }
                return true;
            };
            const auto add_array = [&](ff::zone::View parent,
                                       const native::WeaponReferenceArray &layout,
                                       std::size_t count,
                                       diagnostics::Failure &operation_failure) -> bool {
                if (diagnostics::Failure read_attempt_3_failure; ![&]() -> bool {
                    if (!count) {
                        return true;
                    }
                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> array;
                    if (!graph.resolve(parent, layout.slot, array, read_attempt_3_failure)) {
                        return false;
                    }
                    if (!array) {
                        return true;
                    }
                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                    if (count > SIZE_MAX / layout.stride ||
                        !graph.subview(*array, 0, count * layout.stride, read_1, read_attempt_3_failure)) {
                        return false;
                    }
                    if (qcodex::asset_readers::ff25::native::fastfile::ByteSpan validated_bytes;
                        !graph.bytes(std::move(read_1), validated_bytes, read_attempt_3_failure)) {
                        return false;
                    }
                    for (std::size_t n = 0; n < count; ++n) {
                        if ((stop).stop_requested()) {
                            read_attempt_3_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        if (!add(*array, n * layout.stride + layout.entry, layout.kind, read_attempt_3_failure)) {
                            return false;
                        }
                    }
                    return true;
                }()) {
                    const auto &issue = read_attempt_3_failure;
                    if (issue.kind == diagnostics::FailureKind::cancelled || issue.code == "source_changed") {
                        operation_failure = diagnostics::Failure(issue);
                        return false;
                    } /* The original array decoder reports incomplete input. */
                }

                return true;
            };
            for (std::size_t i = 0; i < pending.size(); ++i) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto [header, kind] = pending[i];
                qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
                if (!graph.bytes(header, bytes, operation_failure)) {
                    return false;
                }
                if (kind == 57) {
                    const auto *layout = weapon_layout(graph, header, operation_failure);
                    if (!layout) {
                        return false;
                    }
                    for (const auto &group : layout->attachment_groups) {
                        std::uint32_t count;
                        if (!ff::u32(bytes, group.alternatives.count, count, operation_failure) ||
                            !add_array(
                                header, group.alternatives, count & layout->attachment_count_mask, operation_failure) ||
                            !add(header, group.fixed, group.alternatives.kind, operation_failure)) {
                            return false;
                        }
                    }
                    std::uint32_t count;
                    if (!ff::u32(bytes, layout->blueprints.count, count, operation_failure) ||
                        !add_array(header, layout->blueprints, count, operation_failure)) {
                        return false;
                    }

                } else if (kind == 157) {
                    const auto *layout = blueprint_layout(graph, header, operation_failure);
                    if (!layout || !visit_blueprint_slots(*layout, [&](auto slot, auto target, std::size_t) {
                        return add(header, slot, target, operation_failure);
                    })) {
                        return false;
                    }
                }
            }
            std::vector<std::size_t> positions;
            for (const auto header : required) {
                if (const auto found = source_index->by_header.find(header); found != source_index->by_header.end()) {
                    positions.insert(positions.end(), found->second.begin(), found->second.end());
                }
            }
            std::ranges::sort(positions);
            for (const auto position : positions) {
                records.push_back(source_index->records[position]);
            }
        } else {
            records = source_index->records;
        }
        std::vector<WeaponRecord> output;
        for (const auto &r : records) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            bool condition_read_6 = static_cast<bool>(selected_only);
            if (condition_read_6) {
                bool condition_read_5 = static_cast<bool>(r.record->kind == 57);
                if (condition_read_5) {
                    qcodex::asset_readers::ff25::catalog_detail::Occurrence read_4;
                    if (!catalog_detail::occurrence(anchor.ref, read_4, operation_failure)) {
                        return false;
                    }
                    condition_read_5 = static_cast<bool>(r.record->ordinal != std::move(read_4).ordinal);
                }
                condition_read_6 = static_cast<bool>(condition_read_5);
            }
            if (condition_read_6) {
                continue;
            }
            if (const auto cached = source_index->projections.find(r.id); cached != source_index->projections.end()) {
                output.push_back(cached->second);
                continue;
            }

            qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
            if (!graph.bytes(r.header, bytes, operation_failure)) {
                return false;
            }
            if (!r.record->name_key) {
                operation_failure = diagnostics::Failure{"semantic_unknown",
                    qcodex::localization::message(
                        "message.weapon-snapshot.weapon_family_registration_key_not_recovered")};
                return false;
            }
            const auto kind = r.record->kind;
            WeaponRecord item{kind,
                r.id,
                r.object,
                std::format("{:016x}", *r.record->name_key),
                bytes.size(),
                r.primary ? "current_occurrence" : "registered_dependency",
                r.record->ordinal};
            if (kind == 157) {
                const auto *layout = blueprint_layout(graph, r.header, operation_failure);
                if (!layout) {
                    return false;
                }
                BlueprintData blueprint;
                std::vector<ExtraAttachment> extra;
                for (const auto name : {"extra_attachments", "second_extra_attachments"}) {
                    const auto *field = layout->child(name);
                    if (!field) {
                        continue;
                    }
                    ExtraAttachment entry{.offset = field->offset};
                    if (!word(bytes, field->offset, entry.raw, operation_failure) ||
                        !ff::u32(bytes, field->count_offset, entry.count, operation_failure)) {
                        return false;
                    }
                    extra.push_back(std::move(entry));
                }
                std::optional<std::string> guard;
                if (!word(bytes, layout->wire.at("extra_guard"), guard, operation_failure)) {
                    return false;
                }
                blueprint.extra_guard_fields = {std::move(guard), std::move(extra)};
                if (!visit_blueprint_slots(*layout, [&](std::size_t offset, std::uint32_t target, std::size_t index) {
                    std::optional<std::string> token;
                    if (!word(bytes, offset, token, operation_failure)) {
                        return false;
                    }
                    SlotReference reference;
                    if (!reference_row(graph,
                            r.header,
                            offset,
                            target,
                            records,
                            SlotReference{.slot = index,
                                .target_kind = target,
                                .offset = std::format("0x{:x}", offset),
                                .raw = std::move(token)},
                            reference,
                            operation_failure)) {
                        return false;
                    }
                    blueprint.slots.push_back(std::move(reference));
                    return true;
                })) {
                    return false;
                }
                if (!model(graph,
                        r.header,
                        layout->wire.at("model"),
                        names,
                        anchor.ref,
                        catalog,
                        *source_index,
                        blueprint.model_0x38,
                        operation_failure,
                        stop)) {
                    return false;
                }
                item.blueprint = std::move(blueprint);
            }
            if (kind == 158) {
                std::uint32_t build = 0;
                const auto *profile = graph.model_layouts(r.header, operation_failure, &build);
                if (!profile) {
                    return false;
                }
                const auto *layout = profile->features.root_for_source(kind, bytes.size(), build);
                if (layout && layout->wire.fields.contains("world_model_key") &&
                    layout->wire.fields.contains("view_model_key")) {
                    auto &appearance = item.appearance.emplace();
                    const auto read_model = [&](const char *field, ModelReference &out) {
                        return model(graph,
                            r.header,
                            layout->wire.at(field),
                            names,
                            anchor.ref,
                            catalog,
                            *source_index,
                            out,
                            operation_failure,
                            stop);
                    };
                    if (!read_model("world_model_key", appearance.world) ||
                        !read_model("view_model_key", appearance.view)) {
                        return false;
                    }
                }
            }
            if (kind == 56) {
                AttachmentData attachment;
                const auto *layout = attachment_layout(graph, r.header, operation_failure);
                if (!layout) {
                    return false;
                }
                const auto &fields = layout->wire;
                if (const auto *list = layout->child("body_30"); fields.size == 3600 && list && list->element &&
                    list->element->wire.fields.contains("use_blueprint_models")) {
                    attachment.use_blueprint_models =
                        bytes[list->offset + list->element->wire.at("use_blueprint_models")] != 0;
                    diagnostics::Failure issue;
                    if (*attachment.use_blueprint_models &&
                        !appearance_keys(graph, r.header, bytes, *list, attachment.blueprint_keys, issue, stop)) {
                        if (issue.kind == diagnostics::FailureKind::cancelled || issue.code == "source_changed" ||
                            (issue.code != "weapon_preview_unresolved" &&
                                !asset::isolatable_content_error(issue.code))) {
                            operation_failure = std::move(issue);
                            return false;
                        }
                        attachment.blueprint_error = error(issue);
                    }
                }
                std::optional<std::string> read_15;
                if (!word(bytes, fields.at("model_choice"), read_15, operation_failure)) {
                    return false;
                }
                std::optional<std::string> read_16;
                if (!word(bytes, fields.at("default_override"), read_16, operation_failure)) {
                    return false;
                }
                std::optional<std::string> read_17;
                if (!word(bytes, fields.at("mount_tag"), read_17, operation_failure)) {
                    return false;
                }
                std::optional<std::string> read_18;
                if (!word(bytes, fields.at("secondary_mount_tag"), read_18, operation_failure)) {
                    return false;
                }
                attachment.branch_guard_fields = {
                    std::move(read_15), std::move(read_16), std::move(read_17), std::move(read_18), {}};
                if (const auto flags = fields.fields.find("selection_flags"); flags != fields.fields.end()) {
                    attachment.branch_guard_fields.byte_0x8eb = bytes[flags->second.offset];
                }
                const auto dual = fields.fields.find("dual_wield");
                if (dual != fields.fields.end() && zero(attachment.branch_guard_fields.default_override)) {
                    attachment.branch_guard_fields.dual_wield = bytes[dual->second.offset] != 0;
                }
                std::vector<ModelReference> refs;
                for (const auto name : native::attachment_model_fields) {
                    ModelReference ref;
                    if (!model(graph,
                            r.header,
                            fields.at(name),
                            names,
                            anchor.ref,
                            catalog,
                            *source_index,
                            ref,
                            operation_failure,
                            stop)) {
                        return false;
                    }
                    if (name == "world_model") {
                        ref.usage = "world";
                    } else if (name == "secondary_model" && dual != fields.fields.end()) {
                        ref.usage = "viewmodel";
                    }
                    refs.push_back(std::move(ref));
                }
                attachment.model_references = std::move(refs);
                item.attachment = std::move(attachment);
            }
            if (kind == 57) {
                WeaponData weapon;
                const auto *layout = weapon_layout(graph, r.header, operation_failure);
                if (!layout) {
                    return false;
                }
                std::optional<std::string> read_19;
                if (!word(bytes, layout->label, read_19, operation_failure)) {
                    return false;
                }
                weapon.name_key = std::move(read_19);
                if (layout->hand_animations.front()) {
                    const ff::LoadedZone *zone;
                    if (!graph.origin(r.header, zone, operation_failure)) {
                        return false;
                    }
                    const auto &refs = zone->session->storage().asset_references;
                    for (std::size_t hand = 0; hand < weapon.hand_animation_keys.size(); ++hand) {
                        const auto &field = *layout->hand_animations[hand];
                        const auto offset = field.offset;
                        std::uint64_t wire;
                        if (!ff::u64(bytes, offset, wire, operation_failure)) {
                            return false;
                        }
                        const auto at = refs.find({r.header.allocation, r.header.offset + offset});
                        // 只记录同一原始字段的声明；包发生项及其成员在播放时另行核验。
                        if (at != refs.end() && at->second.kind == field.kind && (wire & mask) != 0 &&
                            (wire & mask) == (at->second.key & mask)) {
                            weapon.hand_animation_keys[hand] = std::format("{:016x}", wire & mask);
                        }
                    }
                }
                std::optional<ff::zone::View> model_record{r.header};
                WeaponMetadata metadata;
                if (const auto *field = layout->metadata) {
                    if (!graph.resolve(r.header, field->offset, model_record, operation_failure)) {
                        return false;
                    }
                    if (model_record) {
                        const auto &record = field->element->wire;
                        ff::zone::View header;
                        ff::ByteSpan metadata_bytes;
                        if (!graph.subview(*model_record, 0, record.size, header, operation_failure) ||
                            !graph.bytes(header, metadata_bytes, operation_failure)) {
                            return false;
                        }
                        if (record.fields.contains("model_type")) {
                            metadata.native_class = metadata_bytes[record.at("model_type")];
                            metadata.inventory_type = metadata_bytes[record.at("model_flags")];
                        }
                    }
                }
                if (model_record) {
                    for (std::size_t index = 0; index < layout->model_candidates.size(); ++index) {
                        ModelReference value;
                        if (!model(graph,
                                *model_record,
                                layout->model_candidates[index],
                                names,
                                anchor.ref,
                                catalog,
                                *source_index,
                                value,
                                operation_failure,
                                stop)) {
                            return false;
                        }
                        if (index == 0) {
                            value.usage = "base";
                        } else if (index == layout->viewmodel_slot) {
                            value.usage = "viewmodel";
                        }
                        metadata.model_references.push_back(std::move(value));
                    }
                    weapon.metadata = std::move(metadata);
                }
                std::vector<AttachmentArray> arrays;
                std::vector<SlotReference> fixed;
                for (std::size_t slot = 0; slot < layout->attachment_groups.size(); ++slot) {
                    const auto &group = layout->attachment_groups[slot];
                    std::uint32_t read_22;
                    if (!ff::u32(bytes, group.alternatives.count, read_22, operation_failure)) {
                        return false;
                    }
                    const auto count = read_22 & layout->attachment_count_mask;
                    std::optional<std::string> reference;
                    if (!word(bytes, group.alternatives.slot, reference, operation_failure)) {
                        return false;
                    }
                    AttachmentArray row{slot, reference, read_22, count, {}, {}};
                    if (!zero(reference) && count) {
                        if (diagnostics::Failure read_attempt_2_failure; ![&]() -> bool {
                            std::vector<SlotReference> read_1;
                            if (!entries(graph,
                                    r.header,
                                    group.alternatives,
                                    count,
                                    records,
                                    read_1,
                                    read_attempt_2_failure,
                                    stop)) {
                                return false;
                            }
                            row.entries = std::move(read_1);
                            return true;
                        }()) {
                            const auto &e = read_attempt_2_failure;
                            if (e.kind == diagnostics::FailureKind::cancelled || e.code == "source_changed") {
                                operation_failure = diagnostics::Failure(e);
                                return false;
                            }
                            row.error = error(e);
                        }
                    }
                    arrays.push_back(std::move(row));
                    const auto offset = group.fixed;
                    std::optional<std::string> read_24;
                    if (!word(bytes, offset, read_24, operation_failure)) {
                        return false;
                    }
                    SlotReference read_25;
                    if (!reference_row(graph,
                            r.header,
                            offset,
                            group.alternatives.kind,
                            records,
                            SlotReference{
                                .slot = slot, .offset = std::format("0x{:x}", offset), .raw = std::move(read_24)},
                            read_25,
                            operation_failure)) {
                        return false;
                    }
                    fixed.push_back(std::move(read_25));
                }
                weapon.attachment_arrays = std::move(arrays);
                weapon.default_attachments = std::move(fixed);

                std::optional<std::string> matched_name;
                if (!cstring(graph, r.header, layout->internal_name, matched_name, operation_failure)) {
                    return false;
                }
                if (matched_name && (name_exchange::asset_hash(*matched_name) & mask) == (*r.record->name_key & mask)) {
                    weapon.verified_name = *matched_name;
                }

                std::uint32_t count;
                if (!ff::u32(bytes, layout->blueprints.count, count, operation_failure)) {
                    return false;
                }
                std::optional<std::string> read_26;
                if (!word(bytes, layout->blueprints.slot, read_26, operation_failure)) {
                    return false;
                }
                ReferenceArray blueprints{std::move(read_26), count, {}, {}};
                if (diagnostics::Failure read_attempt_1_failure; ![&]() -> bool {
                    std::vector<SlotReference> read_1;
                    if (!entries(graph,
                            r.header,
                            layout->blueprints,
                            count,
                            records,
                            read_1,
                            read_attempt_1_failure,
                            stop)) {
                        return false;
                    }
                    blueprints.entries = std::move(read_1);
                    return true;
                }()) {
                    const auto &e = read_attempt_1_failure;
                    if (e.kind == diagnostics::FailureKind::cancelled || e.code == "source_changed") {
                        operation_failure = diagnostics::Failure(e);
                        return false;
                    }
                    blueprints.error = error(e);
                }
                weapon.blueprints = std::move(blueprints);
                item.weapon = std::move(weapon);
            }
            if (source_index->budget) {
                const auto bytes = source_index->projection_charge.bytes() + projection_cost(item) + 80;
                if (!source_index->budget->grow(source_index->projection_charge, bytes, operation_failure)) {
                    source_index->projections.clear();
                    source_index->candidates.clear();
                    source_index->projection_charge.shrink(0);
                } else {
                    source_index->projections.emplace(r.id, item);
                }
            }
            output.push_back(std::move(item));
        }
        Snapshot out;
        out.source = graph.zones()[0].source;
        out.source.lease = graph.source_lease();
        out.data = {anchor.source_name,
            anchor.ref.source_id,
            out.source.input_sha256,
            anchor.ref.source_revision,
            std::move(output)};
        if (!defer_verification && !out.source.lease->verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(out);
        return true;
    }
} // namespace qcodex::asset_readers::ff25::weapons
