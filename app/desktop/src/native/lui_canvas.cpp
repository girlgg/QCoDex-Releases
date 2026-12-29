#include "lui_text.hpp"
#include "lui_tab.hpp"
#include <qcodex/localization/catalog.hpp>
#include <qcodex/render/pass_renderer.hpp>
#include <qcodex/render/image_upload.hpp>
#include <format>
#include <qcodex/vulkan/resources.hpp>
#include <qcodex/vulkan/context.hpp>
#include <backends/imgui_impl_vulkan.h>
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <immintrin.h>

namespace qcodex::desktop {
    namespace {
        /// @brief 菜单按设计分辨率绘制以保留小字号字形，独立控件沿用原分辨率。四边留白防止最外层线框被截断。
        struct Projection {
            Projection(const lui::Rect &bounds, bool menu) : origin{bounds.left, bounds.top} {
                const auto w = bounds.right - bounds.left, h = bounds.bottom - bounds.top;
                scale = (menu ? 1920.0f : 1024.0f) / std::max({w, h, 1.0f});
                extent = {
                    static_cast<unsigned>(std::ceil(w * scale)) + 8, static_cast<unsigned>(std::ceil(h * scale)) + 8};
            }
            lui::Point project(lui::Point point) const {
                return {(point.x - origin.x) * scale + 4, (point.y - origin.y) * scale + 4};
            }
            lui::Point origin;
            float scale;
            VkExtent2D extent;
        };

        /// @brief 每个非退化边生成两个三角形，避免依赖设备宽线特性。
        struct Vertex {
            float x, y, opacity;
        };
        void append_edge(std::vector<Vertex> &out, VkExtent2D size, lui::Point a, lui::Point b, float opacity) {
            const float dx = b.x - a.x, dy = b.y - a.y;
            const float length = std::hypot(dx, dy);
            if (length < 0.001f) {
                out.resize(out.size() + 6);
                return;
            }
            const auto corner = [&](lui::Point p, float side) {
                const float x = p.x - side * dy / length, y = p.y + side * dx / length;
                // GraphicsPipeline 使用负高度视口。
                return Vertex{2 * x / size.width - 1, 1 - 2 * y / size.height, opacity};
            };
            const auto first = corner(a, 1), second = corner(a, -1), third = corner(b, -1), fourth = corner(b, 1);
            out.insert(out.end(), {first, second, third, first, third, fourth});
        }

        std::vector<Vertex> wire_vertices(const lui::WidgetTree &tree, const Projection &projection) {
            std::vector<Vertex> vertices;
            vertices.reserve(tree.nodes.size() * 24);
            for (auto index : tree.draw_order) {
                const auto &layout = tree.nodes[index].layout;
                const auto &q = layout.corners;
                for (std::size_t i = 0; i < 4; ++i) {
                    append_edge(vertices,
                        projection.extent,
                        projection.project(q[i]),
                        projection.project(q[(i + 1) % 4]),
                        layout.visible ? (index ? 0.58f : 0.9f) : 0.19f);
                }
            }
            return vertices;
        }

