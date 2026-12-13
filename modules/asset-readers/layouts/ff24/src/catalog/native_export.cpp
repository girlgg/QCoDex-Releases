#include <qcodex/cache/contracts.hpp>
#include <qcodex/localization/message.hpp>
// Loader addresses identify storage; portable links use block IDs and physical byte offsets.
#include "native_export.hpp"
#include "native_export_records.hpp"
#include "../native/serialization/rawfile.hpp"
#include "records.hpp"
#include "types.hpp"
#include "content_lease.hpp"
#include "../native/serialization/native_capture.hpp"
#include "../native/serialization/source_state.hpp"
#include "../native/shader_programs.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <format>
#include <set>
namespace qcodex::asset_readers::ff24::catalog_detail {
    namespace {
        using namespace native;
        using namespace original;
        bool file(std::vector<asset::NativeFile> &files,
            std::filesystem::path path,
            std::string role,
            std::shared_ptr<const Bytes> bytes,
            std::size_t start,
            std::size_t length,
            FileMetadata metadata,
            diagnostics::Failure &operation_failure) {
            asset::SourceByteRange range{std::move(bytes), start, length};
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
                {ref.payload.format, ref.payload.version, ref.payload.bytes}};
            return true;
        }
        std::string_view script_status(const ScriptStringSlot &entry, const std::optional<std::string> &text) {
            switch (entry.state) {
            case ScriptStringSlot::State::null_slot: {
                return "null";
            }
            case ScriptStringSlot::State::decoded: {
                return text && text->empty() ? "empty" : "decoded";
            }
            case ScriptStringSlot::State::unsupported_encoding: {
                return "unsupported_encoding";
            }
            case ScriptStringSlot::State::unreadable: {
                return "unreadable";
            }
            }
            return "unreadable";
        }

