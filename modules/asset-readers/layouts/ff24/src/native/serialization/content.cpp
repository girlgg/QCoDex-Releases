#include <qcodex/localization/message.hpp>
#include "content.hpp"
#include "source_state.hpp"
#include "../model_record.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <mutex>
namespace qcodex::asset_readers::ff24::native::serialization {
    struct Memory::Storage {
        std::shared_ptr<Reader> reader;
        std::array<iw_fastfile::LogicalMemory, 16> streams;
        Bytes heap;
        std::deque<Bytes> joined;
        std::mutex mutex;
    };
    bool Memory::bytes(
        std::size_t at, std::size_t size, ByteSpan &operation_output, diagnostics::Failure &operation_failure) const {
        if (at > this->size() || size > this->size() - at) {
            operation_failure = diagnostics::Failure{"invalid_fastfile",
                localization::message("message.content.iw_ff24_content_range_exceeds_owned_memory")};
            return false;
        }
        if (!size) {
            operation_output = {};
            return true;
        }
        const std::lock_guard lock(storage->mutex);
        const auto part = [&](std::size_t stream, std::size_t start, std::size_t count, ByteSpan &output) {
            if (stream == 16) {
                output = ByteSpan(storage->heap).subspan(start, count);
                return true;
            }
            return storage->streams[stream].read(start, count, output, operation_failure);
        };
        for (std::size_t n = 0; n < sizes.size(); ++n) {
            if (at >= starts[n] && at - starts[n] < sizes[n]) {
                if (size <= sizes[n] - (at - starts[n])) {
                    return part(n, at - starts[n], size, operation_output);
                }
                break;
            }
        }
        Bytes joined(size);
        auto position = at;
        for (std::size_t n = 0; n < sizes.size() && position < at + size; ++n) {
            if (position < starts[n] || position - starts[n] >= sizes[n]) {
                continue;
            }
            const auto count = std::min(at + size - position, sizes[n] - (position - starts[n]));
            ByteSpan bytes;
            if (!part(n, position - starts[n], count, bytes)) {
                return false;
            }
            std::copy(bytes.begin(), bytes.end(), joined.begin() + position - at);
            position += count;
        }
        storage->joined.push_back(std::move(joined));
        operation_output = storage->joined.back();
        return true;
    }
    bool Memory::text(
        std::size_t at, std::size_t limit, std::string &output, bool &terminated, diagnostics::Failure &failure) const {
        if (at > size()) {
            ByteSpan invalid;
            return bytes(at, 0, invalid, failure);
        }
        limit = std::min(limit, size() - at);
        std::string result;
        terminated = false;
        for (std::size_t offset = 0; offset < limit;) {
            ByteSpan window;
            if (!bytes(at + offset, std::min(limit - offset, std::size_t{256}), window, failure)) {
                return false;
            }
            const auto end = std::ranges::find(window, std::uint8_t{});
            result.append(
                reinterpret_cast<const char *>(window.data()), static_cast<std::size_t>(end - window.begin()));
            if (end != window.end()) {
                terminated = true;
                break;
            }
            offset += window.size();
        }
        output = std::move(result);
        return true;
    }
    bool Memory::offset(std::uint64_t at,
        std::size_t size,
        std::size_t &operation_output,
        diagnostics::Failure &operation_failure) const {
        std::pair<std::size_t, std::size_t> parts;
        if (at >= heap_base) {
            parts = {16, static_cast<std::size_t>(at - heap_base)};
        } else {
            std::pair<std::size_t, std::size_t> decoded;
            if (!split(at, decoded, operation_failure)) {
                return false;
            }
            parts = decoded;
        }
        const auto [stream, start] = parts;
        if (start > sizes[stream] || size > sizes[stream] - start) {
            operation_failure = unknown(localization::message("message.content.iw_ff24_pointer_target_is_not_loaded"));
            return false;
        }
        operation_output = starts[stream] + start;
        return true;
    }
    bool Memory::original_header(std::size_t at, std::span<std::uint8_t> output, diagnostics::Failure &failure) const {
        const auto origin = header_origins.find(at);
        if (origin == header_origins.end()) {
            failure = {"invalid_fastfile", "FF24 materialized header has no original BODY location"};
            return false;
        }
        const std::lock_guard lock(storage->mutex);
        return storage->reader->read_into(origin->second, output, failure);
    }

    bool Memory::original_payload_start(
        std::size_t at, std::size_t size, std::size_t &start, diagnostics::Failure &failure) const {
        for (std::size_t stream = 0; stream < storage->streams.size(); ++stream) {
            if (at >= starts[stream] && at - starts[stream] < sizes[stream]) {
                const auto origin = storage->streams[stream].source_offset(at - starts[stream], size);
                if (origin) {
                    start = *origin;
                    return true;
                }
                break;
            }
        }
        failure = {"invalid_content", "FF24 payload range has no contiguous original BODY source"};
        return false;
    }

    bool Memory::open_original_payload(
        std::size_t at, std::size_t size, OriginalRead &read, diagnostics::Failure &failure) const {
        std::size_t start;
        if (!original_payload_start(at, size, start, failure)) {
            return false;
        }
        read = [source = storage, start, size](
                   std::size_t offset, std::span<std::uint8_t> bytes, diagnostics::Failure &issue) {
            if (offset > size || bytes.size() > size - offset) {
                issue = {"invalid_content", "FF24 byte page exceeds the original field"};
                return false;
            }
            const std::lock_guard lock(source->mutex);
            return source->reader->read_into(start + offset, bytes, issue);
        };
        return true;
    }

    bool Memory::original_payload(std::size_t at, std::span<std::uint8_t> output, diagnostics::Failure &failure) const {
        std::size_t start;
        const std::lock_guard lock(storage->mutex);
        return original_payload_start(at, output.size(), start, failure) &&
            storage->reader->read_into(start, output, failure);
    }

