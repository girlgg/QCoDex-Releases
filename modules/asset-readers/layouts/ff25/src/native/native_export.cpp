#include "model_record.hpp"
#include <qcodex/localization/message.hpp>
// Export the physical serialization graph before runtime arena rewriting.
#include "native_export_files.hpp"
#include "fastfile/localized_strings.hpp"
#include <qcodex/crypto/sha256.hpp>
#include "../catalog/occurrence.hpp"
#include "../catalog/source_types.hpp"
#include <qcodex/io/error.hpp>
#include <qcodex/io/path.hpp>
#include <deque>
#include <format>
namespace qcodex::asset_readers::ff25::native {
    namespace original {
        bool file(std::vector<asset::NativeFile> &files,
            std::filesystem::path path,
            std::string role,
            std::shared_ptr<const Bytes> bytes,
            std::size_t offset,
            std::size_t length,
            FileMetadata metadata,
            diagnostics::Failure &operation_failure) {
            asset::SourceByteRange range{std::move(bytes), offset, length};
            std::span<const std::uint8_t> checked_bytes;
            if (!range.bytes(checked_bytes, operation_failure)) {
                return false;
            }
            std::string read_1;
            if (!dump_json(metadata, read_1, operation_failure)) {
                return false;
            }
            files.push_back({std::move(path), std::move(role), std::move(read_1), std::move(range)});
            return true;
        }
        bool payload(const fastfile::PackageGraph &graph,
            View header,
            std::size_t slot,
            std::size_t length,
            std::string path,
            std::vector<asset::NativeFile> &files,
            diagnostics::Failure &operation_failure,
            std::optional<RawfileStorage> rawfile_storage) {
            if (!length) {
                std::filesystem::path read_1;
                if (!io::decode_path(path, read_1, operation_failure)) {
                    return false;
                }
                return file(files,
                    std::move(read_1),
                    "primary",
                    std::make_shared<Bytes>(),
                    0,
                    0,
                    PayloadMetadata{"original_payload", slot, std::move(rawfile_storage)},
                    operation_failure);
            }
            std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> view;
            if (!graph.resolve(header, slot, view, operation_failure)) {
                return false;
            }
            if (!view) {
                operation_failure = diagnostics::Failure{"input_missing",
                    qcodex::localization::message("message.native-export.independent_payload_has_no_file_binding")};
                return false;
            }
            if (view->size < length) {
                operation_failure = diagnostics::Failure{"incomplete_body",
                    qcodex::localization::message(
                        "message.native-export.independent_payload_length_exceeds_the_binding_range")};
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::View selected;
            if (!graph.subview(*view, 0, length, selected, operation_failure)) {
                return false;
            }
            const qcodex::asset_readers::ff25::native::fastfile::LoadedZone *read_2;
            if (!graph.origin(selected, read_2, operation_failure)) {
                return false;
            }
            const auto &zone = (*read_2);
            std::optional<std::pair<std::size_t, std::size_t>> range;
            if (!zone.session->native_range(selected, range, operation_failure)) {
                return false;
            }
            if (!range || !zone.native_body) {
                operation_failure = diagnostics::Failure{"incomplete_body",
                    qcodex::localization::message(
                        "message.native-export.independent_payload_has_no_original_physical_source")};
                return false;
            }
            std::filesystem::path read_3;
            if (!io::decode_path(path, read_3, operation_failure)) {
                return false;
            }
            return file(files,
                std::move(read_3),
                "primary",
                zone.native_body,
                range->first,
                range->second,
                PayloadMetadata{"original_payload", slot, std::move(rawfile_storage)},
                operation_failure);
        }
    } // namespace original
    bool native_export_type(std::uint32_t hash) {
        // 原生导出独立声明。编辑器部件的读取规则已经接入原始页，导出仍待实样核验。
        constexpr std::uint32_t excluded[] = {0x213b61ec,
            0x84465ce2,
            0xa9b26a9d,
            0x1418c47f,
            0x2305eece,
            0xa2998263,
            0x09a072f0,
            0xbdfcec6d,
            0xf8f73e81,
            0xddc67364,
            0xd2e4d060,
            0xb35135fa,
            0x622d3ebe,
            0x91df41b0};
        return std::ranges::find(excluded, hash) == std::end(excluded) &&
            std::ranges::find(source_types, hash, &SourceType::hash) != std::end(source_types);
    }
    namespace {
        using namespace original;
        bool verify_native_view(
            const fastfile::PackageGraph &graph, View view, diagnostics::Failure &operation_failure) {
            // Session provenance enumerates captured edges, but deliberately does not
            // qualify projected bindings. Validate only the graph actually exported.
            if (qcodex::asset_readers::ff25::native::fastfile::ByteSpan validated_bytes;
                !graph.bytes(view, validated_bytes, operation_failure)) {
                return false;
            }
            const qcodex::asset_readers::ff25::native::fastfile::LoadedZone *read_1;
            if (!graph.origin(view, read_1, operation_failure)) {
                return false;
            }
            const auto &storage = (*read_1).session->storage();
            const fastfile::zone::BindingKey low{view.allocation, view.offset},
                high{view.allocation, view.offset + view.size};
            for (auto at = storage.unresolved_bindings.lower_bound(low);
                at != storage.unresolved_bindings.end() && at->first < high;
                ++at) {
                operation_failure = diagnostics::Failure{at->second.code, at->second.message};
                return false;
            }
            for (auto at = storage.asset_references.lower_bound(low);
                at != storage.asset_references.end() && at->first < high;
                ++at) {
                if (at->second.unresolved) {
                    operation_failure =
                        diagnostics::Failure{at->second.unresolved->code, at->second.unresolved->message};
                    return false;
                }
                if (at->second.address_query) {
                    operation_failure = diagnostics::Failure{"semantic_unknown",
                        qcodex::localization::message(
                            "message.package.revisited_asset_slot_requires_a_native_address_registry_lookup")};
                    return false;
                }
                // A verified external kind/key reference remains a physical index entry.
                // Only actual payload readers consume registry visibility via asset_field.
            }

            return true;
        }
        bool source_ref(const asset::AssetRef &ref, SourceReference &output, diagnostics::Failure &failure) {
            std::string path;
            if (!io::encode_path(ref.source_path, path, failure)) {
                return false;
            }
            output = {{ref.identity.provider_id, ref.identity.family_id, ref.identity.format_version},
                ref.adapter_revision,
                ref.reader_revision,
                ref.catalog_id,
                ref.source_id,
                ref.source_generation,
                ref.asset_id,
                std::move(path),
                ref.source_revision,
                ref.type_id,
                ref.ordinal,
                ref.native_key,
                ref.object_key,
                {ref.payload.format, ref.payload.version, ref.payload.bytes}};
            return true;
        }
        /** @brief 输出源表索引并借用已有块；不另存CString或制造磁盘偏移。 */
        bool scriptstring_index(const fastfile::LoadedZone &zone,
            ZoneSource &source,
            const SourceReference &reference,
            std::span<const Block> blocks,
            std::string_view encoding,
            std::vector<asset::NativeFile> &files,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            const auto &table = zone.session->storage().script_table;
            if (!table || !zone.native_body) {
                return true;
            }
            const fastfile::ByteSpan body = *zone.native_body;
            ScriptStringIndex index;
            index.asset = reference;
            index.source = source;
            index.length = table->end;
            index.count = table->count;
            index.table_pointer = std::format("{:016x}", table->pointer);
            index.state = !table->pointer ? "no_table" : table->slots.size() == table->count ? "present" : "unreadable";
            if (!crypto::sha256(std::as_bytes(body.first(index.length)), index.sha256, failure, stop)) {
                return false;
            }
            std::size_t covered = 0;
            bool gap = false;
            for (const auto &block : blocks) {
                if (block.zone != source.zone || block.origin.start >= index.length) {
                    continue;
                }
                const auto start = std::max(covered, block.origin.start);
                const auto end = std::min(index.length, block.origin.start + block.origin.length);
                if (end > start) {
                    gap |= start != covered;
                    index.ranges.push_back(
                        {block.path, block.file_offset + start - block.origin.start, start, end - start});
                    covered = end;
                }
            }
            if (zone.native_prefix_blocks) {
                for (const auto &block : *zone.native_prefix_blocks) {
                    if (block.body_offset >= index.length) {
                        break;
                    }
                    index.compressed_blocks.push_back(block);
                }
            }
            if (zone.native_body_delta) {
                index.physical_mapping = "effective_ff_fp_delta_range_has_no_physical_mapping";
            } else {
                index.physical_mapping = !index.compressed_blocks.empty() &&
                        index.compressed_blocks.back().body_offset + index.compressed_blocks.back().body_length >=
                            index.length
                    ? "base_component_0_compressed_blocks"
                    : "compressed_block_mapping_unavailable";
            }
            if (gap || covered != index.length) {
                failure = {"incomplete_body", "FF25 captured prefix does not cover the source ScriptString range"};
                return false;
            }
            strings::Codec codec = strings::Codec::r13_legacy;
            diagnostics::Failure encoding_failure;
            const bool encoding_selected = !encoding.empty() && strings::codec(encoding, codec, encoding_failure);
            index.entries.reserve(table->slots.size());
            for (std::size_t ordinal = 0; ordinal < table->slots.size(); ++ordinal) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto &slot = table->slots[ordinal];
                ScriptStringEntry entry;
                entry.ordinal = ordinal;
                entry.pointer_offset = table->slots_offset + 8 * ordinal;
                entry.pointer = std::format("{:016x}", slot.pointer);
                if (slot.length) {
                    entry.offset = slot.offset;
                    entry.length = slot.length;
                    entry.nul_offset = slot.offset + slot.length - 1;
                    entry.encoded_byte = body[slot.offset];
                    const auto raw = body.subspan(slot.offset, slot.length - 1);
                    if (!encoding_selected && !raw.empty() && (raw.front() & 0xc0) == 0x80) {
                        entry.state = encoding.empty() ? "encoding_unselected" : "unsupported_encoding";
                    } else {
                        std::string text;
                        diagnostics::Failure decode_failure;
                        if (strings::decode(raw, text, decode_failure, stop, codec)) {
                            entry.state = text.empty() ? "empty" : "decoded";
                            entry.text = std::move(text);
                        } else if (!strings::isolatable_decode_error(decode_failure.code)) {
                            failure = std::move(decode_failure);
                            return false;
                        } else {
                            entry.state = decode_failure.code.starts_with("invalid_string_") ? "unreadable"
                                                                                             : "unsupported_encoding";
                        }
                    }
                } else {
                    entry.state = slot.pointer ? "unreadable" : "null";
                }
                index.entries.push_back(std::move(entry));
            }
            std::string json;
            if (!dump_json(index, json, failure)) {
                return false;
            }
            const auto path = std::format("context/zone_{:04}/scriptstrings.json", source.zone);
            std::filesystem::path output_path;
            if (!io::decode_path(path, output_path, failure)) {
                return false;
            }
            auto data = std::make_shared<const Bytes>(json.begin(), json.end());
            if (!file(files,
                    std::move(output_path),
                    "serialization_context",
                    data,
                    0,
                    data->size(),
                    IndexMetadata{"ff25.source-scriptstrings"},
                    failure)) {
                return false;
            }
            source.source_scriptstrings = path;
            return true;
        }

