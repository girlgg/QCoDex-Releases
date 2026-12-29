#include <qcodex/preview/rendering.hpp>
#include <qcodex/preview/service.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <algorithm>
#include <limits>
#include <chrono>
#include <map>
#include <numeric>
namespace qcodex::preview {
    bool accepts_geometry(const Snapshot &snapshot, const pipeline::Pipeline &backend) {
        const auto composition_ready = [&](const composition::ModelDocument &model) {
            return !model.parts.empty() && std::ranges::all_of(model.parts, [&](const auto &part) {
                auto receipt = part.receipt();
                return receipt && backend.accepts_geometry(*receipt);
            });
        };
        return std::visit([&](const auto &source) {
            using T = typename std::decay_t<decltype(source)>::element_type;
            if (!source) {
                return false;
            }
            if constexpr (std::is_same_v<T, const asset::SourceModel> || std::is_same_v<T, const asset::SourceScene> ||
                std::is_same_v<T, const asset::SourceGeometryPreview>) {
                return backend.accepts_geometry(*source);
            } else if constexpr (std::is_same_v<T, const asset::SourceMaterial>) {
                return backend.kind() == pipeline::Kind::bf && backend.accepts_geometry(*source);
            } else if constexpr (std::is_same_v<T, const composition::ModelDocument>) {
                return composition_ready(*source);
            } else if constexpr (std::is_same_v<T, const sequence::Scene>) {
                return !source->sources.empty() && std::ranges::all_of(source->sources, [&](const auto &item) {
                    return item.model && composition_ready(*item.model);
                });
            }
            return false;
        }, snapshot.source);
    }

    bool PreparedGeometry::verify_scene_sources(diagnostics::Failure &failure) const {
        for (const auto &[index, lease] : map_image_leases) {
            if (!lease->verify(failure)) {
                return false;
            }
        }
        for (const auto &lease : residency_leases) {
            if (!lease->verify(failure)) {
                return false;
            }
        }
        for (const auto &snapshot : scene_sources) {
            if (!verify_source(snapshot->source, failure)) {
                return false;
            }
        }
        return true;
    }

    bool summarize_geometry(const pipeline::SceneGeometry &scene,
        std::shared_ptr<const render::GeometrySummary> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        auto result = std::make_shared<render::GeometrySummary>();
        result->display_model = scene.display_model;
        render::SpatialBounds overall{{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
        bool any = false;
        const auto include = [](render::SpatialBounds &bounds, const render::Point3 &p) {
            for (std::size_t a = 0; a < 3; ++a) {
                bounds.min[a] = std::min(bounds.min[a], p[a]);
                bounds.max[a] = std::max(bounds.max[a], p[a]);
            }
        };
        const auto transformed = [](const render::Matrix &m, const render::Point3 &p) {
            render::Point3 out{};
            for (std::size_t a = 0; a < 3; ++a) {
                out[a] = m[12 + a] + m[a] * p[0] + m[4 + a] * p[1] + m[8 + a] * p[2];
            }
            return out;
        };
        for (const auto &mesh : scene.meshes) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            result->vertex_count += mesh.vertices.size();
            result->index_count += mesh.indices.size();
            render::GeometryDrawSummary draw;
            draw.state_key = mesh.mesh;
            // 动态实例的单位放置只描述缓冲布局。独立预览使用模拟得到的运动范围。
            if (!mesh.dynamic_capacity && !mesh.vertices.empty() && !mesh.indices.empty()) {
                auto local = mesh.vertices.bounds();
                if (!local) {
                    local.emplace();
                    local->min = {INFINITY, INFINITY, INFINITY};
                    local->max = {-INFINITY, -INFINITY, -INFINITY};
                    std::size_t n = 0;
                    for (const auto &vertex : mesh.vertices) {
                        if ((n++ & 4095) == 0) {
                            if ((stop).stop_requested()) {
                                operation_failure = diagnostics::cancellation_failure();
                                return false;
                            }
                        }
                        include(*local, vertex.position);
                    }
                }
                render::SpatialBounds bounds{{INFINITY, INFINITY, INFINITY}, {-INFINITY, -INFINITY, -INFINITY}};
                for (const auto &instance : mesh.placements->values()) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    for (unsigned corner = 0; corner < 8; ++corner) {
                        render::Point3 p{};
                        for (std::size_t a = 0; a < 3; ++a) {
                            p[a] = (corner & (1u << a)) ? local->max[a] : local->min[a];
                        }
                        include(bounds, transformed(scene.display_model, transformed(instance.transform, p)));
                    }
                }
                if (!mesh.placements->values().empty()) {
                    draw.view_bounds = bounds;
                    include(overall, bounds.min);
                    include(overall, bounds.max);
                    any = true;
                }
            }
            result->draws.push_back(std::move(draw));
        }
        if (scene.effect_bounds) {
            const auto effect = render::placement_bounds(*scene.effect_bounds, scene.display_model);
            include(overall, effect.min);
            include(overall, effect.max);
            any = true;
        }
        if (!any && scene.effects && scene.effects->preview_bounds) {
            for (const auto &point : *scene.effects->preview_bounds) {
                include(overall, transformed(scene.display_model, point));
            }
            any = true;
        }
        if (!any && scene.collision && !scene.collision->vertices.empty()) {
            for (const auto &point : scene.collision->vertices) {
                include(overall, transformed(scene.display_model, point));
            }
            any = true;
        }
        if (!any && scene.skeleton.bounds) {
            for (unsigned corner = 0; corner < 8; ++corner) {
                render::Point3 p{};
                for (std::size_t a = 0; a < 3; ++a) {
                    p[a] = (corner & (1u << a)) ? scene.skeleton.bounds->max[a] : scene.skeleton.bounds->min[a];
                }
                include(overall, transformed(scene.display_model, p));
            }
            any = true;
        }
        if (any) {
            result->bounds = std::array{overall.min, overall.max};
        }
        operation_output = std::shared_ptr<const render::GeometrySummary>(std::move(result));
        return true;
    }