        bool scriptstring_index(asset::SourceNative &out,
            const SourceReference &reference,
            const Directory &directory,
            const Reader::Input &input,
            ByteSpan prefix,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            ScriptStringIndex index;
            index.source = reference;
            index.length = directory.table_offset;
            index.count = directory.scriptstring_slots.size();
            index.table_pointer = std::format("{:016x}", directory.scriptstring_array);
            index.state = directory.scriptstring_array ? "present" : "no_table";
            if (!crypto::sha256(std::as_bytes(prefix.first(index.length)), index.sha256, failure, stop)) {
                return false;
            }
            for (const auto &component : out.components) {
                std::string path;
                if (!io::encode_path(component.path, path, failure)) {
                    return false;
                }
                index.components.push_back({std::move(path), component.size, component.revision});
            }
            if (out.patched) {
                index.physical_mapping = "effective_ff_fp_delta_range_has_no_physical_mapping";
            } else if (input.blocks) {
                const auto blocks = input.blocks->prefix_origins(index.length);
                for (const auto &block : blocks) {
                    index.compressed_blocks.push_back(
                        {block.body_offset, block.file_offset, block.body_length, block.file_length, 0});
                }
                index.physical_mapping =
                    !blocks.empty() && blocks.back().body_offset + blocks.back().body_length >= index.length
                    ? "compressed_blocks"
                    : "compressed_block_mapping_incomplete";
            } else {
                index.physical_mapping = "compressed_block_mapping_unavailable";
            }
            index.entries.reserve(index.count);
            for (std::size_t ordinal = 0; ordinal < index.count; ++ordinal) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto &slot = directory.scriptstring_slots[ordinal];
                const auto &text = directory.scriptstrings[ordinal];
                ScriptStringEntry entry{ordinal,
                    32 + ordinal * 8,
                    std::format("{:016x}", slot.pointer),
                    std::string(script_status(slot, text))};
                if (slot.length) {
                    entry.offset = slot.offset;
                    entry.length = slot.length;
                    entry.nul_offset = slot.offset + slot.length - 1;
                    entry.encoded_byte = prefix[slot.offset];
                }
                entry.text = text;
                index.entries.push_back(std::move(entry));
            }
            std::string json;
            if (!dump_json(index, json, failure)) {
                return false;
            }
            auto data = std::make_shared<const Bytes>(json.begin(), json.end());
            return file(out.files,
                L"context/scriptstrings.json",
                "serialization_context",
                data,
                0,
                data->size(),
                IndexMetadata{"ff24.source-scriptstrings"},
                failure);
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
        bool buffer(const serialization::NativeSerialization &source,
            std::shared_ptr<const Bytes> body,
            std::size_t slot,
            std::size_t length,
            std::string name,
            std::vector<asset::NativeFile> &files,
            diagnostics::Failure &operation_failure,
            std::optional<RawfileStorage> rawfile_storage = {}) {
            if (!length) {
                std::filesystem::path read_1;
                if (!io::decode_path(name, read_1, operation_failure)) {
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
            const auto found = source.payloads.find(slot);
            if (found == source.payloads.end() || length > found->second.second) {
                operation_failure = diagnostics::Failure{"incomplete_body",
                    qcodex::localization::message(
                        "message.native-export.payload_lacks_a_complete_original_source_or_its_length_exceeds_the_original_data")};
                return false;
            }
            std::filesystem::path read_2;
            if (!io::decode_path(name, read_2, operation_failure)) {
                return false;
            }
            return file(files,
                std::move(read_2),
                "primary",
                std::move(body),
                found->second.first,
                length,
                PayloadMetadata{"original_payload", slot, std::move(rawfile_storage)},
                operation_failure);
        }
        Origin origin(const serialization::NativeBlock &block) {
            return {block.physical, block.length, block.stream, block.record};
        }
    } // namespace
    bool native_export(const std::shared_ptr<cache::ICache> &cpu_cache,
        const source::SourceContext &installation,
        const asset::AssetRef &ref,
        asset::SourceNative &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) try {
        qcodex::asset_readers::ff24::catalog_detail::Occurrence selected;
        if (!occurrence(ref, selected, operation_failure)) {
            return false;
        }
        if (selected.kind == 11 || selected.kind == 21) {
            operation_failure = diagnostics::Failure{"unsupported_asset",
                qcodex::localization::message("message.native-export.this_iw_ff24_type_uses_dedicated_media_export")};
            return false;
        }
        const auto d = description();
        if (ref.identity != installation.identity || ref.identity != d.identity ||
            ref.adapter_revision != d.adapter_revision || ref.reader_revision != d.reader_revision) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.native-export.iw_ff24_original_source_reader_changed")};
            return false;
        }
        std::filesystem::path path;
        if (!checked_path(installation, ref.source_path, path, operation_failure)) {
            return false;
        }
        qcodex::compression::Oodle decoder;
        if (!compression::Oodle::open(decoder, operation_failure, stop)) {
            return false;
        }
        std::shared_ptr<const PreparedSource> prepared;
        if (!prepare_source(cpu_cache, installation, path, decoder, prepared, operation_failure, stop)) {
            return false;
        }
        const auto &input = prepared->lease;
        bool condition_read_3 = static_cast<bool>(ref.source_observation);
        if (condition_read_3) {
            std::optional<std::string> read_2;
            if (!input->observation_key(read_2, operation_failure)) {
                return false;
            }
            condition_read_3 = static_cast<bool>(ref.source_observation != std::move(read_2));
        }
        if (condition_read_3) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.native-export.iw_ff24_original_physical_source_changed")};
            return false;
        }