        /// @brief 布局线框只写覆盖率，合成时使用当前工作台文字色。重叠隐藏项不能抹掉可见轮廓。
        render::PassPlan wireframe_plan(
            const lui::WidgetTree &tree, const Projection &projection, const SceneView::Services &graphics) {
            const auto vertices = wire_vertices(tree, projection);
            render::PassPlan plan;
            plan.compilation = graphics.compilation;
            plan.device_programs = graphics.programs;
            constexpr auto format = VK_FORMAT_R8G8B8A8_UNORM;
            render::PassImage target;
            target.description = {
                projection.extent, format, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT};
            plan.resources.emplace_back("canvas", std::move(target));
            render::PassGraphics pass;
            pass.source = {"lui_wireframe.hlsl", std::make_shared<const std::string>(R"(
[[vk::binding(2,0)]] Texture2D<float4> maskImage;
struct Pixel {
    float4 position : SV_Position;
    float opacity : TEXCOORD0;
};
Pixel vertex_main(float3 input : POSITION) {
    Pixel output;
    output.position = float4(input.xy, 0, 1);
    output.opacity = input.z;
    return output;
}
float4 pixel_main(Pixel input) : SV_Target0 {
    return float4(1, 1, 1, input.opacity);
}
)")};
            pass.vertex = "vertex_main";
            pass.fragment = "pixel_main";
            pass.extent = projection.extent;
            render::ColorTarget color;
            color.format = format;
            color.blend.blendEnable = VK_TRUE;
            color.blend.alphaBlendOp = VK_BLEND_OP_MAX;
            pass.state.colors.push_back(color);
            render::PassColor attachment;
            attachment.image = "canvas";
            attachment.clear.float32[0] = 1;
            attachment.clear.float32[1] = 1;
            attachment.clear.float32[2] = 1;
            pass.colors.push_back(attachment);
            pass.state.vertices.push_back({0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX});
            pass.state.attributes.push_back({0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0});
            if (!vertices.empty()) {
                const auto bytes = std::as_bytes(std::span(vertices));
                render::PassBuffer buffer;
                buffer.size = bytes.size();
                buffer.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
                buffer.initial.assign(bytes.begin(), bytes.end());
                plan.resources.emplace_back("vertices", std::move(buffer));
                render::PassDraw draw;
                draw.vertex_buffers.emplace_back(0, "vertices");
                draw.count = static_cast<std::uint32_t>(vertices.size());
                pass.draws.push_back(std::move(draw));
            }
            plan.passes.push_back({"lui.wireframe", std::move(pass)});
            return plan;
        }

        /// @brief 原生图片的物理块可能带边缘填充，UV 只覆盖逻辑尺寸。
        struct SampledImage {
            std::string resource;
            float u_scale, v_scale;
            float width = 1, height = 1;
        };
        // 每层占两个顶点属性和一个采样绑定，四层连同图文输入不超过 Vulkan 最低属性上限。
        constexpr std::size_t mask_limit = 4;
        using Vector4 = std::array<float, 4>;
        struct ImageVertex {
            float x, y, u, v;
            std::array<float, 3> rgb;
            float alpha;
            Vector4 clip, effects, grid;
            std::array<Vector4, mask_limit> masks, shapes;
        };

        bool prepare_image(const asset::ImageData &data,
            render::PreparedImageUpload &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (data.dimension != asset::ImageDimension::d2 || data.array_layers != 1 || data.depth != 1) {
                failure = {"unsupported_image_format", "LUI requires a 2D image"};
                return false;
            }
            std::vector<image::MipView> levels;
            for (const auto &mip : data.native_mips()) {
                levels.push_back({mip.level, mip.width, mip.height, mip.depth, mip.array_layers, mip.bytes});
            }
            return render::prepare_image_upload({data.width,
                                                    data.height,
                                                    data.depth,
                                                    data.array_layers,
                                                    data.dxgi_format,
                                                    data.mip_count,
                                                    data.selected_mip,
                                                    render::ImageDimension::d2,
                                                    data.srgb,
                                                    data.native_preview_omitted,
                                                    levels,
                                                    data.native_payload()},
                output,
                failure,
                stop);
        }

        /// @brief cod-3c nine_slice.cpp 02b91720，边距挤压时同步裁去边缘 UV，保留翻转。
        struct SliceAxis {
            std::array<float, 4> position;
            std::array<float, 4> uv;
        };
        SliceAxis slice_axis(
            const lui::ImageState &image, int axis, float extent, float dimension, float from, float to) {
            float a = image.margins[axis], b = image.margins[axis + 1];
            float u = image.fractions[axis], v = image.fractions[axis + 1];
            if (image.auto_slice) {
                a = b = std::min(extent, dimension) / 3.f;
                u = v = 1.f / 3.f;
            }
            if (a + b > extent) {
                const float ratio = extent / (a + b);
                a *= ratio;
                b = extent - a;
                u *= ratio;
                v *= ratio;
            }
            return {{0, a / extent, 1 - b / extent, 1}, {from, std::lerp(from, to, u), std::lerp(from, to, 1 - v), to}};
        }

        /// @brief 矩形裁剪沿树相交，纹理遮罩在局部坐标中采样。
        struct Clip {
            lui::Rect bounds{-1e20f, 1e20f, -1e20f, 1e20f};
            std::array<std::size_t, mask_limit> masks{};
            std::size_t depth = 0;
            Vector4 grid{};
            float contrast = 0;
            bool overflow = false;
            bool outside = false;
            void intersect(const lui::ComputedLayout &layout) {
                const auto &q = layout.corners;
                auto [x0, x1] = std::ranges::minmax(q, std::ranges::less{}, &lui::Point::x);
                auto [y0, y1] = std::ranges::minmax(q, std::ranges::less{}, &lui::Point::y);
                bounds.left = std::max(bounds.left, x0.x);
                bounds.right = std::min(bounds.right, x1.x);
                bounds.top = std::max(bounds.top, y0.y);
                bounds.bottom = std::min(bounds.bottom, y1.y);
            }
        };

        void compute_clips(const lui::WidgetTree &tree, const Projection &projection, std::vector<Clip> &clips) {
            // 画布含四像素留白。将实际视口与逐层剪裁结果一同保存，供提交、拾取和诊断使用。
            clips.assign(tree.nodes.size(), Clip{});
            const auto origin = projection.origin;
            clips.front().bounds = {origin.x - 4 / projection.scale,
                origin.x + (projection.extent.width - 4) / projection.scale,
                origin.y - 4 / projection.scale,
                origin.y + (projection.extent.height - 4) / projection.scale};
            for (std::size_t i = 0; i < tree.nodes.size(); ++i) {
                const auto &node = tree.nodes[i];
                auto &clip = clips[i];
                if (node.image.stencil) {
                    clip.intersect(node.layout);
                }
                if (node.image.mask_node) {
                    const auto mask = *node.image.mask_node;
                    clip.intersect(tree.nodes[mask].layout);
                    if (clip.depth == mask_limit) {
                        clip.overflow = true;
                    } else {
                        clip.masks[clip.depth++] = mask;
                    }
                }
                // cod-3c pixel_grid.cpp 029a9fe0 / 029b5120，单精度舍入后保留低字节。
                // 子节点启用时覆盖父作用域，兄弟沿用父值。
                if (node.image.grid_enabled) {
                    for (std::size_t k = 0; k < 4; ++k) {
                        const auto scaled = static_cast<float>(node.image.grid_size[k]) * projection.scale;
                        clip.grid[k] = static_cast<std::uint8_t>(_mm_cvttss_si32(_mm_set_ss(std::floor(scaled + .5f))));
                    }
                    clip.contrast =
                        static_cast<std::uint8_t>(_mm_cvttss_si32(_mm_set_ss(node.image.grid_contrast * 255.f))) /
                        255.f;
                }
                for (auto child : node.children) {
                    clips[child] = clip;
                }
                // 容器自身在裁剪区外时，未开启裁剪的子控件仍可能在区内。
                auto intersection = clip;
                intersection.intersect(node.layout);
                const auto &r = intersection.bounds;
                clip.outside = clip.overflow || r.left >= r.right || r.top >= r.bottom;
            }
        }

        /// @brief 一次提交对应固定顶点区间，时间轴只更新内容，不重建纹理和绘制批次。
        struct QuadBinding {
            std::size_t index, count;
            SampledImage texture;
            std::array<SampledImage, mask_limit> masks;
            unsigned blend;
            bool label;
        };

        /// @brief 逆变换到遮罩坐标，绘制和拾取共享圆角半径、宽高和翻转约定。
        bool mask_coordinates(const lui::WidgetNode &node, lui::Point local, Vector4 &uv, Vector4 &shape) {
            const auto &p = node.layout.corners;
            const auto &m = node.image;
            const float ax = p[1].x - p[0].x, ay = p[1].y - p[0].y, bx = p[3].x - p[0].x, by = p[3].y - p[0].y;
            const auto det = ax * by - ay * bx;
            if (det == 0) {
                return false;
            }
            const auto s = ((local.x - p[0].x) * by - (local.y - p[0].y) * bx) / det;
            const auto t = ((local.y - p[0].y) * ax - (local.x - p[0].x) * ay) / det;
            uv = {s, t, std::lerp(m.u_min, m.u_max, s), std::lerp(m.v_min, m.v_max, t)};
            const float w = std::hypot(ax, ay), h = std::hypot(bx, by);
            shape = {w, h, std::min({w * .5f, h * .5f, m.mask_radius}), 1.f};
            return true;
        }

        bool masks_contain(const lui::WidgetTree &tree, const Clip &clip, lui::Point point) {
            for (std::size_t i = 0; i < clip.depth; ++i) {
                Vector4 uv{}, shape{};
                if (!mask_coordinates(tree.nodes[clip.masks[i]], point, uv, shape)) {
                    return false;
                }
                const auto radius = shape[2];
                const float x = std::max(0.f, (std::abs(uv[0] - .5f) - .5f) * shape[0] + radius);
                const float y = std::max(0.f, (std::abs(uv[1] - .5f) - .5f) * shape[1] + radius);
                if (x * x + y * y > radius * radius) {
                    return false;
                }
            }
            return true;
        }

        void append_quad(std::vector<ImageVertex> &vertices,
            const Projection &projection,
            const lui::WidgetNode &node,
            const SampledImage &image,
            const Clip &clip,
            const lui::WidgetTree &tree,
            const std::array<SampledImage, mask_limit> &textures,
            bool label) {
            const lui::ImageState full;
            const auto &uv = label ? full : node.image;
            const auto &q = node.layout.corners;
            const float width = std::hypot(q[1].x - q[0].x, q[1].y - q[0].y);
            const float height = std::hypot(q[3].x - q[0].x, q[3].y - q[0].y);
            if (width <= 0 || height <= 0) {
                return;
            }
            auto xs = slice_axis(uv, 0, width, image.width, uv.u_min, uv.u_max);
            auto ys = slice_axis(uv, 2, height, image.height, uv.v_min, uv.v_max);
            const auto &r = clip.bounds;
            for (int y = 0; y < 3; ++y) {
                for (int x = 0; x < 3; ++x) {
                    if (xs.position[x + 1] <= xs.position[x] || ys.position[y + 1] <= ys.position[y]) {
                        continue;
                    }
                    for (unsigned index : {0u, 1u, 2u, 0u, 2u, 3u}) {
                        const int i = x + (index == 1 || index == 2), j = y + (index >= 2);
                        auto axis = [&](auto member) {
                            return q[0].*member + (q[1].*member - q[0].*member) * xs.position[i] +
                                (q[3].*member - q[0].*member) * ys.position[j];
                        };
                        const lui::Point local{axis(&lui::Point::x), axis(&lui::Point::y)};
                        const auto point = projection.project(local);
                        std::array<Vector4, mask_limit> masks{}, shapes{};
                        for (std::size_t k = 0; k < clip.depth; ++k) {
                            if (!mask_coordinates(tree.nodes[clip.masks[k]], local, masks[k], shapes[k])) {
                                return;
                            }
                            masks[k][2] *= textures[k].u_scale;
                            masks[k][3] *= textures[k].v_scale;
                        }
                        vertices.push_back({2 * point.x / projection.extent.width - 1,
                            1 - 2 * point.y / projection.extent.height,
                            xs.uv[i] * image.u_scale,
                            ys.uv[j] * image.v_scale,
                            node.layout.rgb,
                            node.layout.alpha,
                            {local.x - r.left, r.right - local.x, local.y - r.top, r.bottom - local.y},
                            {node.inputs.brightness,
                                node.image.blend == "multiply" ? 1.f : 0.f,
                                clip.contrast,
                                projection.scale},
                            clip.grid,
                            masks,
                            shapes});
                    }
                }
            }
        }

        /// @brief 采样原生颜色空间。线性附件按源透明度混合，最后一次性恢复直通透明度和显示颜色。
        render::PassSource image_shader() {
            return {"lui_image.hlsl", std::make_shared<const std::string>(R"(
[[vk::binding(0,0)]] Texture2D<float4> picture;
[[vk::binding(1,0)]] SamplerState linearSampler;
[[vk::binding(2,0)]] Texture2D<float4> mask0;
[[vk::binding(3,0)]] Texture2D<float4> mask1;
[[vk::binding(4,0)]] Texture2D<float4> mask2;
[[vk::binding(5,0)]] Texture2D<float4> mask3;
struct Pixel {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float4 color : COLOR0;
    float4 edges : TEXCOORD1;
    float4 effects : TEXCOORD2;
    float4 grid : TEXCOORD3;
    float4 masks0 : TEXCOORD4;
    float4 masks1 : TEXCOORD5;
    float4 masks2 : TEXCOORD6;
    float4 masks3 : TEXCOORD7;
    float4 shapes0 : TEXCOORD8;
    float4 shapes1 : TEXCOORD9;
    float4 shapes2 : TEXCOORD10;
    float4 shapes3 : TEXCOORD11;
};
Pixel image_vertex(float4 xyuv : POSITION, float4 tint : COLOR0, float4 edges : TEXCOORD1, float4 effects : TEXCOORD2, float4 grid : TEXCOORD3, float4 masks0 : TEXCOORD4,
    float4 masks1 : TEXCOORD5,
    float4 masks2 : TEXCOORD6,
    float4 masks3 : TEXCOORD7, float4 shapes0 : TEXCOORD8,
    float4 shapes1 : TEXCOORD9,
    float4 shapes2 : TEXCOORD10,
    float4 shapes3 : TEXCOORD11) {
    Pixel p;
    p.position = float4(xyuv.xy, 0, 1);
    p.uv = xyuv.zw;
    p.color = tint;
    p.edges = edges;
    p.effects = effects;
    p.grid=grid;
    p.masks0 = masks0;
    p.masks1 = masks1;
    p.masks2 = masks2;
    p.masks3 = masks3;
    p.shapes0 = shapes0;
    p.shapes1 = shapes1;
    p.shapes2 = shapes2;
    p.shapes3 = shapes3;
    return p;
}
float coverageMask(Texture2D<float4> tex,float4 uv,float4 shape,float scale){
    if(shape.w==0) return 1;
    float2 edge=min(uv.xy,1-uv.xy);
    clip(edge);
    float2 d=max(shape.z-edge*shape.xy,0);
    float alpha=shape.z>0?saturate((shape.z-length(d))*scale+0.5):1;
    return alpha*tex.SampleLevel(linearSampler,uv.zw,0).a;
}
float4 image_pixel(Pixel p) : SV_Target0 {
    float4 sampleValue = picture.Sample(linearSampler, p.uv);
    clip(p.edges);
    sampleValue.a *= coverageMask(mask0,p.masks0,p.shapes0,p.effects.w)
                    *coverageMask(mask1,p.masks1,p.shapes1,p.effects.w)
                    *coverageMask(mask2,p.masks2,p.shapes2,p.effects.w)
                    *coverageMask(mask3,p.masks3,p.shapes3,p.effects.w);
    // Approximate a screen-space grid. A zero block dimension disables that axis.
    float2 cell=fmod(max(p.position.xy-4,0),max(p.grid.xy+p.grid.zw,1));
    float2 gap=step(p.grid.xy,cell)*step(1,p.grid.xy);
    sampleValue.rgb *= 1-p.effects.z*max(gap.x,gap.y);
    float3 tint = max(p.color.rgb, 0.0);
    float3 linearTint = lerp(tint / 12.92, pow((tint + 0.055) / 1.055, 2.4), step(0.04045, tint));
    // Preview approximation for property 65. Preserve the original sample at zero.
    float3 color = sampleValue.rgb * linearTint * exp2(p.effects.x);
    float coverage = saturate(sampleValue.a * p.color.a);
    // Multiply contributes D * (S * A) + D * (1 - A). Other modes use SRC_ALPHA.
    return float4(p.effects.y > 0.5 ? color * coverage : color, coverage);
}
float4 display_vertex(uint index : SV_VertexID) : SV_Position {
    return float4(index == 1 ? 3 : -1, index == 2 ? 3 : -1, 0, 1);
}
float4 display_pixel(float4 position : SV_Position) : SV_Target0 {
    float4 value = picture.Load(int3(position.xy, 0));
    float3 rgb = saturate(value.rgb / max(value.a, 1e-6));
    float3 encoded = lerp(rgb * 12.92, 1.055 * pow(rgb, 1.0 / 2.4) - 0.055, step(0.0031308, rgb));
    return float4(encoded, value.a);
}
)")};
        }

        /// @brief 同一控件树仅上传每张可见图片一次。只合并连续同键项，跨图保持原有绘制顺序。
        std::size_t append_images(render::PassPlan &plan,
            const lui::WidgetTree &tree,
            const Projection &projection,
            const application::LuiImages &images,
            LuiLabels &labels,
            const VkClearColorValue &backdrop,
            bool warm,
            std::vector<QuadBinding> &bindings,
            std::vector<Clip> &clips,
            std::set<std::size_t> &drawn_images,
            std::set<std::size_t> &drawn_labels,
            std::map<std::uint64_t, diagnostics::Failure> &errors,
            std::stop_token stop) {
            std::map<std::uint64_t, SampledImage> textures;
            for (const auto &[key, item] : images) {
                if (!item.source) {
                    continue;
                }
                render::PreparedImageUpload upload;
                diagnostics::Failure failure;
                if (!prepare_image(item.source->image, upload, failure, stop)) {
                    errors.emplace(key, std::move(failure));
                    continue;
                }
                auto id = std::format("image.{:016x}", key);
                const auto size = upload.image.description.size;
                textures.emplace(key,
                    SampledImage{id,
                        float(upload.logical_extent.width) / size.width,
                        float(upload.logical_extent.height) / size.height,
                        float(upload.logical_extent.width),
                        float(upload.logical_extent.height)});
                plan.resources.emplace_back(id, std::move(upload.image), true);
            }
            for (auto &[index, upload] : labels.uploads) {
                plan.resources.emplace_back(std::format("label.{}", index), std::move(upload), true);
            }
            render::PassImage solid;
            solid.description = {
                {1, 1}, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
            solid.uploads.emplace_back().data.assign(4, std::byte{255});
            plan.resources.emplace_back("white", std::move(solid), true);
            const SampledImage white{"white", 1, 1};
            VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
            sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
            sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
            sampler.maxLod = VK_LOD_CLAMP_NONE;
            plan.resources.emplace_back("linear", sampler);
            const auto add_target = [&](std::string name, VkFormat format) {
                render::PassImage target;
                target.description = {
                    projection.extent, format, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT};
                plan.resources.emplace_back(std::move(name), std::move(target));
            };
            constexpr auto format = VK_FORMAT_R16G16B16A16_SFLOAT;
            add_target("layers", format);
            add_target("pictures", VK_FORMAT_R8G8B8A8_UNORM);
            const auto source = image_shader();
            std::vector<ImageVertex> vertices;
            render::PassGraphics pass;
            pass.source = source;
            pass.vertex = "image_vertex";
            pass.fragment = "image_pixel";
            pass.extent = projection.extent;
            render::ColorTarget target;
            target.format = format;
            target.blend.blendEnable = VK_TRUE;
            target.blend.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
            target.blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            target.blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            pass.state.colors.push_back(target);
            pass.colors.push_back({"layers"});
            // 与 UI 图层在同一线性空间合成，保证正片叠底和加色有真实的目标颜色。
            pass.colors.front().clear = backdrop;
            pass.state.vertices.push_back({0, sizeof(ImageVertex), VK_VERTEX_INPUT_RATE_VERTEX});
            pass.state.attributes = {{0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0},
                {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(ImageVertex, rgb)},
                {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(ImageVertex, clip)},
                {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(ImageVertex, effects)},
                {4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(ImageVertex, grid)}};
            pass.bindings = {{0, 0, {}}, {0, 1, "linear"}};
            for (unsigned i = 0; i < mask_limit; ++i) {
                pass.state.attributes.push_back({5 + i,
                    0,
                    VK_FORMAT_R32G32B32A32_SFLOAT,
                    static_cast<unsigned>(offsetof(ImageVertex, masks) + i * sizeof(Vector4))});
                pass.state.attributes.push_back({9 + i,
                    0,
                    VK_FORMAT_R32G32B32A32_SFLOAT,
                    static_cast<unsigned>(offsetof(ImageVertex, shapes) + i * sizeof(Vector4))});
                pass.bindings.push_back({0, 2 + i, "white"});
            }
            render::PassDraw draw;
            draw.vertex_buffers.emplace_back(0, "quads");
            draw.count = 0;
            pass.draws.push_back(draw);
            const auto flush = [&]() {
                auto &batch = pass.draws.front();
                if (batch.count) {
                    plan.passes.push_back({std::format("lui.image.{}", batch.first_vertex), pass});
                    batch.first_vertex += batch.count;
                    batch.count = 0;
                    pass.colors.front().load = VK_ATTACHMENT_LOAD_OP_LOAD;
                }
            };
            compute_clips(tree, projection, clips);
            // 每个可能切换混合方式的控件预留相邻批次。采样只填充当前模式，其他为退化三角形。
            std::vector<bool> animated_blend(tree.nodes.size());
            for (const auto &animation : tree.animations) {
                for (const auto &key : animation.segments) {
                    if (key.property == "Blend_Mode" && key.channels) {
                        animated_blend[key.target] = true;
                    }
                }
            }
            std::size_t submitted = 0;
            for (const auto index : tree.draw_order) {
                const auto &node = tree.nodes[index];
                if (!node.layout.visible) {
                    continue;
                }
                const auto &clip = clips[index];
                if (clip.outside && !warm) {
                    continue;
                }
                if (clip.overflow) {
                    continue;
                }
                std::array<SampledImage, mask_limit> masks;
                masks.fill(white);
                for (std::size_t k = 0; k < clip.depth; ++k) {
                    const auto &mask = tree.nodes[clip.masks[k]].image;
                    if (mask.key && textures.contains(*mask.key)) {
                        masks[k] = textures.at(*mask.key);
                    }
                }
                const auto submit = [&](const SampledImage &texture, bool label) {
                    const unsigned current = lui::blend_index(node.image.blend).value_or(0);
                    for (unsigned mode = 0; mode < 3; ++mode) {
                        if (mode != current && !animated_blend[index]) {
                            continue;
                        }
                        auto &resource = pass.bindings.front().resource;
                        auto &blend = pass.state.colors[0].blend;
                        const bool multiply = mode == 1;
                        const auto src = multiply ? VK_BLEND_FACTOR_DST_COLOR : VK_BLEND_FACTOR_SRC_ALPHA;
                        const auto dst = mode == 2 ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                        bool mask_changed = false;
                        for (std::size_t k = 0; k < mask_limit; ++k) {
                            mask_changed = mask_changed || pass.bindings[2 + k].resource != masks[k].resource;
                        }
                        if (resource != texture.resource || mask_changed || blend.srcColorBlendFactor != src ||
                            blend.dstColorBlendFactor != dst) {

                            flush();
                            // 正片叠底仅调制已有颜色，不把完全透明的画布涂黑。
                            blend.srcAlphaBlendFactor = multiply ? VK_BLEND_FACTOR_ZERO : VK_BLEND_FACTOR_ONE;
                            blend.dstAlphaBlendFactor =
                                multiply ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
                            blend.srcColorBlendFactor = src;
                            blend.dstColorBlendFactor = dst;
                            resource = texture.resource;
                            for (std::size_t k = 0; k < mask_limit; ++k) {
                                pass.bindings[2 + k].resource = masks[k].resource;
                            }
                        }
                        const auto first = vertices.size();
                        if (mode == current) {
                            append_quad(vertices, projection, node, texture, clip, tree, masks, label);
                        }
                        const bool visible = vertices.size() > first;
                        const bool sliced = !label &&
                            (node.image.auto_slice || node.image.margins != std::array<float, 4>{} ||
                                node.image.fractions != std::array<float, 4>{});
                        const auto capacity = std::max<std::size_t>(sliced ? 54 : 6, vertices.size() - first);
                        bindings.push_back({index, capacity, texture, masks, mode, label});
                        vertices.resize(first + capacity);
                        pass.draws.front().count += static_cast<std::uint32_t>(capacity);
                        if (visible) {
                            ++submitted;
                            if (label) {
                                drawn_labels.insert(index);
                            } else {
                                drawn_images.insert(index);
                            }
                        }
                    }
                };
                if (node.image.key && !node.image.mask) {
                    const auto found = textures.find(*node.image.key);
                    if (found != textures.end()) {
                        submit(found->second, false);
                    }
                }
                if (!node.image.key && node.image.solid && !node.image.mask) {
                    submit(white, false);
                }
                if (labels.uploads.contains(index)) {
                    submit({std::format("label.{}", index), 1, 1}, true);
                }
            }
            flush();
            if (vertices.empty()) {
                return 0;
            }
            const auto bytes = std::as_bytes(std::span(vertices));
            render::PassBuffer buffer;
            buffer.size = bytes.size();
            buffer.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
            buffer.initial.assign(bytes.begin(), bytes.end());
            plan.resources.emplace_back("quads", std::move(buffer));
            render::PassGraphics display;
            display.source = source;
            display.vertex = "display_vertex";
            display.fragment = "display_pixel";
            display.extent = projection.extent;
            display.state.colors.emplace_back();
            display.colors.push_back({"pictures"});
            display.bindings = {{0, 0, "layers"}};
            display.draws.emplace_back();
            plan.passes.push_back({"lui.display", std::move(display)});
            return submitted;
        }

        /// @brief 在变换后的平行四边形上求局部坐标，翻转仍可拾取，零面积项由树选择。
        bool contains(const std::array<lui::Point, 4> &q, lui::Point p) {
            const double ux = q[1].x - q[0].x, uy = q[1].y - q[0].y;
            const double vx = q[3].x - q[0].x, vy = q[3].y - q[0].y;
            const double det = ux * vy - uy * vx;
            if (det == 0) {
                return false;
            }
            const double x = double(p.x) - q[0].x, y = double(p.y) - q[0].y;
            const double u = (x * vy - y * vx) / det, v = (y * ux - x * uy) / det;
            return u >= 0 && u <= 1 && v >= 0 && v <= 1;
        }
    }

    /// @brief 独占单次构造的静态输出。首次录制完成后只读，窗口提交持有至最后一次采样退休。
    struct LuiTab::Canvas {
        /// @brief 页面按菜单根区域取景，避免屏外背景撑大画布。独立控件仍适配整棵树。
        static lui::Rect frame(const lui::WidgetTree &tree) {
            const auto &root = tree.nodes.front();
            const auto &rect = root.layout.rect;
            if (root.type == "UIMenu" && rect.right > rect.left && rect.bottom > rect.top) {
                return rect;
            }
            return tree.extent;
        }

        explicit Canvas(const lui::WidgetTree &tree) : projection(frame(tree), tree.nodes.front().type == "UIMenu") {}
        ~Canvas() {
            verification.cancel();
            if (pictures) {
                ImGui_ImplVulkan_RemoveTexture(pictures);
            }
            if (texture) {
                ImGui_ImplVulkan_RemoveTexture(texture);
            }
        }
        application::LuiImages images;
        Projection projection;
        /// @brief 仅对同一位置的连续点击轮换重叠项。
        std::optional<lui::Point> last_pick;
        std::unique_ptr<render::PassRenderer> renderer;
        std::shared_ptr<const WindowPresentation::FrameCompletion> submitted;
        VkDescriptorSet texture = VK_NULL_HANDLE, pictures = VK_NULL_HANDLE;
        std::map<std::uint64_t, diagnostics::Failure> errors;
        std::size_t quads = 0, labels = 0;
        std::vector<QuadBinding> bindings;
        std::vector<Clip> clips;
        std::set<std::size_t> fallback, drawn_labels, drawn_images;
        bool chinese = false;
        bool uploaded = false, drawn = false, verified = false;
        jobs::Task<bool> verification;
        diagnostics::Failure failure;
    };

    std::string LuiTab::display_text(std::size_t index, const std::string &language) const {
        const auto &execution = outcome->execution;
        return std::string(
            label_text(execution.session->tree().nodes[index].text, execution.text, language.starts_with("zh")));
    }

    void LuiTab::drawing_status(
        const lui::WidgetNode &node, const std::string &language, std::optional<std::size_t> &pick) {
        const auto text = [&](const char *key) {
            return localization::translate(key, language);
        };
        if (!ImGui::CollapsingHeader(text("ui.Lui.drawing").c_str())) {
            return;
        }
        if (dirty || preparing.valid() || pending_canvas || !canvas) {
            ImGui::TextWrapped("%s",
                text(pending_canvas && !pending_canvas->failure.code.empty() ? "ui.Lui.drawFailed" : "ui.Lui.preparing")
                    .c_str());
            return;
        }
        const auto &nodes = preview.nodes;
        const auto empty_list = [](const lui::WidgetNode &item) {
            return item.children.empty() &&
                (item.type == "UIHorizontalList" || item.type == "UIVerticalList" || item.type == "UIGrid");
        };
        const auto zero_size = [](const lui::WidgetNode &item) {
            const auto &q = item.layout.corners;
            return (q[0].x == q[1].x && q[0].y == q[1].y) || (q[0].x == q[3].x && q[0].y == q[3].y);
        };
        const auto reason = [&] {
            if (!node.inputs.visible) {
                return "ui.Lui.hidden";
            }
            if (node.inputs.alpha <= 0.001) {
                return "ui.Lui.zeroAlpha";
            }
            if (selected && !nodes[parents[selected]].layout.visible) {
                return "ui.Lui.parentHidden";
            }
            if (!node.layout.visible) {
                return "ui.Lui.zeroAlpha";
            }
            if (canvas->drawn_labels.contains(selected)) {
                return "ui.Lui.textDraw";
            }
            if (canvas->drawn_images.contains(selected)) {
                return "ui.Lui.imageDraw";
            }
            if (canvas && selected < canvas->clips.size() && canvas->clips[selected].overflow) {
                return "ui.Lui.maskOverflow";
            }
            if (node.image.mask) {
                return "ui.Lui.mask";
            }
            if (empty_list(node)) {
                return "ui.Lui.emptyList";
            }
            if (zero_size(node)) {
                return "ui.Lui.zeroSize";
            }
            if (canvas->clips[selected].outside) {
                return "ui.Lui.clipped";
            }
            if (node.image.key) {
                return "ui.Lui.noImage";
            }
            if (node.type == "UIImage") {
                return "ui.Lui.noSource";
            }
            if (node.type == "UIText" || node.type == "UIStyledText") {
                return "ui.Lui.noText";
            }
            return "ui.Lui.noDraw";
        };
        ImGui::TextWrapped("%s", text(reason()).c_str());
        if (selected && !nodes[parents[selected]].layout.visible) {
            auto parent = parents[selected];
            while (parent && !nodes[parents[parent]].layout.visible) {
                parent = parents[parent];
            }
            ImGui::TextWrapped("%s  ·  %s",
                nodes[parent].name.c_str(),
                text(nodes[parent].inputs.visible ? "ui.Lui.zeroAlpha" : "ui.Lui.hidden").c_str());
        }
        ImGui::TextDisabled("Alpha  %.3f  /  %.3f", node.inputs.alpha, node.layout.alpha);
        // 以发布树和当前帧的提交集合为准。无值订阅可与已绘制的默认文字同时存在。
        const auto &fields = outcome->execution.session->parameters();
        std::vector<std::size_t> hidden, clipped, empty, missing, zero;
        std::vector<std::size_t> todo{selected};
        std::size_t count = 0, images = 0, labels = 0;
        while (!todo.empty()) {
            const auto index = todo.back();
            todo.pop_back();
            const auto &item = nodes[index];
            ++count;
            images += canvas->drawn_images.contains(index);
            labels += canvas->drawn_labels.contains(index);
            if (!item.layout.visible) {
                if (index == selected || nodes[parents[index]].layout.visible) {
                    hidden.push_back(index);
                }
            } else if (zero_size(item)) {
                zero.push_back(index);
            } else if (canvas->clips[index].outside) {
                clipped.push_back(index);
            }
            if (empty_list(item)) {
                empty.push_back(index);
            }
            for (const auto &[key, binding] : item.bindings) {
                const auto field = fields.find(key);
                if (field != fields.end() && !field->second.original && !applied.contains(key)) {
                    missing.push_back(index);
                    break;
                }
            }
            todo.insert(todo.end(), item.children.rbegin(), item.children.rend());
        }
        if (count > 1) {
            ImGui::TextWrapped("%s  %zu    %s  %zu    %s  %zu",
                text("ui.Lui.subtree").c_str(),
                count,
                text("ui.Lui.subImages").c_str(),
                images,
                text("ui.Lui.subLabels").c_str(),
                labels);
        }
        const auto group = [&](const char *key, const auto &items, bool show_models = false) {
            if (items.empty()) {
                return;
            }
            if (!ImGui::TreeNodeEx(
                    key, ImGuiTreeNodeFlags_SpanAvailWidth, "%s  %zu", text(key).c_str(), items.size())) {
                return;
            }
            for (auto i : items) {
                ImGui::PushID(static_cast<int>(i));
                const auto &item = nodes[i];
                if (ImGui::Selectable(item.name.c_str(), i == selected)) {
                    pick = i;
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::BeginTooltip();
                    ImGui::TextUnformatted(item.type.c_str());
                    if (show_models) {
                        for (const auto &[model, binding] : item.bindings) {
                            const auto field = fields.find(model);
                            if (field != fields.end() && !field->second.original && !applied.contains(model)) {
                                ImGui::TextUnformatted(model.c_str());
                            }
                        }
                    } else if (i) {
                        ImGui::TextUnformatted(nodes[parents[i]].name.c_str());
                    }
                    ImGui::EndTooltip();
                }
                ImGui::PopID();
            }
            ImGui::TreePop();
        };
        group("ui.Lui.emptyLists", empty);
        group("ui.Lui.hiddenBranches", hidden);
        group("ui.Lui.clipped", clipped);
        group("ui.Lui.zeroSize", zero);
        group("ui.Lui.unsetModels", missing, true);
        if (node.image.scrolling_overlay_alpha) {
            ImGui::TextWrapped("%s  %.3f", text("ui.Lui.scrollAlpha").c_str(), *node.image.scrolling_overlay_alpha);
        }
        bool has_tween = false;
        std::size_t endpoints = 0;
        for (const auto &call : node.history) {
            if (call.group != "tween") {
                continue;
            }
            if (call.method == "UnsupportedKeyframe" || call.method == "UnresolvedColor") {
                ImGui::TextWrapped("%s  %s", text("ui.Lui.unresolvedFrame").c_str(), call.value.c_str());
            } else if (call.method == "DirectKeyframe") {
                ++endpoints;
            } else if (call.method == "Keyframe" || call.method.starts_with("Set") || call.method.starts_with("set")) {
                has_tween = true;
            }
        }
        if (endpoints) {
            ImGui::TextWrapped("%s  %zu", text("ui.Lui.directFrames").c_str(), endpoints);
        } else if (has_tween) {
            ImGui::TextWrapped("%s", text("ui.Lui.hasTween").c_str());
        }
    }

    void LuiTab::image_properties(const lui::WidgetNode &node, const std::string &language) {
        if (!node.text.value.empty()) {
            const auto label = label_text(node.text, outcome->execution.text, language.starts_with("zh"));
            if (!label.empty()) {
                ImGui::TextWrapped("%.*s", static_cast<int>(label.size()), label.data());
            }
            if (canvas && canvas->drawn_labels.contains(selected) && !canvas->fallback.contains(selected) &&
                node.text.font) {
                ImGui::TextDisabled("Font  0x%016llx", static_cast<unsigned long long>(*node.text.font));
            }
            if (canvas && canvas->fallback.contains(selected)) {
                ImGui::TextDisabled("%s", localization::translate("ui.Lui.fontFallback", language).c_str());
            }
        }
        if (!node.image.key) {
            return;
        }
        const auto &image = node.image;
        const auto &rgb = node.layout.rgb;
        const auto &images = canvas ? canvas->images : outcome->images;
        if (!images.contains(*image.key)) {
            return;
        }
        const auto &item = images.at(*image.key);
        ImGui::SeparatorText(localization::translate("ui.Lui.image", language).c_str());
        const auto key = std::format("0x{:016x}", *image.key);
        ImGui::TextUnformatted(key.c_str());
        if (item.ref) {
            ImGui::SameLine();
            ImGui::TextDisabled(
                "%s", reinterpret_cast<const char *>(item.ref->source_path.filename().u8string().c_str()));
        }
        ImGui::Text("U %.4g – %.4g    V %.4g – %.4g", image.u_min, image.u_max, image.v_min, image.v_max);
        ImGui::ColorButton("##tint", {rgb[0], rgb[1], rgb[2], node.layout.alpha}, ImGuiColorEditFlags_NoDragDrop);
        ImGui::SameLine();
        ImGui::Text("RGB %.3f  %.3f  %.3f", rgb[0], rgb[1], rgb[2]);
        if (image.mask) {
            ImGui::TextDisabled("%s", localization::translate("ui.Lui.mask", language).c_str());
        } else if (item.source) {
            const auto &data = item.source->image;
            ImGui::TextDisabled("%u × %u   ·   Mip %u", data.width, data.height, data.selected_mip.value_or(0));
        }
        if (!item.failure.code.empty()) {
            ImGui::TextWrapped("%s", localization::render(item.failure.message, language).c_str());
        } else if (canvas && canvas->errors.contains(*image.key)) {
            ImGui::TextWrapped("%s", localization::render(canvas->errors.at(*image.key).message, language).c_str());
        }
    }

    /// @brief 初始化终态可能裁掉整条分支。进入片段前检查目标及后代，不能仅检查目标自身。
    bool LuiTab::needs_animation_canvas(const lui::AnimationClip &clip) const {
        if (!canvas || pending_canvas || preparing.valid()) {
            return true;
        }
        std::vector<bool> affected(preview.nodes.size());
        for (const auto &key : clip.segments) {
            if (key.channels) {
                affected[key.target] = true;
            }
        }
        for (std::size_t i = 0; i < preview.nodes.size(); ++i) {
            if (!affected[i]) {
                continue;
            }
            const auto &node = preview.nodes[i];
            if (!node.layout.visible || canvas->clips[i].outside) {
                if (node.image.key || node.image.solid || !node.text.value.empty()) {
                    return true;
                }
            }
            for (auto child : node.children) {
                affected[child] = true;
            }
        }
        return false;
    }

    void LuiTab::prepare_canvas(bool chinese) {
        VkClearColorValue backdrop{};
        if (background != Background::transparent) {
            const float level = background == Background::dark ? 0.012f : 1.f;
            backdrop = {{level, level, level, 1.f}};
        }
        preparing = graphics.jobs.launch(jobs::Lane::backend,
            "desktop.lui-canvas",
            [backdrop,
                graphics = graphics,
                document = outcome,
                chinese,
                tree =
                    [&] {
            auto base = still ? *still : preview;
            if (visual_owner) {
                base.animations.push_back(preview.animations.back());
            }
            return base;
        }(),
                warm = still.has_value(),
                pointer = hover_enabled,
                active_clip = clip_index,
                catalog = &services.workspace.catalog,
                installation = source](jobs::TaskContext &context) mutable -> tasks::Result<std::shared_ptr<Canvas>> {
            auto result = std::make_shared<Canvas>(tree);
            std::set<std::size_t> pointer_clips;
            if (pointer) {
                for (const auto &node : tree.nodes) {
                    for (auto id : {node.hover_clip, node.release_clip, node.press_clip}) {
                        if (id) {
                            pointer_clips.insert(*id);
                        }
                    }
                }
            }
            bool warm_layout = false;
            for (std::size_t i = 0; i < tree.animations.size(); ++i) {
                const auto &clip = tree.animations[i];
                if (!(warm && i == active_clip) && !clip.automatic && !pointer_clips.contains(i)) {
                    continue;
                }
                for (const auto &key : clip.segments) {
                    if (key.channels && key.property == "Visibility") {
                        tree.nodes[key.target].inputs.visible = true;
                        warm_layout = true;
                    }
                    if (key.channels && key.property == "Alpha") {
                        tree.nodes[key.target].inputs.alpha = 1;
                        warm_layout = true;
                    }
                }
            }
            if (warm_layout) {
                if (!lui::compute_layout(tree)) {
                    return diagnostics::Failure{"invalid_animation_layout", "Invalid animation layout"};
                }
            }
            // 原始文档仅准备可见图片。换图或显示隐藏节点时按编辑后的可见集补读。
            result->images = document->images;
            for (const auto &node : tree.nodes) {
                if (!node.image.key) {
                    continue;
                }
                const auto it = result->images.find(*node.image.key);
                if (it == result->images.end() ||
                    ((node.layout.visible || node.image.mask) && it->second.ref && !it->second.source &&
                        it->second.failure.code.empty())) {
                    if (!application::read_lui_images(*catalog,
                            installation,
                            document->execution,
                            tree,
                            result->images,
                            result->failure,
                            context.stop_token())) {
                        return result->failure;
                    }
                    break;
                }
            }
            auto plan = wireframe_plan(tree, result->projection, graphics);
            auto labels = rasterize_labels(tree, document->execution.text, chinese, context.stop_token());
            result->chinese = chinese;
            result->fallback = std::move(labels.fallback);
            result->quads = append_images(plan,
                tree,
                result->projection,
                result->images,
                labels,
                backdrop,
                warm,
                result->bindings,
                result->clips,
                result->drawn_images,
                result->drawn_labels,
                result->errors,
                context.stop_token());
            result->labels = result->drawn_labels.size();
            std::shared_ptr<const render::PreparedPassPlan> prepared;
            std::uint64_t identity_ns = 0;
            if (!render::prepare_pass_plan(
                    std::move(plan), prepared, identity_ns, result->failure, context.stop_token()) ||
                !render::PassRenderer::open(graphics.context,
                    std::move(prepared),
                    graphics.jobs,
                    graphics.staging,
                    result->renderer,
                    result->failure,
                    context.stop_token())) {
                return result->failure;
            }
            return result;
        });
        requests.manage(preparing.view());
    }

    void LuiTab::draw_canvas(const lui::WidgetTree &tree, const std::string &language, float height) {
        const auto text = [&](const char *key) {
            return localization::translate(key, language);
        };
        const bool chinese = language.starts_with("zh");
        if (preparing.valid() && preparing.ready()) {
            auto result = preparing.get();
            preparing = {};
            if (!dirty) {
                if (result) {
                    pending_canvas = std::move(result).value();
                } else {
                    pending_canvas = std::make_shared<Canvas>(tree);
                    pending_canvas->failure = result.error();
                    pending_canvas->chinese = chinese;
                }
            }
        }
        // 只合并尚未开始的修改。已提交的上传必须退休后才能释放。
        if (pending_canvas && (dirty || pending_canvas->chinese != chinese) &&
            (!pending_canvas->submitted || pending_canvas->submitted->retired())) {
            pending_canvas.reset();
            dirty = true;
        }
        if (!preparing.valid() && !pending_canvas && (dirty || !canvas || canvas->chinese != chinese)) {
            dirty = false;
            prepare_canvas(chinese);
        }
        if (canvas && canvas->pictures) {
            if (ImGui::SmallButton(text(wireframe ? "ui.Lui.showImages" : "ui.Lui.wireframe").c_str())) {
                wireframe = !wireframe;
                canvas->last_pick.reset();
            }
            ImGui::SameLine();
            ImGui::TextDisabled("%s %zu", text("ui.Lui.images").c_str(), canvas->quads - canvas->labels);
            if (canvas->labels) {
                ImGui::SameLine();
                ImGui::TextDisabled("%s %zu", text("ui.Lui.labels").c_str(), canvas->labels);
            }
        } else {
            ImGui::TextUnformatted(text("ui.Lui.wireframe").c_str());
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(text("ui.Lui.fit").c_str())) {
            zoom = 1;
            pan = {};
        }
        ImGui::SameLine();
        ImGui::TextDisabled("%.0f%%", zoom * 100);
        ImGui::SameLine();
        const auto backdrop_label = [&](Background mode) {
            return text(mode == Background::dark ? "ui.Lui.dark"
                    : mode == Background::light  ? "ui.Lui.light"
                                                 : "ui.Lui.transparent");
        };
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
        if (ImGui::BeginCombo("##backdrop", backdrop_label(*background).c_str())) {
            for (auto mode : {Background::dark, Background::light, Background::transparent}) {
                if (ImGui::Selectable(backdrop_label(mode).c_str(), mode == background) && mode != background) {
                    background = mode;
                    dirty = true;
                }
            }
            ImGui::EndCombo();
        }
        if (ImGui::GetContentRegionAvail().x > 125.f) {
            ImGui::SameLine();
        }
        ImGui::BeginDisabled(still.has_value() || wireframe);
        if (ImGui::Checkbox(text("ui.Lui.hoverPreview").c_str(), &hover_enabled)) {
            sample_dirty = true;
            if (hover_enabled) {
                dirty = true;
            }
        }
        ImGui::EndDisabled();
        ImGui::BeginChild(
            "wireframe", {0, height}, 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        const auto viewport = ImGui::GetWindowViewport()->ID;
        // 每个静态文档只有一个上传槽，跨宿主同样等待上一次实际提交退休。
        if (pending_canvas && pending_canvas->failure.code.empty() &&
            (!pending_canvas->submitted || pending_canvas->submitted->retired()) && !pending_canvas->drawn &&
            graphics.desktop.next_frame_slot(viewport)) {
            graphics.desktop.record_before_ui(viewport,
                [frame = pending_canvas](VkCommandBuffer commands,
                    std::uint32_t,
                    const std::shared_ptr<const WindowPresentation::FrameCompletion> &completion) {
                frame->submitted = completion;
                bool ready = false;
                auto &renderer = *frame->renderer;
                if (!renderer.record_uploads(commands, 0, ready, frame->failure) || !ready) {
                    return;
                }
                // 最后一批上传也须等待退休，下一次 record_uploads 归还该槽的暂存预算。
                if (!frame->uploaded && frame->quads) {
                    frame->uploaded = renderer.finish_immutable_uploads(commands, frame->failure);
                    return;
                }
                render::PassStatistics stats;
                if (!renderer.record(commands, stats, frame->failure)) {
                    return;
                }
                const auto sampled = [&](const char *name) {
                    return renderer.image_access(commands,
                        name,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                        VK_ACCESS_SHADER_READ_BIT,
                        frame->failure);
                };
                frame->drawn = sampled("canvas") && (!frame->quads || sampled("pictures"));
            });
        }
        if (pending_canvas && pending_canvas->failure.code.empty() && pending_canvas->drawn &&
            pending_canvas->submitted->retired() && !pending_canvas->texture) {
            if (!pending_canvas->verification.valid()) {
                pending_canvas->verification = requests.launch("desktop.lui-verify",
                    [candidate = pending_canvas,
                        document = outcome,
                        catalog = &services.workspace.catalog,
                        installation = source](jobs::TaskContext &context) -> tasks::Result<bool> {
                    diagnostics::Failure failure;
                    if (!application::verify_lui_images(*catalog,
                            installation,
                            document->execution,
                            candidate->images,
                            failure,
                            context.stop_token())) {
                        return failure;
                    }
                    return true;
                });
            } else if (pending_canvas->verification.ready()) {
                auto result = pending_canvas->verification.get();
                if (!result) {
                    pending_canvas->failure = result.error();
                } else {
                    pending_canvas->verified = true;
                }
            }
        }
        if (pending_canvas && pending_canvas->verified && pending_canvas->failure.code.empty() &&
            !pending_canvas->texture) {
            pending_canvas->renderer->publish_shared_resources();
            const auto bind = [&](const char *name, VkDescriptorSet &descriptor) {
                const vulkan::Image *image = nullptr;
                if (pending_canvas->renderer->image(name, image, pending_canvas->failure)) {
                    descriptor = ImGui_ImplVulkan_AddTexture(image->view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
                    if (!descriptor) {
                        pending_canvas->failure = {"lui_texture_failed", "Could not register the UI texture"};
                    }
                }
            };
            bind("canvas", pending_canvas->texture);
            if (pending_canvas->texture && pending_canvas->quads) {
                bind("pictures", pending_canvas->pictures);
            }
        }
        if (pending_canvas && !dirty && pending_canvas->chinese == chinese && pending_canvas->texture &&
            pending_canvas->failure.code.empty()) {
            canvas = std::move(pending_canvas);
            sample_dirty = still.has_value() || effects.has_value() || hover_enabled;
        }
        if (pending_canvas && !pending_canvas->failure.code.empty()) {
            ImGui::TextWrapped("%s", localization::render(pending_canvas->failure.message, language).c_str());
            if (!canvas) {
                ImGui::EndChild();
                return;
            }
        }
        if (!canvas || !canvas->texture || !canvas->failure.code.empty()) {
            if (canvas && !canvas->failure.code.empty()) {
                ImGui::TextWrapped("%s", localization::render(canvas->failure.message, language).c_str());
            } else {
                ImGui::TextDisabled("%s", text("ui.Lui.preparing").c_str());
            }
            ImGui::EndChild();
            return;
        }
        if (sample_dirty && !dirty && !preparing.valid() && !pending_canvas && canvas->failure.code.empty()) {
            sample_dirty = false;
            compute_clips(tree, canvas->projection, canvas->clips);
            std::vector<ImageVertex> quads;
            canvas->drawn_images.clear();
            canvas->drawn_labels.clear();
            for (const auto &binding : canvas->bindings) {
                const auto index = binding.index;
                const auto &node = tree.nodes[index];
                const auto &clip = canvas->clips[index];
                const auto first = quads.size();
                if (node.layout.visible && !clip.outside &&
                    binding.blend == lui::blend_index(node.image.blend).value_or(0)) {
                    append_quad(
                        quads, canvas->projection, node, binding.texture, clip, tree, binding.masks, binding.label);
                    if (quads.size() > first) {
                        (binding.label ? canvas->drawn_labels : canvas->drawn_images).insert(index);
                    }
                }
                quads.resize(first + binding.count);
            }
            canvas->labels = canvas->drawn_labels.size();
            canvas->quads = canvas->labels + canvas->drawn_images.size();
            graphics.desktop.record_before_ui(viewport,
                [frame = canvas,
                    context = graphics.context,
                    wire = wire_vertices(tree, canvas->projection),
                    quads = std::move(quads)](VkCommandBuffer commands,
                    std::uint32_t,
                    const std::shared_ptr<const WindowPresentation::FrameCompletion> &) {
                auto &renderer = *frame->renderer;
                // 设备侧命令按队列顺序写入。由 PassRenderer 维护前后顶点读取与传输写入之间的屏障。
                const auto update = [&](const char *id, const auto &vertices) {
                    if (vertices.empty()) {
                        return true;
                    }
                    const auto bytes = std::as_bytes(std::span(vertices));
                    const vulkan::Buffer *buffer = nullptr;
                    if (!renderer.buffer(id, buffer, frame->failure)) {
                        return false;
                    }
                    if (buffer->size() != bytes.size()) {
                        frame->failure = {"lui_geometry_changed", "Animation vertex range changed"};
                        return false;
                    }
                    if (!renderer.buffer_access(commands,
                            id,
                            VK_PIPELINE_STAGE_TRANSFER_BIT,
                            VK_ACCESS_TRANSFER_WRITE_BIT,
                            frame->failure)) {
                        return false;
                    }
                    for (std::size_t offset = 0; offset < bytes.size(); offset += 65536) {
                        context->api().vkCmdUpdateBuffer(commands,
                            buffer->handle(),
                            offset,
                            std::min<std::size_t>(65536, bytes.size() - offset),
                            bytes.data() + offset);
                    }
                    return renderer.buffer_access(commands,
                        id,
                        VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                        VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT,
                        frame->failure);
                };
                if (!update("vertices", wire) || !update("quads", quads)) {
                    return;
                }
                render::PassStatistics stats;
                if (!renderer.record(commands, stats, frame->failure)) {
                    return;
                }
                const auto sample = [&](const char *name) {
                    return renderer.image_access(commands,
                        name,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                        VK_ACCESS_SHADER_READ_BIT,
                        frame->failure);
                };
                if (sample("canvas") && frame->pictures) {
                    sample("pictures");
                }
            });
        }
        if (!canvas->failure.code.empty()) {
            ImGui::TextWrapped("%s", localization::render(canvas->failure.message, language).c_str());
        }
        const bool show_images = canvas->pictures && !wireframe;
        const auto &projection = canvas->projection;
        const auto size = projection.extent;
        const ImVec2 start = ImGui::GetCursorScreenPos();
        const auto available = ImGui::GetContentRegionAvail();
        const float hint = ImGui::GetFrameHeightWithSpacing();
        const float width = std::max(available.x, 1.f), h = std::max(available.y - hint, 1.f);
        const ImVec2 end{start.x + width, start.y + h};
        const ImVec2 center{start.x + width * 0.5f, start.y + h * 0.5f};
        const float fit = 0.92f * std::min(width / size.width, h / size.height);
        ImGui::InvisibleButton(
            "##layout", {width, h}, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
        const auto &io = ImGui::GetIO();
        if (ImGui::IsItemHovered()) {
            ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
            if (io.MouseWheel != 0) {
                const auto previous = zoom;
                zoom = std::clamp(zoom * std::pow(1.2f, io.MouseWheel), 0.1f, 24.f);
                const auto factor = zoom / previous;
                pan.x = pan.x * factor + (io.MousePos.x - center.x) * (1 - factor);
                pan.y = pan.y * factor + (io.MousePos.y - center.y) * (1 - factor);
            }
        }
        if (ImGui::IsItemActive() && !ImGui::IsMouseClicked(ImGuiMouseButton_Middle) &&
            ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0)) {
            pan.x += io.MouseDelta.x;
            pan.y += io.MouseDelta.y;
        }
        const float scale = fit * zoom;
        const ImVec2 origin{
            center.x + pan.x - size.width * scale * 0.5f, center.y + pan.y - size.height * scale * 0.5f};
        const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
        std::optional<std::size_t> target;
        if (clicked ||
            (hover_enabled && !still && show_images && ImGui::IsItemHovered() &&
                !ImGui::IsMouseDown(ImGuiMouseButton_Middle))) {
            const lui::Point point{projection.origin.x + ((io.MousePos.x - origin.x) / scale - 4) / projection.scale,
                projection.origin.y + ((io.MousePos.y - origin.y) / scale - 4) / projection.scale};
            std::vector<std::size_t> hits;
            for (auto it = tree.draw_order.rbegin(); it != tree.draw_order.rend(); ++it) {
                if (!contains(tree.nodes[*it].layout.corners, point)) {
                    continue;
                }
                if (show_images) {
                    const auto &clip = canvas->clips[*it];
                    const auto &r = clip.bounds;
                    if (clip.outside || point.x < r.left || point.x > r.right || point.y < r.top ||
                        point.y > r.bottom || !masks_contain(tree, clip, point)) {
                        continue;
                    }
                }
                hits.push_back(*it);
            }
            if (!hits.empty()) {
                // 隐藏项保留淡色诊断框，优先拾取可见项，再按相同次序访问隐藏项。
                std::stable_partition(hits.begin(), hits.end(), [&](auto index) {
                    return tree.nodes[index].layout.visible;
                });
                if (show_images) {
                    std::stable_partition(hits.begin(), hits.end(), [&](auto index) {
                        return canvas->drawn_images.contains(index);
                    });
                    // 透明边框也覆盖整个按钮矩形，先拾取文字，再轮换到边框与底图。
                    std::stable_partition(hits.begin(), hits.end(), [&](auto index) {
                        return canvas->drawn_labels.contains(index);
                    });
                }
                if (hover_enabled && !still && show_images) {
                    for (auto hit : hits) {
                        if (!tree.nodes[hit].layout.visible || tree.nodes[hit].image.mask) {
                            continue;
                        }
                        for (auto owner = hit;; owner = parents[owner]) {
                            const auto &item = tree.nodes[owner];
                            if (item.disabled) {
                                break;
                            }
                            if ((item.hover_clip || item.press_clip) && item.layout.visible &&
                                contains(item.layout.corners, point)) {
                                target = owner;
                                break;
                            }
                            if (!owner) {
                                break;
                            }
                        }
                        if (target || canvas->drawn_labels.contains(hit) || canvas->drawn_images.contains(hit)) {
                            break;
                        }
                    }
                }
                if (clicked) {
                    const auto &last = canvas->last_pick;
                    const bool repeat =
                        last && std::hypot(point.x - last->x, point.y - last->y) * projection.scale * scale <= 3.f;
                    auto it = repeat ? std::ranges::find(hits, selected) : hits.end();
                    selected = it == hits.end() || std::next(it) == hits.end() ? hits.front() : *std::next(it);
                    property.clear();
                    reveal = true;
                }
            }
            if (clicked) {
                canvas->last_pick = point;
            }
        } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            canvas->last_pick.reset();
        }
        update_pointer(tree, target);
        auto &draw = *ImGui::GetWindowDrawList();
        draw.PushClipRect(start, end, true);
        draw.AddRectFilled(start, end, ImGui::GetColorU32(ImGuiCol_FrameBg));
        graphics.desktop.record_before_ui(viewport,
            [hold = canvas](
                VkCommandBuffer, std::uint32_t, const std::shared_ptr<const WindowPresentation::FrameCompletion> &) {
            static_cast<void>(hold);
        });
        draw.AddImage(static_cast<ImTextureID>(
                          reinterpret_cast<std::uintptr_t>(show_images ? canvas->pictures : canvas->texture)),
            origin,
            {origin.x + size.width * scale, origin.y + size.height * scale},
            {0, 0},
            {1, 1},
            show_images ? IM_COL32_WHITE : ImGui::GetColorU32(ImGuiCol_Text));
        std::array<ImVec2, 4> corners;
        for (std::size_t i = 0; i < corners.size(); ++i) {
            const auto point = projection.project(tree.nodes[selected].layout.corners[i]);
            corners[i] = {origin.x + point.x * scale, origin.y + point.y * scale};
        }
        draw.AddPolyline(corners.data(), 4, ImGui::GetColorU32(ImGuiCol_CheckMark), 2.f, ImDrawFlags_Closed);
        draw.PopClipRect();
        ImGui::TextDisabled("%s", text(tree.reference_parent ? "ui.Lui.reference" : "ui.Lui.controls").c_str());
        ImGui::EndChild();
    }
}
