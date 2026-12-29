#include <qcodex/localization/message.hpp>
#include "scan_detail.hpp"
#include <qcodex/application/materials.hpp>
#include <qcodex/preview/document.hpp>
#include <qcodex/preview/media_previewer.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <array>
#include <set>

namespace qcodex::application {
    bool inspect_material(const materials::Compiler &compiler,
        const material::InstanceDesc &instance,
        MaterialInspection &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        materials::ProgramKey key;
        MaterialInspection result;
        if (!compiler.select(instance.algorithm, instance.program, instance.params, key, failure) ||
            !compiler.compose(key, result.program, failure, stop)) {
            return false;
        }
        for (const auto &input : result.program->instance_schema.textures) {
            if (const auto binding = instance.textures.find(input.name); binding != instance.textures.end()) {
                result.image_inputs[binding->second.image].push_back(input.name);
            }
        }
        output = std::move(result);
        return true;
    }

    namespace {
        using material_scan::Geometry;
        using namespace material_scan;
        using Materials = std::vector<Material>;
        bool scan_preview_snapshot(const materials::Compiler &,
            const preview::Snapshot &,
            Materials &,
            diagnostics::Failure &,
            std::stop_token);
        using PlacementCounts = std::vector<std::pair<std::uint64_t, std::uint64_t>>;
        bool geometry(const asset::AppearanceData &appearance,
            asset::MeshView meshes,
            const PlacementCounts &placements,
            std::vector<Geometry> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            std::vector<Geometry> counts(appearance.materials.size());
            for (std::size_t index = 0; index < meshes.size(); ++index) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                const auto &mesh = meshes[index];
                const auto binding =
                    std::ranges::find(appearance.model_slots, meshes.slot(index), &asset::ModelMaterialBinding::slot);
                if (binding == appearance.model_slots.end()) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.document-scan.mesh_material_slot_is_outside_its_appearance")};
                    return false;
                }
                if (!binding->material) {
                    continue;
                }
                if (*binding->material >= counts.size()) {
                    operation_failure = diagnostics::Failure{"invalid_content",
                        qcodex::localization::message(
                            "message.document-scan.mesh_material_reference_is_outside_its_appearance")};
                    return false;
                }
                auto &count = counts[*binding->material];
                const auto triangles = static_cast<std::uint64_t>(mesh.faces().size());
                if (index >= placements.size()) {
                    operation_failure =
                        diagnostics::Failure{"invalid_content", "Mesh placement counts differ from geometry"};
                    return false;
                }
                const auto [instances, all_lod_instances] = placements[index];
                if (!material_scan::add_count(count.mesh_count, 1, operation_failure)) {
                    return false;
                }

                if (!material_scan::add_count(count.triangles, triangles, operation_failure)) {
                    return false;
                }

                if (!material_scan::add_count(count.mesh_instances, instances, operation_failure)) {
                    return false;
                }

                std::uint64_t read_1;
                if (!material_scan::multiply_count(triangles, instances, read_1, operation_failure)) {
                    return false;
                }
                if (!material_scan::add_count(count.instanced_triangles, read_1, operation_failure)) {
                    return false;
                }

                if (!material_scan::add_count(count.all_lod_mesh_instances, all_lod_instances, operation_failure)) {
                    return false;
                }

