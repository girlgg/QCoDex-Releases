#include "../image_layout.hpp"
#include "source_state.hpp"
#include "../types.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>
#include <format>
namespace qcodex::asset_readers::ff24::native::serialization {
    SourceState::SourceState(
        Reader &reader, const Directory &directory, std::stop_token cancel, bool capture, bool retain_payload)
        : reader(reader), cancel(cancel), physical_blocks(directory.body_offset), retain_payload(retain_payload) {
        if (capture) {
            native.emplace();
        }
    }
    bool SourceState::check_cancel(diagnostics::Failure &failure) const {
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        return true;
    }
    std::uint64_t SourceState::retained_bytes() const {
        auto bytes = std::uint64_t{sizeof(*this)} + heap.capacity() + index_headers.retained_bytes() +
            assets.capacity() * sizeof(decltype(assets)::value_type) +
            (stream_stack.capacity() + stream_starts.capacity()) * sizeof(std::size_t) +
            field_contexts.capacity() * sizeof(decltype(field_contexts)::value_type);
        for (const auto &logical : streams) {
            bytes += logical.retained_bytes();
        }
        bytes += header_origins.bucket_count() * sizeof(void *) +
            header_origins.size() * (sizeof(decltype(header_origins)::value_type) + 2 * sizeof(void *));
        bytes += kinds.bucket_count() * sizeof(void *) +
            kinds.size() * (sizeof(decltype(kinds)::value_type) + 2 * sizeof(void *));
        for (const auto &text : string_table) {
            bytes += sizeof(std::string) + text.capacity() + 4 * sizeof(void *);
        }
        return bytes;
    }

