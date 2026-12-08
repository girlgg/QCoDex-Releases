#include <qcodex/asset_readers/model/material_preview.hpp>
#include <cmath>

namespace qcodex::asset_readers::model {
    std::optional<asset::MaterialResolution> basic_material_preview(const BasicMaterialInput &input,
        const asset::MaterialData &source,
        std::span<const asset::MaterialImage> images,
        const asset::MaterialResolution &native_resolution) {
        const auto available = [&](std::uint32_t index) {
            return index < images.size() && images[index].description.dimension == asset::ImageDimension::d2 &&
                !images[index].diagnostic && !images[index].description.native_payload().empty();
        };
        if (!available(input.color)) {
            return {};
        }
        const auto finite = [](const auto &values) {
            return std::ranges::all_of(values, [](float value) {
                return std::isfinite(value);
            });
        };
        if (!finite(input.scale) || !finite(input.offset) || !finite(input.tint) || !std::isfinite(input.angle) ||
            input.scale[0] <= 0.0f || input.scale[1] <= 0.0f) {
            return {};
        }

        material::InstanceDesc instance;
        instance.algorithm = basic_material_algorithm;
        instance.label = source.logical_key;
        instance.state.two_sided = input.two_sided;
        instance.state.blend = input.blend;
        instance.state.depth = input.depth;
        if (input.blend.value_or(material::BlendMode::opaque) == material::BlendMode::opaque &&
            input.depth.value_or(material::DepthMode::read_write) == material::DepthMode::read_write) {
            instance.program = "opaque";
        }
        instance.textures.emplace("color", material::TextureRef{input.color, material::TextureView::native, {}});
        const bool use_normal = input.normal && available(*input.normal);
        if (use_normal) {
            instance.textures.emplace("normal", material::TextureRef{*input.normal, material::TextureView::linear, {}});
        }
        const bool use_tint_mask = input.tint_mask && available(*input.tint_mask);
        if (use_tint_mask) {
            instance.textures.emplace(
                "tint_mask", material::TextureRef{*input.tint_mask, material::TextureView::linear, {}});
        }
        const bool missing_tint_mask = input.tint_mask_expected && !use_tint_mask;
        const auto tint = missing_tint_mask ? asset::Vec3{1, 1, 1} : input.tint;
        instance.params["uv_scale"] = std::vector<float>(input.scale.begin(), input.scale.end());
        instance.params["uv_offset"] = std::vector<float>(input.offset.begin(), input.offset.end());
        instance.params["uv_angle"] = std::vector<float>{input.angle};
        instance.params["tint"] = std::vector<float>(tint.begin(), tint.end());
        if (input.nonlinear_tint && !missing_tint_mask) {
            instance.params["nonlinear_tint"] = std::vector<std::uint32_t>{1u};
        }
        instance.params["reflectance_word"] = std::vector<std::uint32_t>{input.reflectance_word};
        instance.params["normal_word"] = std::vector<std::uint32_t>{input.normal_word};
        instance.params["normal_enabled"] = std::vector<std::uint32_t>{use_normal ? 1u : 0u};

        asset::MaterialResolution preview;
        preview.technique = native_resolution.technique;
        preview.instance = std::move(instance);
        preview.source_preparation = asset::MaterialSourcePreparation::ready;
        preview.support.checked = true;
        preview.support.level = material::SupportLevel::partial_previewable;
        preview.support.issues = input.issues;
        preview.support.issues.push_back({material::IssueSeverity::warning,
            "algorithm",
            "native_slot_preview",
            "basic_surface",
            "Basic native-slot preview using the original local images and mesh UV"});
        if (native_resolution.diagnostic) {
            const auto &issue = *native_resolution.diagnostic;
            preview.support.issues.push_back({material::IssueSeverity::warning,
                "interpretation",
                issue.code,
                "native_program_inputs",
                issue.message});
        }
        if (input.normal_expected && !use_normal) {
            preview.support.issues.push_back({material::IssueSeverity::warning,
                "source",
                "normal_image_unavailable",
                "normal",
                "The preview uses the mesh normal while the native NOG image is unavailable"});
        }
        if (input.tint_mask_expected && !use_tint_mask) {
            preview.support.issues.push_back({material::IssueSeverity::warning,
                "source",
                "tint_mask_unavailable",
                "tint",
                "The preview uses the original color without the unavailable tint mask"});
        }
        return preview;
    }

    std::optional<asset::MaterialVertexPreparation> basic_material_vertices(
        const asset::MeshData &mesh, std::uint32_t mesh_index, const material::InstanceDesc &instance) {
        if (!mesh.uvs || (instance.textures.contains("normal") && (!mesh.normals || !mesh.tangents))) {
            return {};
        }
        asset::MaterialVertexPreparation vertex;
        vertex.mesh_index = mesh_index;
        vertex.algorithm = instance.algorithm;
        vertex.program = instance.program;
        vertex.inputs = material::default_vertex_inputs();
        vertex.selected = true;
        return vertex;
    }
}
