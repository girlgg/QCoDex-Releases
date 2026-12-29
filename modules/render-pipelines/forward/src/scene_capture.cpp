#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/forward/scene_capture.hpp>
#include <qcodex/pipeline/outputs.hpp>
#include <qcodex/pipeline/pipeline.hpp>
#include <qcodex/forward/scene_techniques.hpp>
#include <algorithm>
#include <ranges>
#include <set>
#include <string_view>
#include <unordered_set>
namespace qcodex::pipeline {
    using namespace materials;
    namespace {
        diagnostics::Failure invalid(localization::Text message) {
            return {"invalid_content", std::move(message)};
        }
        bool format(AccumulationFormat f, VkFormat &operation_output, diagnostics::Failure &operation_failure) {
            switch (f) {
            case AccumulationFormat::rg11b10_ufloat: {
                operation_output = VK_FORMAT_B10G11R11_UFLOAT_PACK32;
                return true;
            }
            case AccumulationFormat::rgba16_float: {
                operation_output = VK_FORMAT_R16G16B16A16_SFLOAT;
                return true;
            }
            case AccumulationFormat::rgba8_unorm: {
                operation_output = VK_FORMAT_R8G8B8A8_UNORM;
                return true;
            }
            case AccumulationFormat::rg8_unorm: {
                operation_output = VK_FORMAT_R8G8_UNORM;
                return true;
            }
            }
            operation_failure = {"invalid_content", "Unknown declared path accumulation format"};
            return false;
        }
        bool format(PreparationFormat f, VkFormat &operation_output, diagnostics::Failure &operation_failure) {
            switch (f) {
            case PreparationFormat::rgba8_unorm: {
                operation_output = VK_FORMAT_R8G8B8A8_UNORM;
                return true;
            }
            case PreparationFormat::r32_float: {
                operation_output = VK_FORMAT_R32_SFLOAT;
                return true;
            }
            case PreparationFormat::rgba32_float: {
                operation_output = VK_FORMAT_R32G32B32A32_SFLOAT;
                return true;
            }
            }
            operation_failure =
                invalid(qcodex::localization::message("message.scene-capture.unknown_raw_preparation_format"));
            return false;
        }
    } // namespace

