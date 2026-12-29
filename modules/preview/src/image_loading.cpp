#include <qcodex/preview/media_previewer.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/assets/log.hpp>
#include <qcodex/pipeline/scene_geometry.hpp>
#include <qcodex/pipeline/pipeline.hpp>
#include <qcodex/preview/offline_render.hpp>
#include <qcodex/image/pixels.hpp>
#include "runtime.hpp"
#include "capture/capture_geometry.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <atomic>
#include <limits>
#include <cmath>
#include <numeric>
#include <unordered_map>

namespace qcodex::preview {
    std::vector<std::uint32_t> map_material_mip_levels(const pipeline::SceneGeometry &scene,
        const asset::AppearanceData &base,
        const render::VisibilityView &view,
        std::uint32_t pixel_height,
        std::stop_token stop,
        bool highest_visible) {
        constexpr auto unavailable = UINT32_MAX;
        std::vector<std::uint32_t> target(base.images.size(), unavailable);
        std::vector<float> projected_uv(base.images.size());
        std::unordered_map<const render::InstanceSet *, render::InstanceSet::NearestByLod> nearest;
        const auto texel_size = [&](std::size_t index, std::uint32_t mip) {
            const auto &image = base.images[index].description;
            std::size_t bytes = 0;
            diagnostics::Failure failure;
            if (!image::encoded_size(std::max(1u, image.width >> mip),
                    std::max(1u, image.height >> mip),
                    image.dxgi_format,
                    bytes,
                    failure)) {
                return std::size_t(0);
            }
            return bytes;
        };
        for (std::size_t index = 0; index < base.images.size(); ++index) {
            const auto &image = base.images[index].description;
            if (image.map_mip_streamable && image.selected_mip && image.mip_count > 1 && image.mip_count <= 32) {
                target[index] = *image.selected_mip;
            }
        }
        for (const auto &mesh : scene.meshes) {
            if (stop.stop_requested()) {
                return {};
            }
            if (!mesh.material || !mesh.placements || mesh.indices.size() < 3 ||
                !std::ranges::any_of(mesh.material->bindings, [&](const auto &binding) {
                const auto *texture = std::get_if<materials::TextureInput>(&binding.value);
                return texture && texture->texture && texture->texture->value < target.size() &&
                    target[texture->texture->value] != unavailable;
            })) {
                continue;
            }
            auto [entry, inserted] = nearest.try_emplace(mesh.placements.get());
            if (inserted) {
                entry->second = mesh.placements->closest_visible(view);
            }
            if (mesh.lod_level >= entry->second.size() || !entry->second[mesh.lod_level]) {
                continue;
            }
            const auto [distance, placement] = *entry->second[mesh.lod_level];
            const auto &transform = mesh.placements->values()[placement].transform;
            float pixels_per_uv = highest_visible ? 1.f : 0.f;
            // 四条原 UV0 边的投影只是优先级估算；实际纹素过滤仍由 shader 和采样器决定。
            const auto triangles = mesh.indices.size() / 3;
            const auto samples = highest_visible ? 0 : std::min<std::size_t>(4, triangles);
            for (std::size_t n = 0; n < samples; ++n) {
                const auto triangle = n * triangles / samples * 3;
                const auto a = mesh.vertices[mesh.indices[triangle]];
                for (std::size_t corner = 1; corner <= 2; ++corner) {
                    const auto b = mesh.vertices[mesh.indices[triangle + corner]];
                    const auto uv =
                        std::hypot(a.texcoords_01[0] - b.texcoords_01[0], a.texcoords_01[1] - b.texcoords_01[1]);
                    if (uv <= 1e-5f) {
                        continue;
                    }
                    render::Point3 extent{};
                    for (std::size_t axis = 0; axis < extent.size(); ++axis) {
                        extent[axis] = transform[axis] * (a.position[0] - b.position[0]) +
                            transform[axis + 4] * (a.position[1] - b.position[1]) +
                            transform[axis + 8] * (a.position[2] - b.position[2]);
                    }
                    pixels_per_uv = std::max(pixels_per_uv,
                        std::hypot(extent[0], extent[1], extent[2]) * float(pixel_height) /
                            (2 * std::max(view.tan_half_fov, 0.01f) * std::max(distance, 0.01f) * uv));
                }
            }
            for (const auto &binding : mesh.material->bindings) {
                const auto *texture = std::get_if<materials::TextureInput>(&binding.value);
                if (texture && texture->texture && texture->texture->value < target.size() &&
                    target[texture->texture->value] != unavailable) {
                    auto &demand = projected_uv[texture->texture->value];
                    demand = std::max(demand, pixels_per_uv);
                }
            }
        }
        if (highest_visible) {
            for (std::size_t i = 0; i < target.size(); ++i) {
                if (projected_uv[i] > 0) {
                    target[i] = 0;
                }
            }
            return target;
        }
        std::vector<std::size_t> order(target.size());
        std::iota(order.begin(), order.end(), 0);
        std::ranges::stable_sort(order, [&](std::size_t left, std::size_t right) {
            return projected_uv[left] > projected_uv[right];
        });
        // 预留线性、sRGB 两份物理上传；基础档和前一帧的退休资源另由 Render 管理。
        std::size_t remaining = 128 * 1024 * 1024;
        // 每轮每张可见图最多升一级，防止近裁面上的单个大物体独占多级预算。
        bool advanced = true;
        while (advanced && remaining && !stop.stop_requested()) {
            advanced = false;
            for (const auto index : order) {
                if (projected_uv[index] <= 0) {
                    break;
                }
                const auto &image = base.images[index].description;
                const auto edge = std::max(image.width, image.height) >> target[index];
                if (!target[index] || edge >= projected_uv[index]) {
                    continue;
                }
                const auto bytes = texel_size(index, target[index] - 1);
                if (bytes && bytes <= remaining) {
                    remaining -= bytes;
                    --target[index];
                    advanced = true;
                }
            }
        }
        return target;
    }

