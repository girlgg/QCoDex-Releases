#include <qcodex/localization/message.hpp>
#include "fastfile.hpp"
#include <qcodex/measurement/scope.hpp>
#include "scriptstrings.hpp"
#include <qcodex/asset_readers/iw_fastfile/delta.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <chrono>
namespace qcodex::asset_readers::ff24::native {
    namespace {
        constexpr std::uint64_t max_zone = std::uint64_t{2} << 30;
        constexpr std::array<std::uint8_t, 12> auth{2, 'I', 'W', 'C', 'I', 'W', 'f', 'f', 's', '1', '0', '0'};
        using Clock = std::chrono::steady_clock;
        std::uint64_t elapsed(Clock::time_point from) {
            return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - from).count();
        }
        bool read_into(const io::ReadOnlyFile &file,
            std::uint64_t at,
            std::span<std::uint8_t> out,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel,
            Reader::Statistics &statistics) {
            const auto count = out.size();
            const auto started = Clock::now();
            const auto length = file.opened_observation().size;
            if (at > length || count > length - at) {
                operation_failure = diagnostics::Failure{"invalid_fastfile",
                    qcodex::localization::message("message.fastfile.iw_ff24_physical_read_exceeds_ff_fp_range")};
                return false;
            }
            if (!file.read_into(at, std::as_writable_bytes(std::span(out)), operation_failure, cancel)) {
                return false;
            }
            statistics.read_ns += elapsed(started);
            ++statistics.read_calls;
            statistics.read_bytes += count;
            if (statistics.directory_input) {
                QCODEX_MEASURE_COUNT(Ff24::DirectoryApiBytes, count);
            } else {
                QCODEX_MEASURE_COUNT(Ff24::PayloadApiBytes, count);
            }
            return true;
        }
        bool read(const io::ReadOnlyFile &file,
            std::uint64_t at,
            std::size_t count,
            Bytes &output,
            diagnostics::Failure &failure,
            std::stop_token cancel,
            Reader::Statistics &statistics) {
            Bytes bytes(count);
            if (!read_into(file, at, bytes, failure, cancel, statistics)) {
                return false;
            }
            output = std::move(bytes);
            return true;
        }
        bool zone(
            ByteSpan h, std::string_view code, std::size_t &operation_output, diagnostics::Failure &operation_failure) {
            std::uint32_t version, revision;
            diagnostics::Failure header_failure;
            if (h.size() != 224 || !magic(h, "IWffa100") || !u32(h, 8, version, header_failure) || version != 24 ||
                !u32(h, 12, revision, header_failure) || revision != 1) {
                operation_failure = diagnostics::Failure{std::string(code),
                    qcodex::localization::message("message.fastfile.iw_ff24_ff_header_is_not_iwffa100_v24_1")};
                return false;
            }
            std::uint64_t n;
            if (!u64(h, 56, n, operation_failure)) {
                return false;
            }
            if (n < 32 || n > max_zone) {
                operation_failure = diagnostics::Failure{"resource_limit",
                    qcodex::localization::message(
                        "message.fastfile.iw_ff24_body_exceeds_the_original_32_byte_to_2_gib_format_range")};
                return false;
            }
            operation_output = static_cast<std::size_t>(n);
            return true;
        }
        bool marker(const io::ReadOnlyFile &f,
            std::uint64_t at,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel,
            Reader::Statistics &statistics) {
            Bytes bytes;
            if (!read(f, at, auth.size(), bytes, operation_failure, cancel, statistics)) {
                return false;
            }
            if (bytes != Bytes(auth.begin(), auth.end())) {
                operation_failure = diagnostics::Failure{"invalid_fastfile",
                    qcodex::localization::message("message.fastfile.iw_ff24_ff_fp_authentication_marker_differs")};
                return false;
            }
            return true;
        }
    } // namespace

    Reader::~Reader() {
        QCODEX_MEASURE_COUNT(Ff24::RequiredBodyBytes, read_statistics.required_bytes);
        if (input) {
            input->measure();
        }
    }
    Reader::Statistics Reader::statistics() const {
        auto result = read_statistics;
        const std::lock_guard lock(block_counters->mutex);
        const auto &current = block_counters->values;
        result.blocks += current.blocks - initial_counters.blocks;
        result.read_calls += current.read_calls - initial_counters.read_calls;
        result.read_bytes += current.read_bytes - initial_counters.read_bytes;
        result.read_ns += current.read_ns - initial_counters.read_ns;
        result.decompress_ns += current.decompress_ns - initial_counters.decompress_ns;
        return result;
    }
    bool Reader::initialize(diagnostics::Failure &operation_failure) {
        if ((this->cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (prepared) {
            native_zone_size = prepared->size;
            input = prepared->blocks;
            block_counters = prepared->counters;
            {
                const std::lock_guard lock(block_counters->mutex);
                initial_counters = block_counters->values;
            }
            effective_body = prepared->patched_body;
            return file->verify(operation_failure) && (!patch || patch->verify(operation_failure));
        }
        Bytes header;
        if (!native::read(*this->file, 0, 224, header, operation_failure, this->cancel, read_statistics)) {
            return false;
        }
        std::size_t size;
        if (!zone(header, "unsupported_fastfile", size, operation_failure)) {
            return false;
        }
        native_zone_size = size;
        const auto length = this->file->opened_observation().size;
        std::uint32_t trailing;
        if (!u32(header, 20, trailing, operation_failure)) {
            return false;
        }
        if (trailing > length || length - trailing < 224) {
            operation_failure = diagnostics::Failure{"invalid_fastfile",
                qcodex::localization::message("message.fastfile.iw_ff24_ff_trailing_range_differs")};
            return false;
        }
        const auto auth_at = length - trailing;
        if (!marker(*this->file, auth_at, operation_failure, this->cancel, read_statistics)) {
            return false;
        }

        if (length - auth_at < 32780 + 12) {
            operation_failure = diagnostics::Failure{"invalid_fastfile",
                qcodex::localization::message("message.fastfile.iw_ff24_ff_block_stream_range_differs")};
            return false;
        }
        const auto first = auth_at + 32780;
        const auto prepare_input =
            [&](std::shared_ptr<const io::ReadOnlyFile> source, std::uint64_t first, std::size_t size) {
            // 解码与物理范围只捕获拥有者及本次参数；共享块不借用 Reader 或首次请求的 stop_token。
            return std::make_shared<iw_fastfile::Blocks>(first,
                size,
                source->opened_observation().size,
                [source, counters = block_counters](std::uint64_t at,
                    std::span<std::uint8_t> out,
                    diagnostics::Failure &failure,
                    std::stop_token stop) {
                const auto started = Clock::now();
                const auto ok = source->read_into(at, std::as_writable_bytes(out), failure, stop);
                if (ok) {
                    const std::lock_guard lock(counters->mutex);
                    ++counters->values.read_calls;
                    counters->values.read_bytes += out.size();
                    counters->values.read_ns += elapsed(started);
                    QCODEX_MEASURE_COUNT(Ff24::BodyApiBytes, out.size());
                }
                return ok;
            },
                [decoder = std::make_shared<compression::Oodle>(decoder.retain()), counters = block_counters](
                    ByteSpan packed, std::span<std::uint8_t> out, diagnostics::Failure &failure, std::stop_token stop) {
                QCODEX_MEASURE_SCOPE(Ff24::DecompressBlock);
                const auto started = Clock::now();
                if (!decoder->decompress(packed, out, failure, stop)) {
                    return false;
                }
                const std::lock_guard lock(counters->mutex);
                ++counters->values.blocks;
                counters->values.decompress_ns += elapsed(started);
                QCODEX_MEASURE_COUNT(Ff24::BodyDecodedBytes, out.size());
                return true;
            },
                budget,
                1024 * 1024);
        };
        input = prepare_input(file, first, native_zone_size);
        if (this->patch) {
            Bytes h;
            if (!native::read(*this->patch, 0, 504, h, operation_failure, this->cancel, read_statistics)) {
                return false;
            }
            const auto target = ByteSpan(h).subspan(280, 224);
            std::uint32_t version, revision;
            if (diagnostics::Failure patch_failure; !magic(h, "IWffd100") || !u32(h, 8, version, patch_failure) ||
                version != 18 || !u32(h, 12, revision, patch_failure) || revision != 4 ||
                !std::equal(header.begin(), header.end(), h.begin() + 56)) {
                operation_failure = diagnostics::Failure{"invalid_patch",
                    qcodex::localization::message("message.fastfile.iw_ff24_fp_v18_4_or_base_header_binding_differs")};
                return false;
            }
            std::size_t target_size;
            if (!zone(target, "invalid_patch", target_size, operation_failure)) {
                return false;
            }
            std::uint64_t delta_size, wire_size;
            if (diagnostics::Failure delta_failure;
                !u64(h, 48, delta_size, delta_failure) || !u64(h, 40, wire_size, delta_failure)) {
                operation_failure = delta_failure;
                return false;
            }
            const auto patch_length = this->patch->opened_observation().size;
            if (delta_size < 5 || delta_size > max_zone || patch_length < 568 || wire_size != patch_length - 568) {
                operation_failure = diagnostics::Failure{"invalid_patch",
                    qcodex::localization::message("message.fastfile.iw_ff24_fp_delta_physical_extent_differs")};
                return false;
            }
            if (!marker(*this->patch, 568, operation_failure, this->cancel, read_statistics)) {
                return false;
            }

            // Delta 按同一 IW 块封装读取，base 仅在源 COPY 实际访问时物化。
            auto base_input = input;
            auto delta_input = prepare_input(patch, 568 + 32780, static_cast<std::size_t>(delta_size));
            memory::Lease delta_charge;
            if (!budget->reserve(delta_size, delta_charge, operation_failure)) {
                return false;
            }
            Bytes delta(static_cast<std::size_t>(delta_size));
            if (!delta_input->read_into(0, delta, operation_failure, cancel)) {
                return false;
            }
            const auto patch_started = Clock::now();
            input.reset();
            memory::Lease target_charge;
            if (!budget->reserve(target_size, target_charge, operation_failure)) {
                return false;
            }
            std::vector<std::uint8_t> patched_value;
            if (diagnostics::Failure patched_failure;
                !iw_fastfile::decode_delta(iw_fastfile::DeltaSource{native_zone_size,
                                               [base_input](std::size_t at,
                                                   std::span<std::uint8_t> out,
                                                   diagnostics::Failure &failure,
                                                   std::stop_token stop) {
                return base_input->read_cached_into(at, out, failure, stop);
            }},
                    delta,
                    target_size,
                    patched_value,
                    patched_failure,
                    this->cancel)) {
                auto error = patched_failure;
                if (error.kind != diagnostics::FailureKind::cancelled) {
                    error.message =
                        localization::message("message.fastfile.iw_ff24_delta_rva_0x46e4ca0", {error.message});
                }
                operation_failure = diagnostics::Failure(error);
                return false;
            }
            struct PatchedBody {
                memory::Lease charge;
                Bytes bytes;
            };
            auto body = std::make_shared<PatchedBody>();
            target_charge.observe(patched_value.capacity());
            target_charge.retain();
            body->charge = std::move(target_charge);
            body->bytes = std::move(patched_value);
            const auto *bytes = &body->bytes;
            effective_body = std::shared_ptr<const Bytes>(std::move(body), bytes);
            QCODEX_MEASURE_COUNT(Ff24::PatchSyntheses, 1);
            QCODEX_MEASURE_COUNT(Ff24::PatchTargetBytes, target_size);
            read_statistics.patch_ns += elapsed(patch_started);
            native_zone_size = target_size;
        }
        if (!this->file->verify(operation_failure)) {
            return false;
        }

        if (this->patch) {
            if (!this->patch->verify(operation_failure)) {
                return false;
            }
        }
        return true;
    }
    bool Reader::read(std::size_t offset, std::size_t count, Bytes &out, diagnostics::Failure &failure) {
        if (offset > native_zone_size || count > native_zone_size - offset) {
            failure = {"invalid_fastfile", "Read exceeds the effective FastFile body"};
            return false;
        }
        read_statistics.required_bytes += count;
        if (input && (offset > bytes().size() || count > bytes().size() - offset)) {
            return input->read(offset, count, out, failure, cancel);
        }
        const auto body = bytes();
        out.assign(body.begin() + offset, body.begin() + offset + count);
        return true;
    }
    bool Reader::read_into(std::size_t offset, std::span<std::uint8_t> output, diagnostics::Failure &failure) {
        if (offset > native_zone_size || output.size() > native_zone_size - offset) {
            failure = {"invalid_fastfile", "Read exceeds the effective FastFile body"};
            return false;
        }
        read_statistics.required_bytes += output.size();
        if (input && (offset > bytes().size() || output.size() > bytes().size() - offset)) {
            return input->read_cached_into(offset, output, failure, cancel);
        }
        std::copy_n(bytes().begin() + offset, output.size(), output.begin());
        return true;
    }
    bool Reader::ensure(std::size_t required, diagnostics::Failure &failure) {
        if (required <= bytes().size()) {
            return true;
        }
        if (required > native_zone_size || !input) {
            failure = {"invalid_fastfile", "Read exceeds the effective FastFile body"};
            return false;
        }
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        const auto previous = bytes().size();
        if (required > zone_bytes.capacity()) {
            const auto capacity = std::max(required, std::min(native_zone_size, zone_bytes.capacity() * 2));
            if (!budget->grow(zone_charge, capacity, failure)) {
                return false;
            }
            zone_bytes.reserve(capacity);
            zone_charge.observe(zone_bytes.capacity());
        }
        if (zone_bytes.empty() && previous) {
            zone_bytes.assign(prepared->prefix->begin(), prepared->prefix->end());
        }
        zone_bytes.resize(required);
        read_statistics.required_bytes += required - previous;
        if (!input->read_into(previous, std::span(zone_bytes).subspan(previous), failure, cancel)) {
            zone_bytes.resize(previous);
            return false;
        }
        return true;
    }
    std::shared_ptr<const Reader::Input> Reader::prepared_input(const Directory &directory) {
        auto result = std::make_shared<Input>();
        result->size = native_zone_size;
        result->layouts = configured_layouts;
        result->blocks = input;
        result->counters = block_counters;
        result->patched_body = effective_body;
        if (!effective_body) {
            result->prefix = release_bytes();
        }
        result->directory = std::make_shared<Directory>(directory);
        return result;
    }
    bool Reader::directory(Directory &operation_output, diagnostics::Failure &operation_failure) {
        if (prepared && prepared->directory) {
            operation_output = *prepared->directory;
            return true;
        }
        if (!ensure(32, operation_failure)) {
            return false;
        }

        std::uint32_t strings, count;
        diagnostics::Failure directory_failure;
        if (!u32(bytes(), 0, strings, directory_failure) || !u32(bytes(), 16, count, directory_failure)) {
            operation_failure = directory_failure;
            return false;
        }
        if (strings > 1000000) {
            operation_failure = diagnostics::Failure{"resource_limit",
                qcodex::localization::message(
                    "message.fastfile.iw_ff24_scriptstring_count_exceeds_the_original_limit")};
            return false;
        }
        std::uint64_t string_array, asset_array;
        if (!u64(bytes(), 8, string_array, directory_failure) || !u64(bytes(), 24, asset_array, directory_failure)) {
            operation_failure = directory_failure;
            return false;
        }
        if ((strings && !string_array) || (count && !asset_array)) {
            operation_failure = diagnostics::Failure{"invalid_fastfile",
                qcodex::localization::message("message.fastfile.nonempty_iw_ff24_directory_has_a_null_array")};
            return false;
        }
        const auto array_end = 32 + std::size_t(strings) * 8;
        if (!ensure(array_end, operation_failure)) {
            return false;
        }

        auto cursor = array_end;
        Directory result;
        result.scriptstring_array = string_array;
        result.scriptstrings.reserve(strings);
        result.scriptstring_slots.reserve(strings);
        for (std::size_t n = 0; n < strings; ++n) {
            if ((this->cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            std::uint64_t pointer;
            if (!u64(bytes(), 32 + n * 8, pointer, operation_failure)) {
                return false;
            }
            if (!pointer) {
                result.scriptstrings.emplace_back();
                result.scriptstring_slots.emplace_back();
                continue;
            }
            if (pointer != UINT64_MAX && pointer != UINT64_MAX - 1) {
                operation_failure = diagnostics::Failure{"semantic_unknown",
                    qcodex::localization::message("message.fastfile.iw_ff24_scriptstring_alias_is_unrecovered")};
                return false;
            }
            const auto start = cursor;
            for (;;) {
                const auto end = std::find(bytes().begin() + cursor, bytes().end(), 0);
                if (end != bytes().end()) {
                    cursor = std::size_t(end - bytes().begin()) + 1;
                    if (cursor - start - 1 > (std::size_t{1} << 20)) {
                        operation_failure = diagnostics::Failure{"invalid_fastfile",
                            qcodex::localization::message(
                                "message.fastfile.iw_ff24_scriptstring_exceeds_original_length_limit")};
                        return false;
                    }
                    ScriptStringSlot slot{pointer, start, cursor - start, ScriptStringSlot::State::decoded};
                    std::string text;
                    diagnostics::Failure decoding_failure;
                    if (decode_scriptstring(
                            ByteSpan(bytes()).subspan(start, slot.length - 1), text, decoding_failure)) {
                        result.scriptstrings.push_back(std::move(text));
                    } else {
                        if (decoding_failure.code != "semantic_unknown" &&
                            decoding_failure.code != "invalid_fastfile") {
                            operation_failure = std::move(decoding_failure);
                            return false;
                        }
                        slot.state = decoding_failure.code == "semantic_unknown"
                            ? ScriptStringSlot::State::unsupported_encoding
                            : ScriptStringSlot::State::unreadable;
                        result.scriptstrings.emplace_back();
                    }
                    result.scriptstring_slots.push_back(slot);
                    break;
                }
                const auto next = (std::min)(bytes().size() + 65536, native_zone_size);
                if (next <= bytes().size()) {
                    operation_failure = diagnostics::Failure{"invalid_fastfile",
                        qcodex::localization::message("message.fastfile.unterminated_iw_ff24_scriptstring")};
                    return false;
                }
                if (!ensure(next, operation_failure)) {
                    return false;
                }
            }
        }
        const auto end = cursor + std::size_t(count) * 16;
        if (!ensure(end, operation_failure)) {
            return false;
        }

        result.entries.reserve(count);
        for (std::size_t n = 0; n < count; ++n) {
            if ((this->cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto at = cursor + n * 16;
            std::uint32_t kind;
            std::uint64_t key;
            if (diagnostics::Failure entry_failure;
                !u32(bytes(), at, kind, entry_failure) || !u64(bytes(), at + 8, key, entry_failure)) {
                operation_failure = entry_failure;
                return false;
            }
            result.entries.push_back({kind, key, at});
        }
        result.body_offset = end;
        result.table_offset = cursor;
        result.table_virtual = (cursor - 32 + 7) & ~std::size_t{7};
        result.stream15_end = result.table_virtual + std::size_t(count) * 16;
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::ff24::native
