#include "workbench.hpp"
#include <qcodex/forward/frame_inputs.hpp>
#include <qcodex/render/camera.hpp>
#include <algorithm>
#include <bit>
#include <regex>
#include <qcodex/localization/message.hpp>
namespace qcodex::render {
    namespace {
        using namespace frame_inputs;
        /** @brief 按显式绑定隔离网格材质，复用实际命中源码求候选覆盖及阴影；不要求 bindless。 */
        std::uint32_t coverage_binding(std::uint32_t mesh, std::uint32_t group, std::uint32_t binding) {
            return mesh * 1024 + group * 128 + binding;
        }
        PassBinding coverage_binding(const PassBinding &binding, std::uint32_t mesh) {
            if (binding.group == 0 ||
                (binding.group == 3 && binding.binding != 4 && binding.binding != 5 && binding.binding != 6 &&
                    binding.binding != 15)) {
                return binding;
            }
            return {4, coverage_binding(mesh, binding.group, binding.binding), binding.resource};
        }
        /** @brief 覆盖查询与当前材质入口实际使用的源码及显式资源；不合并不同网格的参数或绑定。 */
        struct RayCoverageProgram {
            PassSource source;
            std::vector<PassBinding> bindings;
        };
        RayCoverageProgram coverage_source(
            const RayScenePlan &frame, const PassSource &base, const RaySceneMesh *material = nullptr) {
            RayCoverageProgram result;
            std::string text =
                "#define QCODEX_RAY_COVERAGE 1\n"
                "bool qcodex_ray_coverage(uint instance, uint primitive, float2 bary, bool front, float3 direction);\n"
                "float3 qcodex_ray_transmission(uint instance, uint primitive, float2 bary, bool front, float3 direction);\n";
            const std::regex declaration(R"(\[\[vk::binding\(\s*(\d+)\s*,\s*(\d+)\s*\)\]\])");
            const auto append_material = [&](const RaySceneMesh &mesh, std::uint32_t index, std::string_view name) {
                // 命名空间内保留普通材质函数，工作组属性仅由外层 dispatch 入口持有。
                const auto original = std::regex_replace(
                    *mesh.hit_source.text, std::regex(R"(\[(numthreads\s*\([^)]*\)|earlydepthstencil)\])"), "");
                text += "namespace " + std::string(name) + " {\n";
                std::size_t previous = 0;
                for (auto i = std::sregex_iterator(original.begin(), original.end(), declaration);
                    i != std::sregex_iterator();
                    ++i) {
                    const auto &match = *i;
                    const auto binding = static_cast<std::uint32_t>(std::stoul(match[1].str()));
                    const auto group = static_cast<std::uint32_t>(std::stoul(match[2].str()));
                    text.append(original, previous, match.position() - previous);
                    const auto remapped = coverage_binding(PassBinding{group, binding, {}}, index);
                    text += "[[vk::binding(" + std::to_string(remapped.binding) + "," + std::to_string(remapped.group) +
                        ")]]";
                    previous = match.position() + match.length();
                }
                text.append(original, previous);
                text += "\n}\n";
                for (const auto &binding : mesh.hit_bindings) {
                    if (binding.group != 0) {
                        result.bindings.push_back(coverage_binding(binding, index));
                    }
                }
                for (const auto &binding :
                    std::vector<PassBinding>{{3, 4, mesh.vertices}, {3, 5, mesh.indices}, {3, 6, mesh.placements}}) {
                    result.bindings.push_back(coverage_binding(binding, index));
                }
            };
            std::uint32_t material_binding = 0;
            for (const auto &mesh : frame.meshes) {
                material_binding = std::max(material_binding, mesh.visibility_key + 1);
                if (mesh.cutout || mesh.transmission) {
                    append_material(mesh, mesh.visibility_key, "ray_material_" + std::to_string(mesh.visibility_key));
                }
            }
            if (material) {
                // 当前入口使用固定的独立绑定区；相同实际源码与布局可复用不可变管线，
                // 各 pass 仍持有自己的参数、图像和几何资源，不按 programme 身份合并。
                append_material(*material, material_binding, "ray_current_material");
            }
            text += *base.text;
            text +=
                "\nbool qcodex_ray_coverage(uint instance, uint primitive, float2 bary, bool front, float3 direction) {\n";
            text += "uint2 info = path_instances[instance];\n";
            text += "switch(info.x) {\n";
            for (const auto &mesh : frame.meshes) {
                if (mesh.cutout) {
                    const auto index = std::to_string(mesh.visibility_key);
                    text += "case " + index + ": return ray_material_" + index +
                        "::path_coverage(info.y, primitive, bary, front, direction);\n";
                }
            }
            text += "default: return true; } }\n";
            text +=
                "float3 qcodex_ray_transmission(uint instance, uint primitive, float2 bary, bool front, float3 direction) {\n"
                "uint2 info = path_instances[instance];\nswitch(info.x) {\n";
            for (const auto &mesh : frame.meshes) {
                if (mesh.transmission) {
                    const auto index = std::to_string(mesh.visibility_key);
                    text += "case " + index + ": return ray_material_" + index +
                        "::path_transmission(info.y, primitive, bary, front, direction);\n";
                }
            }
            text += "default: return 0.0; } }\n";
            if (material) {
                text += "[numthreads(64,1,1)] void cs_ray_material(uint3 id:SV_DispatchThreadID) { "
                        "ray_current_material::cs_path_material(id); }\n";
            }
            result.source = {base.name + "/coverage" + (material ? "/material" : ""),
                std::make_shared<const std::string>(std::move(text))};
            return result;
        }
    }
    bool append_ray_technique(PassPlan &plan, const RayScenePlan &frame, diagnostics::Failure &operation_failure) {
        if (frame.technique != Technique::path_tracing) {
            operation_failure =
                diagnostics::Failure{"invalid_render_input", "Ray plan requires a ray rendering technique"};
            return false;
        }
        std::vector<PassRayInstance> instances;
        std::vector<RenderPass> builds;
        std::vector<std::array<std::uint32_t, 2>> table;
        for (const auto &mesh : frame.meshes) {
            const bool deform = frame.deform && mesh.skeletal_skinning;
            const auto blas = mesh.id + "/blas", positions = deform ? mesh.id + "/ray-positions" : mesh.vertices;
            if (deform) {
                PassBuffer output;
                output.size = std::uint64_t(mesh.vertex_count) * 12;
                output.host_visible = false;
                output.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT |
                    VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
                plan.resources.push_back({positions, std::move(output)});
                PassCompute skin{source(FrameShader::ray_deform, "ray_deform.hlsl"),
                    "cs_ray_deform",
                    {(mesh.vertex_count + 63) / 64, 1, 1},
                    {{0, 1, frame.joints_buffer}, {3, 0, mesh.vertices}, {3, 1, positions, true}}};
                builds.push_back({mesh.id + "/ray-deform", std::move(skin)});
            }
            std::vector<PassRayTriangles> triangles{{positions,
                mesh.indices,
                deform ? 12 : sizeof(SceneVertex),
                mesh.vertex_count,
                mesh.triangle_count,
                !mesh.cutout && !mesh.transmission}};
            plan.resources.push_back({blas, PassAccelerationStructure{std::move(triangles), deform}, !deform});
            builds.push_back({blas + "/build", PassAccelerationBuild{blas, deform, !deform}});
            std::uint32_t placement_index = 0;
            for (const auto &placement : mesh.instances->values()) {
                PassRayInstance instance;
                instance.bottom_level = blas;
                instance.transform = placement.transform;
                instance.material = static_cast<std::uint32_t>(instances.size());
                instance.flags = mesh.two_sided ? VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR : 0;
                if (mesh.front == VK_FRONT_FACE_CLOCKWISE) {
                    instance.flags |= VK_GEOMETRY_INSTANCE_TRIANGLE_FLIP_FACING_BIT_KHR;
                }
                instance.visibility_key = mesh.visibility_key;
                instance.placement_index = placement_index;
                table.push_back({mesh.visibility_key, placement_index++});
                instances.push_back(std::move(instance));
            }
        }
        if (instances.empty()) {
            operation_failure =
                diagnostics::Failure{"invalid_render_input", "Ray traversal has no indexed scene instances"};
            return false;
        }
        const auto top = frame.prefix + "/tlas";
        plan.resources.push_back({top, PassAccelerationStructure{std::move(instances), true}});
        builds.push_back({top + "/build", PassAccelerationBuild{top, true, !frame.deform}});
        plan.passes.insert(plan.passes.begin(), builds.begin(), builds.end());
        const auto composite = std::ranges::find(plan.passes, PassPurpose::display_composite, &RenderPass::purpose);
        if (composite == plan.passes.end()) {
            operation_failure =
                diagnostics::Failure{"invalid_render_input", "Ray rendering requires the common output pass"};
            return false;
        }
        const bool coverage = std::ranges::any_of(frame.meshes, [](const auto &mesh) {
            return mesh.cutout || mesh.transmission;
        });
        const auto instances_table = frame.prefix + "/path/instances";
        buffer(plan,
            instances_table,
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            bytes(std::span<const std::array<std::uint32_t, 2>>(table)));
        constexpr std::uint32_t tile_edge = 256;
        const auto tile_width = std::min(frame.extent.width, tile_edge);
        const auto tile_height = std::min(frame.extent.height, tile_edge);
        const auto capacity = tile_width * tile_height;
        std::uint32_t material_groups = 0;
        for (const auto &mesh : frame.meshes) {
            material_groups = std::max(material_groups, mesh.visibility_key + 1);
        }
        const auto states = frame.prefix + "/path/states", history = frame.prefix + "/path/history",
                   heads = frame.prefix + "/path/heads", links = frame.prefix + "/path/links",
                   active = frame.prefix + "/path/active", control = frame.prefix + "/path/control";
        const auto scratch = [&](const std::string &id, std::uint64_t size, VkBufferUsageFlags extra = 0) {
            PassBuffer value;
            value.size = size;
            value.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | extra;
            value.host_visible = false;
            plan.resources.push_back({id, std::move(value), false, ResourceLifetime::transient});
        };
        scratch(states, std::uint64_t(capacity) * 128);
        if (frame.sample_processing) {
            const auto &screen = *frame.sample_processing;
            scratch(screen.split_states, std::uint64_t(capacity) * RaySampleProcessing::split_state_bytes);
            scratch(screen.samples,
                std::uint64_t(frame.extent.width) * frame.extent.height * RaySampleProcessing::sample_bytes);
            plan.resources.push_back({screen.depth,
                PassImage{
                    vulkan::ImageDescription{
                        frame.extent, VK_FORMAT_R32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT},
                    {}},
                false,
                ResourceLifetime::transient});
        }
        scratch(heads, std::uint64_t(material_groups) * 4);
        scratch(links, std::uint64_t(capacity) * 4);
        scratch(active, std::uint64_t(capacity) * 4);
        scratch(control, 16 + std::uint64_t(material_groups) * 12, VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT);
        plan.resources.push_back({history,
            PassImage{
                vulkan::ImageDescription{frame.extent, VK_FORMAT_R32G32B32A32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT}, {}},
            false,
            ResourceLifetime::history});
        const auto denoise = frame.prefix + "/path/denoise";
        PassBuffer denoise_buffer;
        denoise_buffer.size = std::uint64_t(frame.extent.width) * frame.extent.height * 96;
        denoise_buffer.usage =
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        denoise_buffer.host_visible = false;
        denoise_buffer.external_shared = true;
        plan.resources.push_back({denoise, std::move(denoise_buffer), false, ResourceLifetime::history});
        auto global = source(frame.sample_processing ? FrameShader::path_screen_trace : FrameShader::path_trace,
            frame.sample_processing ? "path_trace_screen.hlsl" : "path_trace.hlsl");
        std::vector<PassBinding> coverage_bindings;
        std::vector<RayCoverageProgram> material_coverage;
        if (coverage) {
            material_coverage.reserve(frame.meshes.size());
            for (const auto &mesh : frame.meshes) {
                material_coverage.push_back(coverage_source(frame, global, &mesh));
            }
            auto query = coverage_source(frame, global);
            global = std::move(query.source);
            coverage_bindings = std::move(query.bindings);
        }
        std::vector<RenderPass> tracing;
        for (std::uint32_t sample = 0; sample < frame.batch_samples; ++sample) {
            for (std::uint32_t y = 0; y < frame.extent.height; y += tile_edge) {
                for (std::uint32_t x = 0; x < frame.extent.width; x += tile_edge) {
                    const auto width = std::min(tile_edge, frame.extent.width - x);
                    const auto height = std::min(tile_edge, frame.extent.height - y);
                    const auto stem = frame.prefix + "/path/sample/" + std::to_string(sample) + "/tile/" +
                        std::to_string(x) + "/" + std::to_string(y);
                    const auto append = [&](std::string name,
                                            PassSource shader,
                                            std::string entry,
                                            std::vector<PassBinding> bindings,
                                            std::uint32_t mesh,
                                            std::uint32_t bounce,
                                            std::uint32_t groups,
                                            std::optional<VkDeviceSize> indirect = {},
                                            const std::vector<PassBinding> *material_bindings = nullptr) {
                        const auto parameters = name + "/parameters";
                        buffer(plan,
                            parameters,
                            VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                            bytes(std::array<std::uint32_t, 12>{mesh,
                                bounce,
                                sample,
                                frame.max_depth,
                                x,
                                y,
                                width,
                                height,
                                material_groups,
                                capacity,
                                0,
                                0}));
                        const auto &query_bindings = material_bindings ? *material_bindings : coverage_bindings;
                        bindings.insert(bindings.end(), query_bindings.begin(), query_bindings.end());
                        bindings.push_back({3, 9, parameters});
                        if (frame.sample_processing) {
                            const auto &screen = *frame.sample_processing;
                            bindings.insert(bindings.end(),
                                {{3, 16, screen.split_states, entry == "cs_path_init"},
                                    {3, 17, screen.samples, entry == "cs_path_init"},
                                    {3, 18, screen.depth, entry == "cs_path_accumulate"}});
                        }
                        bindings.insert(bindings.end(),
                            {{3, 10, heads, entry == "cs_path_reset"},
                                {3, 11, links, entry == "cs_path_trace"},
                                {3, 12, active, entry == "cs_path_compact"},
                                {3, 13, control, entry == "cs_path_reset"}});
                        PassCompute compute{std::move(shader), std::move(entry), {groups, 1, 1}, std::move(bindings)};
                        if (indirect) {
                            compute.indirect = std::pair{control, *indirect};
                        }
                        tracing.push_back({std::move(name), std::move(compute), {}, 3});
                        tracing.back().path_sample = sample;
                    };
                    const auto groups = (width * height + 63) / 64;
                    append(stem + "/init",
                        global,
                        "cs_path_init",
                        {{0, 0, frame.frame_uniform}, {3, 1, states, true}},
                        0,
                        0,
                        groups);
                    for (std::uint32_t bounce = 0; bounce < frame.max_depth; ++bounce) {
                        const auto step = stem + "/bounce/" + std::to_string(bounce);
                        append(step + "/reset", global, "cs_path_reset", {}, 0, bounce, (material_groups + 63) / 64);
                        append(step + "/compact", global, "cs_path_compact", {{3, 1, states}}, 0, bounce, groups);
                        auto common = frame.frame_bindings;
                        common.insert(common.end(), {{3, 0, top}, {3, 1, states}, {3, 2, instances_table}});
                        append(step + "/trace", global, "cs_path_trace", std::move(common), 0, bounce, groups, 4);
                        for (std::size_t mesh_index = 0; mesh_index < frame.meshes.size(); ++mesh_index) {
                            const auto &mesh = frame.meshes[mesh_index];
                            auto bindings = frame.frame_bindings;
                            if (!coverage) {
                                bindings.insert(bindings.end(), mesh.hit_bindings.begin(), mesh.hit_bindings.end());
                            }
                            bindings.insert(bindings.end(),
                                {{3, 0, top},
                                    {3, 1, states},
                                    {3, 2, instances_table},
                                    {3, 4, mesh.vertices},
                                    {3, 5, mesh.indices},
                                    {3, 6, mesh.placements}});
                            append(step + "/material/" + std::to_string(mesh.visibility_key),
                                coverage ? material_coverage[mesh_index].source : mesh.hit_source,
                                coverage ? "cs_ray_material" : "cs_path_material",
                                std::move(bindings),
                                mesh.visibility_key,
                                bounce,
                                1,
                                16 + VkDeviceSize(mesh.visibility_key) * 12,
                                coverage ? &material_coverage[mesh_index].bindings : nullptr);
                        }
                    }
                    append(stem + "/accumulate",
                        global,
                        "cs_path_accumulate",
                        {{0, 0, frame.frame_uniform},
                            {3, 1, states},
                            {3, 7, frame.hdr},
                            {3, 8, history},
                            {3, 14, denoise}},
                        0,
                        0,
                        groups);
                }
            }
            if (frame.sample_processing) {
                const auto &screen = *frame.sample_processing;
                for (auto pass : screen.complete) {
                    pass.name += "/sample/" + std::to_string(sample);
                    pass.path_sample = sample;
                    pass.surface_modes = 3;
                    tracing.push_back(std::move(pass));
                }
                const auto parameters = frame.prefix + "/path/screen/sample/" + std::to_string(sample) + "/parameters";
                buffer(plan,
                    parameters,
                    VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                    bytes(std::array<std::uint32_t, 12>{0,
                        0,
                        sample,
                        frame.max_depth,
                        0,
                        0,
                        frame.extent.width,
                        frame.extent.height,
                        material_groups,
                        capacity,
                        0,
                        0}));
                RenderPass accumulate{frame.prefix + "/path/screen/sample/" + std::to_string(sample) + "/accumulate",
                    PassCompute{global,
                        "cs_path_accumulate_screen",
                        {(frame.extent.width + 7) / 8, (frame.extent.height + 7) / 8, 1},
                        {{0, 0, frame.frame_uniform},
                            {3, 8, history},
                            {3, 9, parameters},
                            {3, 17, screen.samples},
                            {3, 19, screen.resolved}}},
                    {},
                    3};
                accumulate.path_sample = sample;
                tracing.push_back(std::move(accumulate));
            }
        }
        const std::array<std::uint32_t, 3> image_groups{(frame.extent.width + 7) / 8, (frame.extent.height + 7) / 8, 1};
        tracing.push_back({frame.prefix + "/path/display-history",
            PassCompute{global,
                "cs_path_display",
                image_groups,
                {{0, 0, frame.frame_uniform}, {3, 7, frame.hdr}, {3, 8, history}}},
            {},
            3});
        tracing.push_back({frame.prefix + "/path/denoise-pack",
            PassCompute{global,
                "cs_path_denoise_pack",
                image_groups,
                {{0, 0, frame.frame_uniform}, {3, 8, history}, {3, 14, denoise}}},
            {},
            1});
        tracing.back().purpose = PassPurpose::denoise_pack;
        tracing.push_back({frame.prefix + "/path/denoise-unpack",
            PassCompute{global,
                "cs_path_denoise_unpack",
                image_groups,
                {{0, 0, frame.frame_uniform}, {3, 7, frame.hdr}, {3, 14, denoise}}},
            {},
            1});
        tracing.back().purpose = PassPurpose::denoise_unpack;
        plan.passes.insert(composite, std::make_move_iterator(tracing.begin()), std::make_move_iterator(tracing.end()));
        return true;
    }
    std::array<std::string, 5> deferred_targets(PassPlan &plan, std::string_view prefix, VkExtent2D extent) {
        std::array<std::string, 5> names;
        constexpr std::array suffix{"normal", "diffuse", "f0", "emission", "depth-valid"};
        for (std::size_t n = 0; n < names.size(); ++n) {
            names[n] = std::string(prefix) + "/gbuffer/" + suffix[n];
            plan.resources.push_back({names[n],
                PassImage{vulkan::ImageDescription{extent,
                              deferred_formats[n],
                              VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                  VK_IMAGE_USAGE_TRANSFER_DST_BIT},
                    {}}});
        }
        return names;
    }
    namespace {
        std::string receiver_target(
            PassPlan &plan, std::string_view prefix, VkExtent2D extent, std::string_view suffix) {
            auto name = std::string(prefix) + "/gbuffer/" + std::string(suffix);
            plan.resources.push_back({name,
                PassImage{vulkan::ImageDescription{extent,
                              VK_FORMAT_R16G16B16A16_SFLOAT,
                              VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                                  VK_IMAGE_USAGE_TRANSFER_DST_BIT},
                    {}}});
            return name;
        }
    }