    bool prepare_geometry(std::shared_ptr<const asset::SourceModel> source,
        const pipeline::Pipeline &backend,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        std::shared_ptr<const asset::AppearanceData> world_appearance) {
        using Clock = std::chrono::steady_clock;
        const auto started = Clock::now();
        const auto &ref = source->asset;
        auto model = std::shared_ptr<const asset::ModelGeometry>(source, &source->model);
        const pipeline::SceneInput input{source, false, std::move(world_appearance)};
        materials::PreparedMaterials material_inputs;
        if (!backend.prepare_materials(input, material_inputs, operation_failure, stop)) {
            return false;
        }
        auto prepared_materials = std::make_shared<materials::PreparedMaterials>(std::move(material_inputs));
        const auto materials_ready = Clock::now();
        qcodex::materials::PreparedImageUploads read_2;
        if (!materials::prepare_images(*prepared_materials, ref.asset_id, read_2, operation_failure, stop)) {
            return false;
        }
        auto uploads = std::make_shared<materials::PreparedImageUploads>(std::move(read_2));
        const auto images_ready = Clock::now();
        auto scene = std::make_shared<pipeline::SceneGeometry>();
        if (!backend.project(
                input.source, *prepared_materials, render::identity_matrix, *scene, operation_failure, stop)) {
            return false;
        }
        std::array<double, 3> minimum{INFINITY, INFINITY, INFINITY}, maximum{-INFINITY, -INFINITY, -INFINITY};
        std::size_t vertices = 0, triangles = 0, restricted = 0;
        for (const auto &mesh : model->meshes) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            vertices += mesh.positions.size();
            triangles += mesh.faces().size();
            if (mesh.skin && mesh.skin->reference_pose_only) {
                ++restricted;
            }
            for (const auto &v : mesh.positions) {
                for (std::size_t a = 0; a < 3; ++a) {
                    minimum[a] = (std::min)(minimum[a], double(v[a]));
                    maximum[a] = (std::max)(maximum[a], double(v[a]));
                }
            }
        }
        if (vertices > UINT32_MAX || triangles > UINT32_MAX / 3) {
            operation_failure = diagnostics::Failure{"resource_limit",
                qcodex::localization::message(
                    "message.geometry-preview.model_geometry_exceeds_the_viewport_index_range")};
            return false;
        }
        render::SpatialBounds source_bounds;
        for (std::size_t a = 0; a < 3; ++a) {
            source_bounds.min[a] = static_cast<float>(minimum[a]);
            source_bounds.max[a] = static_cast<float>(maximum[a]);
        }
        if (!vertices && scene->skeleton.bounds) {
            source_bounds = *scene->skeleton.bounds;
        }
        const auto normalized = render::display_normalization(source_bounds);
        if ((vertices || scene->skeleton.bounds) && !normalized) {
            operation_failure = diagnostics::Failure{"geometry_unavailable",
                qcodex::localization::message("message.geometry-preview.model_has_no_finite_positive_display_bounds")};
            return false;
        }
        std::shared_ptr<const render::GeometrySummary> geometry;
        if (!summarize_geometry(*scene, geometry, operation_failure, stop)) {
            return false;
        }
        PreparedGeometry result;
        result.source = source;
        result.geometry = std::move(geometry);
        result.materials = std::move(prepared_materials);
        result.images = std::move(uploads);
        result.scene = std::move(scene);
        result.model_source = source;
        for (std::size_t n = 0; n < model->meshes.size(); ++n) {
            const auto &mesh = model->meshes[n];
            GeometrySlot row{mesh.material_slot, std::uint32_t(n), ref.asset_id, {}, model->selected_lod};
            if (result.materials->appearance) {
                const auto &bindings = result.materials->appearance->model_slots;
                const auto found = std::ranges::find(bindings, mesh.material_slot, &asset::ModelMaterialBinding::slot);
                if (found != bindings.end()) {
                    row.material = found->material;
                }
            }
            row.source_mesh = std::uint32_t(n);
            result.material_slots.push_back(std::move(row));
        }
        const auto milliseconds = [](auto duration) {
            return std::chrono::duration<double, std::milli>(duration).count();
        };
        result.statistics = {vertices,
            triangles,
            restricted,
            0,
            {milliseconds(materials_ready - started),
                milliseconds(images_ready - materials_ready),
                milliseconds(Clock::now() - images_ready)}};
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::preview
