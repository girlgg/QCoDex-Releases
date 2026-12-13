#pragma once
#include "serialization/content.hpp"
#include <stop_token>

namespace qcodex::asset_readers::ff24::native {
    /** @brief 原生曲线点的三个已核验字段；x 与 factor 的物理单位未赋名。 */
    struct AnimationCurvePoint {
        float x = 0, y = 0, factor = 0;
    };
    /** @brief 保留完整原生头、原序曲线点与原始插值标志。 */
    struct AnimationCurve {
        Bytes header;
        std::vector<AnimationCurvePoint> points;
        std::uint8_t interpolation = 0;
    };
    /// @brief 借用已验证的曲线根与点数组，视图生命周期由当前 Memory 持有。
    struct AnimationCurveSource {
        ByteSpan header, points;
    };
    /// @brief 按冻结布局读取根与已绑定的原始点范围，仅成功时替换 output。
    bool read_animation_curve_source(
        const serialization::Memory &, std::size_t header, AnimationCurveSource &, diagnostics::Failure &);
    /// @brief 读取并核验曲线点数及有限值，保留原序及重复/下降横坐标，不解释 header+24 的业务含义。
    bool read_animation_curve(
        const serialization::Memory &, std::size_t header, AnimationCurve &, diagnostics::Failure &, std::stop_token);
}