        Reader reader(input->file, input->patch, decoder, cpu_cache->budget(), stop, false, prepared->input);
        if (!reader.initialize(operation_failure)) {
            return false;
        }
        qcodex::asset_readers::ff24::native::Directory directory;
        if (!reader.directory(directory, operation_failure)) {
            return false;
        }
        if (selected.ordinal >= directory.entries.size() || directory.entries[selected.ordinal].kind != selected.kind) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.native-export.iw_ff24_original_catalog_record_changed")};
            return false;
        }
        qcodex::asset_readers::ff24::native::serialization::NativeSerialization snapshot;
        if (!serialization::read_native(reader, directory, selected.ordinal, snapshot, operation_failure, stop)) {
            return false;
        }
        const auto &type = reader.root_layout(selected.kind);
        auto key = type.fixed_key;
        if (type.key_offset) {
            std::uint64_t value;
            if (!u64(snapshot.header, *type.key_offset, value, operation_failure)) {
                return false;
            }
            key = value;
        }
        if (key != std::optional{selected.key} ||
            (selected.origin && *selected.origin != snapshot.header_range.first)) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message(
                    "message.native-export.iw_ff24_original_record_identity_or_header_source_changed")};
            return false;
        }
        std::size_t serialized_end = directory.body_offset;
        for (const auto &[id, block] : snapshot.blocks) {
            if (block.physical) {
                serialized_end = std::max(serialized_end, *block.physical + block.length);
            }
        }
        if (!reader.ensure(serialized_end, operation_failure)) {
            return false;
        }
        auto body = reader.release_bytes();
        asset::SourceNative out;
        out.asset = ref;
        out.identity = d.identity;
        out.adapter_revision = d.adapter_revision;
        out.reader_revision = d.reader_revision;
        out.path = path;
        out.format = "ff24-fastfile-iwffa100-v24";
        std::string read_4;
        if (!input->verified_observation_key(read_4, operation_failure, stop)) {
            return false;
        }
        out.input_sha256 = std::move(read_4);
        if (out.input_sha256 != ref.source_revision) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.native-export.iw_ff24_original_input_sha_256_changed")};
            return false;
        }
        out.components = input->components();
        out.patched = reader.patched();
        std::optional<std::string> read_5;
        if (!input->observation_key(read_5, operation_failure)) {
            return false;
        }
        out.observation_key = std::move(read_5);
        auto lease = std::make_shared<ContentLease>();
        lease->sources.push_back(input);
        if (!file(out.files,
                L"context/directory-prefix.bin",
                "serialization_context",
                body,
                0,
                directory.body_offset,
                ContextMetadata{directory.scriptstrings.size(), directory.table_offset, directory.entries.size()},
                operation_failure)) {
            return false;
        }

        struct Entry {
            std::size_t id, at;
            serialization::NativeBlock block;
        };
        std::vector<Entry> ordered;
        for (const auto &[id, block] : snapshot.blocks) {
            if (block.physical) {
                ordered.push_back({id, *block.physical, block});
            }
        }
        std::stable_sort(ordered.begin(), ordered.end(), [](const auto &a, const auto &b) {
            return a.at < b.at;
        });
        std::vector<Block> blocks;
        std::set<std::size_t> physical;
        std::size_t part = 0;
        for (std::size_t first = 0; first < ordered.size();) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto start = ordered[first].at;
            std::uint64_t read_6;
            if (!serialization::checked_add(start, ordered[first].block.length, read_6, operation_failure)) {
                return false;
            }
            auto end = static_cast<std::size_t>(read_6);
            auto last = first + 1;
            while (last < ordered.size() && ordered[last].at <= end) {
                std::uint64_t read_7;
                if (!serialization::checked_add(
                        ordered[last].at, ordered[last].block.length, read_7, operation_failure)) {
                    return false;
                }
                end = std::max(end, static_cast<std::size_t>(read_7));
                ++last;
            }
            const auto name = std::format("blocks/part_{:06}.bin", part++);
            for (auto i = first; i < last; ++i) {
                const auto &entry = ordered[i];
                physical.insert(entry.id);
                blocks.emplace_back(PhysicalBlock{entry.id, origin(entry.block), name, entry.at - start, false});
            }
            std::filesystem::path read_8;
            if (!io::decode_path(name, read_8, operation_failure)) {
                return false;
            }
            if (!file(out.files,
                    std::move(read_8),
                    "serialized_block",
                    body,
                    start,
                    end - start,
                    BlockMetadata{start},
                    operation_failure)) {
                return false;
            }

            first = last;
        }
        for (const auto &[id, block] : snapshot.blocks) {
            if (!block.physical) {
                blocks.emplace_back(ZeroedBlock{id, origin(block), std::nullopt, true});
            }
        }
        const auto &header = snapshot.header;
        switch (selected.kind) {
        case 69:
        case 70:
        case 76: {
            const auto &layout = *type.payload;
            const auto count =
                iw_fastfile::data_word(ByteSpan(header).subspan(layout.count_offset, layout.count_width));
            const auto filename = selected.kind == 69 ? "script.gsc"
                : selected.kind == 70                 ? "script.gscgdb"
                                                      : "script.luac";
            if (!buffer(snapshot,
                    body,
                    layout.slot,
                    CountedPayload::element_count(count, layout.extra_count) * layout.stride,
                    filename,
                    out.files,
                    operation_failure)) {
                return false;
            }
            break;
        }
        case 68: {
            const auto &layout = reader.rawfile_layout();
            std::uint32_t compressed, plain, storage_type;
            if (!u32(header, layout.record.at("compressed_payload_length"), compressed, operation_failure) ||
                !u32(header, layout.record.at("plain_payload_length"), plain, operation_failure) ||
                !u32(header, layout.record.at("storage_type_hash"), storage_type, operation_failure)) {
                return false;
            }
            if (!buffer(snapshot,
                    body,
                    layout.record.at("payload_slot"),
                    compressed ? std::size_t(compressed) : std::size_t(plain) + layout.plain_suffix,
                    rawfile_path(storage_type),
                    out.files,
                    operation_failure,
                    RawfileStorage{std::format("{:08x}", storage_type), compressed, plain, !compressed})) {
                return false;
            }

            break;
        }
        default: {
            break;
        }
        }
        if (selected.kind == 12 || selected.kind == 14) {
            for (const auto &[id, block] : snapshot.blocks) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (!block.physical) {
                    continue;
                }
                const asset::SourceByteRange range{body, *block.physical, block.length};
                std::span<const std::uint8_t> bytes;
                if (!range.bytes(bytes, operation_failure)) {
                    return false;
                }
                if (magic(bytes, "DXBC")) {
                    std::filesystem::path read_19;
                    if (!io::decode_path(std::format("shaders/block_{:08}.dxbc", id), read_19, operation_failure)) {
                        return false;
                    }
                    std::vector<std::string> read_20;
                    if (!shader_dxbc_chunks(bytes, read_20, operation_failure, stop)) {
                        return false;
                    }
                    if (!file(out.files,
                            std::move(read_19),
                            "shader_container",
                            body,
                            *block.physical,
                            block.length,
                            SerializedShaderMetadata{
                                "original_serialized_block", id, *block.physical, std::move(read_20)},
                            operation_failure)) {
                        return false;
                    }
                }
            }
        }
        std::shared_ptr<Streams> streams;
        ShaderPrograms programs(
            [&](std::uint64_t key,
                std::size_t size,
                native::StreamData &operation_output,
                diagnostics::Failure &operation_failure) -> bool {
            if (!streams) {
                qcodex::asset_readers::ff24::native::Streams read_1;
                if (!Streams::open(installation.dependency_root, read_1, operation_failure, stop)) {
                    return false;
                }
                streams = std::make_shared<Streams>(std::move(read_1));
            }
            qcodex::asset_readers::ff24::native::StreamData read_2;
            if (!streams->read(key, size, decoder, read_2, operation_failure, stop)) {
                return false;
            }
            operation_output = std::move(read_2);
            return true;
        },
            stop);
        for (const auto &shader : snapshot.shaders) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            std::optional<ByteSpan> resident;
            if (shader.resident) {
                const asset::SourceByteRange range{body, shader.resident->first, shader.resident->second};
                std::span<const std::uint8_t> bytes;
                if (!range.bytes(bytes, operation_failure)) {
                    return false;
                }
                resident = bytes;
            }
            ShaderRead read;
            if (!programs.read_source(reader.shader_layouts(), shader.header, resident, read, operation_failure)) {
                return false;
            }
            if (!read.program) {
                if (read.diagnostic) {
                    if (read.diagnostic->code == "no_shader_program_declared") {
                        continue;
                    }
                    operation_failure = {read.diagnostic->code, read.diagnostic->message};
                    return false;
                }
                operation_failure = {"invalid_content",
                    localization::message("message.native-export.shader_program_was_not_read_completely")};
                return false;
            }
            auto &program = *read.program;
            auto bytes = std::make_shared<const Bytes>(std::move(program.bytes.bytes));
            const auto size = program.dxbc_size;
            const auto dxbc_at = reader.shader_layouts().wrapper.size;
            std::filesystem::path read_32;
            if (!io::decode_path(shader.label + ".bin", read_32, operation_failure)) {
                return false;
            }
            if (!file(out.files,
                    std::move(read_32),
                    "shader_program",
                    bytes,
                    0,
                    bytes->size(),
                    ProgramMetadata{std::move(program.source), std::move(program.dxbc_sha256), 24, size, true},
                    operation_failure)) {
                return false;
            }

            std::filesystem::path read_35;
            if (!io::decode_path(shader.label + ".dxbc", read_35, operation_failure)) {
                return false;
            }
            if (!file(out.files,
                    std::move(read_35),
                    "shader_container",
                    bytes,
                    dxbc_at,
                    size,
                    SubrangeMetadata{"original_subrange", shader.label + ".bin", dxbc_at},
                    operation_failure)) {
                return false;
            }
        }
        if (physical.empty()) {
            operation_failure = diagnostics::Failure{"input_missing",
                qcodex::localization::message("message.native-export.asset_has_no_extractable_native_data")};
            return false;
        }
        std::vector<LoaderWrite> writes;
        for (const auto &link : snapshot.links) {
            writes.push_back({link.source,
                link.slot,
                link.width,
                link.target,
                link.target_offset,
                std::format("{:016x}", link.loader_value),
                link.pointer_binding});
        }
        std::string read_36;
        if (!io::encode_path(path, read_36, operation_failure)) {
            return false;
        }
        SourceReference asset_reference;
        if (!source_ref(ref, asset_reference, operation_failure) ||
            !scriptstring_index(out, asset_reference, directory, *prepared->input, *body, operation_failure, stop)) {
            return false;
        }
        std::vector<ScriptStringField> script_fields;
        script_fields.reserve(snapshot.script_string_fields.size());
        for (const auto &field : snapshot.script_string_fields) {
            std::string_view state = directory.scriptstring_array ? "out_of_range" : "no_table";
            if (field.index < directory.scriptstring_slots.size()) {
                state = script_status(directory.scriptstring_slots[field.index], directory.scriptstrings[field.index]);
            }
            script_fields.push_back({field.block, field.offset, field.index, std::string(state)});
        }
        NativeIndex index{1,
            "ff24.native-serialization.v1",
            std::move(asset_reference),
            ref.type_id,
            selected.kind,
            selected.ordinal,
            key ? std::optional{std::format("{:016x}", *key)} : std::nullopt,
            "physical_serialization_and_loader_references",
            std::move(read_36),
            {snapshot.header_range.first, snapshot.header_range.second},
            std::move(blocks),
            std::move(writes),
            localization::render(
                localization::message(
                    "message.native-export.ephemeral_loader_values_portable_targets_use_block_ids_and_offsets_raw_encoded_fields"),
                "en")};
        index.scriptstring_fields = std::move(script_fields);
        std::string text;
        if (!dump_json(index, text, operation_failure, true)) {
            return false;
        }
        auto data = std::make_shared<const Bytes>(text.begin(), text.end());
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

        lease->streams = streams;
        if (!stream_components(out, *lease, operation_failure)) {
            return false;
        }

        out.lease = lease;
        if (!lease->verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(out);
        return true;

    } catch (const std::system_error &error) {
        operation_failure = diagnostics::Failure{"io_error", io::error_message(error.code())};
        return false;

    } catch (const std::bad_alloc &) {
        operation_failure = diagnostics::Failure{"resource_limit",
            qcodex::localization::message("message.native-export.iw_ff24_original_allocation_failed")};
        return false;
    }
} // namespace qcodex::asset_readers::ff24::catalog_detail
