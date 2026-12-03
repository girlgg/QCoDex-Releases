#pragma once

#include "content.hpp"

namespace qcodex::asset_readers::frostbite {
    /** @brief 原始参考姿态的包裹记录，按各 LOD 的原生顺序保存。 */
    struct ClothReference {
        std::vector<std::uint32_t> lod_vertices;
        std::vector<asset::SceneTransform> first_lod;
        std::size_t used_bones = 0;
        /// @brief 已由原始区域三角形和绑定矩阵准备刚性变换的 LOD 数。
        std::size_t rigid_region_lods = 0;
    };

    /** @brief 从原始模拟粒子和逆绑定矩阵准备包裹参考姿态。来源正文仅在调用期间借用。 */
    bool cloth_reference(View simulation, View wrapping, std::stop_token, ClothReference &, diagnostics::Failure &);
}
