#pragma once
#include "serialization/content.hpp"
#include <stop_token>

namespace qcodex::asset_readers::ff24::native {
    /** @brief 原生 kind106 的 12B 行；x 与 factor 的物理单位未赋名。 */
    struct AnimationCurvePoint {
        float x = 0, y = 0, factor = 0;
    };
    /** @brief 保留完整 32B 头及原序曲线点；byte20 原始插值标志独立保留。 */
    struct AnimationCurve {
        Bytes header;
        std::vector<AnimationCurvePoint> points;
        std::uint8_t interpolation = 0;
    };
    /// @brief 读取并核验曲线点数及有限值，保留原序及重复/下降横坐标，不解释 header+24 的业务含义。
    bool read_animation_curve(
        const serialization::Memory &, std::size_t header, AnimationCurve &, diagnostics::Failure &, std::stop_token);
}