    /// @brief 桌面和离屏只为真实上传槽排定目标，统一处理基础档、用户限制及双视图。
    static std::vector<MaterialMipTarget> map_targets(const PreparedGeometry &geometry,
        const Snapshot &snapshot,
        const MapMipView &map,
        bool highest,
        std::stop_token stop) {
        const auto &slots = geometry.materials->appearance->images;
        auto levels = map_material_mip_levels(*geometry.scene, *map.base, map.camera, map.height, stop, highest);
        if (stop.stop_requested()) {
            return {};
        }
        std::vector<MaterialMipTarget> targets;
        for (const auto &[key, source] : geometry.images->sources) {
            const auto index = key.first;
            if (index >= slots.size() || (!targets.empty() && targets.back().index == index)) {
                continue;
            }
            const auto &current = slots[index].description;
            if (levels[index] == UINT32_MAX || !current.selected_mip) {
                continue;
            }
            if (const auto limit = snapshot.request.max_edge) {
                levels[index] = std::max(
                    levels[index], image::mip_for_edge(current.width, current.height, current.mip_count, limit));
            }
            if (levels[index] != *current.selected_mip) {
                targets.push_back({index, levels[index], map.download && levels[index] < *current.selected_mip});
            }
        }

        return targets;
    }
    static asset::ImageReadOptions image_options(const asset::AppearanceData &appearance, MaterialMipTarget target) {
        asset::ImageReadOptions options;
        options.prefer_independent_part = appearance.images[target.index].description.automatic_mip_upgrade;
        const auto index = target.index;
        if (target.download_finer) {
            options.mip = target.mip;
        } else {
            const auto &image = appearance.images[index].description;
            options.native_max_edge =
                std::clamp(std::max(image.width, image.height) >> std::min(target.mip, 31u), 1u, 4096u);
        }

        return options;
    }
    /// @brief 只重建变化的上传槽，任何槽失败都不替换现有准备结果。
    static bool prepare_resident_images(PreparedGeometry &geometry,
        const std::shared_ptr<asset::AppearanceData> &appearance,
        std::vector<std::uint32_t> &changed,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const materials::PreparedImageUploads *previous = nullptr,
        const std::map<std::uint32_t, std::uint32_t> &reused = {}) {
        std::ranges::sort(changed);
        auto updated = std::make_shared<materials::PreparedMaterials>(*geometry.materials);
        updated->appearance = appearance;
        auto uploads = std::make_shared<materials::PreparedImageUploads>();
        if (!materials::prepare_image_changes(
                *updated, *appearance, *geometry.images, changed, *uploads, failure, stop, previous, reused)) {
            return false;
        }
        for (const auto &issue : uploads->diagnostics) {
            if (std::ranges::binary_search(changed, issue.image)) {
                failure = {issue.diagnostic.code, issue.diagnostic.message};
                return false;
            }
        }
        geometry.materials = std::move(updated);
        geometry.images = std::move(uploads);
        return true;
    }
    bool streams_map_geometry(const Snapshot &snapshot) {
        const auto *origin = std::get_if<AssetOrigin>(&snapshot.request.origin);
        if (!origin || origin->asset.type_id != "native:25:02dbd7a1" ||
            origin->asset.identity.provider_id != "native" || origin->asset.identity.family_id != "fastfile" ||
            origin->asset.identity.format_version != "25") {
            return false;
        }
        const auto &values = snapshot.request.configuration.values;
        if (!values.is_object()) {
            return false;
        }
        const auto &fields = values.get_object();
        const auto field = fields.find("stream_map_geometry");
        return field != fields.end() && field->second.is_boolean() && field->second.get_boolean();
    }

    render::CameraClipping map_clipping(const Snapshot *snapshot, render::CameraClipping clip) {
        if (snapshot && streams_map_geometry(*snapshot)) {
            // 远平面对反向深度的偏移压至 float epsilon 以内，保留有限逆投影和原始近裁面。
            const auto far_limit = clip.near_plane / std::numeric_limits<float>::epsilon() + clip.near_plane;
            if (std::isfinite(far_limit)) {
                clip.far_plane = (std::max)(clip.far_plane, far_limit);
            }
        }
        return clip;
    }

    /// @brief 保存已选与已剔除的放置需求。只保存值，不持有读取会话和旧执行器。
    struct MapCoverage {
        struct Placement {
            render::SpatialBounds box;
            std::size_t first, count;
            float reference;
            std::uint32_t levels;
        };
        memory::Lease charge;
        std::vector<Placement> placements;
        std::vector<float> distances;
        std::vector<render::SpatialBounds> excluded_projections;
        std::shared_ptr<const asset::AppearanceData> base;
    };

    namespace {
        /// @brief 当前相机及可能照到相机接收面的光源。只保留来源空间值。
        struct MapViews {
            MapResidency &statistics;
            // 连续浏览预留少量来源空间余量。是否可复用始终按实际相机重新求值。
            float margin = 0;
            render::SpatialBounds padded(render::SpatialBounds box) const {
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    box.min[axis] -= margin;
                    box.max[axis] += margin;
                }
                return box;
            }
            render::VisibilityView camera;
            std::optional<render::Point3> ray;
            std::vector<render::SpatialBounds> lights;

            MapViews(const render::VisibilityView &view,
                const PreparedGeometry &geometry,
                MapResidency &stats,
                const MapCapture *capture)
                : statistics(stats), camera(view) {
                const auto &scene = *geometry.scene;
                const auto &source = geometry.preview_source->scene;
                // 一次性取证按精确请求读取。连续浏览在预算内预取一米，无单位信息时不外推。
                margin = capture && capture->report ? 0.f : source.source_units_per_meter;
                const auto *options = capture ? &capture->settings : nullptr;
                render::SceneLighting lighting;
                if (capture && capture->lighting) {
                    lighting = *capture->lighting;
                } else if (options && options->lights) {
                    lighting.sun_light = options->sun_light;
                    lighting.count = static_cast<std::uint32_t>(options->lights->size());
                    std::copy(options->lights->begin(), options->lights->end(), lighting.lights.begin());
                } else if (!options || options->map_directional_lighting) {
                    const auto eye = render::transform_point(scene.display_model, camera.source_eye);
                    const auto replay = capture && capture->environment_state
                        ? scene.environment_replay(*capture->environment_state)
                        : std::nullopt;
                    scene.apply_map_directional_light(replay ? replay->row : scene.map_environment_row(eye), lighting);
                }
                if (lighting.sun_light && *lighting.sun_light < lighting.count) {
                    const auto &sun = lighting.lights[*lighting.sun_light];
                    const auto &d = sun.source;
                    if (d[3] == 0 && (sun.radiance[0] > 0 || sun.radiance[1] > 0 || sun.radiance[2] > 0)) {
                        ray = render::Point3{-d[0], -d[1], -d[2]};
                    }
                }
                if (source.local_lighting) {
                    const auto &spots = source.local_lighting->spot_lights;
                    for (std::size_t i = 0; i < spots.size(); ++i) {
                        if (options && !options->spot_shadow_lights.empty()) {
                            if (std::ranges::find(options->spot_shadow_lights, i) ==
                                options->spot_shadow_lights.end()) {
                                continue;
                            }
                        } else if (scene.light_regions.empty() ||
                            (spots.size() == scene.light_regions.size() &&
                                (!scene.light_regions[i].enabled || scene.light_regions[i].shadow_near <= 0))) {
                            continue;
                        }
                        const auto &spot = spots[i];
                        render::SpatialBounds box;
                        for (std::size_t a = 0; a < 3; ++a) {
                            const auto radius =
                                spot.radius + std::abs(spot.segment[a]) + std::abs(spot.cone_axis_offset);
                            box.min[a] = spot.position[a] - radius;
                            box.max[a] = spot.position[a] + radius;
                        }
                        if (render::intersects_view(camera, padded(box))) {
                            lights.push_back(box);
                        }
                    }
                }
            }

            bool casts(render::SpatialBounds box) const {
                if (ray && render::intersects_view(camera, box, *ray)) {
                    return true;
                }
                for (const auto &light : lights) {
                    if (light.min[0] <= box.max[0] && light.max[0] >= box.min[0] && light.min[1] <= box.max[1] &&
                        light.max[1] >= box.min[1] && light.min[2] <= box.max[2] && light.max[2] >= box.min[2]) {
                        return true;
                    }
                }
                return false;
            }

