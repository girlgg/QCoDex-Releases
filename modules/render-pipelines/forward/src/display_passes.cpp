#include <stdexcept>
#include <qcodex/localization/message.hpp>
#include <qcodex/forward/display_geometry.hpp>
#include <qcodex/render/scene_source.hpp>
#include <algorithm>

namespace qcodex::pipeline {
    using namespace materials;
    bool append_display_passes(render::PassPlan &plan,
        const SceneGeometry &geometry,
        const DisplayGeometry &prepared,
        const std::map<const render::InstanceSet *, std::string> &instance_buffers,
        const std::string &prefix,
        VkExtent2D extent,
        VkSampleCountFlagBits samples,
        VkFormat depth_format,
        bool stencil,
        diagnostics::Failure &operation_failure) {
        using namespace render;
        const PassSource source{
            "display.hlsl", std::make_shared<const std::string>(frame_shader_source(FrameShader::display))};
        const auto hdr = prefix + "/hdr";
        const auto color = samples == VK_SAMPLE_COUNT_1_BIT ? hdr : prefix + "/hdr-msaa";
        const auto depth = prefix + "/depth";
        const auto base_pass = [&](GraphicsState state, bool blend) {
            PassGraphics pass;
            pass.source = source;
            pass.extent = extent;
            pass.state = std::move(state);
            pass.state.samples = samples;
            pass.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
            pass.state.depth_format = depth_format;
            pass.state.stencil_format = stencil ? depth_format : VK_FORMAT_UNDEFINED;
            pass.state.depth_test = true;
            pass.state.depth_write = false;
            pass.state.depth_compare = VK_COMPARE_OP_GREATER_OR_EQUAL;
            if (blend) {
                auto &b = pass.state.colors[0].blend;
                b.blendEnable = VK_TRUE;
                b.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
                b.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                b.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                b.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            }
            pass.colors = {{color, color == hdr ? "" : hdr, VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
            pass.depth = PassDepth{depth, VK_ATTACHMENT_LOAD_OP_LOAD, 0};
            pass.bindings = {{0, 0, prefix + "/frame"}, {0, 1, prefix + "/joints"}};
            return pass;
        };
        const auto output = prefix + "/output";
        const auto inspection = samples == VK_SAMPLE_COUNT_1_BIT ? output : prefix + "/inspection-msaa";
        if (inspection != output) {
            plan.resources.push_back({inspection,
                PassImage{vulkan::ImageDescription{extent,
                              VK_FORMAT_R8G8B8A8_UNORM,
                              VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
                              VK_IMAGE_ASPECT_COLOR_BIT,
                              samples},
                    {}}});
        }
        PassGraphics inspection_clear;
        inspection_clear.source = source;
        inspection_clear.vertex = "vs_inspection_clear";
        inspection_clear.fragment = "fs_inspection_clear";
        inspection_clear.extent = extent;
        inspection_clear.state.samples = samples;
        inspection_clear.state.depth_format = depth_format;
        inspection_clear.state.stencil_format = stencil ? depth_format : VK_FORMAT_UNDEFINED;
        inspection_clear.depth = PassDepth{depth, VK_ATTACHMENT_LOAD_OP_CLEAR, 0};
        inspection_clear.state.colors = {{VK_FORMAT_R8G8B8A8_UNORM}};
        inspection_clear.colors = {{inspection, inspection == output ? "" : output, VK_ATTACHMENT_LOAD_OP_CLEAR, {}}};
        inspection_clear.draws = {{}};
        std::vector<RenderPass> inspection_passes;
        inspection_passes.push_back({prefix + "/inspection-clear", std::move(inspection_clear), {}, 8});
        std::vector<RenderPass> inspection_facing;
        bool first_inspection = true;
        for (std::size_t n = 0; n < geometry.meshes.size(); ++n) {
            const auto &mesh = geometry.meshes[n];
            if (mesh.indices.empty() || mesh.vertices.empty()) {
                continue;
            }
            const auto base = prefix + "/mesh/" + std::to_string(mesh.mesh);
            qcodex::render::GraphicsState state_input_value;
            if (!scene_vertex_state(state_input_value, operation_failure)) {
                return false;
            }
            auto state = std::move(state_input_value);
            apply_vertex_stride(state, prepared.vertex_strides.at(n));
            auto pass = base_pass(std::move(state), false);
            pass.vertex = "vs_main";
            pass.fragment = "fs_inspection";
            pass.state.colors = {{VK_FORMAT_R8G8B8A8_UNORM}};
            pass.state.cull = VK_CULL_MODE_NONE;
            pass.state.depth_write = true;
            pass.colors = {{inspection,
                inspection == output ? "" : output,
                first_inspection ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD,
                {}}};
            pass.depth->load = first_inspection ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
            pass.bindings.push_back({2, 0, geometry.model_slots ? base + "/draw" : prefix + "/draw"});
            PassDraw draw;
            draw.vertex_buffers = {{0, base + "/vertices"}, {1, instance_buffers.at(mesh.placements.get())}};
            draw.index_buffer = base + "/indices";
            draw.count = static_cast<std::uint32_t>(mesh.indices.size());
            draw.instances = static_cast<std::uint32_t>(mesh.placements->values().size());
            draw.visibility_key = draw.activity_key = static_cast<std::uint32_t>(n);
            pass.draws = {std::move(draw)};
            auto facing_pass = pass;
            facing_pass.fragment = "fs_facing";
            inspection_facing.push_back({base + "/inspection-facing", std::move(facing_pass), {}, 8, display_facing});
            inspection_passes.push_back({base + "/inspection", std::move(pass), {}, 8});
            inspection_passes.back().hide_when_facing = true;
            first_inspection = false;
        }
        std::vector<RenderPass> facing, overlays;
        for (std::size_t n = 0; n < geometry.meshes.size(); ++n) {
            const auto &mesh = geometry.meshes[n];
            if (mesh.indices.empty() || mesh.vertices.empty()) {
                continue;
            }
            const auto base = prefix + "/mesh/" + std::to_string(mesh.mesh);
            const auto &instance_buffer = instance_buffers.at(mesh.placements.get());
            const auto count = static_cast<std::uint32_t>(mesh.placements->values().size());
            const auto positive = mesh.placements->positive_count();
            for (unsigned mirror = 0; mirror < 2; ++mirror) {
                const auto first = mirror ? positive : 0u;
                const auto end = mirror ? count : positive;
                if (first == end) {
                    continue;
                }
                qcodex::render::GraphicsState read_1_input_value;
                if (!scene_vertex_state(read_1_input_value, operation_failure)) {
                    return false;
                }
                auto read_1 = std::move(read_1_input_value);
                apply_vertex_stride(read_1, prepared.vertex_strides.at(n));
                auto pass = base_pass(std::move(read_1), false);
                pass.vertex = "vs_main";
                pass.fragment = "fs_facing";
                pass.state.depth_write = true;
                if (mirror) {
                    pass.state.front = VK_FRONT_FACE_CLOCKWISE;
                }
                PassDraw draw;
                draw.vertex_buffers = {{0, base + "/vertices"}, {1, instance_buffer}};
                draw.index_buffer = base + "/indices";
                draw.count = static_cast<std::uint32_t>(mesh.indices.size());
                draw.first_instance = first;
                draw.instances = end - first;
                draw.visibility_key = draw.activity_key = static_cast<std::uint32_t>(n);
                pass.draws = {std::move(draw)};
                facing.push_back(
                    {base + (mirror ? "/facing-mirrored" : "/facing"), std::move(pass), {}, 7, display_facing});
            }
            if (!prepared.samples.at(n)) {
                continue;
            }
            qcodex::render::GraphicsState state_input_value;
            if (!scene_vertex_state(state_input_value, operation_failure)) {
                return false;
            }
            auto state = std::move(state_input_value);
            std::erase_if(state.vertices, [](const auto &v) {
                return v.binding != 1;
            });
            std::erase_if(state.attributes, [](const auto &a) {
                return a.binding != 1;
            });
            state.topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
            for (const auto flag : {display_normals, display_tangents}) {
                auto pass = base_pass(state, true);
                pass.vertex = flag == display_normals ? "vs_normal" : "vs_tangent";
                pass.fragment = "fs_direction";
                pass.bindings.push_back({1, 0, base + "/directions"});
                if (mesh.frame_deformation) {
                    pass.vertex = flag == display_normals ? "vs_deformed_normal" : "vs_deformed_tangent";
                    pass.bindings.push_back({1, 1, base + "/vertices"});
                }
                PassDraw draw;
                draw.vertex_buffers = {{1, instance_buffer}};
                draw.count = prepared.samples[n] * 6;
                draw.instances = count;
                draw.visibility_key = draw.activity_key = static_cast<std::uint32_t>(n);
                pass.draws = {std::move(draw)};
                overlays.push_back(
                    {base + (flag == display_normals ? "/normals" : "/tangents"), std::move(pass), {}, 7, flag});
            }
        }
        if (!geometry.skeleton.joints.empty()) {
            qcodex::render::GraphicsState state_input_value;
            if (!scene_vertex_state(state_input_value, operation_failure)) {
                return false;
            }
            auto state = std::move(state_input_value);
            std::erase_if(state.vertices, [](const auto &v) {
                return v.binding != 1;
            });
            std::erase_if(state.attributes, [](const auto &a) {
                return a.binding != 1;
            });
            state.vertices.insert(state.vertices.begin(), {0, 24, VK_VERTEX_INPUT_RATE_VERTEX});
            state.attributes.insert(state.attributes.begin(),
                {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12}});
            state.cull = VK_CULL_MODE_BACK_BIT;
            for (const bool hidden : {true, false}) {
                auto pass = base_pass(state, true);
                pass.vertex = "vs_skeleton";
                pass.fragment = hidden ? "fs_skeleton_hidden" : "fs_skeleton";
                pass.state.depth_compare = hidden ? VK_COMPARE_OP_LESS : VK_COMPARE_OP_GREATER_OR_EQUAL;
                const auto stem = prefix + "/skeleton/";
                const auto draw = [&](const char *shape,
                                      const char *indices,
                                      const char *instances,
                                      std::uint32_t count,
                                      std::size_t size) {
                    PassDraw d;
                    d.vertex_buffers = {{0, stem + shape}, {1, stem + instances}};
                    d.index_buffer = stem + indices;
                    d.count = count;
                    d.instances = static_cast<std::uint32_t>(size);
                    pass.draws.push_back(std::move(d));
                };
                if (!geometry.skeleton.bones.empty()) {
                    draw("bone", "bone-indices", "bones", prepared.bone_indices, geometry.skeleton.bones.size());
                }
                draw("sphere", "sphere-indices", "joints", prepared.sphere_indices, geometry.skeleton.joints.size());
                overlays.push_back({stem + (hidden ? "hidden" : "visible"), std::move(pass), {}, 7, display_skeleton});
            }
        }
        if (geometry.collision && !geometry.collision->vertices.empty()) {
            const auto &collision = *geometry.collision;
            const auto stem = prefix + "/collision";
            for (const auto part : {0, 1, 2}) {
                GraphicsState state;
                state.vertices = {{0, 12, VK_VERTEX_INPUT_RATE_VERTEX}};
                state.attributes = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}};
                state.cull = part == 2 ? VK_CULL_MODE_NONE : VK_CULL_MODE_BACK_BIT;
                state.topology = part == 2 ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
                auto pass = base_pass(std::move(state), true);
                pass.vertex = "vs_collision";
                pass.fragment = part == 0 ? "fs_collision_hidden"
                    : part == 1           ? "fs_collision"
                                          : "fs_collision_constraint";
                pass.state.depth_compare = part == 0 ? VK_COMPARE_OP_LESS : VK_COMPARE_OP_GREATER_OR_EQUAL;
                if (part == 2) {
                    pass.state.depth_test = false;
                }
                for (std::uint32_t index = 0; index < collision.draws.size(); ++index) {
                    const auto &draw = collision.draws[index];
                    const auto count = part == 2 ? draw.lines : draw.triangles;
                    if (count) {
                        PassDraw item;
                        item.vertex_buffers = {{0, stem + "/vertices"}};
                        item.count = count;
                        item.first_vertex = draw.first + (part == 2 ? draw.triangles : 0);
                        item.first_instance = index + 1;
                        pass.draws.push_back(std::move(item));
                    }
                }
                if (!pass.draws.empty()) {
                    overlays.push_back({stem + "/" + std::to_string(part), std::move(pass), {}, 7, display_collision});
                }
            }
        }
        std::vector<RenderPass> inspection_overlays;
        for (const auto &overlay : overlays) {
            auto copy = overlay;
            copy.name += "/inspection";
            copy.surface_modes = 8;
            auto &graphics = std::get<PassGraphics>(copy.value);
            graphics.state.colors.front().format = VK_FORMAT_R8G8B8A8_UNORM;
            graphics.colors = {{inspection, inspection == output ? "" : output, VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
            inspection_overlays.push_back(std::move(copy));
        }
        auto scene = std::move(plan.passes);
        plan.passes.clear();
        plan.passes.reserve(
            scene.size() + facing.size() + overlays.size() * 2 + inspection_passes.size() + inspection_facing.size());
        const auto append = [&](std::vector<RenderPass> &passes) {
            plan.passes.insert(
                plan.passes.end(), std::make_move_iterator(passes.begin()), std::make_move_iterator(passes.end()));
        };
        for (auto &pass : scene) {
            const bool clear = pass.purpose == PassPurpose::view_clear;
            const bool composite = pass.purpose == PassPurpose::display_composite;
            pass.hide_when_facing = !clear && !composite;
            if (composite) {
                append(overlays);
            }
            plan.passes.push_back(std::move(pass));
            if (clear) {
                append(facing);
            }
        }
        append(inspection_passes);
        append(inspection_facing);
        append(inspection_overlays);
        return true;
    }
} // namespace qcodex::pipeline
