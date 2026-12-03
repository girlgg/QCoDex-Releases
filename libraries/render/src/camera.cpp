#include <qcodex/render/camera.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>
namespace qcodex::render {
    Matrix multiply(const Matrix &a, const Matrix &b) {
        Matrix out{};
        for (int c = 0; c < 4; ++c) {
            for (int r = 0; r < 4; ++r) {
                for (int k = 0; k < 4; ++k) {
                    out[c * 4 + r] += a[k * 4 + r] * b[c * 4 + k];
                }
            }
        }
        return out;
    }
    std::array<float, 3> transform_point(const Matrix &m, const std::array<float, 3> &p) {
        std::array<float, 3> out;
        const auto w = m[3] * p[0] + m[7] * p[1] + m[11] * p[2] + m[15];
        for (int a = 0; a < 3; ++a) {
            out[a] = (m[a] * p[0] + m[4 + a] * p[1] + m[8 + a] * p[2] + m[12 + a]) / w;
        }
        return out;
    }
    std::optional<CameraClipping> camera_clipping(CameraLens lens,
        float display_units_per_meter,
        const std::array<float, 3> &eye,
        const std::array<float, 3> &center,
        float radius) {
        const auto near_plane = lens.near_meters * display_units_per_meter;
        if (!std::isfinite(lens.near_meters) || lens.near_meters <= 0 || !std::isfinite(display_units_per_meter) ||
            display_units_per_meter <= 0 || !std::isfinite(near_plane) || near_plane <= 0 || !std::isfinite(radius) ||
            radius < 0) {
            return {};
        }
        double squared = 0;
        for (std::size_t axis = 0; axis < 3; ++axis) {
            const auto delta = double(eye[axis]) - center[axis];
            if (!std::isfinite(delta)) {
                return {};
            }
            squared += delta * delta;
        }
        const auto far_plane =
            float(std::max(double(near_plane) * 2, (std::sqrt(squared) + radius) * 1.05 + near_plane));
        if (!std::isfinite(far_plane) || far_plane <= near_plane) {
            return {};
        }
        return CameraClipping{near_plane, far_plane};
    }
    Matrix preview_projection(float aspect, CameraClipping clipping, float vertical_fov_degrees) {
        Matrix out{};
        const auto [near_plane, far_plane] = clipping;
        if (!std::isfinite(aspect) || aspect <= 0 || !std::isfinite(near_plane) || near_plane <= 0 ||
            !std::isfinite(far_plane) || far_plane <= near_plane || !std::isfinite(vertical_fov_degrees) ||
            vertical_fov_degrees <= 0.f || vertical_fov_degrees >= 180.f) {
            return out;
        }
        const auto f = 1 / std::tan((vertical_fov_degrees / 360.f) * std::numbers::pi_v<float>);
        out[0] = f / aspect;
        out[5] = f;
        out[10] = near_plane / (far_plane - near_plane);
        out[11] = -1;
        out[14] = near_plane * (far_plane / (far_plane - near_plane));
        return out;
    }
    float camera_frame_distance(float aspect, float radius, float near_plane, float vertical_fov_degrees) {
        const auto half = std::atan(
            std::tan((vertical_fov_degrees / 360.f) * std::numbers::pi_v<float>) * std::clamp(aspect, .01f, 1.f));
        return std::max(1.15f * radius / std::sin(half), near_plane + 1.15f * radius);
    }
    Matrix look_at(
        const std::array<float, 3> &eye, const std::array<float, 3> &center, const std::array<float, 3> &up) {
        const auto normalize = [](std::array<float, 3> v) {
            const auto length = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
            for (auto &x : v) {
                x /= length;
            }
            return v;
        };
        const auto cross = [](auto a, auto b) {
            return std::array{a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
        };
        const auto dot = [](auto a, auto b) {
            return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
        };
        const auto back = normalize(std::array{eye[0] - center[0], eye[1] - center[1], eye[2] - center[2]}),
                   right = normalize(cross(up, back)), vertical = cross(back, right);
        return {right[0],
            vertical[0],
            back[0],
            0,
            right[1],
            vertical[1],
            back[1],
            0,
            right[2],
            vertical[2],
            back[2],
            0,
            -dot(right, eye),
            -dot(vertical, eye),
            -dot(back, eye),
            1};
    }
    std::optional<Matrix> inverse(const Matrix &input) {
        double rows[4][8]{};
        for (int r = 0; r < 4; ++r) {
            for (int c = 0; c < 4; ++c) {
                rows[r][c] = input[c * 4 + r];
                rows[r][c + 4] = r == c;
            }
        }
        for (int c = 0; c < 4; ++c) {
            int pivot = c;
            for (int r = c + 1; r < 4; ++r) {
                if (std::abs(rows[r][c]) > std::abs(rows[pivot][c])) {
                    pivot = r;
                }
            }
            if (!std::isfinite(rows[pivot][c]) || std::abs(rows[pivot][c]) < 1e-30) {
                return {};
            }
            if (pivot != c) {
                for (int n = 0; n < 8; ++n) {
                    std::swap(rows[pivot][n], rows[c][n]);
                }
            }
            const auto scale = rows[c][c];
            for (auto &value : rows[c]) {
                value /= scale;
            }
            for (int r = 0; r < 4; ++r) {
                if (r != c) {
                    const auto factor = rows[r][c];
                    for (int n = 0; n < 8; ++n) {
                        rows[r][n] -= factor * rows[c][n];
                    }
                }
            }
        }
        Matrix out;
        for (int r = 0; r < 4; ++r) {
            for (int c = 0; c < 4; ++c) {
                out[c * 4 + r] = float(rows[r][c + 4]);
                if (!std::isfinite(out[c * 4 + r])) {
                    return {};
                }
            }
        }
        return out;
    }
}
