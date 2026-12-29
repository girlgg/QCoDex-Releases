#include "particles.hpp"
#include <qcodex/render/camera.hpp>
#include <algorithm>
#include <cmath>
#include <tuple>

namespace qcodex::pipeline::ff {
    namespace {
        using render::Point3;

        Point3 delta(const Point3 &a, const Point3 &b) {
            return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
        }
        float dot(const Point3 &a, const Point3 &b) {
            return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
        }

        /// @brief 将三角形变换到投影体局部空间，按盒轴、三角形法线及边叉积检查分离轴。
        bool intersects(const std::array<Point3, 3> &points, const Point3 &half) {
            const auto separated = [&](const Point3 &axis) {
                const float radius = dot(half, {std::abs(axis[0]), std::abs(axis[1]), std::abs(axis[2])});
                const auto [lo, hi] = std::minmax({dot(points[0], axis), dot(points[1], axis), dot(points[2], axis)});
                return lo > radius || hi < -radius;
            };
            constexpr std::array<Point3, 3> axes{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
            for (const auto &axis : axes) {
                if (separated(axis)) {
                    return false;
                }
            }
            const auto normal = particle_cross(delta(points[1], points[0]), delta(points[2], points[0]));
            if (dot(normal, normal) == 0 || separated(normal)) {
                return false;
            }
            for (unsigned i = 0; i < 3; ++i) {
                const auto edge = delta(points[(i + 1) % 3], points[i]);
                for (const auto &axis : axes) {
                    if (separated(particle_cross(edge, axis))) {
                        return false;
                    }
                }
            }
            return true;
        }

        /// @brief 出生时按手选档或首个可用档查询静态几何，不依赖视锥和屏幕深度。
        bool receives(const ImpactSample &mark,
            const SceneEffects &scene,
            std::span<const PreparedMeshGeometry> meshes,
            const render::VisibilityView &view,
            bool preview) {
            if (preview) {
                return std::abs(dot(mark.position, mark.axes[0])) < mark.size[0];
            }
            Point3 radius{};
            for (unsigned i = 0; i < 3; ++i) {
                for (unsigned j = 0; j < 3; ++j) {
                    radius[i] += std::abs(mark.axes[j][i]) * mark.size[j];
                }
            }
            for (const auto &mesh : meshes) {
                if (!world_mark_receiver(scene, mesh) || !mesh.placements ||
                    mesh.lod_level != mesh.placements->reference_level(view)) {
                    continue;
                }
                const auto bounds = mesh.placements->placement_bounds();
                for (std::size_t instance = 0; instance < bounds.size(); ++instance) {
                    const auto &placement = mesh.placements->values()[instance];
                    if (placement.blocks_marks()) {
                        continue;
                    }
                    const auto &box = bounds[instance];
                    bool outside = false;
                    for (unsigned i = 0; i < 3; ++i) {
                        outside |=
                            mark.position[i] + radius[i] < box.min[i] || mark.position[i] - radius[i] > box.max[i];
                    }
                    if (outside) {
                        continue;
                    }
                    const auto &matrix = placement.transform;
                    for (std::size_t k = 0; k + 2 < mesh.indices.size(); k += 3) {
                        std::array<Point3, 3> triangle;
                        for (unsigned i = 0; i < 3; ++i) {
                            const auto point =
                                render::transform_point(matrix, mesh.vertices[mesh.indices[k + i]].position);
                            const auto diff = delta(point, mark.position);
                            for (unsigned j = 0; j < 3; ++j) {
                                triangle[i][j] = dot(diff, mark.axes[j]);
                            }
                        }
                        if (intersects(triangle, mark.size)) {
                            return true;
                        }
                    }
                }
            }
            return false;
        }

        int channel(float value) {
            return int(std::round(std::clamp(value, 0.f, 1.f) * 255.f));
        }
        /// @brief 按管理器时钟求值，淡入零透明度仍占槽。用有符号整数保持下降通道的截断方向。
        bool evaluate(const BirthImpact &entry, std::int64_t now, ImpactSample &sample) {
            sample = entry.initial;
            const auto &timing = entry.timing;
            auto age = now - entry.created;
            const auto fade_in = 125LL * timing.fade_in;
            const auto transition = 125LL * timing.transition;
            const auto fade_out = 125LL * timing.fade_out;
            if (age < fade_in) {
                sample.color[3] = float(channel(sample.color[3]) * age / fade_in) / 255.f;
                return true;
            }
            age -= fade_in + 125LL * timing.hold;
            if (age < 0) {
                return true;
            }
            if (transition) {
                for (unsigned i = 0; i < 4; ++i) {
                    const int start = channel(sample.color[i]);
                    const int end = channel(timing.terminal[i]);
                    sample.color[i] =
                        float(start + (end - start) * std::min<std::int64_t>(age, transition) / transition) / 255.f;
                }
                if (age < transition) {
                    return true;
                }
                age -= transition;
            }
            if (!fade_out) {
                return !transition || sample.color[3] > 0;
            }
            if (age >= fade_out) {
                return false;
            }
            const int alpha = channel(sample.color[3]);
            sample.color[3] = float(alpha - alpha * age / fade_out) / 255.f;
            return sample.color[3] > 0;
        }

        /// @brief COD26 261D4A2 的默认距离系数为 0.2，261D4C8 默认拒新。这里只处理静态世界同组。
        bool crowded(const BirthImpact &entry, std::span<const BirthImpact> resident) {
            const auto transparent = [](const BirthImpact &mark) {
                return mark.timing.transition && channel(mark.timing.terminal[3]) == 0;
            };
            if (transparent(entry)) {
                return false;
            }
            const float radius = std::ranges::max(entry.initial.size);
            unsigned remaining = entry.timing.multiple ? 4u : 1u;
            for (const auto &old : resident) {
                const float other = std::ranges::max(old.initial.size);
                if (transparent(old) || 4 * other <= radius ||
                    dot(old.initial.axes[0], entry.initial.axes[0]) <= -0.5f) {
                    continue;
                }
                const float threshold = (radius + other) * 0.2f;
                const auto distance = delta(old.initial.position, entry.initial.position);
                if (dot(distance, distance) < threshold * threshold && --remaining == 0) {
                    return true;
                }
            }
            return false;
        }
    }

