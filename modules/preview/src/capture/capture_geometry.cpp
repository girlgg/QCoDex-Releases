#include <qcodex/localization/message.hpp>
#include "capture_geometry.hpp"
#include <qcodex/preview/document.hpp>
#include <qcodex/pipeline/pipeline.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/preview/service.hpp>
#include "raw_outputs.hpp"
#include "capture_report.hpp"
#include <qcodex/preview/rendering.hpp>
#include <qcodex/preview/material_preparation.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
namespace qcodex::preview {
    bool isolated_bounds(const pipeline::SceneGeometry &geometry,
        std::optional<std::array<Vector3, 2>> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        Vector3 low(INFINITY, INFINITY, INFINITY), high(-INFINITY, -INFINITY, -INFINITY);
        bool any = false;
        const auto &display = geometry.display_model;
        const bool deformed_reference = std::ranges::any_of(geometry.reference_joints, [](const auto &joint) {
            return joint != render::identity_matrix;
        });
        for (const auto &mesh : geometry.meshes) {
            if (stop.stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (mesh.vertices.empty() || mesh.indices.empty()) {
                continue;
            }
            // 源顶点仍处在绑定姿态。组合场景已按共享参考姿态计算每个实例的包围盒。
            if (deformed_reference) {
                for (const auto &bounds : mesh.placements->placement_bounds()) {
                    if (stop.stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    const auto placed = render::placement_bounds(bounds, display);
                    for (int axis = 0; axis < 3; ++axis) {
                        low[axis] = std::min(low[axis], placed.min[axis]);
                        high[axis] = std::max(high[axis], placed.max[axis]);
                    }
                    any = true;
                }
                continue;
            }
            Vector3 local_low(INFINITY, INFINITY, INFINITY), local_high(-INFINITY, -INFINITY, -INFINITY);
            // 合并深度隔离后只裁剪索引。原始顶点缓冲中未引用的其他区段不参与取景。
            for (std::size_t n = 0; n < mesh.indices.size(); ++n) {
                if ((n & 4095) == 0) {
                    if (stop.stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }
                }
                const auto index = mesh.indices[n];
                if (index >= mesh.vertices.size()) {
                    operation_failure = {
                        "invalid_capture_geometry", "Isolated draw references a vertex outside its mesh"};
                    return false;
                }
                const auto position = mesh.vertices[index].position;
                for (int axis = 0; axis < 3; ++axis) {
                    const auto value = position[axis];
                    local_low[axis] = std::min(local_low[axis], value);
                    local_high[axis] = std::max(local_high[axis], value);
                }
            }
            for (const auto &instance : mesh.placements->values()) {
                if (stop.stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto transform = render::multiply(display, instance.transform);
                for (unsigned corner = 0; corner < 8; ++corner) {
                    const auto point = render::transform_point(transform,
                        {corner & 1 ? local_high.x() : local_low.x(),
                            corner & 2 ? local_high.y() : local_low.y(),
                            corner & 4 ? local_high.z() : local_low.z()});
                    for (int axis = 0; axis < 3; ++axis) {
                        low[axis] = std::min(low[axis], point[axis]);
                        high[axis] = std::max(high[axis], point[axis]);
                    }
                    any = true;
                }
            }
        }
        operation_output = any ? std::optional{std::array{low, high}} : std::nullopt;
        return true;
    }

    namespace {
        diagnostics::Failure invalid(localization::Text message) {
            return diagnostics::Failure{"invalid_capture_settings", message};
        }
        struct Leaf {
            const asset::SourceReceipt *source;
            const asset::AppearanceData *appearance;
            std::string asset_id;
            std::size_t first;
        };
        void append_override_report(const material::InstanceDesc &description,
            const std::string &logical_key,
            const std::string &asset,
            const material::Values &values,
            CaptureMaterialReport &report) {
            std::map<std::string, CaptureParameter, std::less<>> parameters;
            for (const auto &[name, value] : values) {
                std::visit([&](const auto &data) {
                    using Scalar = typename std::decay_t<decltype(data)>::value_type;
                    parameters[name] = {std::is_same_v<Scalar, float> ? "f32"
                            : std::is_same_v<Scalar, std::uint32_t>   ? "u32"
                                                                      : "i32",
                        data};
                }, value);
            }
            report.overrides.push_back(
                {logical_key, asset, description.algorithm, description.program, true, std::move(parameters)});
        }
        bool isolated_inputs(const pipeline::SceneGeometry &scene,
            const materials::PreparedMaterials &materials,
            std::string_view source_asset,
            glz::raw_json &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {

            std::vector<glz::raw_json> rows;
            for (const auto &mesh : scene.meshes) {
                if (mesh.indices.empty() || mesh.placements->values().empty()) {
                    continue;
                }
                std::array<float, 4> low, high;
                low.fill(std::numeric_limits<float>::infinity());
                high.fill(-std::numeric_limits<float>::infinity());
                std::array<float, 3> position_low, position_high;
                position_low.fill(std::numeric_limits<float>::infinity());
                position_high.fill(-std::numeric_limits<float>::infinity());
                std::size_t finite = 0, nonfinite = 0;
                for (std::size_t n = 0; n < mesh.indices.size(); ++n) {
                    if ((n & 4095) == 0) {
                        if ((stop).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }
                    }
                    if (mesh.indices[n] >= mesh.vertices.size()) {
                        operation_failure =
                            diagnostics::Failure{"invalid_content", "Isolated mesh index is outside its vertices"};
                        return false;
                    }
                    const auto &vertex = mesh.vertices[mesh.indices[n]];
                    const auto &color = vertex.color;
                    for (std::size_t lane = 0; lane < 3; ++lane) {
                        position_low[lane] = std::min(position_low[lane], vertex.position[lane]);
                        position_high[lane] = std::max(position_high[lane], vertex.position[lane]);
                    }
                    if (!std::ranges::all_of(color, [](float v) {
                        return std::isfinite(v);
                    })) {
                        ++nonfinite;
                        continue;
                    }
                    ++finite;
                    for (std::size_t lane = 0; lane < 4; ++lane) {
                        low[lane] = std::min(low[lane], color[lane]);
                        high[lane] = std::max(high[lane], color[lane]);
                    }
                }
                if (mesh.mesh >= materials.meshes.size()) {
                    operation_failure =
                        diagnostics::Failure{"invalid_content", "Isolated mesh is outside its prepared materials"};
                    return false;
                }
                const auto &selected = materials.meshes[mesh.mesh];
                glz::raw_json row;
                if (!capture_records::write(
                        glz::obj{"mesh",
                            mesh.mesh,
                            "lod",
                            mesh.lod_level,
                            "vertices",
                            mesh.vertices.size(),
                            "indices",
                            mesh.indices.size(),
                            "instances",
                            mesh.placements->values().size(),
                            "finite_color_samples",
                            finite,
                            "nonfinite_color_samples",
                            nonfinite,
                            "color_min",
                            finite ? std::optional(low) : std::nullopt,
                            "color_max",
                            finite ? std::optional(high) : std::nullopt,
                            "material_vertex_inputs_prepared",
                            selected.inputs_prepared,
                            "color_origin",
                            selected.inputs_prepared ? "prepared_material_vertex_inputs" : "preview_default",
                            "local_indexed_bounds",
                            std::array{position_low, position_high},
                            "first_instance_transform",
                            mesh.placements->values().front().transform},
                        row.str,
                        operation_failure)) {
                    return false;
                }
                rows.push_back(std::move(row));
            }
            return capture_records::write(
                glz::obj{"meshes",
                    rows,
                    "scope",
                    "Retained CPU vertex colors at indexed corners, before draw visibility and interpolation; not GPU readback or visible-fragment statistics",
                    "source_asset",
                    source_asset},
                operation_output.str,
                operation_failure);
        }
    } // namespace
    std::vector<render::MeshViewState> scene_object_states(const PreparedGeometry &geometry) {
        std::vector<render::MeshViewState> states;
        for (const auto &mesh : geometry.scene->meshes) {
            if (mesh.object_highlighted) {
                if (states.size() <= mesh.mesh) {
                    states.resize(std::size_t(mesh.mesh) + 1);
                }
                states[mesh.mesh].highlighted = true;
            }
        }
        return states;
    }

    /// @brief 每个可见文档只准备一次。附加来源共享同一份设置，整组准备后核对覆盖键唯一性。
    static bool prepare_capture_source(const preview::Snapshot &snapshot,
        const pipeline::Pipeline &backend,
        const CaptureSettings &settings,
        const catalog::Service *service,
        CaptureMaterialReport &report,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        std::vector<std::shared_ptr<const materials::Instance>> *raw_owners,
        const render::Matrix *display,
        bool additional,
        std::shared_ptr<const asset::AppearanceData> world_appearance) {
        QCODEX_MEASURE_SCOPE(Preview::PrepareCaptureGeometry);
        // 组合会拆成多个合法的单模型，必须在拆分来源之前核对整份请求的用途。
        if (backend.kind() == pipeline::Kind::bf && !accepts_geometry(snapshot, backend)) {
            operation_failure = {"bf_geometry_required", "BF requires native Frostbite sources for every part"};
            return false;
        }
        if (backend.kind() == pipeline::Kind::ff && !accepts_geometry(snapshot, backend)) {
            operation_failure = {"ff_geometry_required", "FF requires native Fastfile geometry for every source"};
            return false;
        }
        const bool assembly = !settings.scene.objects.empty();
        if (assembly && !settings.overrides.empty() && backend.kind() != pipeline::Kind::bf) {
            operation_failure = invalid("Scene material overrides require the BF pipeline");
            return false;
        }
        std::vector<Leaf> leaves;
        // 附加来源沿用整组材质编号，确保 prepared_sources 中的输入指向同一条来源记录。
        std::size_t count = report.materials.size();
        const auto register_source = [&](const auto &source) {
            const asset::SourceReceipt *receipt = source.get();
            if (std::ranges::find(leaves, receipt, &Leaf::source) != leaves.end()) {
                return;
            }
            const auto *appearance = [&]() -> const asset::AppearanceData * {
                using T = typename std::decay_t<decltype(source)>::element_type;
                if constexpr (std::is_same_v<T, const asset::SourceMaterial>) {
                    return &source->appearance;
                } else {
                    return source->appearance ? &*source->appearance : nullptr;
                }
            }();
            leaves.push_back({receipt, appearance, source->asset.asset_id, count});
            if (appearance) {
                count += appearance->materials.size();
            }
        };
        if (!std::visit([&](const auto &source) -> bool {
            using T = typename std::decay_t<decltype(source)>::element_type;
            if constexpr (std::is_same_v<T, const asset::SourceModel> || std::is_same_v<T, const asset::SourceScene> ||
                std::is_same_v<T, const asset::SourceGeometryPreview> ||
                std::is_same_v<T, const asset::SourceMaterial>) {
                register_source(source);
            } else if constexpr (std::is_same_v<T, const composition::ModelDocument>) {
                for (const auto &part : source->parts) {
                    part.visit(register_source);
                }
            } else if constexpr (std::is_same_v<T, const sequence::Scene>) {
                for (const auto &row : source->sources) {
                    for (const auto &part : row.model->parts) {
                        part.visit(register_source);
                    }
                }
            } else {
                operation_failure = diagnostics::Failure{"unsupported_capture",
                    qcodex::localization::message(
                        "message.capture-geometry.capture_requires_model_world_composition_or_editor_geometry")};
                return false;
            }
            return true;
        }, snapshot.source)) {
            return false;
        }

        if (settings.only_material && *settings.only_material >= count) {
            operation_failure = invalid(qcodex::localization::message(
                "message.capture-geometry.capture_material_isolation_id_is_outside_the_published_table"));
            return false;
        }
        std::map<const asset::SourceReceipt *, std::map<std::uint32_t, material::Values>> edits;
        for (const auto &leaf : leaves) {
            if (settings.identity && *settings.identity != leaf.source->identity) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.capture-geometry.capture_override_identity_differs_from_the_retained_source"));
                return false;
            }
            if (leaf.appearance) {
                for (std::size_t i = 0; i < leaf.appearance->materials.size(); ++i) {
                    report.materials.push_back({leaf.first + i,
                        leaf.appearance->materials[i].logical_key,
                        leaf.asset_id,
                        i,
                        leaf.source->input_sha256,
                        leaf.source->reader_revision,
                        leaf.source->adapter_revision});
                }
            }
        }
        for (const auto &[key, values] : settings.overrides) {
            const Leaf *match = nullptr;
            std::uint32_t index = 0;
            std::size_t found = 0;
            for (const auto &leaf : leaves) {
                if (leaf.appearance) {
                    for (std::size_t i = 0; i < leaf.appearance->materials.size(); ++i) {
                        if (leaf.appearance->materials[i].logical_key == key &&
                            (!settings.only_material || leaf.first + i == *settings.only_material)) {
                            match = &leaf;
                            index = std::uint32_t(i);
                            ++found;
                        }
                    }
                }
            }
            if (!found && assembly) {
                continue;
            }
            if (found != 1) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.capture-geometry.capture_material_key_must_match_exactly_one_retained_source_record"));
                return false;
            }
            edits[match->source][index] = values;
        }
        const Leaf *raw_leaf = nullptr;
        std::uint32_t raw_index = 0;
        if (settings.raw_outputs) {
            if (!raw_owners) {
                operation_failure = diagnostics::Failure{"invalid_capture_settings",
                    qcodex::localization::message("message.capture-geometry.raw_capture_has_no_output_owner_receiver")};
                return false;
            }
            raw_owners->clear();
            std::size_t matches = 0;
            for (const auto &leaf : leaves) {
                if (leaf.source->identity != settings.raw_outputs->identity) {
                    operation_failure = invalid(qcodex::localization::message(
                        "message.capture-geometry.raw_capture_identity_differs_from_the_retained_source"));
                    return false;
                }
                if (leaf.appearance && !settings.raw_outputs->owner.empty()) {
                    for (std::size_t i = 0; i < leaf.appearance->materials.size(); ++i) {
                        if (leaf.appearance->materials[i].logical_key == settings.raw_outputs->owner &&
                            (!settings.raw_outputs->owner_source_asset ||
                                leaf.asset_id == *settings.raw_outputs->owner_source_asset) &&
                            (!settings.only_material || leaf.first + i == *settings.only_material)) {
                            raw_leaf = &leaf;
                            raw_index = std::uint32_t(i);
                            ++matches;
                        }
                    }
                }
            }
            if (!settings.raw_outputs->owner.empty() && matches != 1) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.capture-geometry.raw_owner_key_must_match_exactly_one_retained_source_material"));
                return false;
            }
            if (raw_leaf) {
                report.raw_owner =
                    CaptureRawOwner{raw_leaf->first + raw_index, settings.raw_outputs->owner, raw_leaf->asset_id};
            }
        }
        for (const auto &leaf : leaves) {
            report.sources.push_back({leaf.asset_id,
                {leaf.source->identity.provider_id,
                    leaf.source->identity.family_id,
                    leaf.source->identity.format_version},
                leaf.source->input_sha256,
                leaf.source->reader_revision,
                leaf.source->adapter_revision});
        }
        const auto native = [&](const auto &source,
                                PreparedGeometry &operation_output,
                                diagnostics::Failure &operation_failure) -> bool {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            qcodex::preview::PreparedGeometry result;
            if (![&] {
                using T = typename std::decay_t<decltype(source)>::element_type;
                if constexpr (std::is_same_v<T, const asset::SourceGeometryPreview>) {
                    if (display) {
                        return prepare_map_geometry(snapshot, backend, *display, result, operation_failure, stop);
                    }
                    return prepare_geometry(source,
                        backend,
                        result,
                        operation_failure,
                        stop,
                        snapshot.request.previewer_id == "builtin.preview.surface_set");
                }
                if constexpr (std::is_same_v<T, const asset::SourceModel>) {
                    return prepare_geometry(source, backend, result, operation_failure, stop, world_appearance);
                }
                return prepare_geometry(source, backend, result, operation_failure, stop);
            }()) {
                return false;
            }
            if (const auto edit = edits.find(source.get()); edit != edits.end()) {
                if (!service || !result.materials || !result.materials->appearance) {
                    operation_failure = invalid(qcodex::localization::message(
                        "message.capture-geometry.capture_material_source_preparation_is_unavailable"));
                    return false;
                }
                MaterialPreparation prepared;
                if (!prepare_material_update(Source{source},
                        result,
                        result.materials->appearance,
                        edit->second,
                        *service,
                        backend,
                        prepared,
                        operation_failure,
                        stop)) {
                    return false;
                }
                const auto current = prepared.geometry.materials;
                for (const auto &[index, values] : edit->second) {
                    const auto &data = result.materials->appearance->materials.at(index);
                    const auto &projection = prepared.previews.at(index);
                    for (const auto &mesh : current->meshes) {
                        if (mesh.material == index && !mesh.placements.empty() && !mesh.inputs_prepared) {
                            operation_failure = diagnostics::Failure{"material_resolution_failed",
                                mesh.diagnostic
                                    ? mesh.diagnostic->message
                                    : qcodex::localization::message(
                                          "message.capture-geometry.edited_material_inputs_were_not_prepared")};
                            return false;
                        }
                    }
                    append_override_report(
                        projection->instance, data.logical_key, source->asset.asset_id, values, report);
                }
                result = std::move(prepared.geometry);
            }
            const auto leaf =
                std::ranges::find(leaves, static_cast<const asset::SourceReceipt *>(source.get()), &Leaf::source);
            if (result.materials && result.images) {
                glz::raw_json inputs;
                if (!capture_input_provenance(*result.materials,
                        *result.images,
                        leaf->first,
                        source->asset.asset_id,
                        inputs,
                        operation_failure,
                        stop)) {
                    return false;
                }
                if (!report.prepared_sources) {
                    report.prepared_sources.emplace();
                }
                report.prepared_sources->push_back(std::move(inputs));
            }
            if (settings.only_material && result.scene) {
                auto scene = std::make_shared<pipeline::SceneGeometry>(*result.scene);
                std::vector<std::uint8_t> selected(result.materials->meshes.size());
                for (const auto &mesh : scene->meshes) {
                    if (mesh.mesh >= result.materials->meshes.size()) {
                        operation_failure =
                            diagnostics::Failure{"invalid_content", "Isolated mesh is outside its prepared materials"};
                        return false;
                    }
                    const auto material = result.materials->meshes[mesh.mesh].material;
                    selected[mesh.mesh] = material && leaf->first + *material == *settings.only_material;
                }
                scene->material_isolated = true;
                if (scene->pipeline &&
                    !scene->pipeline->include_isolated_draws(
                        *scene, *result.materials, selected, operation_failure, stop)) {
                    return false;
                }
                std::erase_if(scene->meshes, [&](const auto &mesh) {
                    return !selected[mesh.mesh];
                });
                glz::raw_json inputs;
                if (!isolated_inputs(
                        *scene, *result.materials, source->asset.asset_id, inputs, operation_failure, stop)) {
                    return false;
                }
                if (!report.isolated_geometry) {
                    report.isolated_geometry.emplace();
                }
                report.isolated_geometry->push_back(std::move(inputs));
                result.scene = std::move(scene);
            }
            if (!source->lease->verify(operation_failure)) {
                return false;
            }

            operation_output = std::move(result);
            return true;
        };
        std::map<const asset::SourceReceipt *, PreparedGeometry> known;
        const auto model = [&](const auto &source,
                               PreparedGeometry &operation_output,
                               diagnostics::Failure &operation_failure) -> bool {
            auto it = known.find(source.get());
            if (it == known.end()) {
                PreparedGeometry read_1;
                if (!native(source, read_1, operation_failure)) {
                    return false;
                }
                it = known.emplace(source.get(), std::move(read_1)).first;
            }
            operation_output = it->second;
            return true;
        };
        PreparedGeometry result;
        if (!std::visit([&](const auto &source) -> bool {
            using T = typename std::decay_t<decltype(source)>::element_type;
            if constexpr (std::is_same_v<T, const asset::SourceModel> || std::is_same_v<T, const asset::SourceScene> ||
                std::is_same_v<T, const asset::SourceGeometryPreview>) {
                PreparedGeometry read_1;
                if (!native(source, read_1, operation_failure)) {
                    return false;
                }
                result = std::move(read_1);
                return true;

            } else if constexpr (std::is_same_v<T, const asset::SourceMaterial>) {
                MaterialPrimitiveRequest request;
                request.source = source;
                request.receipt = source;
                request.appearance = std::shared_ptr<const asset::AppearanceData>(source, &source->appearance);
                request.material = source->material;
                const auto edits_for_source = edits.find(source.get());
                if (edits_for_source != edits.end() && !edits_for_source->second.empty()) {
                    const auto edit = edits_for_source->second.find(source->material);
                    if (edit == edits_for_source->second.end() || edits_for_source->second.size() != 1) {
                        operation_failure =
                            invalid("A material primitive can override only its retained source material");
                        return false;
                    }
                    request.overrides = edit->second;
                } else if (source->material < source->appearance.materials.size()) {
                    const auto &material = source->appearance.materials[source->material];
                    if (material.adaptation && material.adaptation->selected < material.adaptation->candidates.size()) {
                        request.edited = material.adaptation->candidates[material.adaptation->selected].instance;
                    }
                }
                MaterialPrimitivePreparation primitive;
                if (!prepare_material_primitive_source(request, service, backend, primitive, operation_failure, stop)) {
                    return false;
                }
                result = std::move(primitive.geometry);
                if (request.overrides) {
                    append_override_report(result.materials->materials.front().instance->description,
                        source->appearance.materials[source->material].logical_key,
                        source->asset.asset_id,
                        *request.overrides,
                        report);
                }
                result.statistics.vertices = result.geometry->vertex_count;
                result.statistics.triangles = result.geometry->index_count / 3;
                result.statistics.instances = 1;
                glz::raw_json inputs;
                const auto leaf =
                    std::ranges::find(leaves, static_cast<const asset::SourceReceipt *>(source.get()), &Leaf::source);
                if (!capture_input_provenance(*result.materials,
                        *result.images,
                        leaf->first,
                        source->asset.asset_id,
                        inputs,
                        operation_failure,
                        stop)) {
                    return false;
                }
                if (!report.prepared_sources) {
                    report.prepared_sources.emplace();
                }
                report.prepared_sources->push_back(std::move(inputs));
                return true;
            } else if constexpr (std::is_same_v<T, const composition::ModelDocument>) {
                std::vector<PreparedGeometry> parts;
                for (const auto &part : source->parts) {
                    if (part.placement_error) {
                        PreparedGeometry missing;
                        missing.source = part.receipt();
                        if (part.preview) {
                        }
                        parts.push_back(std::move(missing));
                    } else {
                        PreparedGeometry read_2;
                        if (!part.visit([&](const auto &input) {
                            return model(input, read_2, operation_failure);
                        })) {
                            return false;
                        }
                        parts.push_back(std::move(read_2));
                    }
                }
                qcodex::preview::PreparedGeometry assembled;
                if (!assemble_composition_geometry(source, parts, assembled, operation_failure, stop)) {
                    return false;
                }
                result = std::move(assembled);
                return true;

            } else if constexpr (std::is_same_v<T, const sequence::Scene>) {
                std::vector<std::vector<PreparedGeometry>> parts;
                for (const auto &row : source->sources) {
                    auto &values = parts.emplace_back();
                    for (const auto &part : row.model->parts) {
                        PreparedGeometry read_3;
                        if (!part.visit([&](const auto &input) {
                            return model(input, read_3, operation_failure);
                        })) {
                            return false;
                        }
                        values.push_back(std::move(read_3));
                    }
                }
                qcodex::preview::PreparedGeometry assembled;
                if (!prepare_sequence_geometry(*source, parts, assembled, operation_failure, stop)) {
                    return false;
                }
                result = std::move(assembled);
                return true;

            } else {
                operation_failure = diagnostics::Failure{"unsupported_capture",
                    qcodex::localization::message("message.capture-geometry.capture_requires_geometry")};
                return false;
            }
        }, snapshot.source)) {
            return false;
        }
        if (!result.scene) {
            operation_failure = diagnostics::Failure{"geometry_unavailable", "The prepared source has no geometry"};
            return false;
        }
        if (assembly && !additional) {
            if (settings.raw_outputs && backend.kind() != pipeline::Kind::bf) {
                operation_failure = invalid("Raw scene assembly requires the BF pipeline");
                return false;
            }
            std::map<std::string, PreparedGeometry> sources;
            const auto anchor = std::ranges::find(settings.scene.objects, true, &asset::SceneObject::visible);
            if (anchor != settings.scene.objects.end() && anchor->source.empty() && result.scene &&
                result.scene->map_scene && result.materials) {
                world_appearance = result.materials->appearance;
            }
            for (const auto &object : settings.scene.objects) {
                if (!object.visible || object.source.empty() || sources.contains(object.source)) {
                    continue;
                }
                Document document;
                std::filesystem::path path;
                if (!io::decode_path(object.source, path, operation_failure) ||
                    !read_document(path, document, operation_failure, stop) ||
                    !verify_source(document.snapshot->source, operation_failure)) {
                    return false;
                }
                auto &part = sources[object.source];
                if (!prepare_capture_source(*document.snapshot,
                        backend,
                        settings,
                        service,
                        report,
                        part,
                        operation_failure,
                        stop,
                        raw_owners,
                        nullptr,
                        true,
                        world_appearance)) {
                    return false;
                }
                result.scene_sources.push_back(document.snapshot);
            }
            for (const auto &[key, values] : settings.overrides) {
                if (std::ranges::count(report.materials, key, &CaptureSourceMaterial::logical_key) != 1 ||
                    std::ranges::count(report.overrides, key, &CaptureOverride::logical_key) != 1) {
                    operation_failure = invalid(qcodex::localization::message(
                        "message.capture-geometry.capture_material_key_must_match_exactly_one_retained_source_record"));
                    return false;
                }
            }
            if (!assemble_scene(settings.scene, sources, result, operation_failure, stop) ||
                !result.verify_scene_sources(operation_failure)) {
                return false;
            }
        }
        if (const auto &dismemberment = settings.dismemberment) {
            const auto &selected_model = result.model_source;
            if (!selected_model || selected_model->asset.asset_id != dismemberment->asset ||
                selected_model->identity.family_id != "fastfile" || selected_model->identity.format_version != "25" ||
                !selected_model->model.skeleton || !selected_model->model.skeleton->bind_pose_verified) {
                operation_failure = invalid("Dismemberment requires the named FF25 model and its verified skeleton");
                return false;
            }
            const auto &bones = selected_model->model.skeleton->bones;
            if (dismemberment->groups.empty() || dismemberment->groups.size() > 255) {
                operation_failure = invalid("Dismemberment requires between 1 and 255 bone groups");
                return false;
            }
            pipeline::PreparedDismemberment prepared;
            prepared.detached = dismemberment->detached;
            prepared.weight_blend = dismemberment->weight_blend;
            prepared.bone_groups.assign(bones.size(), 255);
            for (const auto &group : dismemberment->groups) {
                const auto compensation = group.compensation_bone.value_or(group.point_bone);
                if (group.bones.empty() || group.point_bone >= bones.size() || compensation >= bones.size()) {
                    operation_failure = invalid("Dismemberment group has an invalid point bone or empty membership");
                    return false;
                }
                for (const auto bone : group.bones) {
                    if (bone >= bones.size() || prepared.bone_groups[bone] != 255) {
                        operation_failure =
                            invalid("Dismemberment bone index is invalid or belongs to multiple groups");
                        return false;
                    }
                    prepared.bone_groups[bone] = static_cast<std::uint32_t>(prepared.points.size());
                }
                prepared.points.push_back(
                    {compensation, group.point_bone, bones[group.point_bone].reference_world.translation});
            }
            auto scene = std::make_shared<pipeline::SceneGeometry>(*result.scene);
            bool grouped_surface = false;
            for (auto &mesh : scene->meshes) {
                if (mesh.mesh >= selected_model->model.meshes.size()) {
                    operation_failure = invalid("Dismemberment mesh does not match the selected model geometry");
                    return false;
                }
                const auto &source_mesh = selected_model->model.meshes[mesh.mesh];
                const auto &skin = source_mesh.skin;
                if (!skin || skin->reference_pose_only || skin->source_influence_counts().empty()) {
                    continue;
                }
                if (skin->source_influence_counts().size() != source_mesh.positions.size()) {
                    operation_failure = invalid("Dismemberment requires the original influence counts");
                    return false;
                }
                mesh.frame_deformation = std::shared_ptr<const asset::SkinWeights>(selected_model, &*skin);
                grouped_surface = true;
            }
            if (!grouped_surface) {
                operation_failure = invalid("Dismemberment requires a verified grouped surface at the selected LOD");
                return false;
            }
            scene->dismemberment = std::move(prepared);
            result.scene = std::move(scene);
        }
        if (raw_leaf) {
            // Use the same first indexed-mesh/instance ordering as the scene recipe.
            // Preserve every matching source row rather than guessing through aliases.
            // 组合的 source 是首部件收据；逐网格来源仍由 material_slots 保留。
            const bool single_source_geometry = result.source && !result.composition_source;
            report.render_materials.emplace();
            std::map<const materials::Instance *, std::size_t> render_ids;
            for (const auto &mesh : result.scene->meshes) {
                if (!mesh.vertices.empty() && !mesh.indices.empty()) {
                    const auto [entry, inserted] = render_ids.emplace(mesh.material.get(), render_ids.size());
                    if (inserted) {
                        report.render_materials->push_back({entry->second, {}});
                    }
                    std::string asset_id;
                    std::optional<std::uint32_t> material;
                    if (single_source_geometry) {
                        const auto leaf = std::ranges::find(leaves, result.source.get(), &Leaf::source);
                        if (leaf != leaves.end()) {
                            asset_id = leaf->asset_id;
                        }
                        material = result.materials->meshes.at(mesh.mesh).material;
                    } else {
                        const auto row = std::ranges::find(result.material_slots, mesh.mesh, &GeometrySlot::mesh);
                        if (row != result.material_slots.end()) {
                            asset_id = row->asset;
                            material = row->material;
                        }
                    }
                    auto &sources = report.render_materials->at(entry->second).source_materials;
                    if (material) {
                        for (const auto &source : report.materials) {
                            if (source.source_asset == asset_id && source.local_material == *material &&
                                std::find(sources.begin(), sources.end(), source) == sources.end()) {
                                sources.push_back(source);
                            }
                        }
                    }
                }
            }
            for (const auto &mesh : result.scene->meshes) {
                bool selected = false;
                if (single_source_geometry) {
                    selected = result.source.get() == raw_leaf->source &&
                        result.materials->meshes.at(mesh.mesh).material == raw_index;
                } else {
                    const auto row = std::ranges::find(result.material_slots, mesh.mesh, &GeometrySlot::mesh);
                    selected = row != result.material_slots.end() && row->asset == raw_leaf->asset_id &&
                        row->material == raw_index;
                }
                if (selected && !mesh.indices.empty() &&
                    std::ranges::find(*raw_owners, mesh.material) == raw_owners->end()) {
                    raw_owners->push_back(mesh.material);
                }
            }
            if (raw_owners->empty()) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.capture-geometry.raw_owner_has_no_indexed_geometry_after_capture_isolation"));
                return false;
            }
        }
        operation_output = std::move(result);
        return true;
    }
    bool prepare_capture_geometry(const preview::Snapshot &snapshot,
        const pipeline::Pipeline &backend,
        const CaptureSettings &settings,
        const catalog::Service *service,
        CaptureMaterialReport &report,
        PreparedGeometry &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        std::vector<std::shared_ptr<const materials::Instance>> *raw_owners,
        const render::Matrix *display) {
        CaptureMaterialReport prepared;
        prepared.only_material = settings.only_material;
        if (!prepare_capture_source(snapshot,
                backend,
                settings,
                service,
                prepared,
                operation_output,
                operation_failure,
                stop,
                raw_owners,
                display,
                false,
                {})) {
            return false;
        }
        report = std::move(prepared);
        return true;
    }
} // namespace qcodex::preview
