#pragma once
#include <qcodex/asset/image.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <stop_token>

namespace qcodex::materials {
    /** @brief 原始显示副本与明确声明的派生 NOG 局部通道；不修改原始图像。 */
    enum class TextureInspectionMode {
        rgba,
        red,
        green,
        blue,
        alpha,
        nog_normal_xy,
        nog_ao,
        nog_gloss
    };
    /** @brief 对已保留来源的离线查看请求；mip 缺省使用原始已选级别，不下载或重读来源。 */
    struct TextureInspectionRequest {
        std::optional<std::uint32_t> mip;
        TextureInspectionMode mode = TextureInspectionMode::rgba;
        /// @brief 仅由选中程序的明确 NOG 声明及实际实例参数提供；缺省时拒绝派生模式。
        std::optional<std::uint32_t> nog_coefficients;
        std::uint32_t layer = 0, slice = 0, max_edge = 1024;
    };
    /** @brief 有损 RGBA8 检查副本及实际 mip；值裁剪至显示范围，不用于导出或材质执行。 */
    struct TextureInspection {
        std::uint32_t width = 0, height = 0, mip = 0;
        std::vector<std::uint8_t> rgba;
        std::vector<std::uint32_t> available_mips;
    };
    /** @brief 解码已保留的原生 mip 平面并生成检查副本；失败或取消时不发布输出。
     * @note 不核验 lease，调用者须在准备前及发布前复核完整来源和请求代次。
     */
    bool inspect_texture(const asset::ImageData &,
        const TextureInspectionRequest &,
        TextureInspection &,
        diagnostics::Failure &,
        std::stop_token = {});
}
