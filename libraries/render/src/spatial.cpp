#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/crash.hpp>
// Spatial queries use Vulkan's 0..w clip depth.
#include <qcodex/render/spatial.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <unordered_set>

namespace qcodex::render {
    namespace {
        Point3 center(SpatialBounds b) {
            Point3 p;
            for (std::size_t a = 0; a < 3; ++a) {
                p[a] = b.min[a] * .5f + b.max[a] * .5f;
            }
            return p;
        }
        Point3 extent(SpatialBounds b) {
            Point3 p;
            for (std::size_t a = 0; a < 3; ++a) {
                p[a] = b.max[a] * .5f - b.min[a] * .5f;
            }
            return p;
        }
        SpatialBounds united(SpatialBounds a, SpatialBounds b) {
            for (std::size_t n = 0; n < 3; ++n) {
                a.min[n] = std::min(a.min[n], b.min[n]);
                a.max[n] = std::max(a.max[n], b.max[n]);
            }
            return a;
        }
        SpatialBounds transformed(SpatialBounds b, const Matrix &m) {
            const auto p = center(b), half = extent(b);
            SpatialBounds out;
            for (std::size_t a = 0; a < 3; ++a) {
                const auto c = ((m[a] * p[0] + m[4 + a] * p[1]) + m[8 + a] * p[2]) + m[12 + a];
                const auto e = (std::abs(m[a]) * half[0] + std::abs(m[4 + a]) * half[1]) + std::abs(m[8 + a]) * half[2];
                out.min[a] = c - e;
                out.max[a] = c + e;
            }
            return out;
        }
        bool finite(Point3 p) {
            return std::ranges::all_of(p, [](float v) {
                return std::isfinite(v);
            });
        }
        void append(std::vector<InstanceRange> &ranges, InstanceRange r) {
            if (r.begin == r.end) {
                return;
            }
            if (!ranges.empty() && ranges.back().end == r.begin) {
                ranges.back().end = r.end;
            } else {
                ranges.push_back(r);
            }
        }
        float distance(SpatialBounds b, Point3 eye, bool farthest) {
            float squared = 0;
            for (std::size_t a = 0; a < 3; ++a) {
                const auto d = farthest ? std::max(std::abs(b.min[a] - eye[a]), std::abs(b.max[a] - eye[a]))
                                        : std::max({b.min[a] - eye[a], eye[a] - b.max[a], 0.f});
                squared += d * d;
            }
            return std::sqrt(squared);
        }
        enum class Classification {
            outside,
            intersecting,
            inside
        };
        struct Frustum {
            std::array<std::array<float, 4>, 6> planes;
            explicit Frustum(const Matrix &clip) {
                for (std::size_t c = 0; c < 4; ++c) {
                    planes[0][c] = clip[c * 4 + 3] + clip[c * 4];
                    planes[1][c] = clip[c * 4 + 3] - clip[c * 4];
                    planes[2][c] = clip[c * 4 + 3] + clip[c * 4 + 1];
                    planes[3][c] = clip[c * 4 + 3] - clip[c * 4 + 1];
                    // Vulkan 0 <= z <= w remains valid for Reversed-Z; only the
                    // physical near/far labels swap, not these two half-spaces.
                    planes[4][c] = clip[c * 4 + 2];
                    planes[5][c] = clip[c * 4 + 3] - clip[c * 4 + 2];
                }
            }
            Classification classify(SpatialBounds bounds, Point3 ray = {}) const {
                float first = 0;
                float last = std::numeric_limits<float>::infinity();
                const auto c = center(bounds), e = extent(bounds);
                bool inside = true;
                for (const auto &p : planes) {
                    if (!std::ranges::all_of(p,
                            [](float v) {
                        return std::isfinite(v);
                    }) ||
                        (p[0] * p[0] + p[1] * p[1]) + p[2] * p[2] == 0) {
                        inside = false;
                        continue;
                    }
                    const auto d = ((p[0] * c[0] + p[1] * c[1]) + p[2] * c[2]) + p[3],
                               r = (std::abs(p[0]) * e[0] + std::abs(p[1]) * e[1]) + std::abs(p[2]) * e[2];
                    const auto tolerance = 1e-5f *
                        ((std::abs(p[0]) * std::abs(c[0]) + std::abs(p[1]) * std::abs(c[1])) +
                            std::abs(p[2]) * std::abs(c[2]) + std::abs(p[3]) + r + 1);
                    const auto slope = p[0] * ray[0] + p[1] * ray[1] + p[2] * ray[2];
                    if (slope > 0) {
                        first = std::max(first, (-tolerance - d - r) / slope);
                    } else if (slope < 0) {
                        last = std::min(last, (-tolerance - d - r) / slope);
                    } else if (d + r < -tolerance) {
                        return Classification::outside;
                    }
                    if (first > last) {
                        return Classification::outside;
                    }
                    if (d - r <= tolerance) {
                        inside = false;
                    }
                }
                return inside ? Classification::inside : Classification::intersecting;
            }
        };
    } // namespace
    std::optional<DisplayNormalization> display_normalization(SpatialBounds bounds) {
        if (!finite(bounds.min) || !finite(bounds.max)) {
            return {};
        }
        double squared = 0;
        DisplayNormalization out;
        for (std::size_t a = 0; a < 3; ++a) {
            if (bounds.min[a] > bounds.max[a]) {
                return {};
            }
            out.center[a] = float((double(bounds.min[a]) + double(bounds.max[a])) * .5);
            const auto extent = double(bounds.max[a]) - double(bounds.min[a]);
            squared += extent * extent;
        }
        const auto radius = std::sqrt(squared) * .5;
        if (!std::isfinite(radius) || radius <= 0 || radius > std::numeric_limits<float>::max()) {
            return {};
        }
        out.radius = static_cast<float>(radius);
        const auto scale = 1.f / out.radius;
        for (std::size_t a = 0; a < 3; ++a) {
            out.transform[a * 5] = scale;
            out.transform[12 + a] = -out.center[a] * scale;
            out.bounds.min[a] = float((double(bounds.min[a]) - out.center[a]) / out.radius);
            out.bounds.max[a] = float((double(bounds.max[a]) - out.center[a]) / out.radius);
        }
        return out;
    }
    std::size_t DistanceLod::available_level(std::size_t level) const {
        level = std::min(level, available.size() - 1);
        for (auto n = level; n < available.size(); ++n) {
            if (available[n]) {
                return n;
            }
        }
        for (auto n = level; n > 0; --n) {
            if (available[n - 1]) {
                return n - 1;
            }
        }
        diagnostics::fatal("Distance LOD has no available level");
    }
    SpatialBounds placement_bounds(SpatialBounds local, const Matrix &transform) {
        return transformed(local, transform);
    }
    bool intersects_view(const VisibilityView &view, SpatialBounds bounds, Point3 ray) {
        return !view.cull_frustum || Frustum(view.source_clip).classify(bounds, ray) != Classification::outside;
    }
    static std::size_t distance_level(std::span<const float> thresholds, float value) {
        const auto found = std::ranges::find_if(thresholds, [&](float limit) {
            return limit > value;
        });
        return found == thresholds.end() ? thresholds.size() - 1 : std::size_t(found - thresholds.begin());
    }
    std::size_t target_lod(const VisibilityView &view,
        SpatialBounds bounds,
        std::span<const float> thresholds,
        float reference_tan_half_fov,
        bool farthest) {
        if (view.manual_lod) {
            return std::min<std::size_t>(*view.manual_lod, thresholds.size() - 1);
        }
        return distance_level(
            thresholds, distance(bounds, view.source_eye, farthest) * view.tan_half_fov / reference_tan_half_fov);
    }
    std::size_t DistanceLod::select(float value) const {
        return available_level(distance_level(thresholds, value));
    }
    static Matrix source_projection(const Matrix &vp, const Matrix &model) {
        Matrix result;
        for (std::size_t c = 0; c < 4; ++c) {
            for (std::size_t r = 0; r < 4; ++r) {
                result[c * 4 + r] =
                    ((vp[r] * model[c * 4] + vp[4 + r] * model[c * 4 + 1]) + vp[8 + r] * model[c * 4 + 2]) +
                    vp[12 + r] * model[c * 4 + 3];
            }
        }
        return result;
    }