    bool SourceState::initialize(const Directory &directory, diagnostics::Failure &) {
        index_headers.bind([this](std::size_t offset, std::span<std::uint8_t> out, diagnostics::Failure &failure) {
            return reader.read_into(offset, out, failure);
        });
        for (auto &logical : streams) {
            logical.bind([this](std::size_t offset, std::span<std::uint8_t> out, diagnostics::Failure &failure) {
                return reader.read_into(offset, out, failure);
            });
        }
        positions[0] = 32;
        streams[0].source(0, 32, 0);
        positions[15] = directory.stream15_end;
        streams[15].reserve(directory.stream15_end);
        streams[15].source(
            directory.table_virtual, directory.body_offset - directory.table_offset, directory.table_offset);
        for (const auto &text : directory.scriptstrings) {
            if (text) {
                collect_string(ByteSpan(reinterpret_cast<const std::uint8_t *>(text->data()), text->size()));
            }
        }
        return true;
    }
    bool SourceState::memory(
        std::uint64_t at, std::size_t size, ByteSpan &operation_output, diagnostics::Failure &operation_failure) const {
        const Bytes *bytes = nullptr;
        std::size_t offset = 0;
        if (at >= heap_base) {
            if (!retain_payload) {
                return index_headers.read(
                    static_cast<std::size_t>(at - heap_base), size, operation_output, operation_failure);
            }
            bytes = &heap;
            offset = static_cast<std::size_t>(at - heap_base);
        } else {
            std::pair<std::size_t, std::size_t> parts;
            if (!split(at, parts, operation_failure)) {
                return false;
            }
            return streams[parts.first].read(parts.second, size, operation_output, operation_failure);
        }
        if (offset > bytes->size() || size > bytes->size() - offset) {
            operation_failure = unknown(localization::message(
                "message.memory.serialization_reads_unloaded_range_0x", {std::format("{:x}", at), size}));
            return false;
        }
        operation_output = ByteSpan(*bytes).subspan(offset, size);
        return true;
    }
    bool SourceState::value(std::uint64_t at,
        std::size_t size,
        std::uint64_t &operation_output,
        diagnostics::Failure &operation_failure) const {
        if (size > 8) {
            operation_failure = diagnostics::Failure{
                "invalid_fastfile", localization::message("message.memory.invalid_serialization_scalar_width")};
            return false;
        }
        std::array<std::uint8_t, 8> scalar;
        ByteSpan bytes;
        if (at < heap_base) {
            std::pair<std::size_t, std::size_t> parts;
            if (!split(at, parts, operation_failure) ||
                !streams[parts.first].read_into(parts.second, std::span(scalar).first(size), operation_failure)) {
                return false;
            }
            bytes = std::span(scalar).first(size);
        } else {
            if (!retain_payload) {
                if (!index_headers.read_into(
                        static_cast<std::size_t>(at - heap_base), std::span(scalar).first(size), operation_failure)) {
                    return false;
                }
                bytes = std::span(scalar).first(size);
            } else if (!memory(at, size, bytes, operation_failure)) {
                return false;
            }
        }
        std::uint64_t result = 0;
        for (std::size_t n = 0; n < size; ++n) {
            result |= std::uint64_t(bytes[n]) << (n * 8);
        }
        operation_output = result;
        if (capture_fields && size) {
            observe_field(at, {.kind = iw_fastfile::ObservedField::Kind::unsigned_integer, .width = size});
        }
        return true;
    }
    bool SourceState::write(
        std::uint64_t at, std::uint64_t value, std::size_t size, diagnostics::Failure &operation_failure) {
        if (this->native) {
            bool future = false;
            for (std::size_t stream_index = 0; stream_index < positions.size(); ++stream_index) {
                std::uint64_t cursor;
                if (!address(stream_index, positions[stream_index], cursor, operation_failure)) {
                    return false;
                }
                if (cursor == value) {
                    future = true;
                    break;
                }
            }
            if (!this->native->write(at, value, size, future, operation_failure)) {
                return false;
            }
        }
        if (size > 8) {
            operation_failure = diagnostics::Failure{
                "invalid_fastfile", localization::message("message.memory.invalid_serialization_scalar_width")};
            return false;
        }
        Bytes *bytes = nullptr;
        std::size_t offset = 0;
        if (at >= heap_base) {
            if (!retain_payload) {
                return index_headers.write(static_cast<std::size_t>(at - heap_base), value, size, operation_failure);
            }
            bytes = &heap;
            offset = static_cast<std::size_t>(at - heap_base);
        } else {
            std::pair<std::size_t, std::size_t> parts;
            if (!split(at, parts, operation_failure)) {
                return false;
            }
            return streams[parts.first].write(parts.second, value, size, operation_failure);
        }
        if (offset > bytes->size() || size > bytes->size() - offset) {
            operation_failure = diagnostics::Failure{
                "invalid_fastfile", localization::message("message.memory.serialization_writes_unallocated_range")};
            return false;
        }
        for (std::size_t n = 0; n < size; ++n) {
            (*bytes)[offset + n] = static_cast<std::uint8_t>(value >> (n * 8));
        }
        return true;
    }
    bool SourceState::reserve(std::size_t size, diagnostics::Failure &operation_failure) {
        std::uint64_t end;
        if (!checked_add(positions[this->stream], size, end, operation_failure)) {
            return false;
        }
        if (end > source_range_limit) {
            operation_failure = diagnostics::Failure{"resource_limit",
                localization::message("message.memory.serialization_stream_exceeds_the_original_1_gib_range")};
            return false;
        }
        auto &bytes = streams[this->stream];
        bytes.reserve(static_cast<std::size_t>(end));
        return true;
    }
    bool SourceState::take(std::uint64_t destination, std::size_t size, diagnostics::Failure &operation_failure) {
        std::uint64_t cursor;
        if (!address(this->stream, positions[this->stream], cursor, operation_failure)) {
            return false;
        }
        if (destination != cursor) {
            operation_failure = unknown(localization::message(
                "message.memory.sequential_destination_differs_from_the_current_stream_position"));
            return false;
        }
        std::uint64_t physical_end;
        if (!checked_add(physical_blocks, size, physical_end, operation_failure)) {
            return false;
        }
        const auto end = static_cast<std::size_t>(physical_end);
        if (end > reader.zone_size()) {
            operation_failure = {"invalid_fastfile", "Serialization advances beyond the effective body"};
            return false;
        }

        if (!reserve(size, operation_failure)) {
            return false;
        }

        const auto offset = positions[this->stream];
        if (this->native) {
            if (!this->native->take(destination, physical_blocks, size, this->stream, operation_failure)) {
                return false;
            }
        }
        streams[this->stream].source(offset, size, physical_blocks);
        if (this->stream == 1) {
            header_origins.insert_or_assign(destination, physical_blocks);
        }
        physical_blocks = end;
        positions[this->stream] += size;
        return true;
    }
    bool SourceState::load(
        std::uint64_t destination, std::size_t size, bool &payload_available, diagnostics::Failure &operation_failure) {
        if (!size) {
            payload_available = true;
            return true;
        }
        if (this->stream == 11) {
            std::uint64_t cursor;
            if (!address(this->stream, positions[this->stream], cursor, operation_failure)) {
                return false;
            }
            if (destination != cursor) {
                operation_failure = diagnostics::Failure{"invalid_fastfile",
                    localization::message("message.memory.zero_initialized_destination_differs_from_stream_position")};
                return false;
            }
            if (!reserve(size, operation_failure)) {
                return false;
            }

            if (this->native) {
                if (!this->native->take(destination, {}, size, this->stream, operation_failure)) {
                    return false;
                }
            }
            positions[this->stream] += size;

            payload_available = false;
            return true;
        }
        if (!take(destination, size, operation_failure)) {
            return false;
        }

        payload_available = true;
        return true;
    }
    bool SourceState::alias(std::uint64_t slot, bool indirect, diagnostics::Failure &operation_failure) {
        std::uint64_t packed;
        if (!value(slot, 8, packed, operation_failure)) {
            return false;
        }
        std::uint64_t target;
        return reference_target(packed, indirect, target, operation_failure) &&
            write(slot, target, 8, operation_failure);
    }
    bool SourceState::reference_target(
        std::uint64_t packed, bool indirect, std::uint64_t &output, diagnostics::Failure &operation_failure) const {
        if (packed >> 37) {
            operation_failure = unknown(localization::message("message.memory.unrecovered_encoded_address_high_bits"));
            return false;
        }
        const auto reference_stream = static_cast<std::size_t>((packed >> 32) & 15);
        std::uint32_t offset = static_cast<std::uint32_t>(packed) - 1u;
        if (packed & (1ull << 36)) {
            if (assets.empty()) {
                operation_failure = diagnostics::Failure{
                    "invalid_fastfile", localization::message("message.memory.relative_address_lacks_an_asset_scope")};
                return false;
            }
            offset = static_cast<std::uint32_t>(offset + assets.front().second[reference_stream]);
        }
        std::uint64_t at;
        if (!address(reference_stream, offset, at, operation_failure)) {
            return false;
        }
        if (indirect) {
            std::uint64_t target;
            if (!value(at, 8, target, operation_failure)) {
                return false;
            }
            output = target;
        } else {
            output = at;
        }
        return true;
    }
    bool SourceState::own(ByteSpan bytes, std::uint64_t &operation_output, diagnostics::Failure &operation_failure) {
        const auto offset = (heap.size() + 15) & ~std::size_t{15};
        std::uint64_t end;
        if (!checked_add(offset, bytes.size(), end, operation_failure)) {
            return false;
        }
        if (end > source_range_limit) {
            operation_failure = diagnostics::Failure{"invalid_fastfile",
                localization::message("message.memory.registered_record_storage_exceeds_original_limit")};
            return false;
        }
        heap.resize(static_cast<std::size_t>(end), 0);
        std::copy(bytes.begin(), bytes.end(), heap.begin() + offset);
        operation_output = heap_base + offset;
        return true;
    }
    bool SourceState::retain_asset(std::uint32_t kind,
        std::uint64_t at,
        std::uint64_t &operation_output,
        diagnostics::Failure &operation_failure) {
        if (kind >= asset_types.size()) {
            operation_failure = {
                "invalid_fastfile", localization::message("message.memory.registration_type_exceeds_registry")};
            return false;
        }
        std::uint64_t owned;
        if (!retain_payload) {
            std::pair<std::size_t, std::size_t> parts;
            if (!split(at, parts, operation_failure)) {
                return false;
            }
            const auto offset = (index_headers.size() + 15) & ~std::size_t{15};
            if (offset > source_range_limit || reader.root_layout(kind).size > source_range_limit - offset) {
                operation_failure = {"invalid_fastfile", "Registered index headers exceed the original source limit"};
                return false;
            }
            if (!streams[parts.first].copy_to(
                    parts.second, reader.root_layout(kind).size, index_headers, offset, operation_failure)) {
                return false;
            }
            owned = heap_base + offset;
        } else {
            ByteSpan source;
            if (!memory(at, reader.root_layout(kind).size, source, operation_failure)) {
                return false;
            }
            Bytes body(source.begin(), source.end());
            if (kind == 21) {
                const auto &layout = reader.image_layout();
                const auto pointer_offset = layout.root.at("resident_data");
                std::uint32_t flags;
                if (!u32(body, layout.root.at("flags"), flags, operation_failure)) {
                    return false;
                }
                if (!(flags & layout.coordinates.streamed_mask)) {
                    std::uint64_t pointer;
                    if (!u64(body, pointer_offset, pointer, operation_failure)) {
                        return false;
                    }
                    if (pointer >= stream_base && pointer < source_stream_end) {
                        std::pair<std::size_t, std::size_t> parts;
                        if (!split(pointer, parts, operation_failure)) {
                            return false;
                        }
                        if (parts.first == layout.resident_stream) {
                            std::uint32_t count;
                            if (!u32(body, layout.root.count_at("resident_data"), count, operation_failure)) {
                                return false;
                            }
                            ByteSpan bytes;
                            if (!memory(pointer, count, bytes, operation_failure)) {
                                return false;
                            }
                            std::uint64_t owned;
                            if (!own(bytes, owned, operation_failure)) {
                                return false;
                            }
                            if (this->native) {
                                if (!this->native->copy(pointer, owned, count, operation_failure)) {
                                    return false;
                                }
                            }
                            for (std::size_t n = 0; n < 8; ++n) {
                                body[pointer_offset + n] = static_cast<std::uint8_t>(owned >> (n * 8));
                            }
                        }
                    }
                }
            }
            if (!own(body, owned, operation_failure)) {
                return false;
            }
            if (this->native) {
                if (!this->native->copy(at, owned, body.size(), operation_failure)) {
                    return false;
                }
            }
        }
        kinds.insert_or_assign(owned, kind);
        if (const auto origin = header_origins.find(at); origin != header_origins.end()) {
            header_origins.insert_or_assign(owned, origin->second);
        }
        operation_output = owned;
        return true;
    }
    void SourceState::collect_string(ByteSpan bytes) {
        if (bytes.empty() || bytes.size() > 1024) {
            return;
        }
        const std::string text(bytes.begin(), bytes.end());
        std::wstring decoded_value;
        diagnostics::Failure decoded_failure;
        const bool decoded = io::decode_utf8(text, decoded_value, decoded_failure);
        if (!decoded || std::ranges::any_of(decoded_value, [](wchar_t c) {
            return c < 32 || (c >= 127 && c <= 159);
        })) {
            return;
        }
        string_table.insert(text);
    }
    bool SourceState::close_scope(
        const DirectoryEntry &entry, std::uint64_t table_entry, diagnostics::Failure &operation_failure) const {
        if (this->stream != 15 || !stream_stack.empty() || !assets.empty() || shared) {
            operation_failure = diagnostics::Failure{
                "invalid_fastfile", localization::message("message.memory.serialization_scopes_did_not_balance")};
            return false;
        }
        if (entry.pointer) {
            std::uint64_t at;
            if (!value(table_entry + 8, 8, at, operation_failure)) {
                return false;
            }
            const auto found = kinds.find(at);
            if (found == kinds.end() || found->second != entry.kind) {
                operation_failure = unknown(localization::message(
                    "message.memory.native_type_has_no_matching_registered_record", {entry.kind}));
                return false;
            }
        }
        return true;
    }
    bool SourceState::close_size(diagnostics::Failure &operation_failure) const {
        std::size_t total = retain_payload ? heap.size() : index_headers.size();
        for (const auto &logical : streams) {
            if (total > source_range_limit || logical.size() > source_range_limit - total) {
                operation_failure = diagnostics::Failure{"invalid_fastfile",
                    localization::message("message.memory.serialization_result_exceeds_the_original_1_gib_limit")};
                return false;
            }
            total += logical.size();
        }
        return true;
    }
    bool SourceState::registered(std::size_t ordinal,
        const Directory &directory,
        std::uint64_t &operation_output,
        diagnostics::Failure &operation_failure) const {
        const auto kind = directory.entries[ordinal].kind;
        if (kind >= asset_types.size()) {
            operation_failure = diagnostics::Failure{
                "invalid_fastfile", localization::message("message.memory.ff_native_type_exceeds_the_exact_registry")};
            return false;
        }
        std::uint64_t table;
        if (!address(15, directory.table_virtual + ordinal * 16 + 8, table, operation_failure)) {
            return false;
        }
        std::uint64_t at;
        if (!value(table, 8, at, operation_failure)) {
            return false;
        }
        if (!at) {
            operation_output = std::uint64_t{0};
            return true;
        }
        if (retain_payload) {
            if (ByteSpan validated_bytes;
                !memory(at, reader.root_layout(kind).size, validated_bytes, operation_failure)) {
                return false;
            }
        } else if (at < heap_base || at - heap_base > index_headers.size() ||
            reader.root_layout(kind).size > index_headers.size() - (at - heap_base)) {
            operation_failure = {"invalid_fastfile", "Registered index header exceeds its stable logical range"};
            return false;
        }
        const auto found = kinds.find(at);
        if (found == kinds.end() || found->second != kind) {
            operation_failure = diagnostics::Failure{"invalid_fastfile",
                localization::message("message.memory.asset_reference_has_no_matching_registered_type")};
            return false;
        }
        operation_output = at;
        return true;
    }
    bool SourceState::key(std::size_t ordinal,
        const Directory &directory,
        std::optional<std::uint64_t> &operation_output,
        diagnostics::Failure &operation_failure) const {
        std::uint64_t at;
        if (!registered(ordinal, directory, at, operation_failure)) {
            return false;
        }
        if (!at) {
            operation_output = std::optional<std::uint64_t>{};
            return true;
        }
        const auto &type = reader.root_layout(directory.entries[ordinal].kind);
        if (type.key_offset) {
            std::uint64_t slot;
            if (!checked_add(at, *type.key_offset, slot, operation_failure)) {
                return false;
            }
            std::uint64_t key;
            if (!value(slot, 8, key, operation_failure)) {
                return false;
            }
            operation_output = std::optional{key};
            return true;
        }
        operation_output = type.fixed_key;
        return true;
    }
    bool SourceState::direct_name(std::size_t ordinal,
        const Directory &directory,
        std::optional<std::string> &operation_output,
        diagnostics::Failure &operation_failure) const {
        std::uint64_t at;
        if (!registered(ordinal, directory, at, operation_failure)) {
            return false;
        }
        if (!at) {
            operation_output = std::optional<std::string>{};
            return true;
        }
        const auto &type = reader.root_layout(directory.entries[ordinal].kind);
        if (!type.name_offset) {
            operation_output = std::optional<std::string>{};
            return true;
        }
        std::uint64_t slot;
        if (!checked_add(at, *type.name_offset, slot, operation_failure)) {
            return false;
        }
        std::uint64_t pointer;
        if (!value(slot, 8, pointer, operation_failure)) {
            return false;
        }
        if (!pointer) {
            operation_output = std::optional<std::string>{};
            return true;
        }
        std::size_t available;
        if (pointer >= heap_base) {
            const auto offset = static_cast<std::size_t>(pointer - heap_base);
            const auto size = retain_payload ? heap.size() : index_headers.size();
            available = offset <= size ? size - offset : 0;
        } else {
            std::pair<std::size_t, std::size_t> parts;
            if (!split(pointer, parts, operation_failure)) {
                return false;
            }
            const auto &bytes = streams[parts.first];
            available = parts.second <= bytes.size() ? bytes.size() - parts.second : 0;
        }
        const auto limit = std::min(available, std::size_t{4097});
        std::string text;
        bool terminated = false;
        for (std::size_t consumed = 0; consumed < limit;) {
            if (!check_cancel(operation_failure)) {
                return false;
            }
            std::array<std::uint8_t, 64> window;
            const auto count = std::min(window.size(), limit - consumed);
            const auto at = pointer + consumed;
            if (at >= heap_base) {
                ByteSpan bytes;
                if (!memory(at, count, bytes, operation_failure)) {
                    return false;
                }
                std::ranges::copy(bytes, window.begin());
            } else {
                std::pair<std::size_t, std::size_t> parts;
                if (!split(at, parts, operation_failure) ||
                    !streams[parts.first].read_into(parts.second, std::span(window).first(count), operation_failure)) {
                    return false;
                }
            }
            const auto bytes = std::span(window).first(count);
            const auto end = std::ranges::find(bytes, std::uint8_t{});
            text.append(bytes.begin(), end);
            if (end != bytes.end()) {
                terminated = true;
                break;
            }
            consumed += count;
        }
        if (!terminated) {
            operation_failure = diagnostics::Failure{
                "invalid_fastfile", localization::message("message.memory.name_is_unterminated_or_exceeds_4096_bytes")};
            return false;
        }
        if (text.empty()) {
            operation_output = std::optional<std::string>{};
            return true;
        }
        if (!io::valid_utf8(text)) {
            operation_failure = diagnostics::Failure{
                "invalid_fastfile", localization::message("message.roster.iw_ff24_asset_name_is_not_utf_8")};
            return false;
        }
        operation_output = std::optional{text};
        return true;
    }
    bool SourceState::origin(std::size_t ordinal,
        const Directory &directory,
        std::optional<std::size_t> &operation_output,
        diagnostics::Failure &operation_failure) const {
        std::uint64_t table;
        if (!address(15, directory.table_virtual + ordinal * 16 + 8, table, operation_failure)) {
            return false;
        }
        std::uint64_t at;
        if (!value(table, 8, at, operation_failure)) {
            return false;
        }
        const auto found = header_origins.find(at);
        if (!at || found == header_origins.end()) {
            operation_output = std::optional<std::size_t>{};
            return true;
        }
        operation_output = std::optional{found->second};
        return true;
    }
    bool SourceState::push_stream(std::size_t requested_stream, diagnostics::Failure &failure) {
        const auto next =
            requested_stream == 7 || requested_stream == 9 || requested_stream == 13 || requested_stream == 14 ? 15
            : requested_stream == 4 || requested_stream == 5                                                   ? 3
                                                             : requested_stream;
        if (next >= streams.size() || stream_stack.size() >= 256) {
            failure = {"invalid_fastfile", "Invalid FF24 logical stream scope"};
            return false;
        }
        stream_stack.push_back(stream);
        stream_starts.push_back(positions[next]);
        stream = next;
        return true;
    }

