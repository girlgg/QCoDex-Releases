#pragma once

#include <qcodex/asset/image.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <bit>
#include <cstring>
#include <span>

namespace qcodex::asset_readers::iw_fastfile {
    /**
     * @brief 从共同的 40 B 内联图像头和已解析的像素读取烘焙光照体纹理。
     * @param[in] format 由具体 FastFile 版本核实的原始格式号。
     * @param[in] dxgi_format 该版本格式表所对应的线性 DXGI 格式。
     * @param[out] output 仅在尺寸、格式、载荷和摘要均有效后更新。
     */
    inline bool read_baked_volume_image(std::span<const std::uint8_t> header,
        std::span<const std::uint8_t> pixels,
        std::uint8_t format,
        std::uint32_t dxgi_format,
        asset::ImageData &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (header.size() != 40) {
            failure = {"unsupported_layout", "An inline baked volume requires its original 40-byte image header"};
            return false;
        }
        const auto read = [&]<class T>(std::size_t offset) {
            T value;
            std::memcpy(&value, header.data() + offset, sizeof(value));
            if constexpr (std::endian::native == std::endian::big) {
                value = std::byteswap(value);
            }
            return value;
        };
        const auto width = read.template operator()<std::uint16_t>(12);
        const auto height = read.template operator()<std::uint16_t>(14);
        const auto depth = read.template operator()<std::uint16_t>(16);
        const auto layers = read.template operator()<std::uint16_t>(18);
        if (header[0] != format || read.template operator()<std::uint32_t>(4) != 0x21003 || header[20] != 1 || !width ||
            !height || !depth || layers != 1 || read.template operator()<std::uint32_t>(8) != pixels.size() ||
            pixels.size() != 4ull * width * height * depth) {
            failure = {"unsupported_layout", "Baked lighting image differs from the verified resident 3D layout"};
            return false;
        }
        asset::ImageData result;
        result.internal_format = format;
        result.dxgi_format = dxgi_format;
        result.width = width;
        result.height = height;
        result.depth = depth;
        result.dimension = asset::ImageDimension::d3;
        result.mip_count = 1;
        result.selected_mip = 0;
        result.mip_selectable = false;
        if (!crypto::sha256(std::as_bytes(pixels), result.source_sha256, failure, stop)) {
            return false;
        }
        result.set_native_payload({pixels.begin(), pixels.end()});
        output = std::move(result);
        return true;
    }
} // namespace qcodex::asset_readers::iw_fastfile