    std::string deferred_receiver_source(PassPlan &plan, std::string_view prefix, VkExtent2D extent) {
        return receiver_target(plan, prefix, extent, "receiver-source-material");
    }

    DeferredReceiverTargets deferred_receiver_targets(
        PassPlan &plan, std::string_view prefix, VkExtent2D extent, bool has_color) {
        DeferredReceiverTargets targets;
        targets.normal = receiver_target(plan, prefix, extent, "receiver-normal-overlay");
        if (has_color) {
            targets.smoothness = receiver_target(plan, prefix, extent, "receiver-smoothness-overlay");
            targets.base_color = receiver_target(plan, prefix, extent, "receiver-color-overlay");
            targets.metalness = receiver_target(plan, prefix, extent, "receiver-metalness-overlay");
            targets.source_material = deferred_receiver_source(plan, prefix, extent);
        }
        return targets;
    }

    RenderPass deferred_lighting_pass(std::string prefix,
        VkExtent2D extent,
        std::string hdr,
        std::vector<PassBinding> bindings,
        const std::array<std::string, 5> &buffers,
        const DeferredReceiverTargets &receiver) {
        PassGraphics lighting;
        lighting.source = source(FrameShader::deferred_lighting, "deferred_lighting.hlsl");
        lighting.vertex = "vs_background";
        lighting.fragment = "fs_deferred";
        lighting.extent = extent;
        lighting.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
        lighting.colors = {{std::move(hdr), "", VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
        lighting.bindings = std::move(bindings);
        for (std::uint32_t n = 0; n < buffers.size(); ++n) {
            lighting.bindings.push_back({3, n, buffers[n]});
        }
        if (!receiver.normal.empty()) {
            lighting.fragment = "fs_deferred_receiver_normal";
            lighting.bindings.push_back({3, 5, receiver.normal});
        }
        if (!receiver.base_color.empty()) {
            lighting.fragment = "fs_deferred_receiver_material";
            lighting.bindings.push_back({3, 6, receiver.smoothness});
            lighting.bindings.push_back({3, 7, receiver.base_color});
            lighting.bindings.push_back({3, 8, receiver.metalness});
            lighting.bindings.push_back({3, 9, receiver.source_material});
        }
        lighting.draws = {{}};
        return {std::move(prefix) + "/deferred-lighting", std::move(lighting), {}, 3};
    }
} // namespace qcodex::render
