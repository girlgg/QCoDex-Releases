#include <qcodex/compression/zlib.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <array>
#include <limits>
#include <zlib.h>

namespace qcodex::compression {
    bool decode_zlib_bounded(std::span<const std::uint8_t> input,
        std::size_t limit,
        std::vector<std::uint8_t> &output,
        diagnostics::Failure &failure,
        std::stop_token cancel) {
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (input.empty() || input.size() > (std::numeric_limits<uInt>::max)()) {
            failure = {"invalid_stream", "Invalid zlib input size"};
            return false;
        }
        z_stream stream{};
        stream.next_in = const_cast<Bytef *>(input.data());
        stream.avail_in = static_cast<uInt>(input.size());
        if (inflateInit(&stream) != Z_OK) {
            failure = {"invalid_stream", "Cannot initialize zlib decoder"};
            return false;
        }
        struct EndStream {
            z_stream &stream;
            ~EndStream() {
                inflateEnd(&stream);
            }
        } end{stream};
        std::vector<std::uint8_t> decoded;
        std::array<std::uint8_t, 32768> buffer;
        for (;;) {
            stream.next_out = buffer.data();
            stream.avail_out = static_cast<uInt>(buffer.size());
            const auto status = inflate(&stream, Z_NO_FLUSH);
            const auto count = buffer.size() - stream.avail_out;
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (count > limit - decoded.size()) {
                failure = {"resource_limit", "Zlib output exceeds its permitted size"};
                return false;
            }
            if (status != Z_OK && (status != Z_STREAM_END || stream.avail_in != 0)) {
                failure = {"invalid_stream", "Truncated or invalid zlib stream or trailing bytes"};
                return false;
            }
            decoded.insert(decoded.end(), buffer.begin(), buffer.begin() + count);
            if (status == Z_STREAM_END) {
                output = std::move(decoded);
                return true;
            }
        }
    }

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