            std::uint32_t demand(
                render::SpatialBounds box, std::span<const float> distances, float reference, bool reserve) const {
                const auto extent = reserve ? padded(box) : box;
                std::uint32_t levels = 0;
                if (render::intersects_view(camera, extent)) {
                    const auto target = render::target_lod(camera, box, distances, reference);
                    ++statistics.camera_lods[target];
                    levels = 1u << target;
                    if (reserve && !camera.manual_lod) {
                        // 最近点距离随观察点位移至多改变位移长度。额外档仍受来源预算准入约束。
                        auto farther = camera;
                        for (std::size_t axis = 0; axis < 3; ++axis) {
                            farther.source_eye[axis] += camera.source_eye[axis] < box.min[axis] ? -margin : margin;
                        }
                        const auto first = render::target_lod(camera, extent, distances, reference);
                        const auto last = render::target_lod(farther, box, distances, reference);
                        for (auto level = first; level <= last; ++level) {
                            levels |= 1u << level;
                        }
                    }
                }
                if (casts(extent)) {
                    const auto level = std::min<std::size_t>(camera.reference_lod(), distances.size() - 1);
                    ++statistics.shadow_lods[level];
                    levels |= 1u << level;
                }
                if (!levels) {
                    ++statistics.rejected_instances;
                }
                return levels;
            }

            std::uint32_t select(const asset::SceneModelBounds *bounds,
                const asset::SceneTransform &transform,
                std::span<const float> distances,
                float reference_fov,
                MapCoverage &coverage) const {
                if (!bounds || distances.empty() || distances.size() > 32) {
                    ++statistics.unbounded_instances;
                    return UINT32_MAX;
                }
                if (distances.size() > statistics.camera_lods.size()) {
                    statistics.camera_lods.resize(distances.size());
                    statistics.shadow_lods.resize(distances.size());
                }
                const auto box = render::placement_bounds({bounds->minimum, bounds->maximum}, transform);
                const auto reference = std::tan(reference_fov * .5f);
                const auto levels = demand(box, distances, reference, margin > 0);
                // 已请求所有档的放置不会产生新的档位需求。其余放置只保留一份相邻的相同阈值表。
                const auto all = UINT32_MAX >> (32 - distances.size());
                if (margin > 0 && levels != all) {
                    const auto count = distances.size();
                    const auto end = coverage.distances.size();
                    if (!coverage.placements.empty() && coverage.placements.back().count == count &&
                        std::ranges::equal(distances, std::span(coverage.distances).last(count))) {
                        coverage.placements.push_back({box, end - count, count, reference, levels});
                    } else {
                        coverage.placements.push_back({box, end, count, reference, levels});
                        coverage.distances.insert(coverage.distances.end(), distances.begin(), distances.end());
                    }
                }
                return levels;
            }

            bool covers(const MapCoverage &coverage, std::stop_token stop) const {
                QCODEX_MEASURE_SCOPE(Preview::CheckMapCoverage);
                for (const auto &item : coverage.placements) {
                    if (stop.stop_requested()) {
                        return false;
                    }
                    if (item.count > statistics.camera_lods.size()) {
                        statistics.camera_lods.resize(item.count);
                        statistics.shadow_lods.resize(item.count);
                    }
                    const auto distances = std::span(coverage.distances).subspan(item.first, item.count);
                    if (demand(item.box, distances, item.reference, false) & ~item.levels) {
                        return false;
                    }
                }
                return std::ranges::none_of(coverage.excluded_projections, [&](const auto &box) {
                    return stop.stop_requested() || render::intersects_view(camera, box);
                });
            }
        };

        /// @brief 只为本次新增工作登记承诺。首批从取景起测，替换沿用该文档实测增量，
        /// 选档后再用已扣除共享块的几何成本校正。设备分配仍走执行器预算。
        struct MapAdmission {
            std::shared_ptr<memory::Budget> budget;
            std::shared_ptr<memory::Commitment> pending;
            std::uint64_t start = 0, estimate = 0;

            bool begin(
                const PreparedGeometry &current, bool replacing, bool allow_overview, diagnostics::Failure &failure) {
                if (!budget) {
                    return true;
                }
                start = budget->statistics().process_private;
                const auto &policy = budget->policy();
                estimate = policy.in_flight + policy.staging;
                if (replacing) {
                    const auto baseline = current.map_entry_private;
                    const auto growth = baseline && start > baseline ? start - baseline : 0;
                    estimate = (std::max)({estimate,
                        current.map_estimate,
                        growth + policy.staging,
                        current.preview_source->map_reads.geometry_estimate});
                    memory::SystemHeadroom room;
                    if (memory::system_headroom(room)) {
                        QCODEX_MEASURE_COUNT(Preview::ReplacementPhysical, room.physical);
                        QCODEX_MEASURE_COUNT(Preview::ReplacementCommit, room.commit);
                    }
                    QCODEX_MEASURE_COUNT(Preview::ReplacementPrivate, start);
                    QCODEX_MEASURE_COUNT(Preview::ReplacementEstimate, estimate);
                }
                pending = budget->commitment();
                return reserve(estimate, failure, replacing && allow_overview);
            }

            bool update(const asset::SourceGeometryPreview::MapReads &reads, diagnostics::Failure &failure) {
                if (!pending) {
                    return true;
                }
                const auto now = budget->statistics().process_private;
                const auto growth = start && now > start ? now - start : 0;
                estimate = (std::max)(estimate, reads.geometry_estimate);
                const auto remaining = (std::max)(budget->policy().staging, estimate - (std::min)(estimate, growth));
                QCODEX_MEASURE_COUNT(Preview::MapLoadedPrivate, now);
                QCODEX_MEASURE_COUNT(Preview::AdmissionRemaining, remaining);
                return reserve(remaining, failure);
            }

            bool reserve(std::uint64_t bytes, diagnostics::Failure &failure, bool allow_retirement = false) {
                if (pending->adjust(bytes, budget->policy().staging)) {
                    return true;
                }
                // 仅双驻留预检可先退回取景。真实分配压力、首次读取及无退路的请求仍尝试回收。
                if (allow_retirement) {
                    QCODEX_MEASURE_COUNT(Preview::ReplacementDeferred, 1);
                } else {
                    budget->reclaim();
                    if (pending->adjust(bytes, budget->policy().staging)) {
                        return true;
                    }
                }
                QCODEX_MEASURE_COUNT(Preview::AdmissionRejected, bytes);
                failure = {"resource_limit", "Insufficient headroom for incremental map preparation"};
                return false;
            }
        };

