#include <qcodex/localization/message.hpp>
#include <qcodex/asset_readers/iw_fastfile/delta.hpp>
#include "default_vcdiff_code_table.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#define XXH_INLINE_ALL
#include <xxhash.h>
#include <algorithm>
#include <array>
#include <format>
#include <optional>
#include <string_view>

namespace qcodex::asset_readers::iw_fastfile {
    namespace {
        using Bytes = std::vector<std::uint8_t>;
        using ByteSpan = std::span<const std::uint8_t>;

        diagnostics::Failure fail(std::string_view code, std::size_t offset, localization::Text text) {
            return {std::string(code),
                localization::message("message.delta.iw_delta_offset_0x", {text, std::format("{:x}", offset)})};
        }

        bool u32(
            ByteSpan bytes, std::size_t at, std::uint32_t &operation_output, diagnostics::Failure &operation_failure) {
            if (at > bytes.size() || bytes.size() - at < 4) {
                operation_failure =
                    fail("invalid_patch", at, localization::message("message.delta.truncated_checksum"));
                return false;
            }
            std::uint32_t value = 0;
            for (unsigned n = 0; n < 4; ++n) {
                value |= std::uint32_t(bytes[at + n]) << (8 * n);
            }
            operation_output = std::move(value);
            return true;
        }

        /**
         * @brief 借用补丁子流并保留原始偏移的有界读取器，varint 在累乘前检查地址空间溢出。
         */
        class Cursor {
        public:
            Cursor(ByteSpan bytes, std::size_t origin = 0, std::string_view code = "invalid_patch")
                : bytes(bytes), origin(origin), code(code) {}

            std::size_t offset() const {
                return this->origin + this->at;
            }

            bool complete() const {
                return this->at == this->bytes.size();
            }

            bool take(std::size_t size, ByteSpan &operation_output, diagnostics::Failure &operation_failure) {
                if (size > this->bytes.size() - this->at) {
                    operation_failure =
                        fail(this->code, offset(), localization::message("message.delta.truncated_input_stream"));
                    return false;
                }
                auto out = this->bytes.subspan(this->at, size);
                this->at += size;
                operation_output = std::move(out);
                return true;
            }

            bool byte(std::uint8_t &operation_output, diagnostics::Failure &operation_failure) {
                ByteSpan bytes;
                if (!take(1, bytes, operation_failure)) {
                    return false;
                }
                operation_output = std::move(bytes[0]);
                return true;
            }

            bool varint(
                std::stop_token cancel, std::size_t &operation_output, diagnostics::Failure &operation_failure) {
                std::size_t value = 0;
                for (;;) {
                    if ((cancel).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    std::uint8_t b;
                    if (!byte(b, operation_failure)) {
                        return false;
                    }
                    if (value > (SIZE_MAX - (b & 0x7f)) / 128) {
                        operation_failure = fail(this->code,
                            offset() - 1,
                            localization::message("message.delta.base_128_integer_exceeds_address_space"));
                        return false;
                    }
                    value = value * 128 + (b & 0x7f);
                    if (!(b & 0x80)) {
                        operation_output = std::move(value);
                        return true;
                    }
                }
            }

            bool finish(diagnostics::Failure &operation_failure) const {
                if (!complete()) {
                    operation_failure = fail(
                        this->code, offset(), localization::message("message.delta.input_stream_has_unconsumed_bytes"));
                    return false;
                }
                return true;
            }

        private:
            ByteSpan bytes;
            std::size_t origin = 0, at = 0;
            std::string_view code;
        };

        bool add(std::size_t a,
            std::size_t b,
            std::size_t offset,
            std::size_t &operation_output,
            diagnostics::Failure &operation_failure) {
            if (b > SIZE_MAX - a) {
                operation_failure = fail(
                    "invalid_patch", offset, localization::message("message.delta.window_address_length_overflows"));
                return false;
            }
            operation_output = std::move(a + b);
            return true;
        }

        template<class F>
        bool chunks(ByteSpan input, std::stop_token cancel, F f, diagnostics::Failure &operation_failure) {
            while (!input.empty()) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto n = (std::min)(input.size(), std::size_t{65536});
                f(input.first(n));
                input = input.subspan(n);
            }
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            return true;
        }

