#include <qcodex/compression/lz4.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <lz4.h>
#include <limits>
#include <string>

namespace qcodex::compression {
    namespace {
        bool validate_block(std::span<const std::uint8_t> input,
            std::size_t expected,
            diagnostics::Failure &failure,
            std::stop_token cancel) {
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            constexpr auto max_size = static_cast<std::size_t>((std::numeric_limits<int>::max)());
            if (input.empty() || input.size() > max_size || expected > max_size) {
                failure = {"invalid_stream", "LZ4 raw block input/output size is invalid or exceeds INT_MAX"};
                return false;
            }
            return true;
        }
        bool decode_block(std::span<const std::uint8_t> input,
            std::span<std::uint8_t> output,
            diagnostics::Failure &failure,
            std::stop_token cancel) {
            char empty_output;
            const int decoded = LZ4_decompress_safe(reinterpret_cast<const char *>(input.data()),
                output.empty() ? &empty_output : reinterpret_cast<char *>(output.data()),
                static_cast<int>(input.size()),
                static_cast<int>(output.size()));
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (decoded < 0) {
                failure = {"invalid_stream", "LZ4_decompress_safe failed: " + std::to_string(decoded)};
                return false;
            }
            if (static_cast<std::size_t>(decoded) != output.size()) {
                failure = {"invalid_stream", localization::message("message.lz4.lz4_decoded_length_differs")};
                return false;
            }
            return true;
        }
    } // namespace

    bool decode_lz4(std::span<const std::uint8_t> input,
        std::size_t expected,
        std::vector<std::uint8_t> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        if (!validate_block(input, expected, operation_failure, cancel)) {
            return false;
        }
        std::vector<std::uint8_t> output(expected);
        if (!decode_block(input, output, operation_failure, cancel)) {
            return false;
        }
        operation_output = std::move(output);
        return true;
    }

    bool decode_lz4(std::span<const std::uint8_t> input,
        std::span<std::uint8_t> output,
        diagnostics::Failure &failure,
        std::stop_token cancel) {
        return validate_block(input, output.size(), failure, cancel) && decode_block(input, output, failure, cancel);
    }
} // namespace qcodex::compression
