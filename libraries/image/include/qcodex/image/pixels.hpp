#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stop_token>
#include <vector>
namespace qcodex::image {
    /** @brief 紧密标准 DXGI 二维平面的字节布局；BC 行以块计，slice_bytes 为整个平面。 */
    struct SurfaceLayout {
        std::size_t row_bytes = 0, rows = 0, slice_bytes = 0;
        bool compressed = false;
        /// @brief 编码块的像素尺寸；R1 为 8×1，其余非 BC 为 1×1。
        std::uint32_t block_width = 1, block_height = 1;
    };
    /** @brief 计算非零尺寸的标准格式布局，拒绝未知格式和 size_t 溢出；不表示 GPU 或 CPU 解码支持。 */
    bool surface_layout(
        std::uint32_t width, std::uint32_t height, std::uint32_t dxgi_format, SurfaceLayout &, diagnostics::Failure &);
    /** @brief 计算一个紧密二维平面的编码字节数。 */
    bool encoded_size(
        std::uint32_t width, std::uint32_t height, std::uint32_t dxgi_format, std::size_t &, diagnostics::Failure &);
    /** @brief 借用一个原生 mip；bytes 按层、深度切片、块行排列，借用寿命覆盖校验调用。 */
    struct MipView {
        std::uint32_t level, width, height, depth, layers;
        std::span<const std::uint8_t> bytes;
    };
    /** @brief 核验标准 mip 后缀的尺寸、级数和完整字节范围；volume 控制深度是否逐级缩小。 */
    bool valid_mip_chain(std::uint32_t width,
        std::uint32_t height,
        std::uint32_t depth,
        std::uint32_t layers,
        std::uint32_t format,
        std::uint32_t mip_count,
        std::uint32_t start,
        bool volume,
        std::span<const MipView> mips,
        bool require_suffix);
    /** @brief 借用单个已选二维平面；row_bytes 为零表示紧密排列，bytes 至少覆盖最后一行的有效字节，行尾填充不参与输出，数据必须在调用期间有效。 */
    struct SurfaceView {
        std::uint32_t width = 0, height = 0, dxgi_format = 0;
        std::span<const std::uint8_t> bytes;
        std::size_t row_bytes = 0;
    };
    /** @brief 拥有紧密像素缓冲；dxgi_format 保留数值类型与 sRGB 标记，不隐式应用颜色变换；无 sRGB 标记不代表已知传递函数。 */
    struct PixelBuffer {
        std::uint32_t width = 0, height = 0, dxgi_format = 0;
        std::vector<std::uint8_t> bytes;
    };
    /** @brief 解包标准像素平面；非 BC 保留原始位深与布局，BC 输出明确的非压缩格式。BC1/2/3/7 输出 RGBA8（保留 sRGB 标记），BC4/5 输出 R/RG8（保留符号），BC6H 输出 RGBA32F、Alpha=1。
     * @note 按行/块检查取消，成功后输出有效，非 BC 不重解释整数或浮点原值。 */
    bool decode_surface(const SurfaceView &, PixelBuffer &, diagnostics::Failure &, std::stop_token = {});
    /** @brief 显式 RGBA8 显示转换请求；调用者将输入 RGB 作为颜色时才请求色调映射；曝光在浮点量化前执行，均不处理 Alpha。 */
    struct DisplayOptions {
        bool tone_map = false;
        float exposure = 1;
    };
    /** @brief 将紧密标准平面转换成有损 RGBA8 显示值；不保留高位深/有符号原值，不执行隐式 gamma 转换；整数按类型全范围映射，浮点 RGB 乘曝光后裁剪或 Reinhard 映射至 [0,1]，Alpha 仅裁剪量化。
     * @note 有符号整数显示映射 [-max,max] 至 [0,255]；浮点非有限 RGB 归零，数据查看应禁用色调映射。成功后输出有效。 */
    bool display_rgba8(std::span<const std::uint8_t>,
        std::uint32_t width,
        std::uint32_t height,
        std::uint32_t dxgi_format,
        std::vector<std::uint8_t> &,
        diagnostics::Failure &,
        const DisplayOptions & = {},
        std::stop_token = {});
    /** @brief 在启动装配、任何 CPU 图像工作开始前调用一次；OpenCV 使用单线程，由 Jobs 限制请求并发。 */
    void initialize_cpu_processing();
    /** @brief 通用 RGBA8 缩小策略；triangle 为既有调用标识，当前采用 OpenCV 面积平均抗混叠，非原三角核。 */
    enum class ResizeFilter {
        nearest,
        triangle
    };
    /** @brief 原位缩小 RGBA8 至指定最大边长；零保持尺寸，成功后更新缓冲与像素尺寸；OpenCV 整体调用前后检查取消，调用中不即时中断。 */
    bool resize_rgba8(std::vector<std::uint8_t> &,
        std::uint32_t &width,
        std::uint32_t &height,
        std::uint32_t max_edge,
        ResizeFilter,
        diagnostics::Failure &,
        std::stop_token = {});
    /** @brief 返回满足最大边长的首个 mip；未给边长返回零，不读取业务选项。 */
    std::uint32_t mip_for_edge(
        std::uint32_t width, std::uint32_t height, std::uint32_t mip_count, std::optional<std::uint32_t> max_edge);
    /** @brief 从紧密 RGBA8 显式提取 0..3 通道为 Gray8；不改变通道数值。 */
    bool extract_channel(std::span<const std::uint8_t>,
        std::uint32_t channel,
        std::vector<std::uint8_t> &,
        diagnostics::Failure &,
        std::stop_token = {});
}
