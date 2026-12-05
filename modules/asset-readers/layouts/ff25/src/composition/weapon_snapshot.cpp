#include <qcodex/localization/message.hpp>
#include "weapons.hpp"
#include "../name_exchange_rules.hpp"
#include "../catalog/occurrence.hpp"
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
        struct WeaponFields {
            std::size_t label, arrays, fixed, blueprints, blueprint_count;
            bool inline_metadata;
            std::ptrdiff_t model_shift = 0;
        };
        bool weapon_fields(
            std::size_t header_bytes, WeaponFields &operation_output, diagnostics::Failure &operation_failure) {
            if (header_bytes == 0x538) {
                operation_output = WeaponFields{0x30, 0x60, 0x370, 0x3f8, 0x400, false};
                return true;
            }
            if (header_bytes == 0x1728 || header_bytes == 0x1690) {
                operation_output = WeaponFields{0x28, 0x58, 0x368, 0x3f0, 0x3f8, true};
                return true;
            }
            if (header_bytes == 0x1710) {
                operation_output = WeaponFields{0x28, 0x58, 0x368, 0x3f0, 0x3f8, true, 8};
                return true;
            }
            if (header_bytes == 0x1760) {
                operation_output = WeaponFields{0x28, 0x58, 0x368, 0x3f0, 0x3f8, true, -8};
                return true;
            }
            operation_failure = diagnostics::Failure{"unsupported_layout",
                qcodex::localization::message("message.weapon-snapshot.weapon_field_layout_is_not_supported")};
            return false;
        }
        struct AttachmentFields {
            std::size_t model, choice, conditional, mount, secondary_mount;
        };
        bool attachment_fields(
            std::size_t header_bytes, AttachmentFields &operation_output, diagnostics::Failure &operation_failure) {
            if (header_bytes == 0x9f0) {
                operation_output = AttachmentFields{0x260, 0x270, 0x628, 0x6a0, 0x6a8};
                return true;
            }
            if (header_bytes == 0x6f0) {
                operation_output = AttachmentFields{0x228, 0x238, 0x3e0, 0x480, 0x488};
                return true;
            }
            if (header_bytes == 0x6f8) {
                operation_output = AttachmentFields{0x228, 0x238, 0x3e0, 0x470, 0x478};
                return true;
            }
            if (header_bytes == 0x7f0) {
                operation_output = AttachmentFields{0x330, 0x340, 0x4e8, 0x580, 0x588};
                return true;
            }
            if (header_bytes == 0x9f8) {
                operation_output = AttachmentFields{0x330, 0x340, 0x700, 0x798, 0x7a0};
                return true;
            }
            operation_failure = diagnostics::Failure{"unsupported_layout",
                qcodex::localization::message("message.weapon-snapshot.attachment_field_layout_is_not_supported")};
            return false;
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
                        if (!ff::zone::asset_identity(8, std::move(read_3), read_4, read_attempt_5_failure)) {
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
                    auto &values = names[key];
                    values.clear();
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

                            values.push_back({entry.name, entry.ref.asset_id});
                        }
                        query.cursor = page.next_cursor;
                    } while (query.cursor);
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
        bool entries(const ff::PackageGraph &graph,
            ff::zone::View parent,
            std::size_t slot,
            std::size_t count,
            std::uint32_t kind,
            std::span<const Record> records,
            std::vector<SlotReference> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            std::vector<SlotReference> rows;
            if (!count) {
                operation_output = std::move(rows);
                return true;
            }
            if (count > SIZE_MAX / 8) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.weapon-snapshot.reference_array_length_overflow")};
                return false;
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> data;
            if (!graph.resolve(parent, slot, data, operation_failure)) {
                return false;
            }
            if (!data) {
                operation_failure = diagnostics::Failure{"input_missing",
                    qcodex::localization::message(
                        "message.weapon-snapshot.declared_nonempty_reference_array_is_not_materialized")};
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
            if (!graph.subview(*data, 0, count * 8, read_1, operation_failure)) {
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

                std::optional<std::string> read_2;
                if (!word(bytes, i * 8, read_2, operation_failure)) {
                    return false;
                }
                SlotReference read_3;
                if (!reference_row(graph,
                        *data,
                        i * 8,
                        kind,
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
    bool name_key(ff::ByteSpan header, std::uint64_t &operation_output, diagnostics::Failure &operation_failure) {
        WeaponFields fields;
        if (!weapon_fields(header.size(), fields, operation_failure)) {
            return false;
        }
        std::uint64_t validation_value;
        if (!ff::u64(header, fields.label, validation_value, operation_failure)) {
            return false;
        }
        operation_output = validation_value;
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
        auto names = input_names;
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
                                       std::size_t slot,
                                       std::size_t count,
                                       std::uint32_t kind,
                                       diagnostics::Failure &operation_failure) -> bool {
                if (diagnostics::Failure read_attempt_3_failure; ![&]() -> bool {
                    if (!count) {
                        return true;
                    }
                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> array;
                    if (!graph.resolve(parent, slot, array, read_attempt_3_failure)) {
                        return false;
                    }
                    if (!array) {
                        return true;
                    }
                    qcodex::asset_readers::ff25::native::fastfile::zone::View read_1;
                    if (!graph.subview(*array, 0, count * 8, read_1, read_attempt_3_failure)) {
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

                        if (!add(*array, n * 8, kind, read_attempt_3_failure)) {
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
                    WeaponFields fields;
                    if (!weapon_fields(bytes.size(), fields, operation_failure)) {
                        return false;
                    }
                    for (std::size_t slot = 0; slot < 17; ++slot) {
                        const auto at = fields.arrays + slot * 16;
                        std::uint32_t read_2;
                        if (!ff::u32(bytes, at + 8, read_2, operation_failure)) {
                            return false;
                        }
                        if (!add_array(header, at, read_2 & 0xffff, 56, operation_failure)) {
                            return false;
                        }

                        if (!add(header, fields.fixed + slot * 8, 56, operation_failure)) {
                            return false;
                        }
                    }
                    std::uint32_t read_3;
                    if (!ff::u32(bytes, fields.blueprint_count, read_3, operation_failure)) {
                        return false;
                    }
                    if (!add_array(header, fields.blueprints, read_3, 157, operation_failure)) {
                        return false;
                    }

                } else if (kind == 157 && bytes.size() >= 0x1dc) {
                    for (std::size_t at = 0x40; at <= 0x148; at += 8) {
                        if (!add(header, at, at <= 0xc0 ? 56u : 158u, operation_failure)) {
                            return false;
                        }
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
                BlueprintData blueprint;
                if (bytes.size() != 0x200 && bytes.size() != 0x210 && bytes.size() != 0x218 && bytes.size() != 0x230) {
                    operation_failure = diagnostics::Failure{"unsupported_layout",
                        qcodex::localization::message("message.weapon-snapshot.weapon_blueprint_body_incomplete")};
                    return false;
                }
                const bool extended = bytes.size() != 0x200;
                const auto count_shift = bytes.size() == 0x230 ? 16u : bytes.size() == 0x218 ? 8u : 0u;
                const auto first_extra = bytes.size() == 0x230 ? 0x1b0u : 0x1a8u;
                std::optional<std::string> read_7;
                if (!word(bytes, first_extra, read_7, operation_failure)) {
                    return false;
                }
                std::uint32_t read_8;
                if (!ff::u32(bytes, extended ? 0x1e0 + count_shift : 0x1d8, read_8, operation_failure)) {
                    return false;
                }
                std::vector<ExtraAttachment> extra{{first_extra, std::move(read_7), read_8}};
                if (extended) {
                    std::optional<std::string> read_9;
                    if (!word(bytes, first_extra + 8, read_9, operation_failure)) {
                        return false;
                    }
                    std::uint32_t read_10;
                    if (!ff::u32(bytes, 0x1e4 + count_shift, read_10, operation_failure)) {
                        return false;
                    }
                    extra.push_back({first_extra + 8, std::move(read_9), read_10});
                }
                std::optional<std::string> read_11;
                if (!word(bytes, 0x1a0, read_11, operation_failure)) {
                    return false;
                }
                blueprint.extra_guard_fields = {std::move(read_11), std::move(extra)};
                std::vector<SlotReference> slots;
                for (std::size_t at = 0x40; at <= 0x148; at += 8) {
                    const auto type = at <= 0xc0 ? 56u : 158u;
                    std::optional<std::string> read_12;
                    if (!word(bytes, at, read_12, operation_failure)) {
                        return false;
                    }
                    SlotReference read_13;
                    if (!reference_row(graph,
                            r.header,
                            at,
                            type,
                            records,
                            SlotReference{.slot = at <= 0xc0 ? (at - 0x40) / 8 : (at - 0xc8) / 8,
                                .target_kind = type,
                                .offset = std::format("0x{:x}", at),
                                .raw = std::move(read_12)},
                            read_13,
                            operation_failure)) {
                        return false;
                    }
                    slots.push_back(std::move(read_13));
                }
                blueprint.slots = std::move(slots);
                ModelReference read_14;
                if (!model(graph,
                        r.header,
                        0x38,
                        names,
                        anchor.ref,
                        catalog,
                        *source_index,
                        read_14,
                        operation_failure,
                        stop)) {
                    return false;
                }
                blueprint.model_0x38 = std::move(read_14);
                item.blueprint = std::move(blueprint);
            }
            if (kind == 56) {
                AttachmentData attachment;
                AttachmentFields fields;
                if (!attachment_fields(bytes.size(), fields, operation_failure)) {
                    return false;
                }
                std::optional<std::string> read_15;
                if (!word(bytes, fields.choice, read_15, operation_failure)) {
                    return false;
                }
                std::optional<std::string> read_16;
                if (!word(bytes, fields.conditional, read_16, operation_failure)) {
                    return false;
                }
                std::optional<std::string> read_17;
                if (!word(bytes, fields.mount, read_17, operation_failure)) {
                    return false;
                }
                std::optional<std::string> read_18;
                if (!word(bytes, fields.secondary_mount, read_18, operation_failure)) {
                    return false;
                }
                attachment.branch_guard_fields = {
                    std::move(read_15), std::move(read_16), std::move(read_17), std::move(read_18), {}};
                if (bytes.size() == 0x9f0) {
                    attachment.branch_guard_fields.byte_0x8eb = bytes[0x8eb];
                }
                // 0x6f0：装备枚举检查 +0x6a5，+0x3e0 非空时需要解析替换附件。
                if (bytes.size() == 0x6f0 && zero(attachment.branch_guard_fields.default_override)) {
                    attachment.branch_guard_fields.dual_wield = bytes[0x6a5] != 0;
                }
                std::vector<ModelReference> refs;
                for (std::size_t index = 0; index < 3; ++index) {
                    ModelReference ref;
                    if (!model(graph,
                            r.header,
                            fields.model + index * 8,
                            names,
                            anchor.ref,
                            catalog,
                            *source_index,
                            ref,
                            operation_failure,
                            stop)) {
                        return false;
                    }
                    if (!index) {
                        ref.usage = "world";
                    } else if (index == 1 && bytes.size() == 0x6f0) {
                        ref.usage = "viewmodel";
                    }
                    refs.push_back(std::move(ref));
                }
                attachment.model_references = std::move(refs);
                item.attachment = std::move(attachment);
            }
            if (kind == 57) {
                WeaponData weapon;
                WeaponFields fields;
                if (!weapon_fields(bytes.size(), fields, operation_failure)) {
                    return false;
                }
                std::optional<std::string> read_19;
                if (!word(bytes, fields.label, read_19, operation_failure)) {
                    return false;
                }
                weapon.name_key = std::move(read_19);
                if (bytes.size() == 0x1760) {
                    const ff::LoadedZone *zone;
                    if (!graph.origin(r.header, zone, operation_failure)) {
                        return false;
                    }
                    const auto &refs = zone->session->storage().asset_references;
                    for (std::size_t hand = 0; hand < weapon.hand_animation_keys.size(); ++hand) {
                        // 此布局的左、右手包分别在 +0x860 / +0x868。
                        const auto offset = 0x860 + 8 * hand;
                        std::uint64_t wire;
                        if (!ff::u64(bytes, offset, wire, operation_failure)) {
                            return false;
                        }
                        const auto at = refs.find({r.header.allocation, r.header.offset + offset});
                        // 只记录同一原始字段的声明；包发生项及其成员在播放时另行核验。
                        if (at != refs.end() && at->second.kind == 87 && (wire & mask) != 0 &&
                            (wire & mask) == (at->second.key & mask)) {
                            weapon.hand_animation_keys[hand] = std::format("{:016x}", wire & mask);
                        }
                    }
                }
                std::vector<ModelReference> refs;
                if (fields.inline_metadata) {
                    for (const auto original : {0x900, 0x908, 0x910, 0x940, 0x948, 0x950}) {
                        ModelReference value;
                        if (!model(graph,
                                r.header,
                                static_cast<std::size_t>(original - fields.model_shift),
                                names,
                                anchor.ref,
                                catalog,
                                *source_index,
                                value,
                                operation_failure,
                                stop)) {
                            return false;
                        }
                        if (original == 0x900) {
                            value.usage = "base";
                        } else if (original == 0x940 && bytes.size() == 0x1760) {
                            value.usage = "viewmodel";
                        }
                        refs.push_back(std::move(value));
                    }
                    weapon.metadata = WeaponMetadata{{}, {}, std::move(refs)};
                } else {
                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> read_21;
                    if (!graph.resolve(r.header, 0x18, read_21, operation_failure)) {
                        return false;
                    }
                    if (const auto metadata = std::move(read_21)) {
                        qcodex::asset_readers::ff25::native::fastfile::zone::View read_20;
                        if (!graph.subview(*metadata, 0, 0x11e0, read_20, operation_failure)) {
                            return false;
                        }
                        qcodex::asset_readers::ff25::native::fastfile::ByteSpan meta;
                        if (!graph.bytes(std::move(read_20), meta, operation_failure)) {
                            return false;
                        }
                        for (const auto at : {0x420, 0x428, 0x430, 0x460, 0x468, 0x470}) {
                            ModelReference value;
                            if (!model(graph,
                                    *metadata,
                                    at,
                                    names,
                                    anchor.ref,
                                    catalog,
                                    *source_index,
                                    value,
                                    operation_failure,
                                    stop)) {
                                return false;
                            }
                            if (at == 0x420) {
                                value.usage = "base";
                            }
                            refs.push_back(std::move(value));
                        }
                        weapon.metadata = WeaponMetadata{meta[0x11cb], meta[0x11cd], std::move(refs)};
                    }
                }
                std::vector<AttachmentArray> arrays;
                std::vector<SlotReference> fixed;
                for (std::size_t slot = 0; slot < 17; ++slot) {
                    const auto at = fields.arrays + slot * 16;
                    std::uint32_t read_22;
                    if (!ff::u32(bytes, at + 8, read_22, operation_failure)) {
                        return false;
                    }
                    const auto count = read_22 & 0xffff;
                    std::optional<std::string> reference;
                    if (!word(bytes, at, reference, operation_failure)) {
                        return false;
                    }
                    std::uint32_t read_23;
                    if (!ff::u32(bytes, at + 8, read_23, operation_failure)) {
                        return false;
                    }
                    AttachmentArray row{slot, reference, read_23, count, {}, {}};
                    if (!zero(reference) && count) {
                        if (diagnostics::Failure read_attempt_2_failure; ![&]() -> bool {
                            std::vector<SlotReference> read_1;
                            if (!entries(
                                    graph, r.header, at, count, 56, records, read_1, read_attempt_2_failure, stop)) {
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
                    const auto offset = fields.fixed + slot * 8;
                    std::optional<std::string> read_24;
                    if (!word(bytes, offset, read_24, operation_failure)) {
                        return false;
                    }
                    SlotReference read_25;
                    if (!reference_row(graph,
                            r.header,
                            offset,
                            56,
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
                if (!cstring(graph, r.header, 8, matched_name, operation_failure)) {
                    return false;
                }
                if (matched_name && (name_exchange::asset_hash(*matched_name) & mask) == (*r.record->name_key & mask)) {
                    weapon.verified_name = *matched_name;
                }

                std::uint32_t count;
                if (!ff::u32(bytes, fields.blueprint_count, count, operation_failure)) {
                    return false;
                }
                std::optional<std::string> read_26;
                if (!word(bytes, fields.blueprints, read_26, operation_failure)) {
                    return false;
                }
                ReferenceArray blueprints{std::move(read_26), count, {}, {}};
                if (diagnostics::Failure read_attempt_1_failure; ![&]() -> bool {
                    std::vector<SlotReference> read_1;
                    if (!entries(graph,
                            r.header,
                            fields.blueprints,
                            count,
                            157,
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