    bool SourceState::pop_stream(diagnostics::Failure &failure) {
        if (stream_stack.empty() || stream_starts.empty()) {
            failure = {"invalid_fastfile", "Unpaired FF24 logical stream scope"};
            return false;
        }
        if (stream == 1) {
            positions[stream] = stream_starts.back();
        } else if (stream == 2 && !align(31, failure)) {
            return false;
        }
        stream_starts.pop_back();
        stream = stream_stack.back();
        stream_stack.pop_back();
        return true;
    }

    bool SourceState::align(std::size_t alignment_mask, diagnostics::Failure &failure) {
        if (alignment_mask > 4095 || !std::has_single_bit(alignment_mask + 1)) {
            failure = {"invalid_fastfile", "Invalid FF24 logical alignment mask"};
            return false;
        }
        std::uint64_t aligned;
        if (!checked_add(positions[stream], alignment_mask, aligned, failure)) {
            return false;
        }
        positions[stream] = static_cast<std::size_t>(aligned) & ~alignment_mask;
        return reserve(0, failure);
    }

    bool SourceState::cursor(std::uint64_t &output, diagnostics::Failure &failure) const {
        return address(stream, positions[stream], output, failure);
    }

    void SourceState::observe_model_field(std::uint64_t slot, iw_fastfile::ModelFieldRead field) {
        if (model_header && assets.size() == 1 && assets.back().first == 9) {
            model_fields.insert_or_assign(slot, field);
        }
    }

