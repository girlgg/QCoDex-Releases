#include <qcodex/localization/message.hpp>
// Standard identifiers: https://learn.microsoft.com/windows/win32/api/dxgiformat/ne-dxgiformat-dxgi_format
// BC decompression uses the retained upstream bcdec implementation.
#include <qcodex/image/pixels.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <cstddef>
#include <cstring>
#include "opencv.hpp"
#include <opencv2/imgproc.hpp>
#define BCDEC_STATIC
#define BCDEC_BC4BC5_PRECISE
#define BCDEC_IMPLEMENTATION
#include <bcdec.h>

namespace qcodex::image {
    namespace {
        using ByteSpan = std::span<const std::uint8_t>;
        diagnostics::Failure invalid(localization::Text message) {
            return {"invalid_image", std::move(message)};
        }
        bool u32(
            ByteSpan bytes, std::size_t at, std::uint32_t &operation_output, diagnostics::Failure &operation_failure) {
            if (at > bytes.size() || 4 > bytes.size() - at) {
                operation_failure = invalid(qcodex::localization::message("message.pixels.pixel_word_exceeds_input"));
                return false;
            }
            operation_output = std::uint32_t(bytes[at]) | (std::uint32_t(bytes[at + 1]) << 8) |
                (std::uint32_t(bytes[at + 2]) << 16) | (std::uint32_t(bytes[at + 3]) << 24);
            return true;
        }
        std::uint8_t unorm(float v) {
            if (std::isnan(v)) {
                return 0;
            }
            return static_cast<std::uint8_t>(std::round(std::clamp(v, 0.f, 1.f) * 255.f));
        }
        std::uint8_t signed_unorm(float v) {
            return unorm(v * .5f + .5f);
        }
        std::uint8_t snorm8(std::uint8_t v) {
            return signed_unorm((std::max)(-1.f, static_cast<float>(std::bit_cast<std::int8_t>(v)) / 127.f));
        }
        std::uint8_t snorm16(std::uint16_t v) {
            return signed_unorm(std::clamp(static_cast<float>(std::bit_cast<std::int16_t>(v)) / 32767.f, -1.f, 1.f));
        }
        std::uint8_t uint_unorm(std::uint32_t v, std::uint32_t maximum) {
            return unorm(static_cast<float>(v) / static_cast<float>(maximum));
        }
        std::uint8_t sint_unorm(std::int32_t v, float maximum) {
            return signed_unorm(std::clamp(static_cast<float>(v) / maximum, -1.f, 1.f));
        }
        std::uint16_t short_at(ByteSpan b, std::size_t at) {
            return static_cast<std::uint16_t>(b[at] | (static_cast<std::uint16_t>(b[at + 1]) << 8));
        }
        bool float_at(ByteSpan b, std::size_t at, float &operation_output, diagnostics::Failure &operation_failure) {
            std::uint32_t read_1;
            if (!u32(b, at, read_1, operation_failure)) {
                return false;
            }
            operation_output = std::bit_cast<float>(read_1);
            return true;
        }
        float half(std::uint16_t v) {
            const float sign = (v & 0x8000) ? -1.f : 1.f;
            const auto e = (v >> 10) & 31, f = v & 1023;
            if (!e) {
                return sign * std::ldexp(static_cast<float>(f) / 1024.f, -14);
            }
            if (e == 31) {
                return f ? std::numeric_limits<float>::quiet_NaN() : sign * std::numeric_limits<float>::infinity();
            }
            return sign * std::ldexp(1.f + static_cast<float>(f) / 1024.f, static_cast<int>(e) - 15);
        }
        float unsigned_float(std::uint32_t v, std::uint32_t bits) {
            const auto e = v >> bits, m = v & ((1u << bits) - 1);
            if (!e) {
                return std::ldexp(static_cast<float>(m) / static_cast<float>(1u << bits), -14);
            }
            if (e == 31) {
                return m ? std::numeric_limits<float>::quiet_NaN() : std::numeric_limits<float>::infinity();
            }
            return std::ldexp(1.f + static_cast<float>(m) / static_cast<float>(1u << bits), static_cast<int>(e) - 15);
        }
        float shared_exponent(std::uint32_t v, std::uint32_t shift) {
            return std::ldexp(static_cast<float>((v >> shift) & 511), static_cast<int>((v >> 27) & 31) - 24);
        }
        std::uint8_t hdr(float v, bool tone_map) {
            if (!std::isfinite(v)) {
                v = 0;
            }
            if (!tone_map) {
                return unorm(v);
            }
            v = (std::max)(0.f, v);
            return unorm(v / (1.f + v));
        }
        std::size_t block_size(std::uint32_t f) {
            switch (f) {
            case 71:
            case 72:
            case 80:
            case 81:
                return 8;
            case 74:
            case 75:
            case 77:
            case 78:
            case 83:
            case 84:
            case 95:
            case 96:
            case 98:
            case 99:
                return 16;
            default:
                return 0;
            }
        }
        bool bpp(std::uint32_t f, std::size_t &operation_output, diagnostics::Failure &operation_failure) {
            switch (f) {
            case 2:
            case 4:
            case 3: {
                operation_output = 16;
                return true;
            }
            case 10:
            case 11:
            case 12:
            case 14:
            case 18:
            case 13:
            case 16:
            case 17:
            case 20: {
                operation_output = 8;
                return true;
            }
            case 24:
            case 25:
            case 26:
            case 28:
            case 29:
            case 30:
            case 32:
            case 38:
            case 43:
            case 31:
            case 34:
            case 35:
            case 36:
            case 37:
            case 40:
            case 41:
            case 42:
            case 67:
            case 87:
            case 91: {
                operation_output = 4;
                return true;
            }
            case 49:
            case 50:
            case 51:
            case 52:
            case 54:
            case 55:
            case 56:
            case 57:
            case 58:
            case 59:
            case 85:
            case 115: {
                operation_output = 2;
                return true;
            }
            case 61:
            case 62:
            case 63:
            case 64:
            case 65:
            case 66: {
                operation_output = 1;
                return true;
            }
            default: {
                operation_failure = diagnostics::Failure{"unsupported_image_format",
                    qcodex::localization::message("message.pixels.unsupported_cpu_image_format")};
                return false;
            }
            }
        }
        using Color = std::array<std::uint8_t, 4>;
        bool decode(ByteSpan in,
            std::uint32_t width,
            std::uint32_t height,
            std::uint32_t f,
            std::vector<std::uint8_t> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token cancel) {
            const auto block = block_size(f);
            const auto columns = (static_cast<std::size_t>(width) + 3) / 4;
            const auto rows = (static_cast<std::size_t>(height) + 3) / 4;
            const auto pixels = static_cast<std::size_t>(width) * height;
            if (pixels > SIZE_MAX / 4) {
                operation_failure =
                    invalid(localization::message("message.pixels.tight_image_extent_differs_from_pixel_data"));
                return false;
            }
            std::size_t expected = columns * rows * block;
            if (!block) {
                std::size_t stride;
                if (!bpp(f, stride, operation_failure)) {
                    return false;
                }
                expected = f == 66 ? ((std::size_t(width) + 7) / 8) * height : pixels * stride;
            }
            if (in.size() != expected) {
                operation_failure =
                    invalid(qcodex::localization::message("message.pixels.tight_image_extent_differs_from_pixel_data"));
                return false;
            }
            std::vector<std::uint8_t> out(pixels * 4);
            if (f == 28 || f == 29 || f == 87 || f == 91 || f == 61 || f == 62 || f == 49 || f == 50) {
                const auto components = f == 61 || f == 62 ? 1 : f == 49 || f == 50 ? 2 : 4;
                for (std::size_t offset = 0; offset < pixels;) {
                    if (cancel.stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto count = static_cast<int>((std::min)(std::size_t{65536}, pixels - offset));
                    try {
                        const cv::Mat source(1,
                            count,
                            CV_MAKETYPE(CV_8U, components),
                            const_cast<std::uint8_t *>(in.data() + offset * components));
                        cv::Mat destination(1, count, CV_8UC4, out.data() + offset * 4);
                        if (components == 1) {
                            cv::cvtColor(source, destination, cv::COLOR_GRAY2RGBA);
                        } else if (components == 2) {
                            destination.setTo(cv::Scalar(0, 0, 0, 255));
                            const int mapping[]{0, 0, 1, 1};
                            cv::mixChannels(&source, 1, &destination, 1, mapping, 2);
                        } else if (f == 87 || f == 91) {
                            cv::cvtColor(source, destination, cv::COLOR_BGRA2RGBA);
                        } else {
                            source.copyTo(destination);
                        }
                    } catch (const cv::Exception &error) {
                        return detail::opencv_failure(error, operation_failure);
                    }
                    offset += count;
                }
                if (cancel.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                operation_output = std::move(out);
                return true;
            }
            if (block) {
                for (std::size_t by = 0; by < rows; ++by) {
                    for (std::size_t bx = 0; bx < columns; ++bx) {
                        if ((cancel).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        const auto *data = in.data() + (by * columns + bx) * block;
                        std::array<std::uint8_t, 64> rgba;
                        rgba.fill(255);
                        switch (f) {
                        case 71:
                        case 72: {
                            bcdec_bc1(data, rgba.data(), 16);
                            break;
                        }
                        case 74:
                        case 75: {
                            bcdec_bc2(data, rgba.data(), 16);
                            break;
                        }
                        case 77:
                        case 78: {
                            bcdec_bc3(data, rgba.data(), 16);
                            break;
                        }
                        case 98:
                        case 99: {
                            bcdec_bc7(data, rgba.data(), 16);
                            break;
                        }
                        }
                        for (std::size_t y = 0; y < 4 && by * 4 + y < height; ++y) {
                            for (std::size_t x = 0; x < 4 && bx * 4 + x < width; ++x) {
                                std::copy_n(rgba.begin() + (y * 4 + x) * 4,
                                    4,
                                    out.begin() + ((by * 4 + y) * width + bx * 4 + x) * 4);
                            }
                        }
                    }
                }
            } else {
                for (std::size_t n = 0; n < pixels; ++n) {
                    if ((n & 4095) == 0) {
                        if ((cancel).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }
                    }
                    Color p{0, 0, 0, 255};
                    const auto mono = [&](std::uint8_t v) {
                        return Color{v, v, v, 255};
                    };
                    switch (f) {
                    case 31: {
                        for (std::size_t c = 0; c < 4; ++c) {
                            p[c] = snorm8(in[n * 4 + c]);
                        }
                        break;
                    }
                    case 63: {
                        p = mono(snorm8(in[n]));
                        break;
                    }
                    case 64: {
                        p = mono(sint_unorm(std::bit_cast<std::int8_t>(in[n]), 127.f));
                        break;
                    }
                    case 65: {
                        p = {255, 255, 255, in[n]};
                        break;
                    }
                    case 51: {
                        p = {snorm8(in[n * 2]), snorm8(in[n * 2 + 1]), 0, 255};
                        break;
                    }
                    case 52: {
                        p = {sint_unorm(std::bit_cast<std::int8_t>(in[n * 2]), 127.f),
                            sint_unorm(std::bit_cast<std::int8_t>(in[n * 2 + 1]), 127.f),
                            0,
                            255};
                        break;
                    }
                    case 55:
                    case 57:
                    case 56: {
                        p = mono(uint_unorm(short_at(in, n * 2), 65535));
                        break;
                    }
                    case 58: {
                        p = mono(snorm16(short_at(in, n * 2)));
                        break;
                    }
                    case 59: {
                        p = mono(sint_unorm(std::bit_cast<std::int16_t>(short_at(in, n * 2)), 32767.f));
                        break;
                    }
                    case 36:
                    case 35: {
                        p = {
                            uint_unorm(short_at(in, n * 4), 65535), uint_unorm(short_at(in, n * 4 + 2), 65535), 0, 255};
                        break;
                    }
                    case 37: {
                        p = {snorm16(short_at(in, n * 4)), snorm16(short_at(in, n * 4 + 2)), 0, 255};
                        break;
                    }
                    case 38: {
                        p = {sint_unorm(std::bit_cast<std::int16_t>(short_at(in, n * 4)), 32767.f),
                            sint_unorm(std::bit_cast<std::int16_t>(short_at(in, n * 4 + 2)), 32767.f),
                            0,
                            255};
                        break;
                    }
                    case 3: {
                        for (std::size_t c = 0; c < 4; ++c) {
                            std::uint32_t read_4;
                            if (!u32(in, n * 16 + c * 4, read_4, operation_failure)) {
                                return false;
                            }
                            p[c] = uint_unorm(read_4, UINT32_MAX);
                        }
                        break;
                    }
                    case 11:
                    case 12: {
                        for (std::size_t c = 0; c < 4; ++c) {
                            p[c] = uint_unorm(short_at(in, n * 8 + c * 2), 65535);
                        }
                        break;
                    }
                    case 13: {
                        for (std::size_t c = 0; c < 4; ++c) {
                            p[c] = snorm16(short_at(in, n * 8 + c * 2));
                        }
                        break;
                    }
                    case 17: {
                        std::uint32_t read_11;
                        if (!u32(in, n * 8, read_11, operation_failure)) {
                            return false;
                        }
                        std::uint32_t read_12;
                        if (!u32(in, n * 8 + 4, read_12, operation_failure)) {
                            return false;
                        }
                        p = {uint_unorm(read_11, UINT32_MAX), uint_unorm(read_12, UINT32_MAX), 0, 255};
                        break;
                    }
                    case 20: {
                        float read_14;
                        if (!float_at(in, n * 8, read_14, operation_failure)) {
                            return false;
                        }
                        p = mono(unorm(read_14));
                        p[3] = in[n * 8 + 4];
                        break;
                    }
                    case 24:
                    case 25: {
                        std::uint32_t v;
                        if (!u32(in, n * 4, v, operation_failure)) {
                            return false;
                        }
                        p = {uint_unorm(v & 1023, 1023),
                            uint_unorm((v >> 10) & 1023, 1023),
                            uint_unorm((v >> 20) & 1023, 1023),
                            uint_unorm(v >> 30, 3)};
                        break;
                    }
                    case 42: {
                        std::uint32_t read_18;
                        if (!u32(in, n * 4, read_18, operation_failure)) {
                            return false;
                        }
                        p = mono(uint_unorm(read_18, UINT32_MAX));
                        break;
                    }
                    case 43: {
                        std::uint32_t read_20;
                        if (!u32(in, n * 4, read_20, operation_failure)) {
                            return false;
                        }
                        p = mono(sint_unorm(std::bit_cast<std::int32_t>(read_20), 2147483647.f));
                        break;
                    }
                    case 66: {
                        p = mono(
                            ((in[(n / width) * ((std::size_t(width) + 7) / 8) + (n % width) / 8] >> ((n % width) % 8)) &
                                1) *
                            255);
                        break;
                    }
                    case 85: {
                        const auto v = short_at(in, n * 2);
                        p = {static_cast<std::uint8_t>(((v >> 11) & 31) * 255 / 31),
                            static_cast<std::uint8_t>(((v >> 5) & 63) * 255 / 63),
                            static_cast<std::uint8_t>((v & 31) * 255 / 31),
                            255};
                        break;
                    }
                    case 115: {
                        const auto v = short_at(in, n * 2);
                        p = {static_cast<std::uint8_t>(((v >> 8) & 15) * 17),
                            static_cast<std::uint8_t>(((v >> 4) & 15) * 17),
                            static_cast<std::uint8_t>((v & 15) * 17),
                            static_cast<std::uint8_t>(((v >> 12) & 15) * 17)};
                        break;
                    }
                    default: {
                        operation_failure = diagnostics::Failure{"unsupported_image_format",
                            qcodex::localization::message(
                                "message.pixels.cpu_preview_is_not_implemented_for_this_dxgi_format")};
                        return false;
                    }
                    }
                    std::copy(p.begin(), p.end(), out.begin() + n * 4);
                }
            }
            operation_output = std::move(out);
            return true;
        }
    } // namespace
    bool surface_layout(std::uint32_t width,
        std::uint32_t height,
        std::uint32_t format,
        SurfaceLayout &output,
        diagnostics::Failure &failure) {
        if (!width || !height) {
            failure = invalid("Empty image extent");
            return false;
        }
        SurfaceLayout layout;
        const auto block = block_size(format);
        layout.compressed = block != 0;
        layout.block_width = block ? 4 : format == 66 ? 8 : 1;
        layout.block_height = block ? 4 : 1;
        std::size_t unit = block;
        if (!block && !bpp(format, unit, failure)) {
            return false;
        }
        const auto columns = block ? (std::size_t(width) + 3) / 4 : std::size_t(width);
        layout.rows = block ? (std::size_t(height) + 3) / 4 : height;
        if (format == 66) {
            layout.row_bytes = (std::size_t(width) + 7) / 8;
        } else {
            if (columns > SIZE_MAX / unit) {
                failure = invalid("Image row extent overflow");
                return false;
            }
            layout.row_bytes = columns * unit;
        }
        if (layout.rows > SIZE_MAX / layout.row_bytes) {
            failure = invalid("Image slice extent overflow");
            return false;
        }
        layout.slice_bytes = layout.row_bytes * layout.rows;
        output = layout;
        return true;
    }
    bool encoded_size(std::uint32_t width,
        std::uint32_t height,
        std::uint32_t format,
        std::size_t &output,
        diagnostics::Failure &failure) {
        SurfaceLayout layout;
        if (!surface_layout(width, height, format, layout, failure)) {
            return false;
        }
        output = layout.slice_bytes;
        return true;
    }
    bool valid_mip_chain(std::uint32_t width,
        std::uint32_t height,
        std::uint32_t depth,
        std::uint32_t layers,
        std::uint32_t format,
        std::uint32_t mip_count,
        std::uint32_t start,
        bool volume,
        std::span<const MipView> mips,
        bool require_suffix) {
        if (!width || !height || !depth || !layers || !mip_count || mip_count > 32 || start >= mip_count ||
            mip_count > std::bit_width((std::max)({width, height, volume ? depth : 1u})) || mips.empty() ||
            (require_suffix ? mips.size() != mip_count - start : mips.size() > mip_count - start)) {
            return false;
        }
        for (std::size_t index = 0; index < mips.size(); ++index) {
            const auto &mip = mips[index];
            const auto level = start + static_cast<std::uint32_t>(index);
            const auto mip_width = (std::max)(width >> level, 1u);
            const auto mip_height = (std::max)(height >> level, 1u);
            const auto mip_depth = volume ? (std::max)(depth >> level, 1u) : depth;
            SurfaceLayout layout;
            diagnostics::Failure failure;
            if (mip.level != level || mip.width != mip_width || mip.height != mip_height || mip.depth != mip_depth ||
                mip.layers != layers || !surface_layout(mip_width, mip_height, format, layout, failure) ||
                layout.slice_bytes > SIZE_MAX / mip_depth || layout.slice_bytes * mip_depth > SIZE_MAX / layers ||
                mip.bytes.size() != layout.slice_bytes * mip_depth * layers) {
                return false;
            }
        }
        return true;
    }
    bool decode_surface(
        const SurfaceView &view, PixelBuffer &output, diagnostics::Failure &failure, std::stop_token cancel) {
        SurfaceLayout layout;
        if (!surface_layout(view.width, view.height, view.dxgi_format, layout, failure)) {
            return false;
        }
        const auto stride = view.row_bytes ? view.row_bytes : layout.row_bytes;
        if (stride < layout.row_bytes || (layout.rows - 1) > (SIZE_MAX - layout.row_bytes) / stride ||
            view.bytes.size() < (layout.rows - 1) * stride + layout.row_bytes) {
            failure = invalid("Surface stride or byte extent differs from layout");
            return false;
        }
        PixelBuffer result{view.width, view.height, view.dxgi_format, {}};
        result.bytes.resize(layout.slice_bytes);
        for (std::size_t row = 0; row < layout.rows; ++row) {
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            std::copy_n(
                view.bytes.begin() + row * stride, layout.row_bytes, result.bytes.begin() + row * layout.row_bytes);
        }
        if (!layout.compressed) {
            output = std::move(result);
            return true;
        }
        const auto format = view.dxgi_format;
        if (format != 80 && format != 81 && format != 83 && format != 84 && format != 95 && format != 96) {
            std::vector<std::uint8_t> pixels;
            if (!decode(result.bytes, view.width, view.height, format, pixels, failure, cancel)) {
                return false;
            }
            result.dxgi_format = format == 72 || format == 75 || format == 78 || format == 99 ? 29 : 28;
            result.bytes = std::move(pixels);
        } else {
            const bool floating = format == 95 || format == 96;
            const auto channels = format == 83 || format == 84 ? 2u : 1u;
            const auto output_bytes = floating ? 16u : channels;
            SurfaceLayout expanded;
            result.dxgi_format = floating ? 2u
                : channels == 2           ? (format == 84 ? 51u : 49u)
                                          : (format == 81 ? 63u : 61u);
            if (!surface_layout(view.width, view.height, result.dxgi_format, expanded, failure)) {
                return false;
            }
            std::vector<std::uint8_t> pixels(expanded.slice_bytes);
            const auto block = block_size(format);
            for (std::size_t y = 0; y < layout.rows; ++y) {
                for (std::size_t x = 0; x < layout.row_bytes / block; ++x) {
                    if (cancel.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto *source = result.bytes.data() + y * layout.row_bytes + x * block;
                    std::array<float, 48> rgb{};
                    std::array<std::uint8_t, 32> rg{};
                    if (floating) {
                        bcdec_bc6h_float(source, rgb.data(), 12, format == 96);
                    } else if (channels == 2) {
                        bcdec_bc5(source, rg.data(), 8, format == 84);
                    } else {
                        bcdec_bc4(source, rg.data(), 4, format == 81);
                    }
                    for (std::size_t by = 0; by < 4 && y * 4 + by < view.height; ++by) {
                        for (std::size_t bx = 0; bx < 4 && x * 4 + bx < view.width; ++bx) {
                            const auto target = ((y * 4 + by) * view.width + x * 4 + bx) * output_bytes;
                            const auto index = by * 4 + bx;
                            if (floating) {
                                const std::array<float, 4> rgba{
                                    rgb[index * 3], rgb[index * 3 + 1], rgb[index * 3 + 2], 1};
                                std::memcpy(pixels.data() + target, rgba.data(), 16);
                            } else {
                                std::copy_n(rg.begin() + index * channels, channels, pixels.begin() + target);
                            }
                        }
                    }
                }
            }
            result.bytes = std::move(pixels);
        }
        output = std::move(result);
        return true;
    }
    bool display_rgba8(std::span<const std::uint8_t> bytes,
        std::uint32_t width,
        std::uint32_t height,
        std::uint32_t format,
        std::vector<std::uint8_t> &operation_output,
        diagnostics::Failure &operation_failure,
        const DisplayOptions &options,
        std::stop_token cancel) {
        if (!std::isfinite(options.exposure) || options.exposure < 0) {
            operation_failure = invalid("Exposure must be finite and nonnegative");
            return false;
        }
        PixelBuffer pixels;
        if (!decode_surface({width, height, format, bytes}, pixels, operation_failure, cancel)) {
            return false;
        }
        const auto f = pixels.dxgi_format;
        const bool floating =
            f == 2 || f == 10 || f == 16 || f == 34 || f == 40 || f == 41 || f == 54 || f == 26 || f == 67;
        std::vector<std::uint8_t> rgba;
        if (floating) {
            if (std::size_t(width) * height > SIZE_MAX / 4) {
                operation_failure = invalid("RGBA extent overflow");
                return false;
            }
            rgba.resize(std::size_t(width) * height * 4);
            const auto input = std::span<const std::uint8_t>(pixels.bytes);
            const auto channels = f == 2 || f == 10 ? 4u : f == 16 || f == 34 ? 2u : f == 26 || f == 67 ? 3u : 1u;
            for (std::size_t n = 0; n < std::size_t(width) * height; ++n) {
                if ((n & 4095) == 0 && cancel.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                std::array<float, 4> value{0, 0, 0, 1};
                for (std::size_t c = 0; c < channels; ++c) {
                    if (f == 26 || f == 67) {
                        std::uint32_t word;
                        if (!u32(input, n * 4, word, operation_failure)) {
                            return false;
                        }
                        value[c] = f == 67
                            ? shared_exponent(word, static_cast<std::uint32_t>(c * 9))
                            : unsigned_float((word >> (c * 11)) & (c == 2 ? 1023 : 2047), c == 2 ? 5 : 6);
                    } else if (f == 10 || f == 34 || f == 54) {
                        value[c] = half(short_at(input, (n * channels + c) * 2));
                    } else if (!float_at(input, (n * channels + c) * 4, value[c], operation_failure)) {
                        return false;
                    }
                }
                if (channels == 1) {
                    value[1] = value[2] = value[0];
                }
                for (std::size_t c = 0; c < 4; ++c) {
                    rgba[n * 4 + c] = c == 3 ? unorm(value[c]) : hdr(value[c] * options.exposure, options.tone_map);
                }
            }
        } else {
            if (!decode(pixels.bytes, width, height, f, rgba, operation_failure, cancel)) {
                return false;
            }
            for (std::size_t n = 0; n < rgba.size(); ++n) {
                if ((n & 16383) == 0 && cancel.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (n % 4 != 3) {
                    rgba[n] = unorm(float(rgba[n]) / 255.f * options.exposure);
                }
            }
        }
        operation_output = std::move(rgba);
        return true;
    }
    void initialize_cpu_processing() {
        cv::setNumThreads(1);
    }
    bool extract_channel(std::span<const std::uint8_t> rgba,
        std::uint32_t channel,
        std::vector<std::uint8_t> &output,
        diagnostics::Failure &failure,
        std::stop_token cancel) {
        if (channel > 3 || rgba.size() % 4) {
            failure = {"invalid_image", "Invalid RGBA channel or byte extent"};
            return false;
        }
        std::vector<std::uint8_t> gray(rgba.size() / 4);
        // 有限分段避免 Mat 的 int 维度溢出，并在通道提取间检查取消。
        for (std::size_t offset = 0; offset < gray.size();) {
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto count = static_cast<int>((std::min)(std::size_t{65536}, gray.size() - offset));
            try {
                const cv::Mat input(1, count, CV_8UC4, const_cast<std::uint8_t *>(rgba.data() + offset * 4));
                cv::Mat destination(1, count, CV_8UC1, gray.data() + offset);
                cv::extractChannel(input, destination, static_cast<int>(channel));
            } catch (const cv::Exception &error) {
                return detail::opencv_failure(error, failure);
            }
            offset += count;
        }
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        output = std::move(gray);
        return true;
    }
} // namespace qcodex::image