        bool copy(Bytes &into,
            std::size_t at,
            ByteSpan input,
            std::stop_token cancel,
            diagnostics::Failure &operation_failure) {
            return chunks(input, cancel, [&](ByteSpan block) {
                std::copy(block.begin(), block.end(), into.begin() + at);
                at += block.size();
            }, operation_failure);
        }

        bool xxh64(ByteSpan bytes,
            std::uint64_t seed,
            std::stop_token cancel,
            std::uint64_t &operation_output,
            diagnostics::Failure &operation_failure) {
            XXH64_state_t state{};
            XXH64_reset(&state, seed);
            if (!chunks(bytes, cancel, [&](ByteSpan block) {
                XXH64_update(&state, block.data(), block.size());
            }, operation_failure)) {
                return false;
            }
            operation_output = std::move(XXH64_digest(&state));
            return true;
        }
    } // namespace
    bool decode_delta(const DeltaSource &source,
        ByteSpan delta,
        std::size_t target_size,
        Bytes &operation_output,
        diagnostics::Failure &operation_failure,
        const std::stop_token &cancel) {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        if (!target_size) {
            operation_failure = fail("invalid_patch", 0, localization::message("message.delta.patch_target_is_empty"));
            return false;
        }
        Cursor stream(delta);
        ByteSpan signature;
        if (!stream.take(4, signature, operation_failure)) {
            return false;
        }
        if (signature[0] != 0xd6 || signature[1] != 0xc3 || signature[2] != 0xc4) {
            operation_failure =
                fail("invalid_patch", 0, localization::message("message.delta.delta_signature_differs"));
            return false;
        }
        std::uint8_t header;
        if (!stream.byte(header, operation_failure)) {
            return false;
        }
        if (header & 0xf3) {
            operation_failure =
                fail("invalid_patch", 4, localization::message("message.delta.unsupported_delta_header_flags"));
            return false;
        }
        Bytes target;
        target.reserve(target_size);
        while (target.size() < target_size) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            target.resize((std::min)(target.size() + 65536, target_size), 0);
        }
        std::size_t produced = 0;
        std::uint64_t seed = 0;
        while (produced < target_size) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto window_offset = stream.offset();
            std::uint8_t flags;
            if (!stream.byte(flags, operation_failure)) {
                return false;
            }
            const auto operation = flags & 3;
            std::size_t source_size = 0, source_start = 0;
            if (operation == 1) {
                std::size_t size;
                if (!stream.varint(cancel, size, operation_failure)) {
                    return false;
                }
                source_size = size;
                std::size_t start;
                if (!stream.varint(cancel, start, operation_failure)) {
                    return false;
                }
                source_start = start;
                auto request_start = source_start;
                if (flags & 4) {
                    std::size_t request;
                    if (!stream.varint(cancel, request, operation_failure)) {
                        return false;
                    }
                    request_start = request;
                }
                std::size_t end;
                if (!add(source_start, source_size, window_offset, end, operation_failure)) {
                    return false;
                }
                if (end > source.size || request_start > end) {
                    operation_failure = fail("invalid_patch",
                        window_offset,
                        localization::message("message.delta.source_window_exceeds_base_input"));
                    return false;
                }
            } else if (operation != 0) {
                operation_failure = fail("invalid_patch",
                    window_offset,
                    operation == 2 ? localization::message("message.delta.native_window_operation_2_is_rejected_0x95")
                                   : localization::message("message.delta.native_window_operation_3_is_rejected_0x94"));
                return false;
            }
            std::size_t encoded_size;
            if (!stream.varint(cancel, encoded_size, operation_failure)) {
                return false;
            }
            std::size_t payload_size;
            if (!add(encoded_size, flags & 8 ? 4 : 0, stream.offset(), payload_size, operation_failure)) {
                return false;
            }
            const auto payload_origin = stream.offset();
            ByteSpan payload;
            if (!stream.take(payload_size, payload, operation_failure)) {
                return false;
            }
            Cursor window(payload, payload_origin);
            std::size_t window_size;
            if (!window.varint(cancel, window_size, operation_failure)) {
                return false;
            }
            if (!window_size) {
                operation_failure = fail("invalid_patch",
                    payload_origin,
                    localization::message("message.delta.patch_window_makes_no_forward_progress"));
                return false;
            }
            std::size_t window_end;
            if (!add(produced, window_size, payload_origin, window_end, operation_failure)) {
                return false;
            }
            if (window_end > target_size) {
                operation_failure = fail("invalid_patch",
                    payload_origin,
                    localization::message("message.delta.window_exceeds_declared_patch_target"));
                return false;
            }
            std::uint8_t compression;
            if (!window.byte(compression, operation_failure)) {
                return false;
            }
            if (compression) {
                operation_failure = fail("invalid_patch",
                    window.offset() - 1,
                    localization::message("message.delta.window_compression_byte_is_nonzero_0x98"));
                return false;
            }
            std::size_t literal_size;
            if (!window.varint(cancel, literal_size, operation_failure)) {
                return false;
            }
            std::size_t instruction_size;
            if (!window.varint(cancel, instruction_size, operation_failure)) {
                return false;
            }
            std::size_t address_size;
            if (!window.varint(cancel, address_size, operation_failure)) {
                return false;
            }
            const auto literal_origin = window.offset();
            ByteSpan literal_bytes;
            if (!window.take(literal_size, literal_bytes, operation_failure)) {
                return false;
            }
            Cursor literals(literal_bytes, literal_origin);
            const auto instruction_origin = window.offset();
            ByteSpan instruction_bytes;
            if (!window.take(instruction_size, instruction_bytes, operation_failure)) {
                return false;
            }
            Cursor code(instruction_bytes, instruction_origin);
            const auto address_origin = window.offset();
            ByteSpan address_bytes;
            if (!window.take(address_size, address_bytes, operation_failure)) {
                return false;
            }
            Cursor addresses(address_bytes, address_origin);
            std::optional<std::uint32_t> checksum;
            if (flags & 8) {
                ByteSpan bytes;
                if (!window.take(4, bytes, operation_failure)) {
                    return false;
                }
                std::uint32_t value;
                if (!u32(bytes, 0, value, operation_failure)) {
                    return false;
                }
                checksum = value;
            }
            if (!window.finish(operation_failure)) {
                return false;
            }
            auto output = produced;
            std::array<std::size_t, 4> ring{};
            std::size_t ring_index = 0;
            std::array<std::size_t, 0x300> cache{};
            while (!code.complete()) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::uint8_t opcode;
                if (!code.byte(opcode, operation_failure)) {
                    return false;
                }
                for (const auto &instruction : default_vcdiff_code_table[opcode]) {
                    const auto function = instruction.type;
                    if (function == InstructionType::noop) {
                        continue;
                    }
                    std::size_t size = instruction.size;
                    if (!size) {
                        std::size_t decoded;
                        if (!code.varint(cancel, decoded, operation_failure)) {
                            return false;
                        }
                        size = decoded;
                    }
                    std::size_t output_end;
                    if (!add(output, size, code.offset(), output_end, operation_failure)) {
                        return false;
                    }
                    if (output_end > window_end) {
                        operation_failure = fail("invalid_patch",
                            code.offset(),
                            localization::message("message.delta.instruction_exceeds_target_window"));
                        return false;
                    }
                    if (function == InstructionType::add) {
                        ByteSpan bytes;
                        if (!literals.take(size, bytes, operation_failure)) {
                            return false;
                        }
                        if (!copy(target, output, bytes, cancel, operation_failure)) {
                            return false;
                        }
                    } else if (function == InstructionType::run) {
                        std::uint8_t value;
                        if (!literals.byte(value, operation_failure)) {
                            return false;
                        }
                        for (auto at = output; at < output_end;) {
                            if ((cancel).stop_requested()) {
                                operation_failure = diagnostics::cancellation_failure();
                                return false;
                            }
                            const auto n = (std::min)(output_end - at, std::size_t{65536});
                            std::fill_n(target.begin() + at, n, value);
                            at += n;
                        }
                    } else if (function == InstructionType::copy) {
                        const auto mode = instruction.mode;
                        std::size_t address = 0;
                        if (mode == 0) {
                            std::size_t value;
                            if (!addresses.varint(cancel, value, operation_failure)) {
                                return false;
                            }
                            address = value;
                        } else if (mode == 1) {
                            std::size_t back;
                            if (!addresses.varint(cancel, back, operation_failure)) {
                                return false;
                            }
                            std::size_t here;
                            if (!add(source_size, output - produced, addresses.offset(), here, operation_failure)) {
                                return false;
                            }
                            if (back > here) {
                                operation_failure = fail("invalid_patch",
                                    addresses.offset(),
                                    localization::message("message.delta.copy_back_reference_underflows"));
                                return false;
                            }
                            address = here - back;
                        } else if (mode <= 5) {
                            std::size_t value;
                            if (!addresses.varint(cancel, value, operation_failure)) {
                                return false;
                            }
                            std::size_t next;
                            if (!add(ring[mode - 2], value, addresses.offset(), next, operation_failure)) {
                                return false;
                            }
                            address = next;
                        } else if (mode <= 8) {
                            std::uint8_t value;
                            if (!addresses.byte(value, operation_failure)) {
                                return false;
                            }
                            address = cache[(mode - 6) * 0x100 + value];
                        } else {
                            operation_failure = fail("invalid_patch",
                                code.offset(),
                                localization::message("message.delta.frozen_copy_mode_is_invalid"));
                            return false;
                        }
                        ring[ring_index] = address;
                        ring_index = (ring_index + 1) & 3;
                        cache[address % 0x300] = address;
                        if (address < source_size) {
                            if (operation != 1 || size > source_size - address) {
                                operation_failure = fail("invalid_patch",
                                    addresses.offset(),
                                    localization::message("message.delta.copy_exceeds_declared_source_window"));
                                return false;
                            }
                            if (!source.read(source_start + address,
                                    std::span(target).subspan(output, size),
                                    operation_failure,
                                    cancel)) {
                                return false;
                            }
                        } else {
                            const auto relative = address - source_size;
                            if (relative >= output - produced && size) {
                                operation_failure = fail("invalid_patch",
                                    addresses.offset(),
                                    localization::message("message.delta.copy_refers_to_unproduced_target_bytes"));
                                return false;
                            }
                            std::size_t start;
                            if (!add(produced, relative, addresses.offset(), start, operation_failure)) {
                                return false;
                            }
                            if (start > window_end) {
                                operation_failure = fail("invalid_patch",
                                    addresses.offset(),
                                    localization::message("message.delta.copy_address_exceeds_target_window"));
                                return false;
                            }
                            for (std::size_t n = 0; n < size; ++n) {
                                if (!(n & 0xffff)) {
                                    if ((cancel).stop_requested()) {
                                        operation_failure = diagnostics::cancellation_failure();
                                        return false;
                                    }
                                }
                                target[output + n] = target[start + n];
                            }
                        }
                    } else {
                        operation_failure = fail("invalid_patch",
                            code.offset(),
                            localization::message("message.delta.frozen_instruction_function_is_invalid"));
                        return false;
                    }
                    output = output_end;
                }
            }
            if (output != window_end) {
                operation_failure = fail("invalid_patch",
                    code.offset(),
                    localization::message("message.delta.window_output_differs_from_declared_size"));
                return false;
            }
            if (!literals.finish(operation_failure)) {
                return false;
            }
            if (!code.finish(operation_failure)) {
                return false;
            }
            if (!addresses.finish(operation_failure)) {
                return false;
            }
            if (checksum) {
                std::uint64_t hash;
                if (!xxh64(ByteSpan(target).subspan(produced, window_size), seed, cancel, hash, operation_failure)) {
                    return false;
                }
                const auto actual = static_cast<std::uint32_t>(hash ^ (hash >> 32));
                if (actual != *checksum) {
                    operation_failure = fail("invalid_patch",
                        window_offset,
                        localization::message("message.delta.window_checksum_differs_0x9a",
                            {std::format("{:08x}", actual), std::format("{:08x}", *checksum)}));
                    return false;
                }
                seed = *checksum;
            }
            produced = window_end;
        }
        if (!stream.finish(operation_failure)) {
            return false;
        }
        if (cancel.stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }
        operation_output = std::move(target);
        return true;
    }
    bool decode_delta(ByteSpan source,
        ByteSpan delta,
        std::size_t target_size,
        Bytes &output,
        diagnostics::Failure &failure,
        const std::stop_token &cancel) {
        return decode_delta(
            DeltaSource{source.size(),
                [source](
                    std::size_t at, std::span<std::uint8_t> into, diagnostics::Failure &error, std::stop_token stop) {
            return chunks(source.subspan(at, into.size()), stop, [&](ByteSpan bytes) {
                std::copy(bytes.begin(), bytes.end(), into.begin());
                into = into.subspan(bytes.size());
            }, error);
        }},
            delta,
            target_size,
            output,
            failure,
            cancel);
    }

} // namespace qcodex::asset_readers::iw_fastfile