        bool load_map_view(const Snapshot &snapshot,
            const catalog::Service &service,
            const source::SourceContext &installation,
            const render::VisibilityView &camera,
            PreparedGeometry &geometry,
            MapResidency &report,
            diagnostics::Failure &failure,
            std::stop_token stop,
            MapCapture *capture,
            MapAdmission &admission,
            bool prefetch) {
            QCODEX_MEASURE_SCOPE(Preview::LoadMapView);
            MediaPreviewer reader;
            if (!verify_source(snapshot.source, failure) ||
                !MediaPreviewer::open(snapshot.request.previewer_id, reader, failure, snapshot.request.configuration)) {
                return false;
            }
            if (!geometry.scene || !geometry.scene->pipeline || !geometry.preview_source) {
                failure = {"invalid_preview", "Map view needs a prepared source and pipeline"};
                return false;
            }
            MapViews views(camera, geometry, report, capture);
            const auto pipeline_owner = geometry.scene->pipeline;
            const auto &backend = *pipeline_owner;
            const auto display = geometry.scene->display_model;
            const auto effects = geometry.scene->effects;
            if (!prefetch) {
                views.margin = 0;
            }
            const auto *overview = std::get_if<std::shared_ptr<const asset::SourceGeometryPreview>>(&snapshot.source);
            // 精确读取已提取相机、灯光和显示变换。仅放下本次草稿的概览投影，
            // 原文档、可回退的预取及已发布的视图仍由各自持有者管理。
            if (!prefetch && overview && geometry.preview_source == *overview && geometry.scene.use_count() == 1) {
                geometry.scene.reset();
                geometry.images.reset();
                geometry.materials.reset();
                geometry.material_slots.clear();
                QCODEX_MEASURE_COUNT(Preview::PreviewReleased, 1);
            }
            auto coverage = std::make_shared<MapCoverage>();
            Snapshot selected;
            if (!reader.read_source(service,
                    installation,
                    snapshot.request,
                    selected,
                    failure,
                    stop,
                    {},
                    [&](const auto *bounds, const auto &transform, auto distances, float fov) {
                return views.select(bounds, transform, distances, fov, *coverage);
            },
                    [&](const asset::SceneProjectionBounds &box) {
                const render::SpatialBounds bounds{box.min, box.max};
                if (render::intersects_view(camera, views.padded(bounds))) {
                    return true;
                }
                if (views.margin > 0) {
                    coverage->excluded_projections.push_back(bounds);
                }
                return false;
            },
                    overview ? overview->get() : nullptr,
                    backend.kind() == pipeline::Kind::qcodex) ||
                !verify_source(selected.source, failure)) {
                return false;
            }
            const auto *batch = std::get_if<std::shared_ptr<const asset::SourceGeometryPreview>>(&selected.source);
            if (!batch || !*batch || (*batch)->asset != geometry.preview_source->asset ||
                (*batch)->scene.logical_key != geometry.preview_source->scene.logical_key ||
                (*batch)->reader_revision != geometry.preview_source->reader_revision ||
                (*batch)->adapter_revision != geometry.preview_source->adapter_revision) {
                failure = {"source_changed", "Map geometry was resolved from a different source"};
                return false;
            }
            if (!service.verify_source_receipt(installation, **batch, failure, stop)) {
                return false;
            }
            if (!admission.update((*batch)->map_reads, failure)) {
                return false;
            }
            PreparedGeometry next;
            const bool ready = capture && capture->report
                ? prepare_capture_geometry(selected,
                      backend,
                      capture->settings,
                      &service,
                      *capture->report,
                      next,
                      failure,
                      stop,
                      capture->owners,
                      &display)
                : prepare_map_geometry(selected, backend, display, next, failure, stop);
            if (!ready || !verify_source(snapshot.source, failure) || !verify_source(selected.source, failure)) {
                return false;
            }
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            next.residency_leases.push_back((*batch)->lease);
            next.map_focus = geometry.map_focus;
            if (next.scene && next.scene->effects && effects) {
                next.scene->effects->inherit_playback(*effects);
            }
            if (views.margin > 0) {
                const auto bytes = sizeof(MapCoverage) +
                    coverage->placements.capacity() * sizeof(MapCoverage::Placement) +
                    coverage->distances.capacity() * sizeof(float) +
                    coverage->excluded_projections.capacity() * sizeof(render::SpatialBounds);
                QCODEX_MEASURE_QUEUE(Preview::CoveragePlacements, coverage->placements.size());
                QCODEX_MEASURE_QUEUE(Preview::CoverageThresholds, coverage->distances.size());
                QCODEX_MEASURE_QUEUE(Preview::CoverageBytes, bytes);
                diagnostics::Failure unavailable;
                const auto budget = service.memory_budget();
                if (budget && budget->reserve(bytes, coverage->charge, unavailable)) {
                    coverage->charge.observe(bytes);
                    coverage->base = next.materials->appearance;
                    next.map_coverage = std::move(coverage);
                }
            }
            geometry = std::move(next);
            return true;
        }

        /// @brief 同一不可变地图的纹理快照共用一次父租约检查。子文件仍逐项核验。
        /// @note 仅限本次同步准备。原租约独立进入 geometry.residency_leases，发布前及后续每次提交均重新核验。
        class MapImageBatch final : public asset::ISourceLease {
        public:
            explicit MapImageBatch(std::shared_ptr<const asset::ISourceLease> parent) : source(std::move(parent)) {}
            bool verify(diagnostics::Failure &failure) const override {
                if (checked) {
                    return true;
                }
                if (!source->verify(failure)) {
                    return false;
                }
                checked = true;
                return true;
            }

