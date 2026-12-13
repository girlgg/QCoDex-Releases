#pragma once

#include <qcodex/asset/image.hpp>
#include <qcodex/crypto/sha256.hpp>
#include <span>

namespace qcodex::asset_readers::iw_fastfile {
    /// @brief 由具体来源布局解释出的内联纹理字段，载荷长度单位为字节。
    struct InlineTextureFields {
        std::uint8_t format = 0, mip_count = 0;
        std::uint16_t width = 0, height = 0, depth = 0, layers = 0;
        std::uint32_t flags = 0, byte_count = 0;
    };

    /**
     * @brief 核验来源已解释的图像字段和像素后发布烘焙光照体纹理。
     * @param[in] format 由具体 FastFile 版本核实的原始格式号。
     * @param[in] dxgi_format 该版本格式表所对应的线性 DXGI 格式。
     * @param[out] output 仅在尺寸、格式、载荷和摘要均有效后更新。
     */
    inline bool read_baked_volume_image(const InlineTextureFields &header,
        std::span<const std::uint8_t> pixels,
        std::uint8_t format,
        std::uint32_t dxgi_format,
        asset::ImageData &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (header.format != format || header.flags != 0x21003 || header.mip_count != 1 || !header.width ||
            !header.height || !header.depth || header.layers != 1 || header.byte_count != pixels.size() ||
            pixels.size() != 4ull * header.width * header.height * header.depth) {
            failure = {"unsupported_layout", "Baked lighting image differs from the verified resident 3D layout"};
            return false;
        }
        asset::ImageData result;
        result.internal_format = format;
        result.dxgi_format = dxgi_format;
        result.width = header.width;
        result.height = header.height;
        result.depth = header.depth;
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
