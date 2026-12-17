#pragma once
#include <qcodex/pipeline/scene_geometry.hpp>
#include <cmath>
namespace qcodex::pipeline::geometry_math {
    using V = asset::Vec3;
    inline V sub(V a, V b) {
        return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    }
    inline V cross(V a, V b) {
        return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
    }
    inline float length(V v) {
        return std::sqrt((v[0] * v[0] + v[1] * v[1]) + v[2] * v[2]);
    }
    inline V unit(V v) {
        const auto n = length(v);
        return n > 0 ? V{v[0] / n, v[1] / n, v[2] / n} : V{};
    }
}
