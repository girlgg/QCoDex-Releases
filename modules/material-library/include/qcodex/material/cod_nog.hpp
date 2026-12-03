#pragma once
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>

namespace qcodex::material {
    /** @brief COD 已证 NOG 采样边界的局部值；不含 UV、切线基底、朝向、层合成或光照。 */
    struct CodNog {
        float gloss = 0;
        std::array<float, 2> normal_xy{};
        float ambient_occlusion = 0;
    };
    /** @brief 为图像检查解码线性 UNORM 采样和原生系数，保持 HLSL cod_decode_nog 的常量及运算顺序。
     * @note 输入须为有限采样；CPU 显示解码不承诺设备指令逐位等价，不重建未定义的法线 Z。
     */
    inline CodNog decode_cod_nog(const std::array<float, 4> &sampled, std::uint32_t coefficients) {
        constexpr float inverse = std::bit_cast<float>(0x3b808080u);
        const float scaled = sampled[0] * float(coefficients & 255u);
        const float biased = scaled + float((coefficients >> 8u) & 255u);
        const float strength = float((coefficients >> 16u) & 255u) * inverse;
        const float u = 2.0f * (0.5f + (sampled[1] - 0.5f) * strength) - 1.0f;
        const float v = 2.0f * (0.5f + (sampled[3] - 0.5f) * strength) - 1.0f;
        const float x = (u + v) * 0.5f;
        const float y = (u - v) * 0.5f;
        const float z = 1.0f - std::abs(x) - std::abs(y);
        const float inverse_length = 1.0f / std::sqrt(x * x + y * y + z * z);
        return {biased * inverse, {x * inverse_length, y * inverse_length}, sampled[2]};
    }
}