    void SourceState::observe_field(std::uint64_t slot, iw_fastfile::ObservedField field) const {
        if (!capture_fields || !observed_header || assets.size() != 1) {
            return;
        }
        const auto previous = observed_fields.find(slot);
        if (previous == observed_fields.end() ||
            (field.width >= previous->second.width && field.kind >= previous->second.kind)) {
            observed_fields.insert_or_assign(slot, field);
        }
    }
    void SourceState::observe_layout(std::uint64_t header, const iw_fastfile::RecordLayout &layout) {
        if (capture_fields && observed_header && assets.size() == 1) {
            observed_layouts.insert_or_assign(std::pair{header, layout.size}, &layout);
        }
    }
    void SourceState::describe_field(
        std::uint64_t slot, std::string_view name, std::string_view count_expression, std::string_view branch) const {
        if (capture_fields && observed_header && assets.size() == 1) {
            const auto at = observed_fields.find(slot);
            if (at != observed_fields.end()) {
                at->second.name = name;
                at->second.count_expression = count_expression;
                if (!branch.empty()) {
                    at->second.branch = branch;
                }
            }
        }
    }

    bool SourceState::read_fields(std::uint64_t slot,
        std::size_t element_count,
        std::size_t element_size,
        std::size_t alignment_mask,
        bool presence,
        const std::function<bool(std::uint64_t, diagnostics::Failure &)> &fields,
        diagnostics::Failure &failure) {
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        std::uint64_t encoded_pointer;
        if (!value(slot, 8, encoded_pointer, failure)) {
            return false;
        }
        observe_model_field(slot, {iw_fastfile::ModelFieldRead::Kind::array, 8, element_count, element_size});
        const std::string_view branch = !encoded_pointer ? "Null slot"
            : presence                                   ? "Nonzero presence reads a local array"
            : encoded_pointer == shared_inline           ? "Shared inline"
            : encoded_pointer == private_inline          ? "Private inline"
                                                         : "Logical alias";
        observe_field(slot,
            {.kind = iw_fastfile::ObservedField::Kind::array,
                .width = 8,
                .count = element_count,
                .stride = element_size,
                .alignment = alignment_mask + 1,
                .branch = branch});
        if (!encoded_pointer) {
            return true;
        }
        if (!presence && encoded_pointer != shared_inline && encoded_pointer != private_inline) {
            return alias(slot, false, failure);
        }
        if (element_size && element_count > source_range_limit / element_size) {
            failure = {"resource_limit",
                std::format(
                    "FF24 array exceeds the logical source range (kind={}, slot=0x{:x}, count={}, stride={}, mask={}, presence={}, stream={}, BODY={})",
                    assets.empty() ? UINT32_MAX : assets.back().first,
                    slot,
                    element_count,
                    element_size,
                    alignment_mask,
                    presence,
                    stream,
                    physical_blocks)};
            return false;
        }
        const bool shared_fields = !presence && encoded_pointer == shared_inline;
        if (shared_fields && ++shared > 1024) {
            failure = {"invalid_fastfile", "FF24 shared field nesting exceeds the source limit"};
            return false;
        }
        std::uint64_t data;
        bool payload_available = false;
        // stream11只保留零初始化逻辑空间；原ReadXFile返回false时不遍历其中的子字段。
        const bool loaded = align(alignment_mask, failure) && cursor(data, failure) && write(slot, data, 8, failure) &&
            load(data, element_count * element_size, payload_available, failure) &&
            (!payload_available || fields(data, failure));
        if (shared_fields) {
            --shared;
        }
        return loaded;
    }