    bool configure_scene_capture(ScenePlan &result,
        const SceneGeometry &geometry,
        std::span<const SceneMaterial> materials,
        const PreparedImageUploads &uploads,
        std::span<const ProcessingGroup> groups,
        const SceneOutputSelection &request,
        VkExtent2D viewport,
        std::array<std::uint32_t, 2> samples,
        const std::string &depth,
        diagnostics::Failure &operation_failure) {
        const auto append_scene_resource = [&](SceneOutputPlan &out, const std::string &name) {
            // BF 的 HDR 直接读取实际颜色附件，其他管线也可能声明同名的 /hdr。
            if (!bf_output_suffix(name).empty() && (!geometry.pipeline || geometry.pipeline->kind() != Kind::bf)) {
                operation_failure = invalid("BF frame output requires the BF pipeline: " + name);
                return false;
            }
            auto actual = result.execution.passes.resources.end();
            if (scene_raw_output(name)) {
                const auto &id = name == weather_depth_output ? result.map_weather_depth_resource
                                                              : result.map_water_sun_moments_resource;
                if (!id.empty()) {
                    actual = std::ranges::find(result.execution.passes.resources, id, &render::PassResource::id);
                }
            } else {
                const auto suffix = scene_output_suffix(name);
                actual = std::ranges::find_if(result.execution.passes.resources, [&](const auto &resource) {
                    return resource.id.ends_with(suffix);
                });
            }
            if (actual == result.execution.passes.resources.end()) {
                operation_failure = invalid("The active frame has no generated scene resource " + name);
                return false;
            }
            if (const auto *buffer = std::get_if<render::PassBuffer>(&actual->value())) {
                if (!(buffer->usage & VK_BUFFER_USAGE_TRANSFER_SRC_BIT)) {
                    operation_failure = invalid("Scene buffer does not support readback " + name);
                    return false;
                }
                out.resources.push_back({actual->id, name, false, buffer->size});
                return true;
            }
            auto image = std::get<render::PassImage>(actual->value());
            image.description.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
            out.resources.push_back({actual->id, name, false, image.description});
            *actual = render::PassResource(actual->id, std::move(image), actual->immutable, actual->lifetime);
            return true;
        };
        const ProcessingGroup *group = nullptr;
        SceneOutputPlan out;
        out.max_bytes = request.max_bytes;
        const auto retain_inputs = [&](bool frame_attachments) {
            out.image_sources = uploads.sources;
            out.camera_composition_frame_resource = result.execution.camera_composition_frame_uniform;
            std::set<std::string> bound_resources;
            for (const auto &material : materials) {
                out.scene_materials.push_back({material.id, material.instance, material.bound});
                for (const auto &binding : material.bound.bindings) {
                    bound_resources.insert(binding.resource);
                }
            }
            std::set<std::string_view> needed;
            if (frame_attachments) {
                // 从请求的结果反查当前帧生产者，单独捕获计算输出时也保留前序几何的静态输入。
                for (const auto &output : out.resources) {
                    needed.insert(output.resource);
                }
                for (const auto &pass : result.execution.passes.passes | std::views::reverse) {
                    if (const auto *compute = std::get_if<render::PassCompute>(&pass.value)) {
                        if (std::ranges::any_of(compute->bindings, [&](const auto &binding) {
                            return needed.contains(binding.resource);
                        })) {
                            for (const auto &binding : compute->bindings) {
                                needed.insert(binding.resource);
                            }
                            if (compute->indirect) {
                                needed.insert(compute->indirect->first);
                            }
                        }
                    } else if (const auto *graphics = std::get_if<render::PassGraphics>(&pass.value)) {
                        if (std::ranges::any_of(graphics->colors,
                                [&](const auto &color) {
                            return needed.contains(color.image);
                        }) ||
                            (graphics->depth && needed.contains(graphics->depth->image))) {
                            for (const auto &binding : graphics->bindings) {
                                bound_resources.insert(binding.resource);
                            }
                        }
                    }
                }
            }
            // Retain shared input payloads, including generated texture/processing UBOs.
            // Per-frame UBO writes are captured after record instead of hashing defaults.
            // 执行计划在采集期间保持不变，借用名称避免按资源重复扫描全部绘制。
            std::unordered_set<std::string_view> frame_writes;
            frame_writes.reserve(result.execution.frame_inputs.size() + result.execution.draw_uniforms.size() + 2);
            frame_writes.insert(result.execution.frame_uniform);
            frame_writes.insert(result.execution.camera_composition_frame_uniform);
            for (const auto &input : result.execution.frame_inputs) {
                frame_writes.insert(input);
            }
            for (const auto &draw : result.execution.draw_uniforms) {
                frame_writes.insert(draw.uniform);
            }
            for (const auto &resource : result.execution.passes.resources) {
                const auto *buffer = std::get_if<render::PassBuffer>(&resource.value());
                std::size_t initialized = 0;
                if (buffer) {
                    std::size_t count;
                    if (!buffer->initial_size(count, operation_failure)) {
                        return false;
                    }
                    initialized = count;
                }
                if (!frame_writes.contains(resource.id) &&
                    (bound_resources.contains(resource.id) ||
                        // 计算着色器也可能直接读取静态几何表。只保留有初始内容的不可变输入。
                        (resource.immutable && initialized && needed.contains(resource.id)) ||
                        (buffer && (buffer->usage & VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT) && initialized))) {
                    out.input_resources.push_back(resource);
                }
            }
            for (const auto &mesh : geometry.meshes) {
                const auto material = std::ranges::find(materials, mesh.material, &SceneMaterial::instance);
                out.mesh_materials.push_back(
                    material == materials.end() ? std::nullopt : std::optional<std::uint64_t>(material->id));
            }
            return true;
        };
        std::set<std::string> unique;
        for (const auto &name : request.resources) {
            if (!unique.insert(name).second) {
                operation_failure =
                    invalid(qcodex::localization::message("message.scene-capture.duplicate_raw_preparation_resource"));
                return false;
            }
        }
        if (!request.scene_sample_depth && request.owners.empty() && !request.resources.empty() &&
            std::ranges::all_of(request.resources, is_scene_capture_output)) {
            for (const auto &name : request.resources) {
                if (!append_scene_resource(out, name)) {
                    return false;
                }
            }
            if (!render::output_capture_peak(out.resources, out.max_bytes, out.peak_bytes, operation_failure)) {
                return false;
            }
            if (std::ranges::all_of(request.resources, [](const auto &name) {
                return !bf_output_suffix(name).empty();
            })) {
                out.group = "bf_frame";
                if (!retain_inputs(true)) {
                    return false;
                }
            }
            result.raw_outputs = std::move(out);
            return true;
        }
        if (request.owners.empty()) {
            operation_failure = invalid(qcodex::localization::message(
                "message.scene-capture.raw_output_owner_is_not_present_in_resolved_geometry"));
            return false;
        }
        const auto &first = *request.owners.front();
        const auto &execution = first.program->execution;
        const bool material_outputs = std::ranges::any_of(request.resources, [&](const std::string &name) {
            return !scene_raw_output(name);
        });
        if (material_outputs) {
            if (!execution.accumulation || !execution.accumulation->preparation || !first.accumulation_enabled) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.scene-capture.raw_capture_requires_an_enabled_accumulation_preparation_owner"));
                return false;
            }
            out.group = execution.accumulation->group;
            const auto found = std::ranges::find(groups, out.group, &ProcessingGroup::group);
            if (found == groups.end() || !found->visible_owner) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.scene-capture.selected_raw_group_was_not_generated_by_visible_owner_geometry"));
                return false;
            }
            group = &*found;
        }
        out.owners = request.owners;
        if (!retain_inputs(false)) {
            return false;
        }
        for (const auto &owner : request.owners) {
            if (!owner || owner->program->description.key != first.program->description.key ||
                (material_outputs &&
                    (owner->program->execution.accumulation != execution.accumulation ||
                        !owner->accumulation_enabled))) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.scene-capture.raw_owner_program_group_selection_is_inconsistent"));
                return false;
            }
            const auto selected = std::ranges::find(materials, owner, &SceneMaterial::instance);
            if (selected == materials.end()) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.scene-capture.raw_owner_material_is_absent_from_the_actual_scene_plan"));
                return false;
            }
            out.owner_materials.push_back(selected->id);
        }
        for (std::size_t n = 0; n < geometry.meshes.size(); ++n) {
            const auto &mesh = geometry.meshes[n];
            if (!mesh.indices.empty() && std::ranges::find(request.owners, mesh.material) != request.owners.end()) {
                out.owner_meshes.push_back(std::uint32_t(n));
            }
        }
        if (out.owner_meshes.empty()) {
            operation_failure =
                invalid(qcodex::localization::message("message.scene-capture.raw_owner_has_no_indexed_draw"));
            return false;
        }
        VkExtent2D grid = viewport;
        if (material_outputs) {
            const auto &preparation = *execution.accumulation->preparation;
            const auto scaled = [&](std::uint32_t value,
                                    std::uint32_t &callback_output,
                                    diagnostics::Failure &callback_failure) -> bool {
                const auto v = std::uint64_t(value) * preparation.grid_scale[0];
                const auto d = preparation.grid_scale[1];
                if (!d || v / d + (v % d != 0) > UINT32_MAX) {
                    callback_failure =
                        invalid(qcodex::localization::message("message.scene-capture.raw_preparation_grid_is_invalid"));
                    return false;
                }
                callback_output = std::uint32_t(v / d + (v % d != 0));
                return true;
            };
            std::uint32_t read_1;
            if (!scaled(viewport.width, read_1, operation_failure)) {
                return false;
            }
            std::uint32_t read_2;
            if (!scaled(viewport.height, read_2, operation_failure)) {
                return false;
            }
            grid = {read_1, read_2};
        }
        for (const auto &name : request.resources) {
            if (scene_raw_output(name)) {
                if (!append_scene_resource(out, name)) {
                    return false;
                }
                continue;
            }
            const auto &accumulation = *execution.accumulation;
            const auto &preparation = *accumulation.preparation;
            const auto declared = std::ranges::find(preparation.resources, name, &PreparationResource::id);
            PreparationResource declaration;
            std::optional<VkFormat> accumulation_format;
            bool path_resource = false;
            if (declared != preparation.resources.end()) {
                declaration = *declared;
            } else if (execution.accumulation->path_screen) {
                // These are existing, actually consumed path resources. The
                // attachment formats remain owned by accumulation.targets.
                path_resource = true;
                if (name == "path_samples") {
                    declaration.kind = PreparationKind::buffer;
                    declaration.bytes_per_grid_pixel = render::RaySampleProcessing::sample_bytes;
                } else if (name == "path_depth") {
                    declaration.kind = PreparationKind::texture2d;
                    declaration.format = PreparationFormat::r32_float;
                } else {
                    constexpr std::string_view prefix = "path_target_";
                    if (!name.starts_with(prefix) || name.size() != prefix.size() + 1 || name.back() < '0' ||
                        name.back() > '9' || std::size_t(name.back() - '0') >= execution.accumulation->targets.size()) {
                        operation_failure = {
                            "invalid_content", "Raw path resource is not declared by the selected owner"};
                        return false;
                    }
                    VkFormat selected;
                    if (!format(execution.accumulation->targets[std::size_t(name.back() - '0')],
                            selected,
                            operation_failure)) {
                        return false;
                    }
                    accumulation_format = selected;
                    declaration.kind = PreparationKind::texture2d;
                }
            } else {
                operation_failure = invalid(qcodex::localization::message(
                    "message.scene-capture.raw_resource_is_not_declared_by_the_selected_owner"));
                return false;
            }
            const auto resource_grid = path_resource ? viewport : grid;
            const auto id = group->resources.find(name);
            if (id == group->resources.end()) {
                operation_failure = invalid(
                    qcodex::localization::message("message.scene-capture.declared_raw_resource_was_not_generated"));
                return false;
            }
            auto actual = std::ranges::find(result.execution.passes.resources, id->second, &render::PassResource::id);
            if (actual == result.execution.passes.resources.end()) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.scene-capture.generated_raw_resource_is_absent_from_the_actual_plan"));
                return false;
            }
            render::OutputResource selected;
            selected.resource = id->second;
            selected.label = name;
            if (declaration.kind == PreparationKind::buffer) {
                auto value = std::get<render::PassBuffer>(actual->value());
                const auto pixels = std::uint64_t(resource_grid.width) * resource_grid.height;
                if (!declaration.bytes_per_grid_pixel || pixels > UINT64_MAX / declaration.bytes_per_grid_pixel ||
                    value.size != pixels * declaration.bytes_per_grid_pixel) {
                    operation_failure = invalid(qcodex::localization::message(
                        "message.scene-capture.raw_buffer_differs_from_its_declared_grid_size"));
                    return false;
                }
                value.usage |= VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
                selected.description = value.size;
                *actual = render::PassResource(actual->id, std::move(value), actual->immutable, actual->lifetime);
            } else if (declaration.kind == PreparationKind::texture2d ||
                declaration.kind == PreparationKind::texture2d_array) {
                auto value = std::get<render::PassImage>(actual->value());
                const auto &d = value.description;
                const auto layers = declaration.kind == PreparationKind::texture2d_array ? declaration.layers : 1;
                bool condition_read_6 = static_cast<bool>(d.size.width != resource_grid.width);
                if (!condition_read_6) {
                    bool condition_read_5 = static_cast<bool>(d.size.height != resource_grid.height);
                    if (!condition_read_5) {
                        VkFormat read_3;
                        if (accumulation_format) {
                            read_3 = *accumulation_format;
                        } else if (!format(declaration.format, read_3, operation_failure)) {
                            return false;
                        }
                        bool condition_read_4 = static_cast<bool>(d.format != std::move(read_3));
                        if (!condition_read_4) {
                            condition_read_4 = static_cast<bool>(d.array_layers != layers ||
                                d.array_view != (declaration.kind == PreparationKind::texture2d_array) ||
                                d.type != VK_IMAGE_TYPE_2D || d.depth != 1 || d.samples != VK_SAMPLE_COUNT_1_BIT ||
                                d.mip_levels != 1);
                        }
                        condition_read_5 = static_cast<bool>(condition_read_4);
                    }
                    condition_read_6 = static_cast<bool>(condition_read_5);
                }
                if (condition_read_6) {
                    operation_failure = invalid(qcodex::localization::message(
                        "message.scene-capture.raw_texture_differs_from_its_full_declared_grid_format_shape"));
                    return false;
                }

                value.description.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
                selected.description = value.description;
                *actual = render::PassResource(actual->id, std::move(value), actual->immutable, actual->lifetime);
            } else {
                operation_failure = invalid(qcodex::localization::message(
                    "message.scene-capture.samplers_3d_textures_and_ordinary_multisample_inputs_are_not_raw_outputs"));
                return false;
            }
            out.resources.push_back(std::move(selected));
        }
        if (request.scene_sample_depth) {
            auto actual = std::ranges::find(result.execution.passes.resources, depth, &render::PassResource::id);
            if (actual == result.execution.passes.resources.end()) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.scene-capture.scene_sample_depth_is_not_produced_by_the_existing_frame_plan"));
                return false;
            }
            auto value = std::get<render::PassImage>(actual->value());
            const auto &d = value.description;
            if (d.format != VK_FORMAT_R32G32_SFLOAT || d.size.width != viewport.width * samples[0] ||
                d.size.height != viewport.height * samples[1] || d.array_layers != 1 ||
                d.samples != VK_SAMPLE_COUNT_1_BIT || d.mip_levels != 1) {
                operation_failure = invalid(qcodex::localization::message(
                    "message.scene-capture.scene_sample_depth_differs_from_its_current_sample_grid"));
                return false;
            }
            value.description.usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
            out.resources.push_back({actual->id, "scene_sample_depth", true, value.description});
            *actual = render::PassResource(actual->id, std::move(value), actual->immutable, actual->lifetime);
        }
        std::uint64_t read_4;
        if (!render::output_capture_peak(out.resources, out.max_bytes, read_4, operation_failure)) {
            return false;
        }

        out.peak_bytes = std::move(read_4);
        result.raw_outputs = std::move(out);

        return true;
    }
} // namespace qcodex::pipeline
