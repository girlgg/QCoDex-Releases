#include <qcodex/preview/rendering.hpp>
#include <qcodex/serialization/json.hpp>
namespace qcodex::preview::description_records {
    struct OmitAbsent {
        template<class T> static constexpr bool skip_if(const T &value, std::string_view, const glz::meta_context &) {
            if constexpr (requires { value.has_value(); }) {
                return !value;
            }
            return false;
        }
    };
}
template<> struct glz::meta<qcodex::preview::GeometryMaterialIssue> {
    using T = qcodex::preview::GeometryMaterialIssue;
    static constexpr auto value = glz::object("severity",
        &T::severity,
        "stage",
        &T::stage,
        "code",
        &T::code,
        "behavior",
        &T::behavior,
        "message",
        &T::message);
};
template<>
struct glz::meta<qcodex::preview::GeometryMaterialDescription> : qcodex::preview::description_records::OmitAbsent {
    using T = qcodex::preview::GeometryMaterialDescription;
    static constexpr auto value = glz::object("mesh",
        &T::mesh,
        "slot",
        &T::slot,
        "algorithm",
        &T::algorithm,
        "program",
        &T::program,
        "programIdentity",
        &T::program_identity,
        "inputsPrepared",
        &T::inputs_prepared,
        "referenced",
        &T::referenced,
        "resourcesPrepared",
        &T::resources_prepared,
        "image",
        &T::image,
        "failureStage",
        &T::failure_stage,
        "code",
        &T::code,
        "message",
        &T::message,
        "supportState",
        &T::support_state,
        "issues",
        &T::issues,
        "sourceAsset",
        &T::source_asset,
        "sourceMaterial",
        &T::source_material);
};
template<>
struct glz::meta<qcodex::preview::GeometryCoverageDescription> : qcodex::preview::description_records::OmitAbsent {
    using T = qcodex::preview::GeometryCoverageDescription;
    static constexpr auto value = glz::object("assetId",
        &T::asset_id,
        "object",
        &T::object,
        "capability",
        &T::capability,
        "available",
        &T::available,
        "lod",
        &T::lod,
        "surface",
        &T::surface,
        "slot",
        &T::slot,
        "mesh",
        &T::mesh,
        "code",
        &T::code,
        "message",
        &T::message);
};
template<> struct glz::meta<qcodex::preview::GeometryDescription> : qcodex::preview::description_records::OmitAbsent {
    using T = qcodex::preview::GeometryDescription;
    static constexpr auto value = glz::object("vertices",
        &T::vertices,
        "triangles",
        &T::triangles,
        "meshes",
        &T::meshes,
        "restricted",
        &T::restricted,
        "instances",
        &T::instances,
        "materials",
        &T::materials,
        "materialInputsPrepared",
        &T::material_inputs_prepared,
        "materialResourcesPrepared",
        &T::material_resources_prepared,
        "materialMeshCount",
        &T::material_mesh_count,
        "materialFailures",
        &T::material_failures,
        "materialFirstError",
        &T::material_first_error,
        "materialImageUploads",
        &T::material_image_uploads,
        "materialImageDiagnostics",
        &T::material_image_diagnostics,
        "assetId",
        &T::asset_id,
        "kind",
        &T::kind,
        "name",
        &T::name,
        "origin",
        &T::origin,
        "algorithm",
        &T::algorithm,
        "lod",
        &T::lod,
        "parts",
        &T::parts,
        "coverage",
        &T::coverage,
        "verifiedUnits",
        &T::verified_units,
        "unavailableUnits",
        &T::unavailable_units,
        "coverageFirstError",
        &T::coverage_first_error,
        "geometryState",
        &T::geometry_state);
};
namespace qcodex::preview {
    GeometryDescription describe_geometry(const PreparedGeometry &value) {
        GeometryDescription out;
        out.vertices = value.geometry ? value.geometry->vertex_count : 0;
        out.triangles = value.geometry ? value.geometry->index_count / 3 : 0;
        out.meshes = value.scene ? value.scene->meshes.size() : 0;
        out.restricted = value.statistics.restricted;
        out.instances = value.statistics.instances;
        std::size_t prepared = 0, resources = 0, visible = 0, failed = 0;
        std::string first;
        std::vector<GeometryMaterialDescription> rows;
        // 独立表面集只持有内置几何着色实例，没有需要报告的原生资产材质。
        const bool neutral_geometry = value.materials && value.materials->inspection_material &&
            value.materials->inspection_material->program->description.key.algorithm == "engine.geometry" &&
            value.materials->inspection_material->program->description.key.program == "neutral" &&
            std::ranges::all_of(value.materials->meshes, [&](const auto &mesh) {
            return mesh.instance == value.materials->inspection_material;
        });
        if (value.materials && !neutral_geometry) {
            for (const auto &mesh : value.materials->meshes) {
                const bool shown = !mesh.placements.empty();
                if (shown) {
                    ++visible;
                    if (value.images && value.images->ready(mesh)) {
                        ++resources;
                    }
                    if (mesh.inputs_prepared) {
                        ++prepared;
                    } else {
                        ++failed;
                    }
                }
                GeometryMaterialDescription row{mesh.mesh,
                    mesh.slot,
                    mesh.instance->program->description.key.algorithm,
                    mesh.instance->program->description.key.program,
                    mesh.instance->program->identity,
                    mesh.inputs_prepared,
                    shown};
                if (mesh.mesh < value.material_slots.size()) {
                    const auto &binding = value.material_slots[mesh.mesh];
                    if (binding.mesh == mesh.mesh && binding.material && !binding.asset.empty()) {
                        row.source_asset = binding.asset;
                        row.source_material = binding.material;
                    }
                }
                if (mesh.support.checked) {
                    row.support_state = material::support_level_name(mesh.support.level);
                    for (const auto &issue : mesh.support.issues) {
                        row.issues.push_back({issue.severity == material::IssueSeverity::warning ? "warning" : "error",
                            issue.stage,
                            issue.code,
                            issue.behavior,
                            localization::render(issue.reason, "en")});
                    }
                }
                row.resources_prepared = value.images && value.images->ready(mesh);
                if (mesh.diagnostic) {
                    row.code = mesh.diagnostic->code;
                    row.message = localization::render(mesh.diagnostic->message, "en");
                    if (first.empty()) {
                        first = mesh.diagnostic->code + ": " + localization::render(mesh.diagnostic->message, "en");
                    }
                } else if (const auto *image = value.images ? value.images->failure(mesh) : nullptr) {
                    row.image = image->image;
                    row.failure_stage = "image_upload";
                    row.code = image->diagnostic.code;
                    row.message = localization::render(image->diagnostic.message, "en");
                    if (shown && first.empty()) {
                        first = image->diagnostic.code + ": " + *row.message;
                    }
                }
                rows.push_back(std::move(row));
            }
        }
        out.materials = std::move(rows);
        out.material_inputs_prepared = prepared;
        out.material_resources_prepared = resources;
        out.material_mesh_count = visible;
        out.material_failures = failed;
        out.material_first_error = first;
        out.material_image_uploads = value.images ? value.images->resources.size() : 0;
        out.material_image_diagnostics = {};
        if (value.images) {
            for (const auto &error : value.images->diagnostics) {
                out.material_image_diagnostics.push_back(
                    {error.image, error.diagnostic.code, localization::render(error.diagnostic.message, "en")});
            }
        }
        if (value.model_source) {
            out.asset_id = value.model_source->asset.asset_id;
        } else if (value.scene_source) {
            out.asset_id = value.scene_source->asset.asset_id;
        } else if (value.preview_source) {
            out.asset_id = value.preview_source->asset.asset_id;
        }
        if (value.model_source) {
            out.kind = "model";
            out.name = value.model_source->model.logical_key;
            out.lod = value.model_source->model.selected_lod;
        } else if (value.scene_source) {
            out.kind = "scene";
            out.name = value.scene_source->scene.logical_key;
        } else if (value.composition_source) {
            out.kind = "composition";
            out.name = value.composition_source->name;
            out.parts = value.composition_source->parts.size();
        } else if (value.preview_source) {
            out.kind = "geometry_projection";
            out.name = value.preview_source->asset.native_key.value_or(value.preview_source->asset.asset_id);
        } else if (value.authored_material) {
            out.kind = "material";
            out.origin = "authored_material";
            out.name = value.authored_material->label;
            out.algorithm = value.authored_material->algorithm;
        } else {
            out.kind = "sequence";
        }
        std::vector<GeometryCoverageDescription> coverage;
        std::uint64_t ready = 0, missing = 0;
        std::string first_error;
        const auto append = [&](const asset::SourceGeometryPreview &source) {
            for (const auto &unit : source.coverage.units) {
                GeometryCoverageDescription row;
                row.asset_id = unit.asset.asset_id;
                row.object = unit.object;
                row.capability = unit.capability;
                row.available = !unit.diagnostic;
                if (unit.lod) {
                    row.lod = *unit.lod;
                }
                if (unit.surface) {
                    row.surface = *unit.surface;
                }
                if (unit.material_slot) {
                    row.slot = *unit.material_slot;
                }
                if (unit.mesh) {
                    row.mesh = *unit.mesh;
                }
                if (unit.diagnostic) {
                    ++missing;
                    row.code = unit.diagnostic->code;
                    row.message = localization::render(unit.diagnostic->message, "en");
                    if (first_error.empty()) {
                        first_error =
                            unit.diagnostic->code + ": " + localization::render(unit.diagnostic->message, "en");
                    }
                } else if (unit.capability == "geometry") {
                    ++ready;
                }
                coverage.push_back(std::move(row));
            }
        };
        if (value.preview_source) {
            append(*value.preview_source);
        }
        if (value.composition_source) {
            for (const auto &part : value.composition_source->parts) {
                if (part.preview) {
                    append(*part.preview);
                }
                if (part.placement_error) {
                    ++missing;
                    GeometryCoverageDescription row;
                    row.asset_id = part.asset_ref().asset_id;
                    row.object = "head";
                    row.capability = "attachment";
                    row.available = false;
                    row.code = part.placement_error->code;
                    row.message = localization::render(part.placement_error->message, "en");
                    coverage.push_back(std::move(row));
                    if (first_error.empty()) {
                        first_error = localization::render(part.placement_error->message, "en");
                    }
                }
            }
        }
        if (!coverage.empty()) {
            out.coverage = std::move(coverage);
            out.verified_units = ready;
            out.unavailable_units = missing;
            out.coverage_first_error = first_error;
            out.geometry_state = !value.scene || value.scene->meshes.empty() ? "unavailable"
                : missing                                                    ? "partial"
                                                                             : "ready";
        }
        return out;
    }
    bool geometry_description_json(
        const GeometryDescription &value, std::string &output, diagnostics::Failure &failure) {
        std::string text;
        if (const auto error = glz::write<serialization::JsonWriteOptions{}>(value, text); error) {
            failure = {"invalid_geometry_description", glz::format_error(error, text)};
            return false;
        }
        if (const auto error = glz::validate_json(text); error) {
            failure = {"invalid_geometry_description", glz::format_error(error, text)};
            return false;
        }
        output = std::move(text);
        return true;
    }

}