    void BirthImpacts::resolve(const SceneEffects &scene,
        std::span<const PreparedMeshGeometry> meshes,
        const render::VisibilityView &view,
        std::int64_t now,
        bool preview) {
        std::ranges::stable_sort(pending, {}, &BirthImpact::created);
        const auto retire = [&](std::int64_t clock) {
            counters.expired += std::uint32_t(std::erase_if(resident, [&](const BirthImpact &entry) {
                ImpactSample sample;
                return !evaluate(entry, clock, sample);
            }));
        };
        std::optional<std::int64_t> evaluated;
        for (auto &entry : pending) {
            if (!receives(entry.initial, scene, meshes, view, preview)) {
                ++counters.missed;
                continue;
            }
            if (evaluated != entry.created) {
                retire(entry.created);
                evaluated = entry.created;
            }
            if (crowded(entry, resident)) {
                ++counters.overlap;
                continue;
            }
            if (resident.size() == capacity) {
                auto victim = std::ranges::min_element(resident, {}, [](const BirthImpact &record) {
                    return std::pair{record.last_submit, record.created};
                });
                *victim = entry;
                ++counters.evicted;
            } else {
                resident.push_back(entry);
            }
            ++counters.accepted;
        }
        pending.clear();
        retire(now);
        counters.resident = std::uint32_t(resident.size());
    }

    void BirthImpacts::sample(
        std::int64_t now, std::optional<std::uint32_t> focus, const ParticleSystems &systems, ParticleFrame &frame) {
        frame.births = counters;
        for (auto &entry : resident) {
            if (focus && *focus != entry.initial.component) {
                continue;
            }
            const auto system = systems.find({entry.table, entry.system});
            if (system == systems.end() || entry.emitter >= system->second.emitters.size()) {
                continue;
            }
            const auto &marks = system->second.emitters[entry.emitter].marks;
            if (entry.slot >= marks.size() || marks[entry.slot].key != entry.key || !marks[entry.slot].bound()) {
                continue;
            }
            ImpactSample sample;
            if (evaluate(entry, now, sample) && sample.color[3] > 0) {
                sample.material = &marks[entry.slot];
                if (frame.marks.size() < capacity) {
                    entry.last_submit = now;
                }
                frame.marks.push_back(sample);
            }
        }
    }
}
