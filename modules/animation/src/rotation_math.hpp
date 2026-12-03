#pragma once
#include <array>

namespace qcodex::animation::detail {
    /** @brief xyzw 四元数乘积；保留调用方 float / double 精度及原运算顺序。 */
    template<class T> std::array<T, 4> product(std::array<T, 4> a, std::array<T, 4> b) {
        const auto [x, y, z, w] = a;
        const auto [u, v, s, t] = b;
        return {w * u + x * t + y * s - z * v,
            w * v - x * s + y * t + z * u,
            w * s + x * v - y * u + z * t,
            w * t - x * u - y * v - z * s};
    }
    template<class T> std::array<T, 4> conjugate(std::array<T, 4> q) {
        return {-q[0], -q[1], -q[2], q[3]};
    }
    /** @brief 按 q × (v,0) × conjugate(q) 旋转；输入旋转须为单位四元数。 */
    template<class T> std::array<T, 3> rotated(std::array<T, 4> q, std::array<T, 3> v) {
        const auto r = product(product(q, {v[0], v[1], v[2], 0}), conjugate(q));
        return {r[0], r[1], r[2]};
    }
}