    bool Memory::resolve(std::size_t slot,
        std::size_t size,
        std::optional<std::size_t> &operation_output,
        diagnostics::Failure &operation_failure) const {
        ByteSpan raw;
        if (!bytes(slot, 8, raw, operation_failure)) {
            return false;
        }
        std::uint64_t at;
        if (!u64(raw, 0, at, operation_failure)) {
            return false;
        }
        if (!at) {
            operation_output = std::optional<std::size_t>{};
            return true;
        }
        std::size_t resolved;
        if (!offset(at, size, resolved, operation_failure)) {
            return false;
        }
        operation_output = std::optional{resolved};
        return true;
    }
    bool Memory::resolve_asset(std::size_t slot,
        std::uint32_t kind,
        std::size_t size,
        std::optional<std::size_t> &operation_output,
        diagnostics::Failure &operation_failure) const {
        std::optional<std::size_t> at;
        if (!resolve(slot, size, at, operation_failure)) {
            return false;
        }
        if (!at) {
            operation_output = std::optional<std::size_t>{};
            return true;
        }
        const auto found = kinds.find(*at);
        if (found == kinds.end() || found->second != kind) {
            operation_failure = diagnostics::Failure{"invalid_fastfile",
                localization::message("message.content.iw_ff24_asset_reference_has_no_matching_registered_type")};
            return false;
        }
        operation_output = std::move(at);
        return true;
    }
    bool SourceState::release(const Directory &directory,
        std::shared_ptr<Reader> owner,
        Memory &operation_output,
        diagnostics::Failure &operation_failure) {
        if (!close_size(operation_failure)) {
            return false;
        }

        Memory result;
        std::size_t total = 0;
        for (std::size_t n = 0; n < 17; ++n) {
            result.starts[n] = total;
            result.sizes[n] = n == 16 ? heap.size() : streams[n].size();
            total += result.sizes[n];
        }
        result.storage = std::make_shared<Memory::Storage>();
        result.storage->reader = std::move(owner);
        result.storage->streams = std::move(streams);
        result.storage->heap = std::move(heap);
        for (auto &logical : result.storage->streams) {
            logical.bind([source = result.storage->reader](
                             std::size_t at, std::span<std::uint8_t> output, diagnostics::Failure &failure) {
                return source->read_into(at, output, failure);
            });
        }
        for (const auto &[at, kind] : this->kinds) {
            if (at < heap_base) {
                operation_failure = diagnostics::Failure{"invalid_fastfile",
                    qcodex::localization::message("message.content.iw_ff24_registered_address_is_not_owned")};
                return false;
            }
            result.kinds.emplace(result.starts[16] + static_cast<std::size_t>(at - heap_base), kind);
        }
        for (const auto &[at, origin] : this->header_origins) {
            if (at >= heap_base) {
                result.header_origins.emplace(result.starts[16] + static_cast<std::size_t>(at - heap_base), origin);
            }
        }
        for (const auto &[slot, field] : model_fields) {
            if (model_owned_header && model_header && slot >= *model_header &&
                slot - *model_header < model_record::root_size) {
                const auto offset = *model_owned_header - heap_base + slot - *model_header;
                result.model_fields.emplace(result.starts[16] + static_cast<std::size_t>(offset), field);
            } else {
                std::pair<std::size_t, std::size_t> logical;
                if (!split(slot, logical, operation_failure)) {
                    return false;
                }
                result.model_fields.emplace(result.starts[logical.first] + logical.second, field);
            }
        }
        for (const auto &[slot, field] : observed_fields) {
            if (observed_owned_header && observed_header && slot >= *observed_header &&
                slot - *observed_header < observed_header_size) {
                const auto offset = *observed_owned_header - heap_base + slot - *observed_header;
                result.observed_fields.emplace(result.starts[16] + static_cast<std::size_t>(offset), field);
            } else if (slot < heap_base) {
                std::pair<std::size_t, std::size_t> logical;
                if (!split(slot, logical, operation_failure)) {
                    return false;
                }
                result.observed_fields.emplace(result.starts[logical.first] + logical.second, field);
            }
        }
        result.table = result.starts[15] + directory.table_virtual;
        result.consumed = physical_blocks;
        result.strings.assign(string_table.begin(), string_table.end());
        result.scriptstrings = directory.scriptstrings;
        operation_output = std::move(result);
        return true;
    }
    bool read(std::shared_ptr<Reader> reader,
        const Directory &directory,
        std::size_t last,
        Memory &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        std::optional<std::size_t> model_ordinal,
        std::optional<std::size_t> observed_ordinal,
        std::optional<std::size_t> range_ordinal) {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        SourceState source_state(*reader, directory, cancel, false, true);
        if (!source_state.initialize(directory, operation_failure)) {
            return false;
        }

        std::optional<Memory::BodyRange> selected_body_range;
        for (std::size_t n = 0; n < directory.entries.size() && n <= last; ++n) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            std::uint64_t at;
            if (!address(15, directory.table_virtual + n * 16, at, operation_failure)) {
                return false;
            }
            source_state.capture_model = model_ordinal == n;
            source_state.capture_fields = observed_ordinal == n;
            const auto body_start = source_state.physical();
            if (!source_state.read_entry(at, operation_failure)) {
                return false;
            }

            if (!source_state.close_scope(directory.entries[n], at, operation_failure)) {
                return false;
            }
            if (range_ordinal == n) {
                selected_body_range = Memory::BodyRange{n, body_start, source_state.physical()};
            }
        }
        Memory result;
        if (!source_state.release(directory, std::move(reader), result, operation_failure)) {
            return false;
        }
        result.selected_body_range = selected_body_range;
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::native::serialization