                std::uint64_t read_2;
                if (!material_scan::multiply_count(triangles, all_lod_instances, read_2, operation_failure)) {
                    return false;
                }
                if (!material_scan::add_count(count.all_lod_instanced_triangles, read_2, operation_failure)) {
                    return false;
                }
            }
            operation_output = std::move(counts);
            return true;
        }
        bool scene_placement_counts(const asset::SceneGeometry &scene,
            PlacementCounts &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            if (!scene.validate(operation_failure)) {
                return false;
            }

            PlacementCounts placements(scene.meshes.size());
            for (const auto &instance : scene.instances) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                auto &count = placements.at(instance.mesh_index);
                if (!material_scan::add_count(count.first, 1, operation_failure)) {
                    return false;
                }

                if (!material_scan::add_count(count.second, 1, operation_failure)) {
                    return false;
                }
            }
            std::vector<std::uint64_t> model_counts(scene.models.size());
            for (const auto &instance : scene.model_instances) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                if (!material_scan::add_count(model_counts.at(instance.model_index), 1, operation_failure)) {
                    return false;
                }
            }
            for (std::size_t index = 0; index < scene.models.size(); ++index) {
                const auto &model = scene.models[index];
                const auto first = std::ranges::find_if(model.lods, [](const auto &lod) {
                    return !lod.meshes.empty();
                });
                for (auto level = model.lods.begin(); level != model.lods.end(); ++level) {
                    for (const auto mesh : level->meshes) {
                        if ((stop).stop_requested()) {
                            operation_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        auto &count = placements.at(mesh);
                        if (level == first) {
                            if (!material_scan::add_count(count.first, model_counts[index], operation_failure)) {
                                return false;
                            }
                        }
                        if (!material_scan::add_count(count.second, model_counts[index], operation_failure)) {
                            return false;
                        }
                    }
                }
            }
            operation_output = std::move(placements);
            return true;
        }
        bool inspection(const asset::AppearanceData &appearance,
            std::uint32_t index,
            Inspection &output,
            diagnostics::Failure &failure) {
            if (index >= appearance.materials.size()) {
                failure = {"invalid_content", "Material inspection index is outside its appearance"};
                return false;
            }
            const auto &text = appearance.materials[index].inspection_json;
            return read_inspection(
                text.empty() ? std::string_view{"{\"status\":\"not_requested\"}"} : text, output, failure);
        }
        bool scan_appearance(const materials::Compiler &compiler,
            const asset::AppearanceData &appearance,
            std::span<const Geometry> counts,
            std::string_view basis,
            Materials &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            const asset::SourceMaterial *standalone = nullptr) {
            Materials rows;
            for (std::uint32_t index = 0; index < appearance.materials.size(); ++index) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                Inspection fields;
                if (standalone && index == standalone->material && !standalone->inspection_json.empty()) {
                    Inspection read_1;
                    if (!read_inspection(standalone->inspection_json, read_1, operation_failure)) {
                        return false;
                    }
                    fields = std::move(read_1);
                } else {
                    Inspection read_2;
                    if (!inspection(appearance, index, read_2, operation_failure)) {
                        return false;
                    }
                    fields = std::move(read_2);
                }
                Material row;
                if (!material_scan::scan_material(compiler, appearance, index, fields, row, operation_failure, stop)) {
                    return false;
                }
                static_cast<Geometry &>(row) = counts[index];
                row.geometry_basis = basis;
                rows.push_back(std::move(row));
            }
            operation_output = std::move(rows);
            return true;
        }
        /** @brief 保留预览提供方逐表面发布的材质准备失败，同时保留已完成的程序编译事实。 */
        template<class Source>
        bool report_surface_material_failures(const Source &source,
            asset::MeshView meshes,
            Materials &rows,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            struct Slot {
                const asset::ModelMaterialBinding *binding;
                bool reported = false;
            };
            std::map<std::uint32_t, Slot> slots;
            for (const auto &binding : source.appearance->model_slots) {
                slots.try_emplace(binding.slot, Slot{&binding});
            }
            std::vector<std::uint64_t> blocked(rows.size());
            const auto report = [&](const Slot &slot, const asset::DataDiagnostic &issue, SurfaceLocation location) {
                const auto index = slot.binding->material;
                if (!index || *index >= rows.size()) {
                    return true;
                }
                auto &row = rows[*index];
                if (row.error && row.validation_stage != "geometry_inputs_failed") {
                    return true;
                }
                Diagnostic problem;
                if (!diagnostic(issue, problem, failure)) {
                    return false;
                }
                row.issues.push_back({"error",
                    "geometry_inputs",
                    problem.code,
                    "required_geometry_or_instance_input",
                    problem.message,
                    std::move(location)});
                if (!row.error) {
                    row.error = std::move(problem);
                    row.status = "error";
                    row.validation_stage = "geometry_inputs_failed";
                }
                if (++blocked[*index] == row.mesh_count && row.support_state) {
                    row.support_state = "partial_blocked";
                }
                return true;
            };
            if constexpr (requires { source.coverage; }) {
                for (const auto &unit : source.coverage.units) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    if (unit.capability != "material_source" || !unit.diagnostic || !unit.material_slot) {
                        continue;
                    }
                    const auto it = slots.find(*unit.material_slot);
                    if (it == slots.end()) {
                        continue;
                    }
                    it->second.reported = true;
                    if (!report(it->second,
                            *unit.diagnostic,
                            {unit.asset.asset_id,
                                unit.asset.source_revision,
                                unit.lod,
                                unit.surface,
                                unit.material_slot})) {
                        return false;
                    }
                }
            }
            // 部分来源只在绑定上发布错误。按实际网格计数，避免将未使用的材质槽计作失败。
            for (std::size_t i = 0; i < meshes.size(); ++i) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                const auto slot = meshes.slot(i);
                const auto it = slots.find(slot);
                if (it == slots.end() || it->second.reported || !it->second.binding->diagnostic) {
                    continue;
                }
                if (!report(it->second, *it->second.binding->diagnostic, {{}, {}, {}, {}, slot})) {
                    return false;
                }
            }
            return true;
        }
        template<class Source>
        bool scan_model(const materials::Compiler &compiler,
            const Source &source,
            Materials &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            if (!source.appearance) {
                operation_failure = diagnostics::Failure{"required_input_missing",
                    qcodex::localization::message(
                        "message.document-scan.the_model_preview_has_no_published_material_appearance")};
                return false;
            }
            const auto meshes = [&]() -> asset::MeshView {
                if constexpr (requires { source.model; }) {
                    return source.model.meshes;
                } else {
                    return source.scene.meshes;
                }
            }();
            std::vector<Geometry> counts;
            if (!geometry(*source.appearance,
                    meshes,
                    PlacementCounts(meshes.size(), {1, 1}),
                    counts,
                    operation_failure,
                    stop)) {
                return false;
            }
            Materials read_1;
            if (!scan_appearance(
                    compiler, *source.appearance, counts, "selected_model_lod", read_1, operation_failure, stop)) {
                return false;
            }
            if (!report_surface_material_failures(source, meshes, read_1, operation_failure, stop)) {
                return false;
            }
            operation_output = std::move(read_1);
            return true;
        }
        /** @brief 仅记录失败材质的使用位置。保留未放置表面，避免从最高档计数推断全部档位。 */
        bool locate_scene_failures(const asset::SceneGeometry &scene,
            const asset::AppearanceData &appearance,
            Materials &rows,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            std::map<std::uint32_t, Material *> failed;
            for (const auto &binding : appearance.model_slots) {
                if (binding.material && *binding.material < rows.size() && rows[*binding.material].error) {
                    failed.emplace(binding.slot, &rows[*binding.material]);
                }
            }
            if (failed.empty()) {
                return true;
            }
            std::vector<std::uint64_t> models(scene.models.size()), placed(scene.meshes.size());
            std::vector<bool> used(scene.meshes.size());
            for (const auto &instance : scene.model_instances) {
                ++models[instance.model_index];
            }
            for (const auto &instance : scene.instances) {
                ++placed[instance.mesh_index];
            }
            const auto record = [&](std::size_t index,
                                    std::uint64_t count,
                                    std::optional<std::size_t> model,
                                    std::optional<std::size_t> lod,
                                    bool highest) {
                const auto &mesh = scene.meshes[index];
                if (auto it = failed.find(scene.meshes.slot(index)); it != failed.end()) {
                    it->second->scene_uses.push_back({index,
                        mesh.surface_index,
                        scene.meshes.slot(index),
                        mesh.faces().size(),
                        count,
                        model,
                        lod,
                        highest});
                }
            };
            for (std::size_t i = 0; i < scene.models.size(); ++i) {
                if (stop.stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                bool first = true;
                const auto &lods = scene.models[i].lods;
                for (std::size_t lod = 0; lod < lods.size(); ++lod) {
                    for (auto index : lods[lod].meshes) {
                        used[index] = true;
                        record(index, models[i], i, lod, first);
                    }
                    first = first && lods[lod].meshes.empty();
                }
            }
            for (std::size_t i = 0; i < scene.meshes.size(); ++i) {
                if (!used[i] || placed[i]) {
                    record(i, placed[i], {}, {}, true);
                }
            }
            return true;
        }

        template<class Source>
        bool scan_scene(const materials::Compiler &compiler,
            const Source &source,
            std::string_view basis,
            Materials &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            if (!source.appearance) {
                operation_failure = diagnostics::Failure{"required_input_missing",
                    qcodex::localization::message(
                        "message.document-scan.the_scene_preview_has_no_published_material_appearance")};
                return false;
            }
            PlacementCounts read_1;
            if (!scene_placement_counts(source.scene, read_1, operation_failure, stop)) {
                return false;
            }
            std::vector<Geometry> counts;
            if (!geometry(
                    *source.appearance, source.scene.meshes, std::move(read_1), counts, operation_failure, stop)) {
                return false;
            }
            Materials read_2;
            if (!scan_appearance(compiler, *source.appearance, counts, basis, read_2, operation_failure, stop)) {
                return false;
            }
            if (!report_surface_material_failures(source, source.scene.meshes, read_2, operation_failure, stop)) {
                return false;
            }
            if (!locate_scene_failures(source.scene, *source.appearance, read_2, operation_failure, stop)) {
                return false;
            }
            operation_output = std::move(read_2);
            return true;
        }
        bool append_parts(Materials &rows,
            const materials::Compiler &compiler,
            const composition::ModelDocument &model,
            std::optional<std::uint64_t> object,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            for (std::size_t part = 0; part < model.parts.size(); ++part) {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                Materials materials;
                auto &visitor_output_materials = materials;
                if (!model.parts[part].visit([&](const auto &input) -> bool {
                    Materials read_1_input_value;
                    if (!scan_model(compiler, *input, read_1_input_value, operation_failure, stop)) {
                        return false;
                    }
                    auto read_1 = std::move(read_1_input_value);
                    visitor_output_materials = std::move(read_1);
                    return true;
                })) {
                    return false;
                }
                for (auto &row : materials) {
                    row.part_material = row.index;
                    row.index = rows.size();
                    row.part = part;
                    if (object) {
                        row.object = *object;
                    }
                    rows.push_back(std::move(row));
                }
            }

            return true;
        }
        bool shared_json(std::string_view text, glz::raw_json &output, diagnostics::Failure &failure) {
            if (!io::valid_utf8(text)) {
                failure = {"invalid_content", "Shared inspection is not valid UTF-8"};
                return false;
            }
            if (const auto error = glz::validate_json(text)) {
                failure = {"invalid_content", glz::format_error(error, text)};
                return false;
            }
            output.str = text;
            return true;
        }
        bool null_json(const glz::raw_json &value) {
            const auto first = value.str.find_first_not_of(" \t\r\n");
            return first != std::string::npos &&
                value.str.substr(first, value.str.find_last_not_of(" \t\r\n") - first + 1) == "null";
        }
        bool shared_inspection(
            const preview::Snapshot &snapshot, std::optional<SharedEvidence> &output, diagnostics::Failure &failure) {
            std::optional<SharedEvidence> result;
            if (!std::visit([&](const auto &source) -> bool {
                using T = typename std::decay_t<decltype(source)>::element_type;
                if constexpr (std::is_same_v<T, const asset::SourceModel> ||
                    std::is_same_v<T, const asset::SourceScene> ||
                    std::is_same_v<T, const asset::SourceGeometryPreview>) {
                    if (source->appearance && !source->appearance->inspection_json.empty()) {
                        glz::raw_json data;
                        if (!shared_json(source->appearance->inspection_json, data, failure)) {
                            return false;
                        }
                        if (!null_json(data)) {
                            result = std::move(data);
                        }
                    }
                    return true;
                } else if constexpr (std::is_same_v<T, const composition::ModelDocument> ||
                    std::is_same_v<T, const sequence::Scene>) {
                    std::map<const asset::SourceReceipt *, std::size_t> known;
                    SharedInspection shared;
                    const auto add = [&](const composition::ModelDocument &model,
                                         std::optional<std::uint64_t> object) -> bool {
                        for (std::size_t n = 0; n < model.parts.size(); ++n) {
                            const auto &part = model.parts[n];
                            const auto [found, fresh] = known.emplace(part.receipt().get(), known.size());
                            if (fresh) {
                                SharedSource entry;
                                entry.index = found->second;
                                if (!part.visit([&](const auto &input) -> bool {
                                    if (input->appearance && !input->appearance->inspection_json.empty()) {
                                        return shared_json(input->appearance->inspection_json, entry.data, failure);
                                    }
                                    return true;
                                })) {
                                    return false;
                                }
                                shared.sources.push_back(std::move(entry));
                            }
                            shared.parts.push_back({n, found->second, object});
                        }
                        return true;
                    };
                    if constexpr (std::is_same_v<T, const composition::ModelDocument>) {
                        if (!add(*source, {})) {
                            return false;
                        }
                    } else {
                        for (const auto &entry : source->sources) {
                            if (!add(*entry.model, entry.id)) {
                                return false;
                            }
                        }
                    }
                    result = std::move(shared);
                    return true;
                } else {
                    return true;
                }
            }, snapshot.source)) {
                return false;
            }
            output = std::move(result);
            return true;
        }
        template<class Source>
        void source_coverage(const Source &source,
            std::uint64_t &unavailable,
            std::uint64_t &unbound,
            std::uint64_t &unavailable_material_surfaces,
            Coverage &report) {
            if constexpr (requires { source.coverage; }) {
                for (const auto &unit : source.coverage.units) {
                    if (!unit.diagnostic) {
                        continue;
                    }
                    if (unit.capability == "material_source") {
                        ++unavailable_material_surfaces;
                    } else {
                        ++unavailable;
                    }
                }
            }
            const auto meshes = [&]() -> asset::MeshView {
                if constexpr (requires { source.model; }) {
                    return source.model.meshes;
                } else {
                    return source.scene.meshes;
                }
            }();
            if (meshes.empty()) {
                bool no_geometry_declared = false;
                if constexpr (requires { source.model; }) {
                    const auto &model = source.model;
                    // 已核验的零槽参考模型不声明待枚举材质，不能按缺失几何计数。
                    no_geometry_declared = model.material_keys.empty() && !model.lods.empty() &&
                        std::ranges::all_of(model.lods, [](const auto &lod) {
                        return !lod.surface_start && !lod.surface_count &&
                            lod.unavailable_reason == "no_geometry_declared";
                    });
                }
                if (!no_geometry_declared) {
                    ++unavailable;
                }
            }
            if (!source.appearance) {
                unbound += meshes.size();
                return;
            }
            std::map<std::uint32_t, const asset::ModelMaterialBinding *> slots;
            for (const auto &binding : source.appearance->model_slots) {
                slots.try_emplace(binding.slot, &binding);
            }
            for (std::size_t i = 0; i < meshes.size(); ++i) {
                const auto slot = meshes.slot(i);
                const auto binding = slots.find(slot);
                if (binding == slots.end()) {
                    ++unbound;
                    continue;
                }
                if (!binding->second->material) {
                    ++unbound;
                    if (const auto &issue = binding->second->diagnostic) {
                        report.unbound_slot_issues.push_back({i,
                            meshes[i].surface_index,
                            slot,
                            issue->code,
                            localization::render(issue->message, "en")});
                    }
                }
            }
        }
        Coverage coverage(const preview::Snapshot &snapshot) {
            Coverage result;
            std::uint64_t unavailable = 0, unbound = 0, placement = 0, unavailable_material_surfaces = 0;
            bool supported = true;
            const auto model = [&](const composition::ModelDocument &value) {
                if (value.parts.empty()) {
                    ++unavailable;
                }
                for (const auto &part : value.parts) {
                    if (part.placement_error) {
                        ++placement;
                    }
                    part.visit([&](const auto &input) {
                        source_coverage(*input, unavailable, unbound, unavailable_material_surfaces, result);
                    });
                }
            };
            std::visit([&](const auto &source) {
                using T = typename std::decay_t<decltype(source)>::element_type;
                if constexpr (std::is_same_v<T, const asset::SourceModel> ||
                    std::is_same_v<T, const asset::SourceScene> ||
                    std::is_same_v<T, const asset::SourceGeometryPreview>) {
                    source_coverage(*source, unavailable, unbound, unavailable_material_surfaces, result);
                } else if constexpr (std::is_same_v<T, const composition::ModelDocument>) {
                    model(*source);
                } else if constexpr (std::is_same_v<T, const sequence::Scene>) {
                    if (source->sources.empty()) {
                        ++unavailable;
                    }
                    for (const auto &entry : source->sources) {
                        model(*entry.model);
                    }
                } else if constexpr (!std::is_same_v<T, const asset::SourceMaterial>) {
                    supported = false;
                }
            }, snapshot.source);
            result.supported_source = supported;
            result.unavailable_units = unavailable;
            result.unbound_material_slots = unbound;
            result.unplaced_parts = placement;
            result.unavailable_material_surfaces = unavailable_material_surfaces;
            result.complete = supported && !unavailable && !unbound && !placement;
            return result;
        }
        bool visit(const materials::Compiler &,
            const preview::Service &,
            const source::SourceContext &,
            const material_scan::Source &,
            const MaterialScanRequest &,
            Row &,
            diagnostics::Failure &,
            std::stop_token,
            std::uint32_t max_edge = 0);
        /// @brief 对已冻结的角色或武器选择复用组装服务。完整核验后才将一个分支的材料加入报告。
        template<class Service, class Selection>
        bool scan_composition(const materials::Compiler &compiler,
            const source::SourceContext &installation,
            const Service &service,
            const Selection &selection,
            Branch &branch,
            Materials &rows,
            std::uint64_t &gaps,
            diagnostics::Failure &failure,
            std::stop_token stop,
            std::uint32_t lod) {
            asset::ModelReadOptions options;
            options.lod = lod;
            options.materials = options.shaders = options.images = options.inspect_materials = true;
            options.image_options.max_edge = 256;
            options.image_options.rgba = options.image_options.tone_map = true;
            preview::image_display_policy(options.image_options, installation.identity);
            composition::ModelDocument model;
            Materials prepared;
            if (!service.geometry_preview(installation, selection, options, model, failure, stop) ||
                !model.verify(failure) || !append_parts(prepared, compiler, model, {}, failure, stop) ||
                !model.verify(failure)) {
                return false;
            }
            auto &coverage = branch.coverage.emplace();
            std::uint64_t unavailable = model.parts.empty() ? 1 : 0, unbound = 0, placement = 0, surfaces = 0;
            for (const auto &part : model.parts) {
                if (part.placement_error) {
                    ++placement;
                }
                part.visit([&](const auto &input) {
                    source_coverage(*input, unavailable, unbound, surfaces, coverage);
                });
            }
            coverage.unavailable_units = unavailable;
            coverage.unbound_material_slots = unbound;
            coverage.unplaced_parts = placement;
            coverage.unavailable_material_surfaces = surfaces;
            coverage.complete = !unavailable && !unbound && !placement;
            if (!coverage.complete) {
                ++gaps;
            }
            for (auto &material : prepared) {
                material.index = rows.size();
                if (branch.weapon) {
                    material.weapon = branch.weapon;
                    material.appearance = branch.appearance;
                    material.weapon_context = branch.context;
                } else {
                    material.skin = branch.skin;
                    material.character = branch.character;
                    material.character_context = branch.context;
                }
                rows.push_back(std::move(material));
            }
            branch.status = "scanned";
            return true;
        }

        /// @brief 将名单提供方拒绝的来源保留为分支故障，不折算为材质失败。
        void record_blocked(Row &row, const std::vector<composition::RosterBlocked> &blocked) {
            for (const auto &item : blocked) {
                auto &branch = row.branches->emplace_back();
                branch.context = item.branch;
                branch.status = "blocked";
                branch.error = Diagnostic{"roster_blocked", localization::render(item.reason, "en")};
            }
        }

        /// @brief 仅枚举武器来源实际发布的默认装备、变体与蓝图，附件关系由原生选择持有。
        bool weapon_visit(const materials::Compiler &compiler,
            const composition::IWeapons &weapons,
            const source::SourceContext &installation,
            const material_scan::Source &source,
            const MaterialScanRequest &args,
            Row &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            Row row;
            row.key = source.key;
            row.name = source.entry.name;
            row.branches.emplace();
            const auto &ref = source.entry.ref;
            row.source = CharacterSource{ref.asset_id, ref.source_revision, ref.reader_revision, ref.source_generation};
            auto &coverage = row.coverage.emplace();
            coverage.complete = false;
            composition::Weapons roster;
            diagnostics::Failure problem;
            if (!weapons.read_asset(installation, ref, roster, problem, stop)) {
                if (problem.kind == diagnostics::FailureKind::cancelled || problem.code == "source_changed") {
                    failure = std::move(problem);
                    return false;
                }
                row.status = "load_failed";
                row.error = Diagnostic{problem.code, localization::render(problem.message, "en")};
                output = std::move(row);
                return true;
            }
            record_blocked(row, roster.blocked);
            std::uint64_t attempted = 0, failed = 0, gaps = roster.blocked.size();
            for (const auto &weapon : roster.weapons) {
                const auto inspect = [&](const composition::WeaponAppearance &appearance, std::string_view context) {
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    ++attempted;
                    auto &branch = row.branches->emplace_back();
                    branch.weapon = weapon.asset.asset_id;
                    branch.appearance = appearance.selection;
                    branch.context = context;
                    diagnostics::Failure error;
                    if (!appearance.preview) {
                        error = {
                            "weapon_selection_unavailable", "No verified model selection for this weapon appearance"};
                        for (const auto &part : appearance.parts) {
                            if (part.diagnostic) {
                                error = {part.diagnostic->code, part.diagnostic->message};
                                break;
                            }
                        }
                    } else if (scan_composition(compiler,
                                   installation,
                                   weapons,
                                   *appearance.preview,
                                   branch,
                                   row.materials,
                                   gaps,
                                   error,
                                   stop,
                                   args.preview_lod.value_or(0))) {
                        return true;
                    }
                    if (error.kind == diagnostics::FailureKind::cancelled || error.code == "source_changed") {
                        failure = std::move(error);
                        return false;
                    }
                    ++failed;
                    branch.status = "load_failed";
                    branch.error = Diagnostic{error.code, localization::render(error.message, "en")};
                    return true;
                };
                if (weapon.default_appearance && !inspect(*weapon.default_appearance, "default")) {
                    return false;
                }
                for (const auto &item : weapon.default_variants) {
                    if (!inspect(item, "default_variant")) {
                        return false;
                    }
                }
                for (const auto &item : weapon.blueprints) {
                    if (!inspect(item, "blueprint")) {
                        return false;
                    }
                }
            }
            if (!roster.verify(failure)) {
                return false;
            }
            coverage.appearance_attempts = attempted;
            coverage.failed_appearances = failed;
            coverage.incomplete_branches = gaps;
            coverage.complete = attempted && !failed && !gaps;
            row.status = attempted ? "scanned" : "unavailable";
            if (!attempted) {
                row.error =
                    Diagnostic{"weapon_appearances_unavailable", "No weapon appearances were declared or resolved"};
            }
            output = std::move(row);
            return true;
        }

        bool character_visit(const materials::Compiler &compiler,
            const preview::Service &previews,
            const composition::ICharacters &characters,
            const source::SourceContext &installation,
            const material_scan::Source &source,
            const MaterialScanRequest &args,
            Row &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            Row row;
            row.key = source.key;
            row.name = source.entry.name;
            row.branches.emplace();
            std::uint64_t attempted = 0, failed = 0, gaps = 0;
            if (diagnostics::Failure scan_attempt_6_failure; ![&]() -> bool {
                qcodex::composition::Characters roster;
                if (!characters.read_asset(installation, source.entry.ref, roster, scan_attempt_6_failure, stop)) {
                    return false;
                }
                for (const auto &character : roster.characters) {
                    for (const auto &skin : character.skins) {
                        if ((stop).stop_requested()) {
                            scan_attempt_6_failure = diagnostics::cancellation_failure();
                            return false;
                        }

                        ++attempted;
                        bool skin_failed = false;
                        const std::array pairs{std::pair{std::string_view("standard"), &skin.previews.standard},
                            std::pair{std::string_view("variant"), &skin.previews.variant}};
                        for (const auto &[context, selected_pair] : pairs) {
                            if (context == "variant" && !skin.previews.variant_configured) {
                                continue;
                            }
                            Branch branch;
                            branch.context = context;
                            branch.character = character.identity;
                            branch.skin = skin.identity;
                            diagnostics::Failure scan_attempt_5_failure;
                            const bool scan_attempt_5 = [&]() -> bool {
                                if (!*selected_pair) {
                                    scan_attempt_5_failure = diagnostics::Failure{"character_selection_invalid",
                                        "Character skin has no " + std::string(context) + " model pair"};
                                    return false;
                                }
                                const auto &pair = **selected_pair;
                                composition::CharacterSelection selection;
                                selection.skin_identity = skin.identity;
                                selection.root = character.asset;
                                selection.roster_input_sha256 = character.input_sha256;
                                selection.head_asset_id = pair.head_asset_id;
                                selection.body_asset_id = pair.body_asset_id;
                                selection.kind = context == "variant" ? composition::CharacterKind::variant
                                                                      : composition::CharacterKind::standard;
                                selection.lod = args.preview_lod.value_or(0);
                                selection.display_name = character.display_name.value_or(character.identity) + " / " +
                                    skin.name.value_or(skin.identity);
                                for (const auto &part : skin.components) {
                                    if (part.asset) {
                                        if (part.asset->asset_id == pair.head_asset_id) {
                                            selection.head = part.asset;
                                        }
                                        if (part.asset->asset_id == pair.body_asset_id) {
                                            selection.body = part.asset;
                                        }
                                        if (pair.auxiliary_asset_id &&
                                            part.asset->asset_id == *pair.auxiliary_asset_id) {
                                            selection.auxiliary = part.asset;
                                        }
                                    }
                                }
                                return scan_composition(compiler,
                                    installation,
                                    characters,
                                    selection,
                                    branch,
                                    row.materials,
                                    gaps,
                                    scan_attempt_5_failure,
                                    stop,
                                    selection.lod);
                            }();
                            if (!scan_attempt_5) {
                                const auto &e = scan_attempt_5_failure;
                                if (e.kind == diagnostics::FailureKind::cancelled) {
                                    scan_attempt_6_failure = diagnostics::Failure(e);
                                    return false;
                                }
                                if (e.code == "source_changed") {
                                    scan_attempt_6_failure = diagnostics::Failure(e);
                                    return false;
                                }
                                skin_failed = true;
                                branch.status = "load_failed";
                                branch.error = Diagnostic{e.code, localization::render(e.message, "en")};
                            }
                            row.branches->push_back(std::move(branch));
                        }
                        // 第一人称手、腿是独立的实际模型分支，不与第三人称头身同时装配。
                        for (const auto &part : skin.components) {
                            if ((part.slot != composition::CharacterSlot::viewhands &&
                                    part.slot != composition::CharacterSlot::viewlegs) ||
                                !part.reference || !*part.reference) {
                                continue;
                            }
                            Branch branch;
                            branch.character = character.identity;
                            branch.skin = skin.identity;
                            branch.context =
                                part.slot == composition::CharacterSlot::viewhands ? "viewhands" : "viewlegs";
                            if (part.status != composition::ComponentStatus::resolved || !part.asset) {
                                branch.status = "load_failed";
                                branch.error = part.diagnostic
                                    ? Diagnostic{part.diagnostic->code,
                                          localization::render(part.diagnostic->message, "en")}
                                    : Diagnostic{"character_component_unresolved",
                                          "Declared first-person model has no resolved source"};
                                skin_failed = true;
                                row.branches->push_back(std::move(branch));
                                continue;
                            }
                            material_scan::Source component_source;
                            component_source.key = source.key + ":" + skin.identity + ":" + branch.context;
                            component_source.entry.ref = *part.asset;
                            component_source.entry.name = part.name.value_or(part.asset->asset_id);
                            Row component_row;
                            if (!visit(compiler,
                                    previews,
                                    installation,
                                    component_source,
                                    args,
                                    component_row,
                                    scan_attempt_6_failure,
                                    stop,
                                    256)) {
                                return false;
                            }
                            if (component_row.error && component_row.error->code == "source_changed") {
                                scan_attempt_6_failure = {"source_changed", component_row.error->message};
                                return false;
                            }
                            branch.status = std::move(component_row.status);
                            branch.error = std::move(component_row.error);
                            branch.coverage = std::move(component_row.coverage);
                            if (branch.status != "scanned" || branch.error) {
                                skin_failed = true;
                            } else if (!branch.coverage || !branch.coverage->complete) {
                                ++gaps;
                            }
                            for (auto &material : component_row.materials) {
                                material.character = character.identity;
                                material.skin = skin.identity;
                                material.character_context = branch.context;
                                material.index = row.materials.size();
                                row.materials.push_back(std::move(material));
                            }
                            row.branches->push_back(std::move(branch));
                        }
                        failed += skin_failed;
                    }
                }
                if (roster.lease) {
                    if (!roster.lease->verify(scan_attempt_6_failure)) {
                        return false;
                    }
                }
                record_blocked(row, roster.blocked);
                gaps += roster.blocked.size();
                row.status = attempted ? "scanned" : "unavailable";

                return true;
            }()) {
                const auto &e = scan_attempt_6_failure;
                if (e.kind == diagnostics::FailureKind::cancelled) {
                    operation_failure = diagnostics::Failure(e);
                    return false;
                }
                row.status = "load_failed";
                row.materials.clear();
                row.error = Diagnostic{e.code, localization::render(e.message, "en")};
            }

            Coverage total;
            total.skin_attempts = attempted;
            total.failed_skins = failed;
            total.incomplete_branches = gaps;
            total.complete = attempted > 0 && !failed && !gaps;
            row.coverage = std::move(total);
            row.source = CharacterSource{source.entry.ref.asset_id,
                source.entry.ref.source_revision,
                source.entry.ref.reader_revision,
                source.entry.ref.source_generation};
            operation_output = std::move(row);
            return true;
        }
        bool visit(const materials::Compiler &compiler,
            const preview::Service &previews,
            const source::SourceContext &installation,
            const material_scan::Source &source,
            const MaterialScanRequest &args,
            Row &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop,
            std::uint32_t max_edge) {
            Row row;
            row.key = source.key;
            row.name = source.entry.name;
            std::shared_ptr<const preview::Snapshot> snapshot;
            if (diagnostics::Failure scan_attempt_4_failure; ![&]() -> bool {
                qcodex::preview::Support support;
                if (!previews.inspect(installation, source.entry.ref, support, scan_attempt_4_failure, stop)) {
                    return false;
                }
                if (!support.binding) {
                    scan_attempt_4_failure = diagnostics::Failure{"unsupported_material_source", support.reason};
                    return false;
                }
                const auto &factory = support.binding->default_previewer;
                if (factory != "builtin.preview.model" && factory != "builtin.preview.scene" &&
                    factory != "builtin.preview.material") {
                    scan_attempt_4_failure = diagnostics::Failure{"unsupported_material_source",
                        qcodex::localization::message(
                            "message.document-scan.the_selected_preview_does_not_expose_native_material_content")};
                    return false;
                }
                preview::Request request;
                request.origin = preview::AssetOrigin{source.entry.ref};
                request.previewer_id = factory;
                request.max_edge = max_edge;

                request.inspect_materials = true;
                if (factory == "builtin.preview.model") {
                    request.configuration = {1, {{"lod", args.preview_lod.value_or(0)}}};
                }
                qcodex::preview::Session session;
                if (!previews.open(installation, std::move(request), session, scan_attempt_4_failure)) {
                    return false;
                }
                std::shared_ptr<const qcodex::preview::Snapshot> read_1;
                if (!session.wait(read_1, scan_attempt_4_failure, stop)) {
                    return false;
                }
                snapshot = std::move(read_1);

                return true;
            }()) {
                const auto &e = scan_attempt_4_failure;
                if (e.kind == diagnostics::FailureKind::cancelled) {
                    operation_failure = diagnostics::Failure(e);
                    return false;
                }
                row.status = "load_failed";
                row.materials.clear();
                row.error = Diagnostic{e.code, localization::render(e.message, "en")};
                operation_output = std::move(row);
                return true;
            }

            if (diagnostics::Failure scan_attempt_3_failure; ![&]() -> bool {
                Materials read_1;
                if (!scan_preview_snapshot(compiler, *snapshot, read_1, scan_attempt_3_failure, stop)) {
                    return false;
                }
                row.materials = std::move(read_1);
                row.status = "scanned";
                row.coverage = coverage(*snapshot);
                if (!row.coverage->supported_source.value_or(false)) {
                    row.status = "unavailable";
                }
                // Preserve provider-authored shared inspection once per document.
                std::optional<SharedEvidence> shared;
                if (!shared_inspection(*snapshot, shared, scan_attempt_3_failure)) {
                    return false;
                }
                if (shared.has_value()) {
                    row.provider_inspection_shared = shared;
                }
                row.source = PreviewSource{snapshot->request.previewer_id,
                    installation.identity.provider_id,
                    installation.identity.family_id,
                    installation.identity.format_version,
                    source.entry.ref.asset_id,
                    source.entry.ref.source_revision,
                    source.entry.ref.reader_revision,
                    source.entry.ref.source_generation,
                    args.preview_lod.value_or(0)};
                return true;
            }()) {
                const auto &e = scan_attempt_3_failure;
                if (e.kind == diagnostics::FailureKind::cancelled) {
                    operation_failure = diagnostics::Failure(e);
                    return false;
                }
                row.status = "scan_failed";
                row.materials.clear();
                row.error = Diagnostic{e.code, localization::render(e.message, "en")};
            }

            operation_output = std::move(row);
            return true;
        }

        bool scan_preview_snapshot(const materials::Compiler &compiler,
            const preview::Snapshot &snapshot,
            Materials &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (!preview::verify_source(snapshot.source, operation_failure)) {
                return false;
            }

            Materials rows;
            auto &visitor_output_rows = rows;
            if (!std::visit([&](const auto &source) -> bool {
                using T = typename std::decay_t<decltype(source)>::element_type;
                if constexpr (std::is_same_v<T, const asset::SourceModel>) {
                    Materials read_1_input_value;
                    if (!scan_model(compiler, *source, read_1_input_value, operation_failure, stop)) {
                        return false;
                    }
                    auto read_1 = std::move(read_1_input_value);
                    visitor_output_rows = std::move(read_1);
                    return true;

                } else if constexpr (std::is_same_v<T, const asset::SourceScene>) {
                    Materials read_2_input_value;
                    if (!scan_scene(compiler,
                            *source,
                            "scene_static_and_highest_available_model_lod",
                            read_2_input_value,
                            operation_failure,
                            stop)) {
                        return false;
                    }
                    auto read_2 = std::move(read_2_input_value);
                    visitor_output_rows = std::move(read_2);
                    return true;

                } else if constexpr (std::is_same_v<T, const asset::SourceGeometryPreview>) {
                    Materials read_3_input_value;
                    if (!scan_scene(compiler,
                            *source,
                            source->selected_lod ? "selected_model_lod"
                                                 : "scene_static_and_highest_available_model_lod",
                            read_3_input_value,
                            operation_failure,
                            stop)) {
                        return false;
                    }
                    auto read_3 = std::move(read_3_input_value);
                    visitor_output_rows = std::move(read_3);
                    return true;

                } else if constexpr (std::is_same_v<T, const asset::SourceMaterial>) {
                    Materials read_4;
                    if (!scan_appearance(compiler,
                            source->appearance,
                            std::vector<Geometry>(source->appearance.materials.size()),
                            "none",
                            read_4,
                            operation_failure,
                            stop,
                            source.get())) {
                        return false;
                    }
                    visitor_output_rows = std::move(read_4);
                    return true;

                } else if constexpr (std::is_same_v<T, const composition::ModelDocument>) {
                    Materials rows;
                    if (!append_parts(rows, compiler, *source, {}, operation_failure, stop)) {
                        return false;
                    }

                    visitor_output_rows = std::move(rows);
                    return true;

                } else if constexpr (std::is_same_v<T, const sequence::Scene>) {
                    Materials rows;
                    for (const auto &entry : source->sources) {
                        if (!append_parts(rows, compiler, *entry.model, entry.id, operation_failure, stop)) {
                            return false;
                        }
                    }
                    visitor_output_rows = std::move(rows);
                    return true;

                } else {
                    visitor_output_rows.clear();
                    return true;
                }
            }, snapshot.source)) {
                return false;
            }
            if (!preview::verify_source(snapshot.source, operation_failure)) {
                return false;
            }

            if ((stop).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            operation_output = std::move(rows);
            return true;
        }
    } // namespace
    bool scan_preview_materials(const ScanProgressSink &progress,
        const catalog::Service &catalog,
        const preview::Service &previews,
        const materials::Compiler &compiler,
        const source::SourceContext &installation,
        const MaterialScanRequest &args,
        ScanReport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const composition::ICharacters &characters,
        const composition::IWeapons &weapons) {
        std::set<std::string> ids(args.preview_assets.begin(), args.preview_assets.end());
        CatalogState catalog_state;
        std::vector<material_scan::Source> sources;
        sources.reserve(ids.size());
        {
            catalog::ReadSession view;
            if (!catalog.read_session(installation, view, operation_failure, stop)) {
                return false;
            }
            auto types = args.scope == "models" ? previews.native_types(installation, {"qcodex.preview.input.model", 1})
                : args.scope == "maps"          ? previews.native_types(installation, {"qcodex.preview.input.scene", 1})
                : args.scope == "characters"    ? characters.root_types(installation)
                : args.scope == "weapons"       ? weapons.root_types(installation)
                                                : std::vector<std::string>{};
            catalog::CatalogQuery status_query;
            status_query.limit = 1;
            status_query.type_ids = types;
            catalog::CatalogPage read_1;
            if (!view.query(read_1, operation_failure, status_query)) {
                return false;
            }
            const auto status = std::move(read_1).status;
            catalog_state = {!ids.empty() || status.complete,
                status.complete,
                status.source_errors,
                {},
                status.full_scan,
                status.freshness};
            if (args.scope != "materials" && types.empty()) {
                operation_failure = diagnostics::Failure{"unsupported_material_source",
                    qcodex::localization::message("message.scan.scope_has_no_declared_root_types")};
                return false;
            }
            if (ids.empty() && args.scope != "materials") {
                catalog::CatalogQuery query;
                query.type_ids = types;
                query.limit = 500;
                for (;;) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    catalog::CatalogPage page;
                    if (!view.query(page, operation_failure, query)) {
                        return false;
                    }
                    for (auto &entry : page.entries) {
                        sources.push_back(
                            {"preview:" + entry.ref.asset_id + ":lod:" + std::to_string(args.preview_lod.value_or(0)),
                                std::move(entry)});
                    }
                    query.cursor = page.next_cursor;
                    if (!query.cursor) {
                        break;
                    }
                }
            } else {
                for (const auto &id : ids) {
                    if ((stop).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    catalog::CatalogEntry entry;
                    if (!view.asset(id, entry, operation_failure)) {
                        return false;
                    }
                    if (!types.empty() && std::ranges::find(types, entry.ref.type_id) == types.end()) {
                        operation_failure = diagnostics::Failure{"invalid_arguments",
                            qcodex::localization::message("message.scan.asset_is_outside_selected_scope")};
                        return false;
                    }
                    sources.push_back(
                        {"preview:" + id + ":lod:" + std::to_string(args.preview_lod.value_or(0)), std::move(entry)});
                }
            }
        }
        std::ranges::sort(sources, {}, &material_scan::Source::key);
        ScanReport read_2;
        if (!material_scan::run_ledger(progress,
                sources,
                args,
                [&](const material_scan::Source &source,
                    Row &visitor_output,
                    diagnostics::Failure &visitor_failure,
                    std::stop_token cancel) -> bool {
            if (args.scope == "weapons") {
                return weapon_visit(
                    compiler, weapons, installation, source, args, visitor_output, visitor_failure, cancel);
            }
            if (args.scope == "characters") {
                Row read_1;
                if (!character_visit(
                        compiler, previews, characters, installation, source, args, read_1, visitor_failure, cancel)) {
                    return false;
                }
                visitor_output = std::move(read_1);
                return true;
            }
            Row read_2;
            if (!visit(compiler, previews, installation, source, args, read_2, visitor_failure, cancel)) {
                return false;
            }
            visitor_output = std::move(read_2);
            return true;
        },
                read_2,
                operation_failure,
                stop,
                catalog_state)) {
            return false;
        }
        operation_output = std::move(read_2);
        return true;
    }
    bool scan_document_materials(const ScanProgressSink &progress,
        const materials::Compiler &compiler,
        const MaterialScanRequest &args,
        ScanReport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        std::vector<material_scan::Source> sources;
        sources.reserve(args.documents.size());
        for (const auto &path : args.documents) {
            material_scan::Source source;
            std::string read_1;
            if (!io::encode_path(path, read_1, operation_failure)) {
                return false;
            }
            source.key = std::move(read_1);
            source.entry.name = source.key;
            sources.push_back(std::move(source));
        }
        std::ranges::sort(sources, {}, &material_scan::Source::key);
        const auto duplicate = std::ranges::unique(sources, {}, &material_scan::Source::key);
        sources.erase(duplicate.begin(), duplicate.end());
        ScanReport read_2;
        if (!material_scan::run_ledger(progress,
                sources,
                args,
                [&](const material_scan::Source &source,
                    Row &visitor_output,
                    diagnostics::Failure &visitor_failure,
                    std::stop_token cancel) -> bool {
            Row row;
            row.key = source.key;
            row.name = source.entry.name;
            std::optional<preview::Document> document;
            if (diagnostics::Failure scan_attempt_2_failure; ![&]() -> bool {
                std::filesystem::path read_1;
                if (!io::decode_path(source.key, read_1, scan_attempt_2_failure)) {
                    return false;
                }
                qcodex::preview::Document read_2;
                if (!preview::read_document(std::move(read_1), read_2, scan_attempt_2_failure, cancel)) {
                    return false;
                }
                document = std::move(read_2);
                return true;
            }()) {
                const auto &e = scan_attempt_2_failure;
                if (e.kind == diagnostics::FailureKind::cancelled) {
                    visitor_failure = diagnostics::Failure(e);
                    return false;
                }
                row.status = "load_failed";
                row.materials.clear();
                row.error = Diagnostic{e.code, localization::render(e.message, "en")};
                visitor_output = std::move(row);
                return true;
            }

            if (diagnostics::Failure scan_attempt_1_failure; ![&]() -> bool {
                const auto &snapshot = *document->snapshot;
                row.name = snapshot.display_name;
                Materials read_1;
                if (!scan_preview_snapshot(compiler, snapshot, read_1, scan_attempt_1_failure, cancel)) {
                    return false;
                }
                row.materials = std::move(read_1);
                row.status = "scanned";
                row.coverage = coverage(snapshot);
                if (!row.coverage->supported_source.value_or(false)) {
                    row.status = "unavailable";
                }
                std::optional<SharedEvidence> shared;
                if (!shared_inspection(snapshot, shared, scan_attempt_1_failure)) {
                    return false;
                }
                if (shared.has_value()) {
                    row.provider_inspection_shared = shared;
                }
                row.document = Document{
                    document->info.version, document->info.bytes, document->info.sha256, snapshot.source.index()};
                if (const auto *audio = std::get_if<std::shared_ptr<const asset::SourceAudio>>(&snapshot.source)) {
                    if (const auto *unavailable = std::get_if<asset::AudioUnavailable>(&(*audio)->data)) {
                        row.status = "unavailable";
                        row.unavailable =
                            Diagnostic{unavailable->code, localization::render(unavailable->message, "en")};
                    }
                }

                return true;
            }()) {
                const auto &e = scan_attempt_1_failure;
                if (e.kind == diagnostics::FailureKind::cancelled) {
                    visitor_failure = diagnostics::Failure(e);
                    return false;
                }
                row.status = "scan_failed";
                row.materials.clear();
                row.error = Diagnostic{e.code, localization::render(e.message, "en")};
            }

            visitor_output = std::move(row);
            return true;
        },
                read_2,
                operation_failure,
                stop)) {
            return false;
        }
        operation_output = std::move(read_2);
        return true;
    }

} // namespace qcodex::application
