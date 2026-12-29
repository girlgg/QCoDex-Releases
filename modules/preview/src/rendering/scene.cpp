#include <qcodex/preview/session.hpp>
#include <qcodex/preview/rendering.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <chrono>
#include <map>
#include <numeric>
#include <numbers>
namespace qcodex::preview {
    /** @brief 以灯光密集区域的中位点取景，避免远处独立布景拉远镜头。 */
    static std::optional<PreparedGeometry::MapFocus> map_focus(
        const pipeline::SceneGeometry &scene, const render::GeometrySummary &geometry) {
        const auto meter = scene.display_units_per_meter();
        const auto &lights = scene.map_spot_lights;
        if (!scene.map_scene || !geometry.bounds || lights.size() < 8 || !(meter > 0) || !std::isfinite(meter)) {
            return {};
        }
        const auto &[low, high] = *geometry.bounds;
        if (std::hypot(high[0] - low[0], high[1] - low[1], high[2] - low[2]) < 32 * meter) {
            return {};
        }
        // 均匀抽样限制两两比较的成本。只取完整边界内的灯。
        std::vector<std::array<float, 3>> points;
        const auto count = std::min<std::size_t>(1024, lights.size());
        for (std::size_t i = 0; i < count; ++i) {
            const auto &p = lights[i * lights.size() / count].position_inverse_radius;
            if (p[0] >= low[0] && p[0] <= high[0] && p[1] >= low[1] && p[1] <= high[1] && p[2] >= low[2] &&
                p[2] <= high[2]) {
                points.push_back({p[0], p[1], p[2]});
            }
        }
        const auto nearby = [range = 8 * meter](const auto &p, const auto &q) {
            const auto x = p[0] - q[0], y = p[1] - q[1], z = p[2] - q[2];
            return x * x + y * y + z * z <= range * range;
        };
        std::size_t best = 0;
        std::array<float, 3> anchor{};
        for (const auto &p : points) {
            const auto hits = static_cast<std::size_t>(std::ranges::count_if(points, [&](const auto &q) {
                return nearby(p, q);
            }));
            if (hits > best) {
                best = hits;
                anchor = p;
            }
        }
        if (best < 8) {
            return {};
        }
        std::erase_if(points, [&](const auto &p) {
            return !nearby(anchor, p);
        });
        PreparedGeometry::MapFocus focus;
        const bool y_up = scene.source_up_axis == asset::SourceUpAxis::positive_y;
        focus.eye_direction = y_up ? std::array{0.f, 0.f, 1.f} : std::array{0.f, 1.f, 0.f};
        focus.radius = 3.25f * meter;
        if (scene.pipeline && scene.pipeline->kind() == pipeline::Kind::bf) {
            // 灯群常在建筑内部。以灯群周围的街区为初始构图，保留完整世界裁剪。
            focus.radius = 14.f * meter;
            const auto vertical = y_up ? 1u : 2u;
            const auto horizontal = y_up ? 2u : 1u;
            float altitude = 0.5f;
            float azimuth = std::numbers::pi_v<float> * 0.5f;
            if (scene.map_directional_light) {
                const auto &sun = scene.map_directional_light->source;
                const float length = std::hypot(sun[0], sun[horizontal]);
                if (length > 0.f) {
                    azimuth = std::atan2(sun[horizontal], sun[0]);
                    altitude = std::clamp(std::atan2(sun[vertical], length), 0.45f, 1.2f);
                }
            }
            focus.eye_direction[0] = std::cos(altitude) * std::cos(azimuth);
            focus.eye_direction[horizontal] = std::cos(altitude) * std::sin(azimuth);
            focus.eye_direction[vertical] = std::sin(altitude);
        }
        for (std::size_t i = 0; i < 3; ++i) {
            std::ranges::sort(points, {}, [i](const auto &p) {
                return p[i];
            });
            focus.center[i] = 0.5f * (points[(best - 1) / 2][i] + points[best / 2][i]);
        }
        return focus;
    }

