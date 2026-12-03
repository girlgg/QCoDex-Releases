#include <qcodex/localization/message.hpp>
// RGBE decoding adapted from image 0.25.10 (MIT), codecs/hdr/decoder.rs.
// See thirdparty/radiance/ORIGIN.txt and LICENSE-MIT for source and license.
#include <qcodex/image/radiance.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <bit>
#include <charconv>
#include <cctype>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>

namespace qcodex::image {
    namespace {
        diagnostics::Failure invalid(localization::Text reason) {
            return {"invalid_image", std::string("HDR: ") + reason};
        }
        std::string_view trim(std::string_view s) {
            while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) {
                s.remove_prefix(1);
            }
            while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) {
                s.remove_suffix(1);
            }
            return s;
        }
        struct Reader {
            std::span<const std::byte> bytes;
            std::size_t offset = 0;
            std::stop_token cancel;
            bool byte(std::uint8_t &operation_output, diagnostics::Failure &operation_failure) {
                if (offset >= bytes.size()) {
                    operation_failure = invalid(qcodex::localization::message("message.radiance.truncated_pixel_data"));
                    return false;
                }
                operation_output = std::move(std::to_integer<std::uint8_t>(bytes[offset++]));
                return true;
            }
            bool pixel(std::array<std::uint8_t, 4> &operation_output, diagnostics::Failure &operation_failure) {
                std::uint8_t r;
                if (!byte(r, operation_failure)) {
                    return false;
                }
                std::uint8_t g;
                if (!byte(g, operation_failure)) {
                    return false;
                }
                std::uint8_t b;
                if (!byte(b, operation_failure)) {
                    return false;
                }
                std::uint8_t e;
                if (!byte(e, operation_failure)) {
                    return false;
                }
                operation_output = std::move(std::array<std::uint8_t, 4>{r, g, b, e});
                return true;
            }
            bool line(std::string &operation_output, diagnostics::Failure &operation_failure) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (offset >= bytes.size()) {
                    operation_failure = invalid(qcodex::localization::message("message.radiance.truncated_header"));
                    return false;
                }
                const auto start = offset;
                while (offset < bytes.size() && bytes[offset] != std::byte{'\n'}) {
                    ++offset;
                }
                auto end = offset;
                if (offset < bytes.size()) {
                    ++offset;
                }
                if (end > start && bytes[end - 1] == std::byte{'\r'}) {
                    --end;
                }
                operation_output =
                    std::move(std::string{reinterpret_cast<const char *>(bytes.data() + start), end - start});
                return true;
            }
        };
        bool numeric_header(std::string_view value, unsigned count, diagnostics::Failure &operation_failure) {
            std::istringstream stream{std::string(value)};
            stream.imbue(std::locale::classic());
            std::string token;
            for (std::size_t n = 0; n < count; ++n) {
                if (!(stream >> token)) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.radiance.invalid_numeric_header"));
                    return false;
                }
                auto text = std::string_view(token);
                if (text.starts_with("+")) {
                    text.remove_prefix(1);
                }
                float number;
                const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
                if (error != std::errc{} || end != text.data() + text.size()) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.radiance.invalid_numeric_header"));
                    return false;
                }
            }
            if (stream >> token) {
                operation_failure =
                    invalid(qcodex::localization::message("message.radiance.extra_numeric_header_values"));
                return false;
            }
            return true;
        }
    } // namespace
    bool decode_radiance(std::span<const std::byte> bytes,
        RadianceImage &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        RadianceLimits limits) {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        Reader reader{bytes, 0, cancel};
        std::string signature;
        if (!reader.line(signature, operation_failure)) {
            return false;
        }
        if (!signature.starts_with("#?RADIANCE")) {
            operation_failure = invalid(qcodex::localization::message("message.radiance.invalid_radiance_signature"));
            return false;
        }
        for (;;) {
            std::string line;
            if (!reader.line(line, operation_failure)) {
                return false;
            }
            if (line.empty()) {
                break;
            }
            if (line.front() == '#') {
                continue;
            }
            const auto at = line.find('=');
            if (at == std::string::npos) {
                continue;
            }
            const auto key = trim(std::string_view(line).substr(0, at));
            const auto value = trim(std::string_view(line).substr(at + 1));
            if (key == "FORMAT" && value != "32-bit_rle_rgbe") {
                operation_failure = invalid(qcodex::localization::message("message.radiance.unsupported_rgbe_format"));
                return false;
            }
            if (key == "EXPOSURE" || key == "PIXASPECT") {
                if (!numeric_header(value, 1, operation_failure)) {
                    return false;
                }

            } else if (key == "COLORCORR") {
                if (!numeric_header(value, 3, operation_failure)) {
                    return false;
                }
            }
        }
        std::string read_1;
        if (!reader.line(read_1, operation_failure)) {
            return false;
        }
        std::istringstream dimensions{std::move(read_1)};
        dimensions.imbue(std::locale::classic());
        std::string y, x, h, w, extra;
        dimensions >> y >> h >> x >> w;
        if (y != "-Y" || x != "+X" || (dimensions >> extra)) {
            operation_failure =
                invalid(qcodex::localization::message("message.radiance.unsupported_orientation_or_dimensions"));
            return false;
        }
        const auto size =
            [](std::string_view s, std::uint32_t &lambda_output, diagnostics::Failure &lambda_failure) -> bool {
            if (s.starts_with("+")) {
                s.remove_prefix(1);
            }
            std::uint32_t v = 0;
            const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), v);
            if (error != std::errc{} || end != s.data() + s.size()) {
                lambda_failure = invalid(qcodex::localization::message("message.radiance.invalid_dimensions"));
                return false;
            }
            lambda_output = std::move(v);
            return true;
        };
        RadianceImage result;
        std::uint32_t read_2;
        if (!size(w, read_2, operation_failure)) {
            return false;
        }
        result.width = read_2;
        std::uint32_t read_3;
        if (!size(h, read_3, operation_failure)) {
            return false;
        }
        result.height = read_3;
        if (!result.width || !result.height || result.width > limits.max_width || result.height > limits.max_height ||
            std::uint64_t(result.width) * result.height > limits.max_pixels ||
            std::uint64_t(result.width) * result.height > SIZE_MAX / sizeof(std::array<float, 3>)) {
            operation_failure = invalid("Radiance dimensions exceed explicit decode limits");
            return false;
        }
        result.pixels.resize(std::size_t(result.width) * result.height);
        std::vector<std::array<std::uint8_t, 4>> row(result.width);
        for (std::uint32_t yrow = 0; yrow < result.height; ++yrow) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            std::array<std::uint8_t, 4> first;
            if (!reader.pixel(first, operation_failure)) {
                return false;
            }
            if (first[0] == 2 && first[1] == 2 && first[2] < 128) {
                for (unsigned component = 0; component < 4; ++component) {
                    std::size_t pos = 0;
                    while (pos < row.size()) {
                        std::uint8_t code;
                        if (!reader.byte(code, operation_failure)) {
                            return false;
                        }
                        const std::size_t count = code > 128 ? code - 128 : code;
                        if (count > row.size() - pos) {
                            operation_failure =
                                invalid(qcodex::localization::message("message.radiance.invalid_component_rle_length"));
                            return false;
                        }
                        if (code > 128) {
                            std::uint8_t value;
                            if (!reader.byte(value, operation_failure)) {
                                return false;
                            }
                            for (std::size_t n = 0; n < count; ++n) {
                                row[pos++][component] = value;
                            }
                        } else {
                            for (std::size_t n = 0; n < count; ++n) {
                                std::uint8_t read_4;
                                if (!reader.byte(read_4, operation_failure)) {
                                    return false;
                                }
                                row[pos++][component] = read_4;
                            }
                        }
                    }
                }
            } else {
                if (first[0] == 1 && first[1] == 1 && first[2] == 1) {
                    operation_failure =
                        invalid(qcodex::localization::message("message.radiance.first_pixel_is_a_legacy_rle_marker"));
                    return false;
                }
                row[0] = first;
                std::size_t pos = 1;
                std::uint64_t multiplier = 1;
                auto previous = first;
                while (pos < row.size()) {
                    std::array<std::uint8_t, 4> pixel;
                    if (!reader.pixel(pixel, operation_failure)) {
                        return false;
                    }
                    if (pixel[0] == 1 && pixel[1] == 1 && pixel[2] == 1) {
                        const auto count = std::uint64_t(pixel[3]) * multiplier;
                        if (count > row.size() - pos) {
                            operation_failure =
                                invalid(qcodex::localization::message("message.radiance.invalid_legacy_rle_length"));
                            return false;
                        }
                        std::fill_n(row.begin() + pos, static_cast<std::size_t>(count), previous);
                        pos += static_cast<std::size_t>(count);
                        multiplier = std::min(multiplier * 256, std::uint64_t(row.size()) + 1);
                    } else {
                        row[pos++] = pixel;
                        previous = pixel;
                        multiplier = 1;
                    }
                }
            }
            for (std::size_t column = 0; column < row.size(); ++column) {
                const auto &pixel = row[column];
                const auto e = pixel[3];
                const float scale =
                    std::bit_cast<float>(e > 1 ? std::uint32_t(e - 1) << 23 : std::uint32_t(e) << 22) * 0.00390625f;
                auto &out = result.pixels[std::size_t(yrow) * result.width + column];
                for (unsigned c = 0; c < 3; ++c) {
                    out[c] = pixel[c] * scale;
                }
            }
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::image
