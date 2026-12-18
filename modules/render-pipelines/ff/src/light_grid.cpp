#include "light_grid.hpp"
#include <algorithm>
#include <bit>
#include <cmath>

namespace qcodex::pipeline::ff {
    namespace {
        constexpr std::uint32_t bins = 8192;
        // 前向量 xyz、深度比例、实际数量、区间起点。可选的紧凑槽到来源索引表紧随其后。
        constexpr std::uint32_t header = 6;
        constexpr std::size_t max_selected = 256;

        // 穿过眼位的前平面和四个侧面。原始影响盒常延伸至光源中心背后。
        bool visible(const render::Matrix &clip, const SceneGeometry::LightRegion &box) {
            for (unsigned plane = 0; plane < 5; ++plane) {
                const auto component = [&](unsigned col) {
                    return clip[col + 3] + (plane == 4 ? 0.0f : clip[col + plane / 2] * (plane % 2 ? 1.0f : -1.0f));
                };
                float support = component(12);
                for (unsigned axis = 0; axis < 3; ++axis) {
                    const float n = component(4 * axis);
                    support += n * box.center[axis] + std::abs(n) * box.half_extent[axis];
                }
                if (support <= 0) {
                    return false;
                }
            }
            return true;
        }

        /** @brief 只重排轻量索引，避免重传灯体和重建按来源绑定的阴影投影。 */
        void select_lights(const SceneGeometry &scene,
            const render::Matrix &clip,
            const std::array<float, 3> &eye,
            std::vector<std::uint32_t> &order,
            ViewObservations &observations) {
            observations.local_light_boxes = 0;
            observations.local_light_ids.clear();
            struct Candidate {
                float squared;
                std::uint32_t index;
            };
            std::vector<Candidate> candidates;
            for (std::uint32_t i = 0; i < scene.light_regions.size(); ++i) {
                const auto &box = scene.light_regions[i];
                if (!visible(clip, box)) {
                    continue;
                }
                ++observations.local_light_boxes;
                const auto &light = scene.map_spot_lights[i];
                const auto &rgb = light.radiance_cone_offset;
                if (!box.enabled || std::max({rgb[0], rgb[1], rgb[2]}) <= 0) {
                    continue;
                }
                float squared = 0;
                for (unsigned axis = 0; axis < 3; ++axis) {
                    const float delta = light.position_inverse_radius[axis] - eye[axis];
                    squared += delta * delta;
                }
                const auto &fade = light.falloff;
                if ((std::copysign(std::sqrt(squared), fade[3]) - fade[0]) * std::abs(fade[3]) >= 1) {
                    continue;
                }
                candidates.push_back({squared, i});
            }
            std::ranges::stable_sort(candidates, {}, &Candidate::squared);
            for (const auto &candidate : candidates) {
                if (order.size() == max_selected) {
                    break;
                }
                order.push_back(candidate.index);
                observations.local_light_ids.push_back(scene.light_regions[candidate.index].record_id);
            }
        }
        constexpr std::uint32_t tile = 16;

        /// @brief 场景点投影到 Vulkan 负高度视口。穿越近面时使用整个屏幕。
        struct Bounds {
            float left = 1, right = -1, top = 1, bottom = -1;
            float near_depth = INFINITY, far_depth = -INFINITY;
            void include(const render::SceneFrame &frame,
                const std::array<float, 3> &point,
                const std::array<float, 3> &forward) {
                const auto &m = frame.view_projection;
                const auto project = [&](unsigned row) {
                    return m[row] * point[0] + m[row + 4] * point[1] + m[row + 8] * point[2] + m[row + 12];
                };
                const auto w = project(3);
                if (w <= 1e-5f || project(2) >= w) {
                    left = top = -1;
                    right = bottom = 1;
                } else {
                    const float x = project(0) / w, y = -project(1) / w;
                    left = std::min(left, x);
                    right = std::max(right, x);
                    top = std::min(top, y);
                    bottom = std::max(bottom, y);
                }
                float depth = 0;
                for (unsigned i = 0; i < 3; ++i) {
                    depth += (point[i] - frame.camera_exposure[i]) * forward[i];
                }
                near_depth = std::min(near_depth, depth);
                far_depth = std::max(far_depth, depth);
            }
        };
    }

