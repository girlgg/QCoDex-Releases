#pragma once
#include <qcodex/image/pixels.hpp>
#include <qcodex/render/pass_renderer.hpp>
namespace qcodex::render {
    /** @brief 标准图像上传拓扑，与提供方原生格式及来源身份无关。 */
    enum class ImageDimension {
        d2,
        d3,
        d2_array,
        cube
    };
    /** @brief 借用本次调用期间有效的标准紧密 mip 数据；不读取文件，不核验业务来源。 */
    struct ImageUploadRequest {
        std::uint32_t width = 0, height = 0, depth = 1, array_layers = 1;
        std::uint32_t dxgi_format = 0, mip_count = 1;
        std::optional<std::uint32_t> selected_mip;
        ImageDimension dimension = ImageDimension::d2;
        bool srgb = false, decode_fallback = false;
        std::span<const image::MipView> mips;
        std::span<const std::uint8_t> selected_bytes;
        /// @brief 着色器按无符号纹素读取时保留整数视图。
        bool unsigned_sampled = false;
        /// @brief 可选的不可变字节所有者，须覆盖所给全部 mip 的像素范围，不必持有描述数组。
        std::shared_ptr<const void> pixel_owner;
    };
    /** @brief 独立上传资源与逻辑采样尺寸；GPU 物理尺寸可因块对齐而扩大。 */
    struct PreparedImageUpload {
        PassImage image;
        VkExtent2D logical_extent{};
    };
    /** @brief 保留标准格式的数值、sRGB 视图与原生 BC 字节；只对无直接映射的格式解码。 */
    bool prepare_image_upload(
        const ImageUploadRequest &, PreparedImageUpload &, diagnostics::Failure &, std::stop_token = {});
} // namespace qcodex::render
