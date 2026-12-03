#include <qcodex/compression/zlib.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <limits>
#include <zlib.h>

namespace qcodex::compression {
    bool decode_zlib(std::span<const std::uint8_t> input,
        std::size_t expected,
        std::vector<std::uint8_t> &output,
        diagnostics::Failure &failure,
        std::stop_token cancel) {
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        constexpr auto max_size = (std::numeric_limits<uLong>::max)();
        if (input.empty() || input.size() > max_size || expected > max_size) {
            failure = {"invalid_stream", "Zlib input or output size is outside the supported range"};
            return false;
        }
        std::vector<std::uint8_t> decoded(expected);
        auto input_length = static_cast<uLong>(input.size());
        auto decoded_length = static_cast<uLongf>(expected);
        std::uint8_t empty = 0;
        const auto status =
            uncompress2(expected ? decoded.data() : &empty, &decoded_length, input.data(), &input_length);
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (status != Z_OK || input_length != input.size() || decoded_length != expected) {
            failure = {"invalid_stream", "Zlib stream does not match its declared input and output lengths"};
            return false;
        }
        output = std::move(decoded);
        return true;
    }
}