    std::size_t LightGrid::capacity(std::uint32_t width, std::uint32_t height, const SceneGeometry &scene) {
        const auto lights = scene.map_spot_lights.size();
        const auto slots = scene.light_regions.empty() ? 0 : std::min(lights, max_selected);
        if (!lights || lights > 65535) {
            return 0;
        }
        const auto stride = ((slots ? slots : lights) + 31) / 32;
        const auto size = header + bins + slots + stride * ((width + 15) / tile) * ((height + 15) / tile);
        return size <= (32u << 20) / sizeof(std::uint32_t) ? size : (slots ? header + slots : 0);
    }

    void LightGrid::update(const render::SceneFrame &frame,
        const SceneGeometry &scene,
        const render::Matrix &clip,
        ViewObservations &observations) {
        const auto &lights = scene.map_spot_lights;
        const std::array<float, 3> eye{frame.camera_exposure[0], frame.camera_exposure[1], frame.camera_exposure[2]};
        if (!words.empty() && previous_projection == frame.view_projection && previous_eye == eye &&
            previous_clip == clip) {
            return;
        }
        previous_projection = frame.view_projection;
        previous_eye = eye;
        previous_clip = clip;
        const auto width = frame.viewport[0], height = frame.viewport[1];
        const auto columns = (width + 15) / tile;
        std::vector<std::uint32_t> order;
        const bool compact = !scene.light_regions.empty();
        if (compact) {
            select_lights(scene, clip, eye, order, observations);
        }
        const auto count = compact ? order.size() : lights.size();
        const auto stride = (count + 31) / 32;
        words.assign(capacity(width, height, scene), 0);
        if (words.empty()) {
            return;
        }
        words[4] = static_cast<std::uint32_t>(count);
        words[5] = static_cast<std::uint32_t>(header + order.size());
        std::ranges::copy(order, words.begin() + header);
        if (words.size() < header + bins) {
            words[5] = 0;
            return;
        }
        const auto &m = frame.inverse_view_projection;
        std::array<float, 3> forward{};
        for (unsigned i = 0; i < 3; ++i) {
            forward[i] = m[12 + i] * m[11] - m[8 + i] * m[15];
        }
        const float length = std::hypot(forward[0], forward[1], forward[2]);
        const float scale = std::hypot(frame.model[0], frame.model[1], frame.model[2]);
        for (unsigned i = 0; i < 3; ++i) {
            forward[i] = length > 0 ? forward[i] / length : 0;
            words[i] = std::bit_cast<std::uint32_t>(forward[i]);
        }
        const float factor = scale > 0 ? 1.0f / (32 * scale) : 0;
        words[3] = std::bit_cast<std::uint32_t>(factor);
        auto *ranges = words.data() + words[5];
        std::fill_n(ranges, bins, 0xffff0000u);
        const auto bin = [factor](float z) {
            return static_cast<unsigned>(std::clamp(z * factor, 0.0f, float(bins - 1)));
        };
        const auto cell = [](float clip, unsigned size, float margin) {
            const float pixel = (clip * 0.5f + 0.5f) * size + margin;
            return static_cast<unsigned>(std::clamp(pixel, 0.0f, float(size - 1))) / tile;
        };
        for (unsigned index = 0; index < count; ++index) {
            const auto &light = lights[compact ? order[index] : index];
            const auto &center = light.position_inverse_radius;
            const float radius = 1.0f / center[3];
            Bounds bounds;
            for (unsigned corner = 0; corner < 8; ++corner) {
                std::array<float, 3> point{};
                for (unsigned axis = 0; axis < 3; ++axis) {
                    const float extent = radius + std::abs(light.segment_cone_bias[axis]);
                    point[axis] = center[axis] + ((corner >> axis) & 1 ? extent : -extent);
                }
                bounds.include(frame, point, forward);
            }
            if (bounds.far_depth < 0 || bounds.right < -1 || bounds.left > 1 || bounds.bottom < -1 || bounds.top > 1) {
                continue;
            }
            const auto first = bin(bounds.near_depth);
            const auto last = std::min(bins - 1, bin(bounds.far_depth) + 1);
            for (auto z = first ? first - 1 : 0; z <= last; ++z) {
                ranges[z] = std::min(ranges[z] >> 16, index) << 16 | index;
            }
            const auto right = cell(bounds.right, width, 1), bottom = cell(bounds.bottom, height, 1);
            const auto left = cell(bounds.left, width, -1);
            for (auto y = cell(bounds.top, height, -1); y <= bottom; ++y) {
                for (auto x = left; x <= right; ++x) {
                    ranges[bins + (y * columns + x) * stride + index / 32] |= 1u << (index % 32);
                }
            }
        }
    }
}
