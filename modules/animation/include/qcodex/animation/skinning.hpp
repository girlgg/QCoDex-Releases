#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/animation/animation.hpp>
#include <stop_token>

namespace qcodex::animation {
    /**
     * @brief 线性或双四元数蒙皮方式，不覆盖来源声明的变形限制。
     */
    enum class SkinningMethod {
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
        bool deform_positions(std::span<const asset::Vec3>,
            const asset::SkinWeights &,
            std::vector<asset::Vec3> &operation_output,
            diagnostics::Failure &operation_failure,
            SkinningMethod method = SkinningMethod::linear,
            std::stop_token = {}) const;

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