    bool visibility_view(const Matrix &vp,
        const Matrix &model,
        Point3 eye,
        VisibilityView &operation_output,
        diagnostics::Failure &operation_failure,
        std::optional<std::uint32_t> manual) {
        const auto inverse = make_scene_instance(model);
        if (!inverse) {
            operation_failure = diagnostics::Failure{
                "invalid_content", qcodex::localization::message("message.spatial.invalid_scene_camera_transform")};
            return false;
        }
        VisibilityView out;
        out.manual_lod = manual;
        for (std::size_t a = 0; a < 3; ++a) {
            out.source_eye[a] = 0;
            for (std::size_t b = 0; b < 3; ++b) {
                out.source_eye[a] += inverse->normal_columns[a][b] * (eye[b] - model[12 + b]);
            }
        }
        out.source_clip = source_projection(vp, model);
        out.tan_half_fov = 1 / std::sqrt((vp[1] * vp[1] + vp[5] * vp[5]) + vp[9] * vp[9]);
        if (!finite(out.source_eye) || !std::isfinite(out.tan_half_fov) || out.tan_half_fov <= 0) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.spatial.invalid_perspective_camera_projection")};
            return false;
        }
        operation_output = std::move(out);
        return true;
    }
    bool InstanceSet::prepare(std::vector<SceneInstance> values,
        SpatialBounds local,
        bool cull,
        std::shared_ptr<const InstanceSet> &operation_output,
        diagnostics::Failure &operation_failure,
        std::optional<DistanceLod> lod,
        std::stop_token cancel) {
        if (values.empty() || values.size() > UINT32_MAX || !finite(local.min) || !finite(local.max)) {
            operation_failure = diagnostics::Failure{
                "invalid_content", qcodex::localization::message("message.spatial.invalid_instance_bounds_or_count")};
            return false;
        }
        for (std::size_t a = 0; a < 3; ++a) {
            if (local.min[a] > local.max[a]) {
                operation_failure = diagnostics::Failure{
                    "invalid_content", qcodex::localization::message("message.spatial.invalid_instance_bounds")};
                return false;
            }
        }
        if (lod &&
            (!std::isfinite(lod->reference_tan_half_fov) || lod->reference_tan_half_fov <= 0 ||
                lod->thresholds.empty() || lod->thresholds.size() != lod->available.size() ||
                !std::ranges::any_of(lod->available, [](bool v) {
            return v;
        }) || !std::ranges::all_of(lod->thresholds, [](float v) {
            return std::isfinite(v) && v >= 0;
        }))) {
            operation_failure = diagnostics::Failure{
                "invalid_content", qcodex::localization::message("message.spatial.invalid_distance_lod_policy")};
            return false;
        }
        auto set = std::shared_ptr<InstanceSet>(new InstanceSet);
        set->cull = cull;
        set->lod = std::move(lod);
        struct Entry {
            SceneInstance instance;
            SpatialBounds bounds;
        };
        std::vector<Entry> entries;
        entries.reserve(values.size());
        for (std::size_t n = 0; n < values.size(); ++n) {
            if ((n & 4095) == 0) {
                if ((cancel).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }
            }
            const auto &i = values[n];
            const auto bounds = transformed(local, i.transform);
            if (!std::ranges::all_of(i.transform,
                    [](float v) {
                return std::isfinite(v);
            }) ||
                i.transform[3] != 0 || i.transform[7] != 0 || i.transform[11] != 0 || i.transform[15] != 1 ||
                !finite(bounds.min) || !finite(bounds.max) || i.material_channels > 4) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.spatial.invalid_affine_instance_bounds_or_channels")};
                return false;
            }
            for (const auto &c : i.normal_columns) {
                for (float v : c) {
                    if (!std::isfinite(v)) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message("message.spatial.invalid_instance_normal_columns")};
                        return false;
                    }
                }
            }
            for (const auto &c : i.material_values) {
                for (float v : c) {
                    if (!std::isfinite(v)) {
                        operation_failure = diagnostics::Failure{"invalid_content",
                            qcodex::localization::message("message.spatial.invalid_instance_material_channels")};
                        return false;
                    }
                }
            }
            entries.push_back({i, bounds});
        }
        for (std::size_t n = 0; n < entries.size(); ++n) {
            if (entries[n].instance.normal_columns[0][3] >= 0) {
                std::swap(entries[n], entries[set->positive]);
                ++set->positive;
            }
        }
        std::function<bool(std::size_t, std::size_t, std::size_t &, diagnostics::Failure &)> build =
            [&](std::size_t begin,
                std::size_t end,
                std::size_t &operation_output,
                diagnostics::Failure &operation_failure) {
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            auto bounds = entries[begin].bounds;
            for (auto n = begin + 1; n < end; ++n) {
                bounds = united(bounds, entries[n].bounds);
            }
            const auto node = set->nodes.size();
            set->nodes.push_back({bounds, {static_cast<std::uint32_t>(begin), static_cast<std::uint32_t>(end)}, {}});
            if (end - begin > 64) {
                const auto e = extent(bounds);
                const std::size_t axis = e[0] >= e[1] && e[0] >= e[2] ? 0 : e[1] >= e[2] ? 1 : 2;
                const auto middle = begin + (end - begin) / 2;
                std::nth_element(entries.begin() + begin,
                    entries.begin() + middle,
                    entries.begin() + end,
                    [&](const auto &a, const auto &b) {
                    return center(a.bounds)[axis] < center(b.bounds)[axis];
                });
                std::size_t left;
                if (!build(begin, middle, left, operation_failure)) {
                    return false;
                }
                std::size_t right;
                if (!build(middle, end, right, operation_failure)) {
                    return false;
                }
                set->nodes[node].children = std::array{left, right};
            }
            operation_output = std::move(node);
            return true;
        };
        if (set->positive) {
            std::size_t read_1;
            if (!build(0, set->positive, read_1, operation_failure)) {
                return false;
            }
            set->roots.push_back(read_1);
        }
        if (set->positive < entries.size()) {
            std::size_t read_2;
            if (!build(set->positive, entries.size(), read_2, operation_failure)) {
                return false;
            }
            set->roots.push_back(read_2);
        }
        set->instance_values.reserve(entries.size());
        set->bounds.reserve(entries.size());
        for (auto &entry : entries) {
            set->instance_values.push_back(std::move(entry.instance));
            set->bounds.push_back(entry.bounds);
        }
        operation_output = std::move(set);
        return true;
    }
    InstanceSet::NearestByLod InstanceSet::closest_visible(const VisibilityView &view) const {
        InstanceVisibility visible;
        visible_ranges(view, visible);
        NearestByLod nearest(visible.levels.size());
        for (std::size_t level = 0; level < visible.levels.size(); ++level) {
            auto &best = nearest[level];
            for (const auto &range : visible.levels[level]) {
                for (auto i = range.begin; i < range.end; ++i) {
                    const float d = distance(bounds[i], view.source_eye, false);
                    if (!best || d < best->first) {
                        best.emplace(d, i);
                    }
                }
            }
        }
        return nearest;
    }
    void InstanceSet::visible_ranges(const VisibilityView &view, InstanceVisibility &out) const {
        const auto count = this->lod ? this->lod->thresholds.size() : 1;
        out.levels.resize(count);
        for (auto &level : out.levels) {
            level.clear();
        }
        const Frustum frustum(view.source_clip);
        if (!this->cull && !this->lod) {
            append(out.levels[0], {0, positive});
            if (positive < instance_values.size()) {
                out.levels[0].push_back({positive, static_cast<std::uint32_t>(instance_values.size())});
            }
            return;
        }
        out.scratch.resize(count);
        const auto selected = [&](SpatialBounds b, bool farthest) {
            return this->lod ? this->lod->available_level(target_lod(
                                   view, b, this->lod->thresholds, this->lod->reference_tan_half_fov, farthest))
                             : std::size_t(0);
        };
        const auto visit = [&](auto &&self, std::size_t index, bool parent_inside) -> void {
            const auto &node = nodes[index];
            const auto classification = parent_inside ? Classification::inside : frustum.classify(node.bounds);
            if (classification == Classification::outside) {
                return;
            }
            const bool inside = classification == Classification::inside;
            const auto lower = selected(node.bounds, false);
            const bool same = lower == selected(node.bounds, true);
            if (inside && same) {
                append(out.scratch[lower], node.range);
            } else if (node.children) {
                self(self, (*node.children)[0], inside);
                self(self, (*node.children)[1], inside);
            } else {
                for (auto n = node.range.begin; n < node.range.end; ++n) {
                    if (inside || frustum.classify(this->bounds[n]) != Classification::outside) {
                        append(out.scratch[same ? lower : selected(this->bounds[n], false)], {n, n + 1});
                    }
                }
            }
        };
        for (auto root : roots) {
            for (auto &level : out.scratch) {
                level.clear();
            }
            visit(visit, root, !this->cull || !view.cull_frustum);
            for (std::size_t n = 0; n < count; ++n) {
                out.levels[n].insert(out.levels[n].end(), out.scratch[n].begin(), out.scratch[n].end());
            }
        }
    }
    bool DrawVisibility::contains(std::uint32_t key, std::uint32_t instance) const {
        const auto &list = ranges.at(key);
        const auto found = std::ranges::upper_bound(list, instance, {}, &InstanceRange::begin);
        return found != list.begin() && instance < std::prev(found)->end;
    }
    void VisibilityCache::project(
        std::span<const InstanceBinding> bindings, std::span<const Matrix> clips, const Matrix &model) {
        draws.projections.resize(clips.size());
        for (std::size_t index = 0; index < clips.size(); ++index) {
            auto &ranges = draws.projections[index];
            ranges.resize(bindings.size());
            VisibilityView projection;
            projection.source_clip = source_projection(clips[index], model);
            projection.manual_lod = view->reference_lod();
            std::unordered_set<const InstanceSet *> visited;
            for (std::size_t key = 0; key < bindings.size(); ++key) {
                if (!draws.reference_active[key]) {
                    ranges[key].clear();
                    continue;
                }
                const auto &binding = bindings[key];
                auto &scratch = sets.at(binding.set.get());
                if (visited.insert(binding.set.get()).second) {
                    binding.set->visible_ranges(projection, scratch);
                }
                ranges[key] = scratch.levels[binding.level];
            }
        }
    }

    bool VisibilityCache::update(std::span<const InstanceBinding> bindings,
        const VisibilityView &view,
        const DrawVisibility *&operation_output,
        diagnostics::Failure &operation_failure,
        std::span<const MeshViewState> states) {
        // 缺省与尾部的显式可见项等价。高亮只写着色状态，不改变可见范围。
        const auto last_hidden = std::find_if(states.rbegin(), states.rend(), [](const MeshViewState &state) {
            return !state.visible;
        });
        states = states.first(last_hidden.base() - states.begin());
        if (this->view && *this->view == view &&
            std::ranges::equal(visibility_mask, states, {}, {}, &MeshViewState::visible)) {
            operation_output = &draws;
            return true;
        }
        QCODEX_MEASURE_SCOPE(Render::UpdateVisibility);
        this->view.reset();
        draws.ranges.resize(bindings.size());
        draws.active.resize(bindings.size());
        draws.reference_active.resize(bindings.size());
        std::unordered_set<const InstanceSet *> seen;
        for (std::size_t n = 0; n < bindings.size(); ++n) {
            const auto &b = bindings[n];
            if (!b.set) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message("message.spatial.visibility_binding_has_no_placements")};
                return false;
            }
            draws.active[n] = b.state_key >= states.size() || states[b.state_key].visible;
            draws.reference_active[n] = draws.active[n] && b.level == b.set->reference_level(view);
            if (!draws.active[n]) {
                draws.ranges[n].clear();
                continue;
            }
            auto &set = sets[b.set.get()];
            if (seen.insert(b.set.get()).second) {
                b.set->visible_ranges(view, set);
            }
            if (b.level >= set.levels.size()) {
                operation_failure = diagnostics::Failure{"invalid_content", "Visibility binding LOD is out of range"};
                return false;
            }
            draws.ranges[n] = set.levels[b.level];
        }
        QCODEX_MEASURE_COUNT(Render::VisibleBindingInstances, [&] {
            std::uint64_t count = 0;
            for (const auto &ranges : draws.ranges) {
                for (const auto &range : ranges) {
                    count += range.end - range.begin;
                }
            }
            return count;
        }());
        QCODEX_MEASURE_COUNT(Render::VisibleBindingLodSum, [&] {
            std::uint64_t sum = 0;
            for (std::size_t n = 0; n < bindings.size(); ++n) {
                for (const auto &range : draws.ranges[n]) {
                    sum += std::uint64_t(bindings[n].level) * (range.end - range.begin);
                }
            }
            return sum;
        }());
        draws.visible_by_lod.clear();
        for (std::size_t n = 0; n < bindings.size(); ++n) {
            const auto level = bindings[n].level;
            for (const auto &range : draws.ranges[n]) {
                if (draws.visible_by_lod.size() <= level) {
                    draws.visible_by_lod.resize(level + 1);
                }
                draws.visible_by_lod[level] += range.end - range.begin;
            }
        }
        visibility_mask.clear();
        std::ranges::transform(states, std::back_inserter(visibility_mask), &MeshViewState::visible);
        this->view = view;
        ++generation;
        operation_output = &draws;
        return true;
    }
} // namespace qcodex::render