    bool SourceState::read_array(std::uint64_t slot,
        std::size_t element_count,
        std::size_t element_size,
        std::size_t alignment_mask,
        bool presence,
        std::optional<std::uint64_t> &output,
        diagnostics::Failure &failure) {
        std::optional<std::uint64_t> loaded;
        if (!read_fields(slot,
                element_count,
                element_size,
                alignment_mask,
                presence,
                [&](std::uint64_t data, diagnostics::Failure &) {
            loaded = data;
            return true;
        },
                failure)) {
            return false;
        }
        output = loaded;
        return true;
    }

    bool SourceState::read_script_string_index(std::uint64_t field, diagnostics::Failure &failure) {
        if (!native || native->planning) {
            return true;
        }
        std::uint64_t index;
        if (!value(field, 4, index, failure)) {
            return false;
        }
        native->script_string_field(field, static_cast<std::uint32_t>(index));
        return true;
    }

    bool SourceState::read_string(std::uint64_t slot, diagnostics::Failure &failure) {
        observe_field(slot, {.kind = iw_fastfile::ObservedField::Kind::cstring, .width = 8});
        std::uint64_t encoded_pointer;
        if (!value(slot, 8, encoded_pointer, failure)) {
            return false;
        }
        if (!encoded_pointer) {
            return true;
        }
        if (encoded_pointer != shared_inline && encoded_pointer != private_inline) {
            return alias(slot, false, failure);
        }
        const bool shared_text = encoded_pointer == shared_inline;
        if (shared_text && ++shared > 1024) {
            failure = {"invalid_fastfile", "FF24 shared string nesting exceeds the source limit"};
            return false;
        }
        std::uint64_t text;
        if (!cursor(text, failure) || !write(slot, text, 8, failure)) {
            return false;
        }
        const auto start = physical_blocks;
        Bytes decoded;
        for (;;) {
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto window_size = std::min(
                {std::size_t{256}, std::size_t{65536} - physical_blocks % 65536, reader.zone_size() - physical_blocks});
            if (!window_size) {
                failure = {"invalid_fastfile", "Unterminated FF24 model string"};
                return false;
            }
            Bytes window;
            if (!reader.read(physical_blocks, window_size, window, failure)) {
                return false;
            }
            const auto end = std::ranges::find(window, std::uint8_t{});
            const auto consumed = end == window.end() ? window.size() : std::size_t(end - window.begin()) + 1;
            std::uint64_t destination;
            if (!cursor(destination, failure) || !take(destination, consumed, failure)) {
                return false;
            }
            if (decoded.size() <= 1024) {
                decoded.insert(decoded.end(), window.begin(), window.begin() + consumed);
            }
            if (physical_blocks - start > (1u << 20)) {
                failure = {"invalid_fastfile", "FF24 model string exceeds the source 1 MiB limit"};
                return false;
            }
            if (end != window.end()) {
                break;
            }
        }
        if (physical_blocks - start <= 1024) {
            collect_string(ByteSpan(decoded).first(decoded.size() - 1));
        }
        if (shared_text) {
            --shared;
        }
        return true;
    }

}