        private:
            std::shared_ptr<const asset::ISourceLease> source;
            mutable std::atomic_bool checked = false;
        };
    }

    bool prepare_map_residency(const Snapshot &snapshot,
        const catalog::Service &service,
        const source::SourceContext &installation,
        PreparedGeometry &geometry,
        const render::VisibilityView &view,
        std::uint32_t height,
        bool highest,
        MapResidency &report,
        diagnostics::Failure &failure,
        std::stop_token stop,
        bool download,
        MapCapture *capture) {
        const auto *origin = std::get_if<AssetOrigin>(&snapshot.request.origin);
        if (!origin || !geometry.scene || !geometry.scene->map_scene || !geometry.source || !geometry.materials ||
            !geometry.materials->appearance || (!geometry.scene_source && !geometry.preview_source)) {
            failure = {"invalid_capture_settings", "Map residency requires a native map document"};
            return false;
        }
        std::shared_ptr<const asset::AppearanceData> previous;
        std::shared_ptr<const materials::PreparedImageUploads> previous_uploads;
        decltype(geometry.map_image_leases) previous_leases;
        MapAdmission admission{service.memory_budget()};
        if (streams_map_geometry(snapshot)) {
            MapResidency checked;
            if ((!capture || !capture->report) && geometry.map_coverage &&
                MapViews(view, geometry, checked, capture).covers(*geometry.map_coverage, stop)) {
                if (!service.verify_source_receipt(installation, *geometry.source, failure, stop) ||
                    !geometry.verify_scene_sources(failure)) {
                    return false;
                }
                report = std::move(checked);
                QCODEX_MEASURE_COUNT(Preview::MapCoverageReused, 1);
            } else {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto *overview =
                    std::get_if<std::shared_ptr<const asset::SourceGeometryPreview>>(&snapshot.source);
                const bool replacing =
                    overview && *overview && geometry.preview_source && geometry.preview_source != *overview;
                const auto previous_state = replacing ? geometry.preview_source->map_state : nullptr;
                const auto entry = geometry.map_entry_private;
                const auto previous_estimate = geometry.map_estimate;
                if (!admission.begin(geometry, replacing, !capture, failure)) {
                    return false;
                }
                if (replacing && !geometry.map_image_leases.empty()) {
                    previous = geometry.materials->appearance;
                    previous_uploads = geometry.images;
                    previous_leases = geometry.map_image_leases;
                }
                const bool reserve = !capture || !capture->report;
                if (!load_map_view(snapshot,
                        service,
                        installation,
                        view,
                        geometry,
                        report,
                        failure,
                        stop,
                        capture,
                        admission,
                        reserve)) {
                    if (!reserve || replacing || failure.code != "resource_limit" || stop.stop_requested()) {
                        return false;
                    }
                    // 初次准入时允许放弃预取，不能因相邻档的代价拒绝本来可显示的画面。
                    failure = {};
                    report = {};
                    if (!load_map_view(snapshot,
                            service,
                            installation,
                            view,
                            geometry,
                            report,
                            failure,
                            stop,
                            capture,
                            admission,
                            false)) {
                        return false;
                    }
                }
                if (previous_state && geometry.preview_source && geometry.preview_source->map_state) {
                    geometry.map_overlap = geometry.preview_source->map_state->overlap(*previous_state);
                }
                if (!admission.update(geometry.preview_source->map_reads, failure)) {
                    return false;
                }
                geometry.map_entry_private = replacing ? 0 : (entry ? entry : admission.start);
                geometry.map_estimate = (std::max)(admission.estimate, previous_estimate);
            }
        }
        const auto finish = [&] {
            if (admission.pending) {
                if (!admission.update(geometry.preview_source->map_reads, failure)) {
                    return false;
                }
                geometry.map_commitment = std::move(admission.pending);
            }
            return true;
        };
        const auto &base = *geometry.materials->appearance;
        MapMipView map{geometry.map_coverage ? geometry.map_coverage->base : geometry.materials->appearance,
            view,
            height,
            download};
        const auto targets = map_targets(geometry, snapshot, map, highest, stop);
        if (stop.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (!std::ranges::any_of(base.images, [](const auto &slot) {
            return slot.description.map_mip_streamable;
        })) {
            if (streams_map_geometry(snapshot)) {
                return finish();
            }
            failure = {"invalid_capture_settings", "Map source requires a document prepared with map_material_mips"};
            return false;
        }
        if (targets.empty()) {
            return finish();
        }
        auto appearance = std::make_shared<asset::AppearanceData>(base);
        std::vector<std::uint32_t> changed;
        std::optional<asset::SourceReceipt> batch;
        if (streams_map_geometry(snapshot)) {
            batch.emplace(*geometry.source);
            // load_map_view 已核验共同依赖。子回执只携带本图新增的依赖，批次结束再核验完整父回执。
            batch->dependencies.clear();
            batch->lease = std::make_shared<MapImageBatch>(geometry.source->lease);
        }
        std::unordered_multimap<std::string_view, std::uint32_t> candidates;
        for (const auto &[index, lease] : previous_leases) {
            const auto &slot = previous->images.at(index);
            if (!slot.payload.bytes.empty() && !slot.diagnostic && !slot.description.diagnostic) {
                candidates.emplace(slot.description.logical_key, index);
            }
        }
        std::map<std::uint32_t, std::uint32_t> reused;
        for (auto target : targets) {
            if (stop.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            const auto index = target.index;
            auto &slot = appearance->images[index];
            const auto &image = slot.description;
            const auto mip = target.mip;
            if (geometry.map_coverage && mip > *image.selected_mip &&
                map.base->images[index].description.selected_mip == mip) {
                slot = map.base->images[index];
                geometry.map_image_leases.erase(index);
                changed.push_back(index);
                continue;
            }
            // 逻辑键只缩小候选范围。原生定位、所有者、实际档位与图像布局必须一致。
            const auto [begin, end] = candidates.equal_range(image.logical_key);
            for (auto it = begin; it != end; ++it) {
                const auto old_index = it->second;
                const auto &old = previous->images[old_index];
                const auto &data = old.description;
                if (data.selected_mip != mip || data.width != image.width || data.height != image.height ||
                    data.depth != image.depth || data.array_layers != image.array_layers ||
                    data.internal_format != image.internal_format || data.dxgi_format != image.dxgi_format ||
                    data.srgb != image.srgb || data.dimension != image.dimension || data.mip_count != image.mip_count ||
                    old.source_asset_id != slot.source_asset_id || old.payload != slot.payload || slot.diagnostic ||
                    image.diagnostic || data.native_payload().empty()) {
                    continue;
                }
                const auto &lease = previous_leases.at(old_index);
                if (!lease->verify(failure)) {
                    return false;
                }
                geometry.map_image_leases[index] = lease;
                const auto name = image.name;
                slot.description = data;
                slot.description.name = name;
                changed.push_back(index);
                reused.emplace(index, old_index);
                break;
            }
            if (reused.contains(index)) {
                continue;
            }
            ++report.requested_images;
            const auto options = image_options(base, target);
            asset::SourceMaterialImage value;
            diagnostics::Failure issue;
            if (!service.material_image(installation,
                    origin->asset,
                    batch ? *batch : *geometry.source,
                    base,
                    index,
                    value,
                    issue,
                    options,
                    stop)) {
                if (issue.code == "missing_stream" || issue.code == "missing_cdn") {
                    ++report.unmet_images;
                    continue;
                }
                failure = std::move(issue);
                return false;
            }
            const auto &loaded = value.image.description;
            if (!value.lease || value.image_index != index || slot.source_asset_id != value.image.source_asset_id ||
                loaded.logical_key != image.logical_key || !loaded.selected_mip || loaded.native_payload().empty()) {
                failure = {"source_changed", "Map image no longer matches the frozen slot"};
                return false;
            }
            if (*loaded.selected_mip > mip) {
                ++report.unmet_images;
            }
            if (*loaded.selected_mip < *image.selected_mip ||
                (*loaded.selected_mip == mip && mip > *image.selected_mip)) {
                geometry.map_image_leases[index] = std::move(value.lease);
                slot = std::move(value.image);
                changed.push_back(index);
            }
        }
        if (batch && !service.verify_source_receipt(installation, *geometry.source, failure, stop)) {
            return false;
        }
        if (changed.empty()) {
            return geometry.verify_scene_sources(failure) && finish();
        }
        report.upgraded_images = static_cast<std::uint32_t>(changed.size());
        geometry.reused_map_images = static_cast<std::uint32_t>(reused.size());
        geometry.requested_map_images = report.requested_images;
        QCODEX_MEASURE_COUNT(Preview::MapImagesReused, reused.size());
        QCODEX_MEASURE_COUNT(Preview::MapImagesRead, report.requested_images);
        if (!prepare_resident_images(geometry, appearance, changed, failure, stop, previous_uploads.get(), reused)) {
            return false;
        }
        return geometry.verify_scene_sources(failure) && finish();
    }
    bool MaterialImageResult::usable() const {
        return !error && value && !value->image.diagnostic && value->image.description.selected_mip &&
            (!exact_mip || *value->image.description.selected_mip == target_mip) &&
            !value->image.description.native_payload().empty();
    }

    std::vector<std::uint32_t> material_image_candidates(
        const asset::AppearanceData &appearance, const std::set<std::uint32_t> &skip, std::size_t window) {
        std::vector<std::uint32_t> result;
        if (!window) {
            return result;
        }
        for (std::uint32_t index = 0; index < appearance.images.size(); ++index) {
            if (skip.contains(index)) {
                continue;
            }
            const auto &image = appearance.images[index];
            const auto code = image.diagnostic ? image.diagnostic->code : std::string{};
            if (image.description.selected_mip.value_or(0) > 0 || code == "missing_stream" || code == "missing_cdn" ||
                code == "not_requested") {
                result.push_back(index);
                if (result.size() >= std::min<std::size_t>(window, 32)) {
                    break;
                }
            }
        }
        return result;
    }
    std::vector<UpgradeBatch> material_upgrades(const RenderInput &input) {
        const auto &geometry = input.geometry;
        if (!input.snapshot || !geometry.images || !geometry.materials || !geometry.materials->appearance) {
            return {};
        }
        const auto &snapshot = *input.snapshot;
        const auto &slots = geometry.materials->appearance->images;
        std::vector<UpgradeBatch> result;
        // 共享依赖按完整资产身份合并。未登记的图像只能按同来源中的相同私有载荷复用。
        struct Read {
            const asset::AssetRef *dependency;
            std::size_t batch, position;
        };
        std::unordered_multimap<std::string_view, Read> reads;
        std::size_t offset = 0;
        const auto append = [&](const asset::AssetRef &owner,
                                std::shared_ptr<const asset::SourceReceipt> receipt,
                                const std::shared_ptr<const asset::AppearanceData> &appearance) {
            if (!receipt || !appearance || offset + appearance->images.size() > slots.size()) {
                return false;
            }
            const auto first_batch = result.size();
            for (std::uint32_t local = 0; local < appearance->images.size(); ++local) {
                const auto index = static_cast<std::uint32_t>(offset + local);
                const auto &image = appearance->images[local];
                const auto &merged = slots[index];
                if (merged.source_asset_id != image.source_asset_id ||
                    merged.description.logical_key != image.description.logical_key) {
                    return false;
                }
                if (!merged.description.automatic_mip_upgrade) {
                    continue;
                }
                const auto bound = geometry.images->sources.lower_bound({index, {}});
                if (bound == geometry.images->sources.end() || bound->first.first != index) {
                    continue;
                }
                const asset::AssetRef *dependency = nullptr;
                if (!image.source_asset_id.empty()) {
                    const auto found =
                        std::ranges::find(receipt->dependencies, image.source_asset_id, &asset::AssetRef::asset_id);
                    if (found != receipt->dependencies.end()) {
                        dependency = &*found;
                    }
                }
                const auto [begin, end] = reads.equal_range(image.description.logical_key);
                const auto same = std::find_if(begin, end, [&](const auto &entry) {
                    const auto &read = entry.second;
                    const auto &batch = result[read.batch];
                    const auto &other = batch.appearance->images[batch.images[read.position].index];
                    if (other.source_asset_id != image.source_asset_id) {
                        return false;
                    }
                    if (dependency && read.dependency) {
                        return *dependency == *read.dependency;
                    }
                    return !image.payload.bytes.empty() && receipt->identity == batch.source->identity &&
                        receipt->path == batch.source->path && receipt->input_sha256 == batch.source->input_sha256 &&
                        image.payload == other.payload;
                });
                if (same != end) {
                    const auto &read = same->second;
                    result[read.batch].images[read.position].slots.push_back(index);
                    continue;
                }
                if (result.size() == first_batch || result.back().images.size() == 4) {
                    result.push_back({owner, receipt, appearance, {}});
                }
                reads.emplace(
                    image.description.logical_key, Read{dependency, result.size() - 1, result.back().images.size()});
                result.back().images.push_back({local, {index}});
            }
            offset += appearance->images.size();
            return true;
        };
        if (const auto &model = geometry.composition_source) {
            const auto *origin = std::get_if<CompositionOrigin>(&snapshot.request.origin);
            if (!origin || model->parts.size() != geometry.composition_parts.size()) {
                return {};
            }
            for (std::size_t n = 0; n < model->parts.size(); ++n) {
                const auto &part = model->parts[n];
                const auto &prepared = geometry.composition_parts[n];
                if (part.placement_error || !prepared.scene || !prepared.materials || !prepared.materials->appearance) {
                    continue;
                }
                if (std::ranges::find(origin->inputs, part.asset_ref()) == origin->inputs.end() ||
                    !append(part.asset_ref(), part.receipt(), prepared.materials->appearance)) {
                    return {};
                }
            }
        } else {
            const auto *origin = std::get_if<AssetOrigin>(&snapshot.request.origin);
            if (!origin ||
                (!std::holds_alternative<std::shared_ptr<const asset::SourceModel>>(snapshot.source) &&
                    !std::holds_alternative<std::shared_ptr<const asset::SourceMaterial>>(snapshot.source)) ||
                !append(origin->asset, geometry.source, geometry.materials->appearance)) {
                return {};
            }
        }
        if (offset != slots.size()) {
            return {};
        }
        return result;
    }

    jobs::Task<std::shared_ptr<const RenderInput>> Service::start_material_upgrade(
        const source::SourceContext &installation,
        std::shared_ptr<const RenderInput> base,
        UpgradeBatch batch,
        std::function<void(std::size_t, const asset::StreamProgress &)> stream) const {
        if (!base || !base->snapshot || !batch.source || !batch.appearance || batch.images.empty()) {
            return {};
        }
        MaterialImageRequest request{installation, batch.owner, batch.source, batch.appearance};
        request.stream = std::move(stream);
        for (const auto &image : batch.images) {
            request.targets.push_back({image.index, 0, true});
        }
        return core->image_tasks.launch("preview.material-images",
            [this, base = std::move(base), request = std::move(request), images = std::move(batch.images)](
                jobs::TaskContext context) mutable -> jobs::Work<std::shared_ptr<const RenderInput>> {
            const auto stop = context.stop_token();
            auto task = start_material_images(std::move(request));
            task.context().parent(context.id());
            const std::stop_callback cancel(stop, [&task] {
                task.cancel();
            });
            auto result = co_await task;
            if (!result) {
                co_return result.error();
            }
            auto patch = std::move(result).value();
            if (patch.failure) {
                co_return diagnostics::Failure{patch.failure->code, patch.failure->message};
            }
            if (stop.stop_requested() || patch.cancelled) {
                co_return diagnostics::cancellation_failure();
            }
            if (patch.images.size() != images.size()) {
                co_return diagnostics::Failure{"source_changed", "Material image count changed"};
            }
            auto next = std::make_shared<RenderInput>(*base);
            diagnostics::Failure failure;
            // 每张图独立准备。局部解码或上传准备失败时保留它原先的视图。
            for (std::size_t i = 0; i < images.size(); ++i) {
                auto &item = patch.images[i];
                if (!item.usable()) {
                    continue;
                }
                const auto &value = *item.value;
                if (!value.lease || value.image_index != images[i].index) {
                    co_return diagnostics::Failure{"source_changed", "Material image identity changed"};
                }
                auto appearance = std::make_shared<asset::AppearanceData>(*next->geometry.materials->appearance);
                for (auto index : images[i].slots) {
                    if (index >= appearance->images.size()) {
                        co_return diagnostics::Failure{"source_changed", "Material image slot changed"};
                    }
                    auto &slot = appearance->images[index];
                    if (slot.source_asset_id != value.image.source_asset_id ||
                        slot.description.logical_key != value.image.description.logical_key) {
                        co_return diagnostics::Failure{"source_changed", "Material image no longer matches its slot"};
                    }
                    auto name = slot.description.name;
                    slot.description = value.image.description;
                    slot.description.name = std::move(name);
                    slot.diagnostic.reset();
                }
                if (!prepare_resident_images(next->geometry, appearance, images[i].slots, failure, stop)) {
                    if (stop.stop_requested() || failure.code == "source_changed") {
                        co_return failure;
                    }
                    failure = {};
                    continue;
                }
                for (auto index : images[i].slots) {
                    next->image_leases[index] = value.lease;
                }
            }
            if (stop.stop_requested()) {
                co_return diagnostics::cancellation_failure();
            }
            if (!next->verify_sources(failure)) {
                co_return failure;
            }
            if (base->geometry.images == next->geometry.images) {
                co_return base;
            }
            co_return std::shared_ptr<const RenderInput>(std::move(next));
        });
    }

    jobs::Task<std::shared_ptr<const RenderInput>> Service::start_map_image_upgrade(
        const source::SourceContext &installation,
        const asset::AssetRef &owner,
        std::shared_ptr<const RenderInput> base,
        MapMipView map) const {
        if (!base || !base->snapshot) {
            return {};
        }
        const auto *origin = std::get_if<AssetOrigin>(&base->snapshot->request.origin);
        if (!origin || origin->asset != owner) {
            return {};
        }
        const auto &input = base->geometry;
        if (!input.materials || !input.images || !input.source || !input.materials->appearance ||
            (!input.scene_source && !input.preview_source) || !map.base || !input.scene ||
            map.base->images.size() != input.materials->appearance->images.size()) {
            return {};
        }

        // 只处理当前程序实际引用、由读取器允许补图的槽。多视图共享一次读取。
        MaterialImageRequest request{installation, owner, input.source, input.materials->appearance};
        return core->image_tasks.launch("preview.material-images",
            [this, base = std::move(base), request = std::move(request), map = std::move(map)](
                jobs::TaskContext context) mutable -> jobs::Work<std::shared_ptr<const RenderInput>> {
            const auto stop = context.stop_token();
            if (streams_map_geometry(*base->snapshot)) {
                auto selected = std::make_shared<RenderInput>(*base);
                diagnostics::Failure failure;
                MapResidency report;
                const auto &previous = base->geometry;
                const auto *overview =
                    std::get_if<std::shared_ptr<const asset::SourceGeometryPreview>>(&base->snapshot->source);
                const bool can_retire = overview && *overview && previous.preview_source != *overview;
                if (!prepare_map_residency(*base->snapshot,
                        core->catalog_service,
                        request.installation,
                        selected->geometry,
                        map.camera,
                        map.height,
                        false,
                        report,
                        failure,
                        stop,
                        map.download)) {
                    if (!can_retire || failure.code != "resource_limit") {
                        co_return failure;
                    }
                    QCODEX_MEASURE_COUNT(Preview::FallbackToOverview, 1);
                    failure = {};
                    selected->geometry = {};
                    const auto budget = core->catalog_service.memory_budget();
                    const auto prepare_overview = [&] {
                        return prepare_map_geometry(*base->snapshot,
                            *previous.scene->pipeline,
                            previous.scene->display_model,
                            selected->geometry,
                            failure,
                            stop);
                    };
                    if (!prepare_overview()) {
                        if (!budget || failure.code != "resource_limit" || stop.stop_requested()) {
                            co_return failure;
                        }
                        selected->geometry = {};
                        failure = {};
                        budget->reclaim();
                        if (!prepare_overview()) {
                            co_return failure;
                        }
                    }
                    selected->geometry.map_focus = previous.map_focus;
                    if (selected->geometry.scene && selected->geometry.scene->effects && previous.scene &&
                        previous.scene->effects) {
                        selected->geometry.scene->effects->inherit_playback(*previous.scene->effects);
                    }
                    // 回退期间旧资源逐步释放，重试起点不能代替首次加载基线。
                    selected->geometry.map_entry_private = previous.map_entry_private;
                    selected->geometry.map_estimate = previous.map_estimate;
                    // 只交接基础块。保留量必须有界且给取景构建留足在途窗口。
                    const auto cost = previous.preview_source->map_reads.transfer_bytes;
                    memory::SystemHeadroom room;
                    if (budget && cost && cost <= budget->policy().in_flight / 2 && memory::system_headroom(room) &&
                        cost + budget->policy().in_flight + budget->policy().staging <=
                            (std::min)(room.physical, room.commit)) {
                        selected->geometry.map_retry = previous.preview_source->map_state;
                        selected->geometry.map_transfer = cost;
                        QCODEX_MEASURE_COUNT(Preview::RetainedMapBytes, cost);
                    }
                } else if (map.transfer && selected->geometry.preview_source &&
                    selected->geometry.preview_source->map_state) {
                    selected->geometry.map_overlap =
                        selected->geometry.preview_source->map_state->overlap(*map.transfer);
                    map.transfer.reset();
                    QCODEX_MEASURE_COUNT(Preview::TransferredLevels, selected->geometry.map_overlap.reused);
                }
                if (stop.stop_requested()) {
                    co_return diagnostics::cancellation_failure();
                }
                if (selected->geometry.scene == previous.scene && selected->geometry.images == previous.images) {
                    co_return base;
                }
                selected->image_leases.clear();
                selected->mesh_states.clear();
                if (!selected->verify_sources(failure)) {
                    co_return failure;
                }
                co_return std::shared_ptr<const RenderInput>(std::move(selected));
            }
            auto targets = map_targets(base->geometry, *base->snapshot, map, false, stop);
            if (stop.stop_requested()) {
                co_return diagnostics::cancellation_failure();
            }
            if (targets.empty()) {
                co_return base;
            }
            auto appearance = std::make_shared<asset::AppearanceData>(*request.appearance);
            auto next = std::make_shared<RenderInput>(*base);
            std::vector<std::uint32_t> indices;
            for (std::size_t first = 0; first < targets.size(); first += request.window) {
                if (stop.stop_requested()) {
                    co_return diagnostics::cancellation_failure();
                }
                request.targets.clear();
                for (auto i = first; i < std::min(targets.size(), first + request.window); ++i) {
                    const auto &target = targets[i];
                    const auto index = target.index;
                    if (target.mip == map.base->images[index].description.selected_mip) {
                        appearance->images[index] = map.base->images[index];
                        next->image_leases.erase(index);
                        indices.push_back(index);
                    } else {
                        request.targets.push_back(target);
                    }
                }
                if (request.targets.empty()) {
                    continue;
                }
                auto task = start_material_images(request);
                task.context().parent(context.id());
                const std::stop_callback cancel(stop, [&task] {
                    task.cancel();
                });
                auto result = co_await task;
                if (!result) {
                    co_return result.error();
                }
                auto patch = std::move(result).value();
                if (stop.stop_requested() || patch.cancelled) {
                    co_return diagnostics::cancellation_failure();
                }
                if (patch.failure) {
                    co_return diagnostics::Failure{patch.failure->code, patch.failure->message};
                }
                if (patch.source != request.source || patch.appearance != request.appearance ||
                    patch.images.size() != request.targets.size()) {
                    co_return diagnostics::Failure{"source_changed", "Material image source changed"};
                }
                for (std::size_t i = 0; i < patch.images.size(); ++i) {
                    auto &item = patch.images[i];
                    if (!item.usable()) {
                        // 缺片只保留该槽当前档。来源变化与取消已在整窗检查中拦截。
                        continue;
                    }
                    const auto index = request.targets[i].index;
                    auto &slot = appearance->images[index];
                    if (item.index != index || !item.usable() || !item.value->lease ||
                        item.value->image_index != index || slot.source_asset_id != item.value->image.source_asset_id ||
                        slot.description.logical_key != item.value->image.description.logical_key) {
                        co_return diagnostics::Failure{"source_changed", "Material image no longer matches its slot"};
                    }
                    const auto loaded = *item.value->image.description.selected_mip;
                    const auto current = *slot.description.selected_mip;
                    if (loaded == current || (item.target_mip < current && loaded > current) ||
                        loaded > *map.base->images[index].description.selected_mip) {
                        continue;
                    }
                    next->image_leases[index] = item.value->lease;
                    indices.push_back(index);
                    slot = std::move(item.value->image);
                }
            }
            if (indices.empty()) {
                co_return base;
            }
            diagnostics::Failure failure;
            if (!prepare_resident_images(next->geometry, appearance, indices, failure, stop)) {
                co_return failure;
            }
            if (!next->verify_sources(failure)) {
                co_return failure;
            }
            co_return std::shared_ptr<const RenderInput>(std::move(next));
        });
    }

    jobs::Task<MaterialImagePatch> Service::start_material_images(MaterialImageRequest request) const {
        return core->image_tasks.launch("material.images",
            [this, request = std::move(request)](jobs::TaskContext context) mutable -> jobs::Work<MaterialImagePatch> {
            if (!request.source || !request.appearance || !request.window) {
                co_return diagnostics::Failure{
                    "invalid_material_images", "Image loading needs retained source and appearance"};
            }
            if (context.stop_token().stop_requested()) {
                co_return diagnostics::cancellation_failure();
            }
            MaterialImagePatch patch{request.source, request.appearance};
            const bool adaptive = !request.targets.empty();
            if (!adaptive) {
                for (const auto index : material_image_candidates(*request.appearance, request.skip, request.window)) {
                    request.targets.push_back({index, 0, true});
                }
            }
            for (const auto &target : request.targets) {
                if (target.index >= request.appearance->images.size()) {
                    co_return diagnostics::Failure{"invalid_material_images", "Requested image is outside its source"};
                }
                patch.images.push_back({target.index, {}, {}, target.mip, target.download_finer});
            }
            context.report({"read", {}, "items", 0, patch.images.size()});
            if (request.progress) {
                request.progress(0, patch.images.size());
            }
            std::vector<jobs::Task<asset::SourceMaterialImage>> children;
            for (std::size_t position = 0; position < patch.images.size(); ++position) {
                const auto target = request.targets[position];
                auto child = core->image_reads.launch("material.image",
                    [this, request, target, position](
                        jobs::TaskContext context) -> tasks::Result<asset::SourceMaterialImage> {
                    auto options = image_options(*request.appearance, target);
                    const auto index = target.index;
                    if (request.stream) {
                        options.stream_progress = [sink = request.stream, position](
                                                      const asset::StreamProgress &progress) {
                            sink(position, progress);
                        };
                    }
                    asset::SourceMaterialImage value;
                    diagnostics::Failure failure;
                    if (!core->catalog_service.material_image(request.installation,
                            request.owner,
                            *request.source,
                            *request.appearance,
                            index,
                            value,
                            failure,
                            options,
                            context.stop_token())) {
                        if (target.download_finer || failure.code == "source_changed") {
                            assets::log_asset_failure(diagnostics::Severity::warning,
                                "Preview.MaterialImage",
                                failure,
                                request.owner,
                                std::format("material image index={} source={}",
                                    index,
                                    diagnostics::path_text(request.source->path)));
                        }
                        return failure;
                    }
                    return value;
                });
                child.context().parent(context.id());
                children.push_back(std::move(child));
            }
            const std::stop_callback cancel(context.stop_token(), [&children] {
                for (const auto &child : children) {
                    child.cancel();
                }
            });
            for (std::size_t position = 0; position < children.size(); ++position) {
                auto result = co_await children[position];
                auto &item = patch.images[position];
                if (result) {
                    item.value = std::move(result).value();
                } else if (result.error().kind == diagnostics::FailureKind::cancelled) {
                    patch.cancelled = true;
                } else {
                    item.error = asset::DataDiagnostic{result.error().code, result.error().message};
                    if (item.error->code == "source_changed") {
                        patch.failure = item.error;
                        for (const auto &child : children) {
                            child.cancel();
                        }
                    }
                }
                context.report({"read", {}, "items", position + 1, children.size()});
                if (request.progress) {
                    request.progress(position + 1, children.size());
                }
            }
            if (!adaptive && !patch.cancelled && !context.stop_token().stop_requested()) {
                for (const auto &item : patch.images) {
                    if (!item.error && !item.usable()) {
                        const auto diagnostic = item.value ? item.value->image.diagnostic : std::nullopt;
                        const diagnostics::Failure failure{diagnostic ? diagnostic->code : "missing_material_image",
                            diagnostic ? diagnostic->message : "No usable mip 0 returned"};
                        assets::log_asset_failure(diagnostics::Severity::warning,
                            "Preview.MaterialImage",
                            failure,
                            request.owner,
                            std::format("material image index={} source={}",
                                item.index,
                                diagnostics::path_text(request.source->path)));
                    }
                }
            }
            // 全部读取结清后才发布报告；来源变化不会作为可发布的部分补载。
            co_return patch;
        },
            jobs::Priority::foreground,
            [](const tasks::Result<MaterialImagePatch> &result) -> std::optional<diagnostics::Failure> {
            const auto &patch = result.value();
            if (patch.failure) {
                return diagnostics::Failure{
                    patch.failure->code, patch.failure->message, diagnostics::FailureKind::error, {}, true};
            }
            if (patch.cancelled) {
                return diagnostics::cancellation_failure();
            }
            for (const auto &item : patch.images) {
                if (item.error) {
                    return diagnostics::Failure{
                        item.error->code, item.error->message, diagnostics::FailureKind::error, {}, true};
                }
                if (!item.usable()) {
                    const auto error = item.value ? item.value->image.diagnostic : std::nullopt;
                    return diagnostics::Failure{error ? error->code : "missing_material_image",
                        error ? error->message : "No usable mip 0 returned",
                        diagnostics::FailureKind::error,
                        {},
                        true};
                }
            }
            return {};
        });
    }
}
