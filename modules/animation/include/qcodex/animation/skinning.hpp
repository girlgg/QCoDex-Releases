#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/animation/animation.hpp>
#include <stop_token>

namespace qcodex::animation {
    /**
     * @brief 按来源算法或显式选择的蒙皮方式，不覆盖来源声明的变形限制。
     */
    enum class SkinningMethod {
        source,
        linear,
        dual_quaternion
    };
    /**
     * @brief 由绑定 / 当前姿态准备的蒙皮调色板，供几何变形复用。
     * @note 在来源空间计算 W × inverse(B)，使用有效单位姿态；内部 double 精度与 DQ 影响次序保持稳定。
     */
    class SkinningPalette final {
    public:
        SkinningPalette() = default;
        static bool open(std::span<const asset::BoneTransform> bind,
            std::span<const asset::BoneTransform> pose,
            SkinningPalette &operation_output,
            diagnostics::Failure &operation_failure);
        bool matrices(
            std::vector<std::array<float, 16>> &operation_output, diagnostics::Failure &operation_failure) const;
        /** @brief 按调色板原序输出 xyzw 刚体旋转，保留符号供有序半球判定使用。 */
        std::vector<asset::Vec4> rotations() const;
        /**
         * @brief 在来源空间变形位置，并可输出 weight-blend 的四元数框架。
         * @param[out] frames 非空时接收来源混合算法的 xyzw 框架；其他算法返回空数组。
         * @note source 尊重逐顶点系数与有序影响；所有输出只在完整成功时发布。
         */
        bool deform_positions(std::span<const asset::Vec3>,
            const asset::SkinWeights &,
            std::vector<asset::Vec3> &operation_output,
            diagnostics::Failure &operation_failure,
            SkinningMethod method = SkinningMethod::source,
            std::stop_token = {},
            std::vector<asset::Vec4> *frames = nullptr) const;

    private:
        struct Rigid {
            std::array<double, 3> translation;
            std::array<double, 4> rotation;
        };
        bool blended_dual(const std::array<std::uint16_t, 8> &,
            const std::array<float, 8> &,
            Rigid &operation_output,
            diagnostics::Failure &operation_failure) const;
        std::vector<Rigid> values;
        std::vector<std::array<double, 4>> dual;
    };
} // namespace qcodex::animation