        std::string rawfile_path(std::uint32_t key) {
            for (const std::string_view extension : {".atr",
                     ".lua",
                     ".luac",
                     ".gsc",
                     ".csv",
                     ".ddl",
                     ".hkt",
                     ".js",
                     ".css",
                     ".html",
                     ".json",
                     ".cfg",
                     ".tif",
                     ".bin",
                     ".png",
                     ".ttf",
                     ".txt",
                     ".news",
                     ".graph"}) {
                std::uint32_t hash = 0x811c9dc5;
                for (unsigned char c : extension) {
                    hash = (hash ^ c) * 0x1000193;
                }
                if (hash == key) {
                    return "rawfile" + std::string(extension);
                }
            }
            return "rawfile.bin";
        }
    } // namespace
    bool native_export(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        const fastfile::PackageLoader &packages,
        CdnStore &cdn,
        asset::SourceNative &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const catalog::IReferences *references) try {
        fastfile::PackageRequest request(packages, installation, references, stop);
        using namespace original;
        using fastfile::zone::NativeSpan;
        qcodex::asset_readers::ff25::catalog_detail::Occurrence target_input_value;
        if (!catalog_detail::occurrence(ref, target_input_value, operation_failure)) {
            return false;
        }
        auto target = std::move(target_input_value);
        if (!native_export_type(target.type)) {
            operation_failure = diagnostics::Failure{"unsupported_asset",
                qcodex::localization::message(
                    "message.native-export.this_type_has_no_original_native_extraction_binding")};
            return false;
        }
        std::shared_ptr<const qcodex::asset_readers::ff25::native::fastfile::PackageGraph> graph;
        if (!request.open(ref.source_path,
                {fastfile::zone::Scope::Mode::through, target.type, true, 0, true},
                true,
                graph,
                operation_failure,
                {},
                target.region)) {
            return false;
        }
        if (graph->zones()[0].source.input_sha256 != ref.source_revision) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.native-export.native_extraction_source_changed")};
            return false;
        }
        const auto &records = graph->zones()[0].session->records();
        if (target.ordinal >= records.size()) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.native-export.native_extraction_record_ordinal_missing")};
            return false;
        }
        const auto &record = records[static_cast<std::size_t>(target.ordinal)];
        if (record.type_hash != target.type) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.native-export.native_extraction_record_type_changed")};
            return false;
        }
        if (record.diagnostic) {
            operation_failure = diagnostics::Failure{record.diagnostic->code, record.diagnostic->message};
            return false;
        }
        if (!record.header) {
            operation_failure = diagnostics::Failure{
                "input_missing", qcodex::localization::message("message.native-export.asset_has_no_native_record")};
            return false;
        }
        if (ref.native_key && (!record.name_key || ref.native_key != std::format("0x{:016x}", *record.name_key))) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.native-export.native_extraction_record_identity_changed")};
            return false;
        }
        const auto header = *record.header;
        const auto zone_id =
            [&](View view, std::size_t &operation_output, diagnostics::Failure &operation_failure) -> bool {
            const qcodex::asset_readers::ff25::native::fastfile::LoadedZone *read_1;
            if (!graph->origin(view, read_1, operation_failure)) {
                return false;
            }
            const auto &owner = (*read_1);
            for (std::size_t i = 0; i < graph->zones().size(); ++i) {
                if (&graph->zones()[i] == &owner) {
                    operation_output = std::move(i);
                    return true;
                }
            }
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.native-export.native_extraction_source_missing")};
            return false;
        };
        std::deque<View> queue{header};
        std::set<View> visited;
        std::set<std::size_t> zones;
        std::map<std::pair<std::size_t, std::size_t>, NativeSpan> spans;
        std::vector<GraphNode> nodes;
        std::vector<ScriptStringField> script_fields;
        std::set<std::tuple<std::size_t, std::size_t, std::size_t>> seen_script_fields;
        while (!queue.empty()) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto view = queue.front();
            queue.pop_front();
            if (!visited.insert(view).second) {
                continue;
            }
            if (visited.size() > 1'000'000) {
                operation_failure = diagnostics::Failure{"resource_limit",
                    qcodex::localization::message("message.native-export.native_reference_graph_limit_exceeded")};
                return false;
            }
            if (!verify_native_view(*graph, view, operation_failure)) {
                return false;
            }

            std::size_t z;
            if (!zone_id(view, z, operation_failure)) {
                return false;
            }
            zones.insert(z);
            const auto &session = *graph->zones()[z].session;
            std::vector<std::pair<std::size_t, qcodex::asset_readers::ff25::native::fastfile::zone::NativeSpan>>
                selected;
            if (!session.native_spans(view, selected, operation_failure)) {
                return false;
            }
            qcodex::asset_readers::ff25::native::fastfile::zone::NativeEdges edges;
            if (!session.native_edges(view, edges, operation_failure)) {
                return false;
            }
            std::vector<Link> links;
            std::vector<Reference> refs;
            std::vector<std::size_t> block_ids;
            for (const auto &edge : edges.children) {
                if (edge.relation == "pointer_binding") {
                    std::optional<qcodex::asset_readers::ff25::native::fastfile::zone::View> resolved;
                    if (!graph->resolve(view, edge.slot, resolved, operation_failure)) {
                        return false;
                    }
                    if (!resolved || *resolved != edge.target) {
                        operation_failure = diagnostics::Failure{"ambiguous_reference",
                            qcodex::localization::message(
                                "message.session.one_source_field_has_different_materialized_targets")};
                        return false;
                    }
                }
                if (qcodex::asset_readers::ff25::native::fastfile::ByteSpan validated_bytes;
                    !graph->bytes(edge.target, validated_bytes, operation_failure)) {
                    return false;
                }
                std::size_t read_1;
                if (!zone_id(edge.target, read_1, operation_failure)) {
                    return false;
                }
                links.push_back({edge.slot, edge.relation, edge.copy_event, read_1, node(edge.target)});
                queue.push_back(edge.target);
            }
            for (const auto &[slot, reference] : edges.references) {
                refs.push_back({slot,
                    reference.kind,
                    std::format("{:016x}", reference.key),
                    reference.before,
                    reference.address_query});
            }
            for (const auto &[id, span] : selected) {
                if (span.object) {
                    queue.push_back(*span.object);
                }
                block_ids.push_back(id);
                spans.insert_or_assign({z, id}, span);
            }
            std::optional<std::array<std::size_t, 2>> range;

            std::optional<std::pair<std::size_t, std::size_t>> checked_native_range;
            if (!session.native_range(view, checked_native_range, operation_failure)) {
                return false;
            }
            if (const auto r = std::move(checked_native_range)) {
                range = std::array{r->first, r->second};
            }

            const auto &fields = session.storage().map_script_fields;
            const fastfile::zone::BindingKey low{view.allocation, view.offset},
                high{view.allocation, view.offset + view.size};
            for (auto at = fields.lower_bound(low); at != fields.end() && at->first < high; ++at) {
                const auto &field = at->first;
                const auto &wire = at->second;
                if (seen_script_fields.emplace(z, field.first, field.second).second) {
                    script_fields.push_back({z,
                        field.first,
                        field.second,
                        range ? std::optional{(*range)[0] + field.second - view.offset} : std::nullopt,
                        wire.field_word,
                        wire.transport_word,
                        wire.transport_offset,
                        std::format("{:08x}{:08x}", wire.transport_word, wire.field_word)});
                }
            }

            nodes.push_back({z, node(view), range, std::move(block_ids), std::move(links), std::move(refs)});
        }
        for (const auto z : zones) {
            for (const auto &[id, span] : graph->zones()[z].session->native_prefix()) {
                spans.insert_or_assign({z, id}, span);
            }
        }
        struct Entry {
            std::size_t zone, id;
            NativeSpan span;
        };
        std::vector<Entry> ordered;
        for (const auto &[key, span] : spans) {
            ordered.push_back({key.first, key.second, span});
        }
        std::stable_sort(ordered.begin(), ordered.end(), [](const auto &a, const auto &b) {
            return std::pair{a.zone, a.span.start} < std::pair{b.zone, b.span.start};
        });
        asset::SourceNative out;
        static_cast<asset::SourceReceipt &>(out) = graph->zones()[0].source;
        out.asset = ref;
        std::vector<Block> blocks;
        std::size_t part = 0;
        for (std::size_t first = 0; first < ordered.size();) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto z = ordered[first].zone;
            const auto start = ordered[first].span.start;
            std::size_t end = start + ordered[first].span.length, last = first + 1;
            while (last < ordered.size() && ordered[last].zone == z && ordered[last].span.start <= end) {
                end = std::max(end, ordered[last].span.start + ordered[last].span.length);
                ++last;
            }
            const auto path = std::format("blocks/zone_{:04}/part_{:06}.bin", z, part++);
            for (auto i = first; i < last; ++i) {
                const auto &entry = ordered[i];
                const auto &span = entry.span;
                std::optional<Node> object;
                if (span.object) {
                    object = node(*span.object);
                }
                blocks.push_back({z,
                    entry.id,
                    path,
                    span.start - start,
                    std::move(object),
                    {span.start, span.length, span.stream, span.asset, span.role}});
            }
            const auto &body = graph->zones()[z].native_body;
            if (!body) {
                operation_failure = diagnostics::Failure{
                    "invalid_content", qcodex::localization::message("message.native-export.native_body_not_retained")};
                return false;
            }
            std::filesystem::path read_3;
            if (!io::decode_path(path, read_3, operation_failure)) {
                return false;
            }
            if (!file(out.files,
                    std::move(read_3),
                    "serialized_block",
                    body,
                    start,
                    end - start,
                    BlockMetadata{z, start},
                    operation_failure)) {
                return false;
            }

            first = last;
        }
        qcodex::asset_readers::ff25::native::fastfile::ByteSpan bytes;
        if (!graph->bytes(header, bytes, operation_failure)) {
            return false;
        }
        const auto *source_layout = graph->model_layouts(header, operation_failure);
        if (!source_layout) {
            return false;
        }
        switch (record.kind) {
        case 71: {
            const auto *record_layout = source_layout->features.root_for_extent(record.kind, bytes.size());
            if (!record_layout) {
                operation_failure = {"unsupported_layout", "LuaFile export has no source layout"};
                return false;
            }
            const auto &field = *record_layout->child("bytes");
            std::uint32_t size;
            if (!fastfile::u32(bytes, field.count_offset, size, operation_failure) ||
                !payload(*graph,
                    header,
                    field.offset,
                    std::size_t(size) * field.stride,
                    "script.luac",
                    out.files,
                    operation_failure)) {
                return false;
            }
            break;
        }
        case 64:
        case 65: {
            const auto &field = source_layout->array_roots.at(record.kind).arrays.front();
            std::uint32_t count;
            if (!fastfile::u32(bytes, field.count_at, count, operation_failure) ||
                !payload(*graph,
                    header,
                    field.slot,
                    std::size_t(count) * field.stride,
                    record.kind == 64 ? "script.gsc" : "script.gscgdb",
                    out.files,
                    operation_failure)) {
                return false;
            }
            break;
        }
        case 63: {
            const auto &layouts = *source_layout;
            const auto &layout = layouts.rawfile;
            std::uint32_t compressed;
            if (!fastfile::u32(bytes, layout.at("packed_length"), compressed, operation_failure)) {
                return false;
            }
            std::uint32_t plain;
            if (!fastfile::u32(bytes, layout.at("plain_length"), plain, operation_failure)) {
                return false;
            }
            std::uint32_t read_11;
            if (!fastfile::u32(bytes, layout.at("export_path_key"), read_11, operation_failure)) {
                return false;
            }
            if (!payload(*graph,
                    header,
                    layout.at("buffer"),
                    compressed ? std::size_t(compressed) : std::size_t(plain) + layouts.rawfile_plain_suffix,
                    rawfile_path(read_11),
                    out.files,
                    operation_failure,
                    RawfileStorage{std::format("{:08x}", read_11),
                        compressed,
                        plain,
                        !compressed && layouts.rawfile_plain_suffix != 0})) {
                return false;
            }

            break;
        }
        default: {
            break;
        }
        }
        std::optional<Streams> streams;
        ShaderReader reader(installation, cdn, streams, stop);
        if (!shaders(*graph, header, record.kind, reader, out.files, operation_failure, stop)) {
            return false;
        }

        std::vector<ZoneSource> sources;
        for (const auto z : zones) {
            const auto &source = graph->zones()[z].source;
            std::vector<Component> components;
            for (const auto &component : source.components) {
                std::string read_14;
                if (!io::encode_path(component.path, read_14, operation_failure)) {
                    return false;
                }
                components.push_back({std::move(read_14), component.size, component.revision});
            }
            std::string read_15;
            if (!io::encode_path(source.path, read_15, operation_failure)) {
                return false;
            }
            sources.push_back({z,
                std::move(read_15),
                source.input_sha256,
                source.adapter_revision,
                source.reader_revision,
                source.patched,
                std::move(components)});
        }
        SourceReference asset;
        if (!source_ref(ref, asset, operation_failure)) {
            return false;
        }
        for (auto &source : sources) {
            if (!scriptstring_index(graph->zones()[source.zone],
                    source,
                    asset,
                    blocks,
                    installation.text_encoding,
                    out.files,
                    operation_failure,
                    stop)) {
                return false;
            }
        }
        const NativeIndex index{1,
            "ff25.native-serialization.v1",
            std::move(asset),
            ref.type_id,
            record.kind,
            target.ordinal,
            record.name_key ? std::optional{std::format("{:016x}", *record.name_key)} : std::nullopt,
            "physical_serialization_and_bound_data",
            std::move(sources),
            std::move(nodes),
            std::move(blocks),
            std::move(script_fields)};
        std::string text;
        if (!dump_json(index, text, operation_failure, true)) {
            return false;
        }
        auto data = std::make_shared<Bytes>(text.begin(), text.end());
        if (!file(out.files,
                L"native-index.json",
                "primary",
                data,
                0,
                data->size(),
                IndexMetadata{},
                operation_failure)) {
            return false;
        }

        auto files = reader.cache_leases();
        if (streams) {
            const auto local = streams->leases();
            files.insert(files.end(), local.begin(), local.end());
        }
        for (const auto &f : files) {
            out.components.push_back({f->path(), f->opened_observation().size, f->opened_observation().revision_key()});
        }
        out.lease = fastfile::source_lease(std::move(files), streams ? streams->bind_lease(graph) : graph);
        if (!out.lease->verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(out);
        return true;

    } catch (const std::system_error &error) {
        operation_failure = diagnostics::Failure{"io_error", io::error_message(error.code())};
        return false;

    } catch (const std::bad_alloc &) {
        operation_failure = diagnostics::Failure{"resource_limit",
            qcodex::localization::message("message.native-export.native_extraction_allocation_failed")};
        return false;
    }
} // namespace qcodex::asset_readers::ff25::native
