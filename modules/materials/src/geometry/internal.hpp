#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/materials/geometry.hpp>
#include <cmath>
#include <stdexcept>

namespace qcodex::materials::geometry {
    using V3 = asset::Vec3;
    struct Basis {
        V3 anchor, u, v, w;
    };
    struct Candidate {
        Basis basis;
        const asset::MeshData *mesh;
        std::vector<std::array<std::uint32_t, 3>> triangles;
    };
    inline V3 add(V3 a, V3 b) {
        for (std::size_t n = 0; n < 3; ++n) {
            a[n] += b[n];
        }
        return a;
    }
    inline V3 mul(V3 a, float scale) {
        for (auto &lane : a) {
            lane *= scale;
        }
        return a;
    }
    inline float dot(V3 a, V3 b) {
        float out = 0;
        for (std::size_t n = 0; n < 3; ++n) {
            out += a[n] * b[n];
        }
        return out;
    }
    inline std::optional<V3> unit(V3 a) {
        const auto length = std::sqrt(dot(a, a));
        if (!std::isfinite(length) || length <= 1e-6f) {
            return {};
        }
        return mul(a, 1.0f / length);
    }
    bool select_pairs(std::span<const Candidate>,
        std::size_t islands,
        std::size_t expected,
        float normal_sign,
        std::vector<Basis> &operation_output,
        diagnostics::Failure &operation_failure);
} // namespace qcodex::materials::geometry