    template<class Source>
    static bool prepare_scene(std::shared_ptr<const Source> source,
        const pipeline::Pipeline &backend,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        bool neutral_inspection = false,
        const render::Matrix *fixed_display = nullptr) {
        QCODEX_MEASURE_SCOPE(Preview::PrepareSceneGeometry);
        const auto &scene = source->scene;
        const pipeline::SceneInput input{source, neutral_inspection};
        materials::PreparedMaterials material_inputs;
        {
            QCODEX_MEASURE_SCOPE(Preview::PrepareSceneMaterials);
            if (!backend.prepare_materials(input, material_inputs, operation_failure, stop)) {
                return false;
            }
        }
        auto prepared_materials = std::make_shared<materials::PreparedMaterials>(std::move(material_inputs));
        qcodex::materials::PreparedImageUploads read_2;
        {
            QCODEX_MEASURE_SCOPE(Preview::PrepareSceneImages);
            if (!materials::prepare_images(
                    *prepared_materials, source->asset.asset_id, read_2, operation_failure, stop)) {
                return false;
            }
        }
        auto uploads = std::make_shared<materials::PreparedImageUploads>(std::move(read_2));
        const render::SpatialBounds empty{{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
        std::vector<render::SpatialBounds> local(scene.meshes.size(), empty), models(scene.models.size(), empty);
        const auto include = [](render::SpatialBounds &bounds, const render::SpatialBounds &value) {
            for (std::size_t a = 0; a < 3; ++a) {
                bounds.min[a] = std::min(bounds.min[a], value.min[a]);
                bounds.max[a] = std::max(bounds.max[a], value.max[a]);
            }
        };
        for (std::size_t n = 0; n < scene.meshes.size(); ++n) {
            for (std::size_t v = 0; v < scene.meshes[n].positions.size(); ++v) {
                if ((v & 4095) == 0) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                }
                const auto &p = scene.meshes[n].positions[v];
                include(local[n], {p, p});
            }
        }
        for (std::size_t n = 0; n < scene.models.size(); ++n) {
            for (const auto &level : scene.models[n].lods) {
                for (auto mesh : level.meshes) {
                    include(models[n], local[mesh]);
                }
            }
        }
        auto world = empty;
        const auto placement_bounds = [&](const render::SpatialBounds &bounds, const render::Matrix &m) -> bool {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            for (unsigned corner = 0; corner < 8; ++corner) {
                const float x = corner & 1 ? bounds.max[0] : bounds.min[0],
                            y = corner & 2 ? bounds.max[1] : bounds.min[1],
                            z = corner & 4 ? bounds.max[2] : bounds.min[2];
                render::Point3 p{};
                for (std::size_t a = 0; a < 3; ++a) {
                    p[a] = ((m[a] * x + m[4 + a] * y) + m[8 + a] * z) + m[12 + a];
                }
                include(world, {p, p});
            }
            return true;
        };
        for (const auto &placement : scene.instances) {
            if (!placement_bounds(local[placement.mesh_index], placement.transform)) {
                return false;
            }
        }
        for (const auto &placement : scene.model_instances) {
            if (!placement_bounds(models[placement.model_index], placement.transform)) {
                return false;
            }
        }
        const bool collision_only = std::is_same_v<Source, asset::SourceGeometryPreview> && scene.meshes.empty();
        const auto normalization = render::display_normalization(world);
        if (!normalization && !collision_only &&
            (scene.effect_sources.empty() || !scene.model_instances.empty() || !scene.instances.empty())) {
            operation_failure = diagnostics::Failure{"geometry_unavailable",
                qcodex::localization::message("message.scene-preview.scene_has_no_finite_positive_display_bounds")};
            return false;
        }
        const auto display = fixed_display ? *fixed_display
            : normalization                ? normalization->transform
                                           : render::identity_matrix;
        auto prepared = std::make_shared<pipeline::SceneGeometry>();
        {
            QCODEX_MEASURE_SCOPE(Preview::ProjectScene);
            if (!backend.project(input.source, *prepared_materials, display, *prepared, operation_failure, stop)) {
                return false;
            }
        }
        if (!normalization && !collision_only && (!prepared->effects || !prepared->effects->preview_bounds)) {
            operation_failure = {"geometry_unavailable", "No drawable geometry or independent effect bounds"};
            return false;
        }
        std::shared_ptr<const render::GeometrySummary> geometry;
        {
            QCODEX_MEASURE_SCOPE(Preview::SummarizeScene);
            if (!summarize_geometry(*prepared, geometry, operation_failure, stop)) {
                return false;
            }
        }
        std::size_t instances = 0;
        for (const auto &mesh : prepared->meshes) {
            if (!mesh.dynamic_capacity) {
                instances += mesh.placements->values().size();
            }
        }
        PreparedGeometry result;
        result.source = source;
        result.geometry = std::move(geometry);
        result.materials = std::move(prepared_materials);
        result.images = std::move(uploads);
        result.scene = std::move(prepared);
        if constexpr (std::is_same_v<Source, asset::SourceScene>) {
            result.scene_source = source;
            result.map_focus = map_focus(*result.scene, *result.geometry);
            for (const auto &mesh : result.scene->meshes) {
                if (mesh.material_diagnostic) {
                    const auto &code = mesh.material_diagnostic->code;
                    if (code == "dependency_index_incomplete" || code == "dependency_index_pending" ||
                        code == "dependency_index_stale") {
                        ++result.unindexed_meshes;
                    }
                }
            }
        } else {
            result.preview_source = source;
        }
        QCODEX_MEASURE_QUEUE(Preview::SceneVertices, result.geometry->vertex_count);
        QCODEX_MEASURE_QUEUE(Preview::SceneIndices, result.geometry->index_count);
        result.statistics.vertices = result.geometry->vertex_count;
        result.statistics.triangles = result.geometry->index_count / 3;
        result.statistics.instances = instances;
        for (std::size_t n = 0; n < scene.meshes.size(); ++n) {
            const auto material_slot = scene.meshes.slot(n);
            GeometrySlot slot{material_slot, std::uint32_t(n), source->asset.asset_id};
            if (result.materials->appearance) {
                const auto &bindings = result.materials->appearance->model_slots;
                const auto found = std::ranges::find(bindings, material_slot, &asset::ModelMaterialBinding::slot);
                if (found != bindings.end()) {
                    slot.material = found->material;
                }
            }
            slot.source_mesh = std::uint32_t(n);
            result.material_slots.push_back(std::move(slot));
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool prepare_map_geometry(const Snapshot &snapshot,
        const pipeline::Pipeline &backend,
        const render::Matrix &display,
        PreparedGeometry &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (const auto *scene = std::get_if<std::shared_ptr<const asset::SourceScene>>(&snapshot.source);
            scene && *scene) {
            return prepare_scene(*scene, backend, output, failure, stop, false, &display);
        }
        const auto *preview = std::get_if<std::shared_ptr<const asset::SourceGeometryPreview>>(&snapshot.source);
        if (!preview || !*preview) {
            failure = {"invalid_preview", "Expected a map scene for view selection"};
            return false;
        }
        return (*preview)->validate(failure) &&
            prepare_scene(*preview, backend, output, failure, stop, false, &display);
    }

    bool prepare_geometry(std::shared_ptr<const asset::SourceScene> source,
        const pipeline::Pipeline &backend,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        return prepare_scene(std::move(source), backend, operation_output, operation_failure, stop);
    }
    bool prepare_geometry(std::shared_ptr<const asset::SourceGeometryPreview> source,
        const pipeline::Pipeline &backend,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        bool neutral_inspection) {
        if (!source->validate(operation_failure)) {
            return false;
        }

        if (!source->scene.meshes.empty() || source->physics) {
            return prepare_scene(
                std::move(source), backend, operation_output, operation_failure, stop, neutral_inspection);
        }
        PreparedGeometry result;
        result.source = source;
        result.preview_source = std::move(source);
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::preview
