#include <qcodex/render/image_upload.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <algorithm>
#include <bit>
#include <cstring>
namespace qcodex::render {
    namespace {
        std::optional<VkFormat> encoding(std::uint32_t dxgi_format, bool srgb, bool unsigned_sampled) {
            switch (dxgi_format) {
            case 2:
                return VK_FORMAT_R32G32B32A32_SFLOAT;
            case 10:
                return VK_FORMAT_R16G16B16A16_SFLOAT;
            case 54:
                return VK_FORMAT_R16_SFLOAT;
            case 61:
                return VK_FORMAT_R8_UNORM;
            case 65:
                return {};
            case 49:
                return VK_FORMAT_R8G8_UNORM;
            case 63:
                return VK_FORMAT_R8_SNORM;
            case 51:
                return VK_FORMAT_R8G8_SNORM;
            case 31:
                return VK_FORMAT_R8G8B8A8_SNORM;
            case 56:
                return VK_FORMAT_R16_UNORM;
            case 35:
                return VK_FORMAT_R16G16_UNORM;
            case 11:
                return VK_FORMAT_R16G16B16A16_UNORM;
            case 58:
                return VK_FORMAT_R16_SNORM;
            case 37:
                return VK_FORMAT_R16G16_SNORM;
            case 13:
                return VK_FORMAT_R16G16B16A16_SNORM;
            case 34:
                return VK_FORMAT_R16G16_SFLOAT;
            case 41:
                return VK_FORMAT_R32_SFLOAT;
            case 42:
                return unsigned_sampled ? std::optional{VK_FORMAT_R32_UINT} : std::nullopt;
            case 16:
                return VK_FORMAT_R32G32_SFLOAT;
            case 24:
                return VK_FORMAT_A2B10G10R10_UNORM_PACK32;
            case 26:
                return VK_FORMAT_B10G11R11_UFLOAT_PACK32;
            case 67:
                return VK_FORMAT_E5B9G9R9_UFLOAT_PACK32;
            case 85:
                return VK_FORMAT_R5G6B5_UNORM_PACK16;
            case 28:
            case 29:
                return srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
            case 71:
            case 72:
                return srgb ? VK_FORMAT_BC1_RGBA_SRGB_BLOCK : VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
            case 74:
            case 75:
                return srgb ? VK_FORMAT_BC2_SRGB_BLOCK : VK_FORMAT_BC2_UNORM_BLOCK;
            case 77:
            case 78:
                return srgb ? VK_FORMAT_BC3_SRGB_BLOCK : VK_FORMAT_BC3_UNORM_BLOCK;
            case 80:
                return VK_FORMAT_BC4_UNORM_BLOCK;
            case 81:
                return VK_FORMAT_BC4_SNORM_BLOCK;
            case 83:
                return VK_FORMAT_BC5_UNORM_BLOCK;
            case 84:
                return VK_FORMAT_BC5_SNORM_BLOCK;
            case 95:
                return VK_FORMAT_BC6H_UFLOAT_BLOCK;
            case 96:
                return VK_FORMAT_BC6H_SFLOAT_BLOCK;
            case 98:
            case 99:
                return srgb ? VK_FORMAT_BC7_SRGB_BLOCK : VK_FORMAT_BC7_UNORM_BLOCK;
            default:
                return {};
            }
        }
        diagnostics::Failure invalid(localization::Text message) {
            return {"invalid_image", std::move(message)};
        }
        bool multiply(
            std::size_t a, std::size_t b, std::size_t &operation_output, diagnostics::Failure &operation_failure) {
            if (a && b > SIZE_MAX / a) {
                operation_failure =
                    invalid(qcodex::localization::message("message.image-uploads.image_upload_extent_overflow"));
                return false;
            }
            operation_output = a * b;
            return true;
        }
        std::size_t blocks(std::uint32_t value, std::size_t block) {
            return (std::size_t(value) + block - 1) / block;
        }
        bool padded(std::uint32_t value,
            std::size_t block,
            std::uint32_t &operation_output,
            diagnostics::Failure &operation_failure) {
            const auto result = blocks(value, block) * block;
            if (result > UINT32_MAX) {
                operation_failure =
                    invalid(qcodex::localization::message("message.image-uploads.padded_image_extent_overflow"));
                return false;
            }
            operation_output = static_cast<std::uint32_t>(result);
            return true;
        }
    } // namespace
    bool prepare_image_upload(const ImageUploadRequest &data,
        PreparedImageUpload &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) {
        std::vector<image::MipView> mips;
        image::PixelBuffer decoded;
        const auto native = encoding(data.dxgi_format, data.srgb, data.unsigned_sampled);
        const auto first = data.mips.empty() ? data.selected_mip.value_or(0) : data.mips.front().level;
        if (first >= 32 || !data.width || !data.height || !data.depth || !data.array_layers) {
            operation_failure =
                invalid(qcodex::localization::message("message.image-uploads.image_upload_has_invalid_base_metadata"));
            return false;
        }
        const auto shrink = [](std::uint32_t value, std::uint32_t level) {
            return (std::max)(value >> level, 1u);
        };
        VkFormat format = data.srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
        std::uint32_t layout_format = data.dxgi_format;
        if (native && !data.decode_fallback) {
            format = *native;
            if (data.mips.empty()) {
                mips.push_back({first,
                    shrink(data.width, first),
                    shrink(data.height, first),
                    shrink(data.depth, first),
                    data.array_layers,
                    data.selected_bytes});
            } else {
                for (const auto &m : data.mips) {
                    mips.push_back({m.level, m.width, m.height, m.depth, m.layers, m.bytes});
                }
            }
        } else {
            if (data.dimension != ImageDimension::d2) {
                operation_failure = diagnostics::Failure{"unsupported_image_format",
                    qcodex::localization::message(
                        "message.image-uploads.cpu_upload_fallback_is_limited_to_the_original_two_dimensional_preview")};
                return false;
            }
            const auto width = shrink(data.width, first);
            const auto height = shrink(data.height, first);
            const auto bytes = data.mips.empty() ? std::span(data.selected_bytes) : std::span(data.mips.front().bytes);
            if (!image::decode_surface({width, height, data.dxgi_format, bytes}, decoded, operation_failure, cancel)) {
                return false;
            }
            switch (decoded.dxgi_format) {
            case 2:
                format = VK_FORMAT_R32G32B32A32_SFLOAT;
                break;
            case 61:
                format = VK_FORMAT_R8_UNORM;
                break;
            case 63:
                format = VK_FORMAT_R8_SNORM;
                break;
            case 49:
                format = VK_FORMAT_R8G8_UNORM;
                break;
            case 51:
                format = VK_FORMAT_R8G8_SNORM;
                break;
            case 65:
            case 115: {
                // Exact A8 / 4-bit channel expansion; no HDR quantization or display color transform.
                std::vector<std::uint8_t> rgba;
                if (!image::display_rgba8(
                        decoded.bytes, width, height, decoded.dxgi_format, rgba, operation_failure, {}, cancel)) {
                    return false;
                }
                decoded.bytes = std::move(rgba);
                decoded.dxgi_format = 28;
                format = VK_FORMAT_R8G8B8A8_UNORM;
                break;
            }
            case 28:
            case 29:
                format = data.srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
                break;
            default:
                operation_failure = {"unsupported_image_format", "CPU upload has no numeric-preserving Vulkan mapping"};
                return false;
            }
            layout_format = decoded.dxgi_format;
            mips.push_back({first, width, height, 1, 1, decoded.bytes});
        }
        if (!image::valid_mip_chain(data.width,
                data.height,
                data.depth,
                data.array_layers,
                layout_format,
                data.mip_count,
                first,
                data.dimension == ImageDimension::d3,
                mips,
                false)) {
            operation_failure = invalid("Image upload has an invalid standard mip chain");
            return false;
        }
        const auto &base = mips.front();
        image::SurfaceLayout base_layout;
        if (!image::surface_layout(base.width, base.height, layout_format, base_layout, operation_failure)) {
            return false;
        }
        if (!base.width || !base.height || !base.depth || !base.layers) {
            operation_failure =
                invalid(qcodex::localization::message("message.image-uploads.image_upload_has_an_empty_view"));
            return false;
        }
        PreparedImageUpload out;
        auto &desc = out.image.description;
        std::uint32_t read_2;
        if (!padded(base.width, base_layout.block_width, read_2, operation_failure)) {
            return false;
        }
        std::uint32_t read_3;
        if (!padded(base.height, base_layout.block_height, read_3, operation_failure)) {
            return false;
        }
        desc.size = {read_2, read_3};
        desc.depth = base.depth;
        desc.array_layers = base.layers;
        desc.format = format;
        desc.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        desc.mip_levels = static_cast<std::uint32_t>(mips.size());
        desc.type = data.dimension == ImageDimension::d3 ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
        desc.array_view = data.dimension == ImageDimension::d2_array;
        desc.cube = data.dimension == ImageDimension::cube;
        if (desc.mip_levels > std::bit_width((std::max)({desc.size.width, desc.size.height, desc.depth}))) {
            operation_failure = invalid(qcodex::localization::message(
                "message.image-uploads.image_upload_mip_count_exceeds_its_physical_view"));
            return false;
        }
        if ((data.dimension == ImageDimension::d2 && (base.depth != 1 || base.layers != 1)) ||
            (desc.array_view && base.depth != 1) || (desc.type == VK_IMAGE_TYPE_3D && base.layers != 1) ||
            (desc.cube && (base.depth != 1 || base.layers != 6 || base.width != base.height))) {
            operation_failure = invalid(qcodex::localization::message(
                "message.image-uploads.image_upload_topology_differs_from_its_dimension"));
            return false;
        }
        for (std::size_t i = 0; i < mips.size(); ++i) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            const auto &m = mips[i];
            image::SurfaceLayout source_layout, target_layout;
            if (!image::surface_layout(m.width, m.height, layout_format, source_layout, operation_failure) ||
                !image::surface_layout(shrink(desc.size.width, static_cast<std::uint32_t>(i)),
                    shrink(desc.size.height, static_cast<std::uint32_t>(i)),
                    layout_format,
                    target_layout,
                    operation_failure)) {
                return false;
            }
            std::size_t slices, upload_size;
            if (!multiply(m.depth, m.layers, slices, operation_failure) ||
                !multiply(target_layout.slice_bytes, slices, upload_size, operation_failure)) {
                return false;
            }
            if (data.pixel_owner && decoded.bytes.empty() && upload_size == m.bytes.size() &&
                source_layout.row_bytes == target_layout.row_bytes &&
                source_layout.slice_bytes == target_layout.slice_bytes) {
                out.image.uploads.push_back({static_cast<std::uint32_t>(i),
                    0,
                    m.layers,
                    {},
                    {data.pixel_owner, std::as_bytes(m.bytes).data()},
                    upload_size});
                continue;
            }
            std::vector<std::byte> bytes(upload_size);
            // 保留原始块字节；物理 mip 对齐带来的额外块保持零初始化。
            for (std::size_t slice = 0; slice < slices; ++slice) {
                for (std::size_t y = 0; y < source_layout.rows; ++y) {
                    std::memcpy(bytes.data() + slice * target_layout.slice_bytes + y * target_layout.row_bytes,
                        m.bytes.data() + slice * source_layout.slice_bytes + y * source_layout.row_bytes,
                        source_layout.row_bytes);
                }
            }
            out.image.uploads.push_back({static_cast<std::uint32_t>(i), 0, m.layers, std::move(bytes)});
        }
        out.logical_extent = {base.width, base.height};
        operation_output = std::move(out);
        return true;
    }

} // namespace qcodex::render
