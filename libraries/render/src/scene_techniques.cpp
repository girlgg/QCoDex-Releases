#include <qcodex/render/scene_techniques.hpp>
#include <qcodex/render/scene_source.hpp>
#include <qcodex/render/camera.hpp>
#include <algorithm>
#include <bit>
#include <regex>
#include <qcodex/localization/message.hpp>
namespace qcodex::render {
    const SkyRegion *select_sky_region(
        std::span<const SkyRegion> regions, const Matrix &display_model, const std::array<float, 3> &display_eye) {
        if (regions.empty()) {
            return nullptr;
        }
        const auto source_model = inverse(display_model);
        if (!source_model) {
            return nullptr;
        }
        const auto eye = transform_point(*source_model, display_eye);
        const auto found = std::ranges::find_if(regions, [&](const SkyRegion &region) {
            return std::ranges::any_of(region.groups, [&](const auto &group) {
                return std::ranges::all_of(group, [&](const auto &plane) {
                    return eye[0] * plane[0] + eye[1] * plane[1] + eye[2] * plane[2] <= plane[3];
                });
            });
        });
        return found != regions.end() ? &*found : nullptr;
    }
    std::string sky_atlas_prefix(const std::string &view_prefix, std::uint32_t atlas) {
        return atlas ? view_prefix + "/sky/" + std::to_string(atlas) : view_prefix;
    }
    namespace {
        constexpr std::array<std::string_view, 9> sky_irradiance_keys{"map-sky-irradiance-params",
            "map-sky-irradiance-mask",
            "map-sky-irradiance-height",
            "map-sky-irradiance-coefficients",
            "map-sky-irradiance-basis",
            "map-sky-irradiance-indirection",
            "map-sky-irradiance-blocks",
            "map-sky-irradiance-fallback-dc",
            "map-sky-irradiance-fallback-bands"};
        template<class T> std::vector<std::byte> bytes(std::span<const T> values) {
            const auto data = std::as_bytes(values);
            return {data.begin(), data.end()};
        }
        template<class T> std::vector<std::byte> bytes(const T &value) {
            return bytes(std::span<const T>(&value, 1));
        }
        void buffer(PassPlan &plan,
            std::string id,
            VkBufferUsageFlags usage,
            std::vector<std::byte> data,
            bool immutable = true) {
            const auto size = data.size();
            plan.resources.push_back({std::move(id), PassBuffer{size, usage, std::move(data)}, immutable});
        }
        PassSource source(FrameShader stage, std::string name) {
            return {std::move(name), std::make_shared<const std::string>(frame_shader_source(stage))};
        }
        std::string composed_hdr(const ViewConfiguration &frame, const std::string &prefix) {
            return prefix + (frame.cloud_shape ? "/map-cloud-hdr" : frame.atmospheric_fog ? "/map-fog-hdr" : "/hdr");
        }
        /** @brief 依次保存每级 8 × 8 亮度归约输出的范围，末级为 1 × 1。 */
        std::vector<VkExtent2D> exposure_reduction_extents(VkExtent2D extent) {
            std::vector<VkExtent2D> levels;
            do {
                extent = {(extent.width + 7) / 8, (extent.height + 7) / 8};
                levels.push_back(extent);
            } while (extent.width > 1 || extent.height > 1);
            return levels;
        }
        std::string exposure_meter(const std::string &prefix, std::size_t level) {
            return prefix + "/map-local-exposure/meter/" + std::to_string(level);
        }
        VkExtent2D mip_extent(VkExtent2D full, std::uint32_t level) {
            return {std::max(1u, full.width >> level), std::max(1u, full.height >> level)};
        }
        // FF24 普通模式 0 的四项原权重包含全分辨率和三个降采样级。
        constexpr std::array exposure_guide_weights{1.f / 43.f, 2.f / 43.f, 8.f / 43.f, 32.f / 43.f};
        std::string exposure_guide(const std::string &prefix, bool upsample, std::size_t level) {
            return prefix + (upsample ? "/map-local-exposure/guide/up/" : "/map-local-exposure/guide/down/") +
                std::to_string(level);
        }
        void append_local_exposure_resources(
            PassPlan &plan, const ViewConfiguration &frame, const std::string &prefix) {
            const auto image = [&](std::string id, VkExtent2D extent, VkFormat format, VkImageUsageFlags writer) {
                plan.resources.push_back({std::move(id),
                    PassImage{vulkan::ImageDescription{extent, format, writer | VK_IMAGE_USAGE_SAMPLED_BIT}, {}},
                    false,
                    ResourceLifetime::transient});
            };
            const auto extents = exposure_reduction_extents(frame.extent);
            for (std::size_t level = 0; level < extents.size(); ++level) {
                image(
                    exposure_meter(prefix, level), extents[level], VK_FORMAT_R32G32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT);
            }
            image(prefix + "/map-local-exposure/log-luminance",
                frame.extent,
                VK_FORMAT_R32_SFLOAT,
                VK_IMAGE_USAGE_STORAGE_BIT);
            image(prefix + "/map-local-exposure/hdr",
                frame.extent,
                VK_FORMAT_R16G16B16A16_SFLOAT,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
            const auto &exposure = *frame.local_exposure;
            if (exposure.pyramid_guide) {
                const auto x_scale = std::max(1.f, float(frame.extent.width) / 1920.f);
                const auto y_scale = std::max(1.f, float(frame.extent.height) / 1080.f);
                buffer(plan,
                    prefix + "/map-local-exposure/guide/down-filter",
                    VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                    bytes(std::array{0.f, 0.f, x_scale, y_scale}));
                for (std::uint32_t level = 1; level < exposure_guide_weights.size(); ++level) {
                    image(exposure_guide(prefix, false, level),
                        mip_extent(frame.extent, level),
                        VK_FORMAT_R32_SFLOAT,
                        VK_IMAGE_USAGE_STORAGE_BIT);
                    const auto output = exposure_guide(prefix, true, level - 1);
                    image(
                        output, mip_extent(frame.extent, level - 1), VK_FORMAT_R32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT);
                    const auto first_upsample = level + 1 == exposure_guide_weights.size();
                    buffer(plan,
                        output + "/filter",
                        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                        bytes(std::array{first_upsample ? exposure_guide_weights[level] : 1.f,
                            exposure_guide_weights[level - 1],
                            x_scale,
                            y_scale}));
                }
            }
            buffer(plan,
                prefix + "/map-local-exposure/params",
                VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                bytes(std::array{
                    exposure.weight, exposure.log_luminance_deadzone, exposure.weight_in_log_space ? 1.f : 0.f, 0.f}));
        }
        /** @brief 普通原图的 mip 范围及逐级回采样权重。FF25 的六个原值归一化后与 FF24 一致。 */
        struct VeilLayout {
            static constexpr std::array<float, 7> weights{0.f, .025f, .075f, .15f, .2f, .25f, .3f};
            std::uint32_t finest = 0;
            std::uint32_t coarsest = 0;
        };
        VeilLayout veil_layout(VkExtent2D extent) {
            auto reference = extent;
            std::uint32_t finest = 0;
            while (finest < 2 && (reference.width > 160 || reference.height > 90)) {
                reference.width >>= 1;
                reference.height >>= 1;
                ++finest;
            }
            const auto available = static_cast<std::uint32_t>(
                std::clamp(static_cast<int>(std::bit_width(std::min(extent.width, extent.height))) - 1, 1, 9));
            finest = std::min(finest, available - 1);
            return {finest, std::min(available - 1, finest + std::uint32_t(VeilLayout::weights.size() - 1))};
        }
        std::string veil_image(const std::string &prefix, bool upsample, std::uint32_t level) {
            return prefix + (upsample ? "/map-veil/up/" : "/map-veil/down/") + std::to_string(level);
        }
        void append_veil_resources(PassPlan &plan, const ViewConfiguration &frame, const std::string &prefix) {
            const auto [finest, coarsest] = veil_layout(frame.extent);
            const auto image = [&](bool upsample, std::uint32_t level) {
                plan.resources.push_back({veil_image(prefix, upsample, level),
                    PassImage{vulkan::ImageDescription{mip_extent(frame.extent, level),
                                  VK_FORMAT_R16G16B16A16_SFLOAT,
                                  VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT},
                        {}},
                    false,
                    ResourceLifetime::transient});
            };
            for (std::uint32_t level = 1; level <= coarsest; ++level) {
                image(false, level);
            }
            const auto x_scale = std::max(1.f, float(frame.extent.width) / 1920.f);
            const auto y_scale = std::max(1.f, float(frame.extent.height) / 1080.f);
            for (std::uint32_t level = coarsest; level > finest; --level) {
                image(true, level - 1);
                const float low = level == coarsest ? VeilLayout::weights[level - finest] : 1.f;
                const float high = VeilLayout::weights[level - finest - 1];
                buffer(plan,
                    veil_image(prefix, true, level - 1) + "/filter",
                    VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                    bytes(std::array{low, high, x_scale, y_scale}));
            }
            buffer(plan,
                prefix + "/map-veil/composite",
                VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                bytes(std::array{frame.veil->weight, 0.f, 0.f, 0.f}));
        }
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
        /** @brief 同属视图的线性 HDR、真实采样深度及可见性附件；相机子计划不创建外部显示输出。 */
        void append_frame_targets(PassPlan &plan,
            const ViewConfiguration &frame,
            const std::string &prefix,
            std::array<std::uint32_t, 2> grid,
            bool stencil,
            bool include_output) {
            const auto image = [&](std::string id,
                                   VkExtent2D extent,
                                   VkFormat format,
                                   VkImageUsageFlags usage,
                                   VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT,
                                   VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT) {
                plan.resources.push_back({std::move(id),
                    PassImage{vulkan::ImageDescription{extent, format, usage, aspect, samples}, {}},
                    false,
                    ResourceLifetime::transient});
            };
            const auto hdr = prefix + "/hdr";
            const auto msaa = frame.samples == VK_SAMPLE_COUNT_1_BIT ? hdr : prefix + "/hdr-msaa";
            const auto depth = prefix + "/depth";
            const auto scene = prefix + "/scene";
            const auto nearest = prefix + "/scene-depth";
            const auto samples = prefix + "/sample-depth";
            const auto visibility = prefix + "/visibility";
            const auto sample_visibility = prefix + "/sample-visibility";
            constexpr auto color_usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
            image(hdr,
                frame.extent,
                VK_FORMAT_R16G16B16A16_SFLOAT,
                color_usage | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                    (frame.technique == Technique::path_tracing ? VK_IMAGE_USAGE_STORAGE_BIT : 0));
            if (msaa != hdr) {
                image(msaa, frame.extent, VK_FORMAT_R16G16B16A16_SFLOAT, color_usage, frame.samples);
            }
            const auto depth_format = stencil ? VK_FORMAT_D32_SFLOAT_S8_UINT : VK_FORMAT_D32_SFLOAT;
            image(depth,
                frame.extent,
                depth_format,
                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                frame.samples,
                VK_IMAGE_ASPECT_DEPTH_BIT | (stencil ? VK_IMAGE_ASPECT_STENCIL_BIT : 0));
            image(scene,
                frame.extent,
                VK_FORMAT_R16G16B16A16_SFLOAT,
                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
            image(nearest, frame.extent, VK_FORMAT_R32_SFLOAT, color_usage);
            image(samples,
                {frame.extent.width * grid[0], frame.extent.height * grid[1]},
                VK_FORMAT_R32G32_SFLOAT,
                color_usage);
            image(visibility, frame.extent, VK_FORMAT_R32G32B32A32_UINT, color_usage, frame.samples);
            image(sample_visibility,
                {frame.extent.width * grid[0], frame.extent.height * grid[1]},
                VK_FORMAT_R32G32B32A32_UINT,
                color_usage);
            if (include_output) {
                if (frame.atmospheric_fog) {
                    image(prefix + "/map-fog-hdr", frame.extent, VK_FORMAT_R16G16B16A16_SFLOAT, color_usage);
                }
                if (frame.cloud_shape) {
                    image(prefix + "/map-cloud-hdr", frame.extent, VK_FORMAT_R16G16B16A16_SFLOAT, color_usage);
                }
                image(prefix + "/output",
                    frame.extent,
                    VK_FORMAT_R8G8B8A8_UNORM,
                    color_usage | (frame.capture_output ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0));
                plan.resources.back().lifetime = ResourceLifetime::external_output;
            }
        }
        constexpr std::array<std::string_view, 3> lightmap_keys{
            "map-lightmap-weight", "map-lightmap-lighting", "map-lightmap-direction"};
        constexpr std::uint32_t lightmap_first_binding = 22;
        constexpr std::uint32_t volume_first_binding = 18;
        constexpr std::array<std::string_view, 3> volume_keys{
            "map-baked-samples", "map-baked-lighting", "map-baked-high-bands"};

        std::string lightmap_resource(const std::string &prefix, std::string_view channel, std::uint32_t atlas) {
            return prefix + "/surface-lightmap/" + std::to_string(atlas) + "/" + std::string(channel);
        }
        std::string baked_volume_resource(const std::string &prefix, std::string_view channel, std::uint32_t volume) {
            return prefix + "/" + std::string(channel) + (volume ? "/" + std::to_string(volume) : "");
        }
    } // namespace
    void bind_map_baked_lighting(std::vector<PassBinding> &bindings, const std::string &prefix) {
        for (std::uint32_t channel = 0; channel < volume_keys.size(); ++channel) {
            bindings.push_back(
                {0, volume_first_binding + channel, baked_volume_resource(prefix, volume_keys[channel], 0)});
        }
        bindings.push_back({0, 21, prefix + "/sampler"});
        bindings.push_back({2, 3, prefix + "/empty-lightmap-coordinates"});
        for (std::uint32_t channel = 0; channel < lightmap_keys.size(); ++channel) {
            bindings.push_back(
                {0, lightmap_first_binding + channel, prefix + "/" + std::string(lightmap_keys[channel])});
        }
    }
    void bind_map_baked_volume(std::vector<PassBinding> &bindings, const std::string &prefix, std::uint32_t volume) {
        for (auto &binding : bindings) {
            if (binding.group == 0 && binding.binding >= volume_first_binding &&
                binding.binding - volume_first_binding < volume_keys.size()) {
                binding.resource =
                    baked_volume_resource(prefix, volume_keys[binding.binding - volume_first_binding], volume);
            }
        }
    }
    void bind_map_surface_lightmap(std::vector<PassBinding> &bindings, const std::string &prefix, std::uint32_t atlas) {
        for (auto &binding : bindings) {
            if (binding.group == 0 && binding.binding >= lightmap_first_binding &&
                binding.binding - lightmap_first_binding < lightmap_keys.size()) {
                binding.resource =
                    lightmap_resource(prefix, lightmap_keys[binding.binding - lightmap_first_binding], atlas);
            }
        }
    }
    void bind_map_decals(std::vector<PassBinding> &bindings, const std::string &prefix) {
        auto slot = 25u;
        const auto resources = std::span(map_decal_resource_keys);
        constexpr std::size_t first_extended = 4 + static_cast<std::size_t>(DecalAtlasFormat::bc7_linear);
        for (const auto id : resources.first(first_extended)) {
            bindings.push_back({0, slot++, prefix + "/" + std::string(id)});
        }
        bindings.push_back({0, slot, prefix + "/sampler"});
        slot = 47;
        for (const auto id : resources.subspan(first_extended)) {
            bindings.push_back({0, slot++, prefix + "/" + std::string(id)});
        }
    }
    void append_map_decal_resources(PassPlan &plan, const StaticDecalInputs *decals, const std::string &prefix) {
        const auto &keys = map_decal_resource_keys;
        if (!decals) {
            buffer(plan,
                prefix + "/" + std::string(keys[0]),
                VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                std::vector<std::byte>(48));
            buffer(plan,
                prefix + "/" + std::string(keys[1]),
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                std::vector<std::byte>(8));
            buffer(plan,
                prefix + "/" + std::string(keys[2]),
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                std::vector<std::byte>(4));
            buffer(plan,
                prefix + "/" + std::string(keys[3]),
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                std::vector<std::byte>(288));
        } else {
            for (auto resource : decals->resources) {
                resource.id = prefix + "/" + resource.id;
                plan.resources.push_back(std::move(resource));
            }
        }
        vulkan::ImageDescription description{
            {1, 1}, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
        description.array_view = true;
        PassResource empty_image{"", PassImage{description, {{0, 0, 1, std::vector<std::byte>(4)}}}, true};
        for (const auto key : std::span(keys).subspan(4)) {
            if (!decals || std::ranges::find(decals->resources, key, &PassResource::id) == decals->resources.end()) {
                empty_image.id = prefix + "/" + std::string(key);
                plan.resources.push_back(empty_image);
            }
        }
    }
    /** @brief 按当前源相机从遮挡树生成由粗到细的俯视天气深度层。 */
    static void append_map_weather_depth(PassPlan &plan, const MapWeatherDepth &depth, const std::string &prefix) {
        auto tiles = depth.tiles;
        tiles.id = prefix + "/map-weather-depth-tiles";
        plan.resources.push_back(std::move(tiles));
        auto nodes = depth.nodes;
        nodes.id = prefix + "/map-weather-depth-nodes";
        plan.resources.push_back(std::move(nodes));
        struct Uniform {
            std::array<float, 4> domain;
            std::array<std::uint32_t, 4> shape;
            std::array<float, 4> normalization;
            std::array<float, 4> steps;
        };
        const auto settings = prefix + "/map-weather-depth-settings";
        buffer(plan, settings, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            bytes(Uniform{depth.domain, depth.shape, {depth.inverse_height_span, 0.f, 0.f, 0.f}, depth.steps}), true);
        const auto edge = depth.shape[2];
        const auto layers = depth.shape[3];
        vulkan::ImageDescription image{{edge, edge},
            VK_FORMAT_R32_SFLOAT,
            VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
        image.array_layers = layers;
        image.array_view = true;
        const auto output = prefix + "/map-weather-depth";
        plan.resources.push_back({output, PassImage{image, {}}});
        const auto tiles_per_axis = (edge + 7u) / 8u;
        plan.passes.push_back({prefix + "/generate-map-weather-depth",
            PassCompute{source(FrameShader::map_weather_depth, "map-weather-depth.hlsl"),
                "cs_map_weather_depth",
                {tiles_per_axis, tiles_per_axis, layers},
                {{0, 0, prefix + "/frame"},
                    {0, 10, settings},
                    {0, 11, prefix + "/map-weather-depth-tiles"},
                    {0, 12, prefix + "/map-weather-depth-nodes"},
                    {0, 13, output}}}});
    }

    /** @brief 从当前帧源相机和原 flowmap 计算全局风页，供原生材质前向消费。 */
    static void append_map_wind(PassPlan &plan, const GlobalWindResources &wind, const std::string &prefix) {
        auto flow = wind.flow;
        flow.id = prefix + "/weather-wind-flowmap";
        plan.resources.push_back(std::move(flow));
        auto ripple = wind.ripple;
        ripple.id = prefix + "/weather-wind-ripple";
        plan.resources.push_back(std::move(ripple));
        buffer(plan, prefix + "/weather-wind-settings", VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, bytes(wind.settings));
        const auto velocity = prefix + "/weather-wind-velocity";
        plan.resources.push_back({velocity,
            PassImage{vulkan::ImageDescription{{8, 8},
                          VK_FORMAT_R32G32_SFLOAT,
                          VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT},
                {}},
            false});
        VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sampler.minFilter = VK_FILTER_LINEAR;
        sampler.magFilter = VK_FILTER_LINEAR;
        sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        const auto wrapped = prefix + "/weather-wind-sampler";
        plan.resources.push_back({wrapped, sampler, true});
        plan.passes.push_back({prefix + "/weather-wind",
            PassCompute{source(FrameShader::map_wind, "map-wind.hlsl"),
                "cs_map_global_wind_page",
                {1, 1, 1},
                {{0, 0, prefix + "/frame"},
                    {0, 10, prefix + "/weather-wind-settings"},
                    {0, 11, prefix + "/weather-wind-flowmap"},
                    {0, 12, wrapped},
                    {0, 13, velocity}}}});
    }

    void bind_map_wind(std::vector<PassBinding> &bindings, const GlobalWindResources *wind, const std::string &prefix) {
        bindings.push_back({0, 36, prefix + (wind ? "/weather-wind-velocity" : "/black")});
        bindings.push_back({0, 37, prefix + (wind ? "/weather-wind-ripple" : "/black")});
        bindings.push_back({0, 38, prefix + (wind ? "/weather-wind-sampler" : "/sampler")});
    }

    void bind_projected_weather(
        std::vector<PassBinding> &bindings, const ProjectedWeather *weather, const std::string &prefix) {
        bindings.push_back({0, 43, prefix + (weather ? "/weather-projection-depth" : "/black")});
        bindings.push_back({0, 44, prefix + (weather && weather->rain ? "/weather-projection-rain" : "/black")});
        bindings.push_back({0, 45, prefix + (weather && weather->rain ? "/weather-projection-sampler" : "/sampler")});
        bindings.push_back({0, 46, prefix + "/weather-projection-params"});
    }

    namespace {
        constexpr std::array classified_weather_images{"/classified-weather-colour",
            "/classified-weather-normal", "/classified-weather-coverage", "/classified-weather-emission"};
    }

    void bind_map_classified_weather(std::vector<PassBinding> &bindings, const MapClassifiedWeather *weather,
        bool has_weather_depth, const std::string &prefix) {
        bindings.push_back({0, 82, prefix + "/classified-weather-params"});
        for (std::uint32_t index = 0; index < classified_weather_images.size(); ++index) {
            bindings.push_back({0, 83 + index,
                prefix + (weather && weather->images[index] ? classified_weather_images[index] : "/black")});
        }
        bindings.push_back({0, 87, prefix + "/classified-weather-noise"});
        bindings.push_back({0, 88, prefix + (weather ? "/classified-weather-sampler" : "/sampler")});
        bindings.push_back({0, 89, prefix + "/classified-weather-volumes"});
        bindings.push_back({0, 90, prefix + "/classified-weather-masks"});
        bindings.push_back({0, 91, prefix +
            (has_weather_depth ? "/map-weather-depth" : "/classified-weather-noise")});
        bindings.push_back({0, 92, prefix + "/classified-weather-region-params"});
        bindings.push_back({0, 93, prefix + "/classified-weather-sparse"});
        bindings.push_back({0, 94, map_regional_rain_resource(prefix)});
    }

    void bind_map_reflection(
        std::vector<PassBinding> &bindings, const std::string &prefix) {
        bindings.push_back({0, 69, prefix + "/map-reflection-probes"});
        bindings.push_back({0, 70, prefix + "/map-reflection-octahedra"});
        bindings.push_back({0, 71, prefix + "/map-reflection-ggx"});
        bindings.push_back({0, 72, prefix + "/map-reflection-sampler"});
    }

    std::string map_regional_rain_resource(const std::string &prefix) {
        return prefix + "/regional-rain-volumes";
    }

    std::string map_sky_irradiance_parameters_resource(const std::string &prefix) {
        return prefix + "/" + std::string(sky_irradiance_keys[0]);
    }

    float MapSkyIrradiance::decode_probe_half(std::uint32_t packed) {
        const auto sign = (packed & 0x8000u) << 16;
        const auto exponent = packed & 0x7c00u;
        const auto mantissa = packed & 0x3ffu;
        if (exponent == 0) {
            const auto midpoint = sign | 0x3f000000u;
            return std::bit_cast<float>(midpoint + mantissa) - std::bit_cast<float>(midpoint);
        }
        return std::bit_cast<float>(sign | (0x38000000u + ((exponent | mantissa) << 13)));
    }

    void bind_map_sky_irradiance(std::vector<PassBinding> &bindings, const std::string &prefix) {
        for (std::uint32_t index = 0; index < sky_irradiance_keys.size(); ++index) {
            bindings.push_back({0, 73 + index, prefix + "/" + std::string(sky_irradiance_keys[index])});
        }
    }

    bool append_frame_resources(PassPlan &plan,
        const ViewConfiguration &frame,
        const std::string &prefix,
        std::array<std::uint32_t, 2> grid,
        bool stencil,
        diagnostics::Failure &operation_failure) {
        buffer(plan, prefix + "/frame", VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, bytes(frame.values), false);
        if (frame.lights.size() > max_scene_lights) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message("message.scene.scene_light_count_exceeds_its_original_abi")};
            return false;
        }
        std::array<SceneLight, max_scene_lights> lights{};
        std::copy(frame.lights.begin(), frame.lights.end(), lights.begin());
        buffer(plan, prefix + "/lights", VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, bytes(lights), false);
        const MapSpotLight empty_spot{};
        const auto spot_lights =
            frame.map_spot_lights.empty() ? std::span<const MapSpotLight>(&empty_spot, 1) : frame.map_spot_lights;
        buffer(plan, prefix + "/map-spot-lights", VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, bytes(spot_lights), false);
        const auto profile_id = prefix + "/map-light-profiles";
        if (frame.map_light_profiles) {
            auto profile = *frame.map_light_profiles;
            profile.id = profile_id;
            plan.resources.push_back(std::move(profile));
        } else {
            vulkan::ImageDescription image{
                {1, 1}, VK_FORMAT_R16_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
            image.array_view = true;
            plan.resources.push_back({profile_id, PassImage{image, {{0, 0, 1, std::vector<std::byte>(2)}}}, true});
        }
        VkSamplerCreateInfo profile_sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        profile_sampler.minFilter = profile_sampler.magFilter = VK_FILTER_LINEAR;
        profile_sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        profile_sampler.addressModeU = profile_sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        profile_sampler.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        plan.resources.push_back({prefix + "/map-light-profile-sampler", profile_sampler, true});
        const MapAreaLight empty_area{};
        const std::array<float, 4> empty_area_lookup{};
        const auto area_lights = frame.map_area_lighting
            ? std::span<const MapAreaLight>(frame.map_area_lighting->lights)
            : std::span<const MapAreaLight>(&empty_area, 1);
        const auto area_lookup = frame.map_area_lighting
            ? std::span<const std::array<float, 4>>(frame.map_area_lighting->lookup)
            : std::span<const std::array<float, 4>>(&empty_area_lookup, 1);
        buffer(plan, prefix + "/map-area-spot-lights", VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, bytes(area_lights), true);
        buffer(plan, prefix + "/map-area-lookup", VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, bytes(area_lookup), true);
        const std::array<MapReflectionProbe, max_map_reflection_probes> empty_probes{};
        buffer(plan,
            prefix + "/map-reflection-probes",
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            bytes(empty_probes),
            !frame.map_reflection_lighting);
        const auto octahedra_id = prefix + "/map-reflection-octahedra";
        const auto ggx_id = prefix + "/map-reflection-ggx";
        const vulkan::ImageDescription reflection_black{
            {1, 1}, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
        if (frame.map_reflection_lighting) {
            auto octahedra = frame.map_reflection_lighting->octahedra;
            octahedra.id = octahedra_id;
            plan.resources.push_back(std::move(octahedra));
        } else {
            auto black_array = reflection_black;
            black_array.array_view = true;
            plan.resources.push_back({octahedra_id, PassImage{black_array, {{0, 0, 1, std::vector<std::byte>(8)}}}, true});
        }
        if (frame.map_reflection_lighting && frame.map_reflection_lighting->surface_ggx) {
            auto ggx = *frame.map_reflection_lighting->surface_ggx;
            ggx.id = ggx_id;
            plan.resources.push_back(std::move(ggx));
        } else {
            plan.resources.push_back(
                {ggx_id, PassImage{reflection_black, {{0, 0, 1, std::vector<std::byte>(8)}}}, true});
        }
        VkSamplerCreateInfo reflection_sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        reflection_sampler.minFilter = reflection_sampler.magFilter = VK_FILTER_LINEAR;
        reflection_sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        reflection_sampler.maxLod = 5.f;
        reflection_sampler.addressModeU = reflection_sampler.addressModeV = reflection_sampler.addressModeW =
            VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        plan.resources.push_back({prefix + "/map-reflection-sampler", reflection_sampler, true});
        const auto *sky = frame.map_sky_irradiance.get();
        buffer(plan,
            map_sky_irradiance_parameters_resource(prefix),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            bytes(sky ? sky->parameters : MapSkyIrradiance::Parameters{}),
            !sky || !sky->updates_parameters());
        const std::array<const PassImage *, 8> sky_images{sky ? sky->detail_mask.get() : nullptr,
            sky ? sky->height.get() : nullptr,
            sky ? sky->coefficients.get() : nullptr,
            sky ? sky->basis.get() : nullptr,
            sky ? sky->indirection.get() : nullptr,
            sky ? sky->blocks.get() : nullptr,
            sky ? sky->fallback_dc.get() : nullptr,
            sky ? sky->fallback_bands.get() : nullptr};
        for (std::size_t index = 0; index < sky_images.size(); ++index) {
            auto id = prefix + "/" + std::string(sky_irradiance_keys[index + 1]);
            if (sky_images[index]) {
                plan.resources.push_back({std::move(id), *sky_images[index], true});
                continue;
            }
            vulkan::ImageDescription description{{1, 1},
                index == 4 ? VK_FORMAT_R32_UINT : VK_FORMAT_R8G8B8A8_UNORM,
                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
            description.type = index == 2 || index == 5 ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
            description.array_view = index == 3 || index == 7;
            plan.resources.push_back(
                {std::move(id), PassImage{description, {{0, 0, 1, std::vector<std::byte>(4)}}}, true});
        }
        const BakedVolumeSample empty_baked{};
        buffer(plan,
            baked_volume_resource(prefix, volume_keys[0], 0),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            bytes(std::span<const BakedVolumeSample>(&empty_baked, 1)),
            true);
        buffer(plan,
            prefix + "/empty-lightmap-coordinates",
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            bytes(std::array<float, 2>{}),
            true);
        const auto add_baked_image = [&](std::string id, const PassResource *source, VkImageType type) {
            if (source) {
                auto image = *source;
                image.id = std::move(id);
                plan.resources.push_back(std::move(image));
                return;
            }
            vulkan::ImageDescription description{
                {1, 1}, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
            description.type = type;
            plan.resources.push_back(
                {std::move(id), PassImage{description, {{0, 0, 1, std::vector<std::byte>(4)}}}, true});
        };
        add_baked_image(baked_volume_resource(prefix, volume_keys[1], 0), nullptr, VK_IMAGE_TYPE_3D);
        add_baked_image(baked_volume_resource(prefix, volume_keys[2], 0), nullptr, VK_IMAGE_TYPE_3D);
        for (std::uint32_t index = 0; index < frame.baked_volumes.size(); ++index) {
            const auto &volume = *frame.baked_volumes[index];
            const auto binding = index + 1;
            buffer(plan,
                baked_volume_resource(prefix, volume_keys[0], binding),
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                bytes(std::span<const BakedVolumeSample>(volume.samples)),
                true);
            add_baked_image(baked_volume_resource(prefix, volume_keys[1], binding), &volume.lighting, VK_IMAGE_TYPE_3D);
            add_baked_image(
                baked_volume_resource(prefix, volume_keys[2], binding), &volume.high_bands, VK_IMAGE_TYPE_3D);
        }
        for (const auto key : lightmap_keys) {
            add_baked_image(prefix + "/" + std::string(key), nullptr, VK_IMAGE_TYPE_2D);
        }
        for (std::uint32_t index = 0; index < frame.surface_lightmaps.size(); ++index) {
            const auto &atlas = frame.surface_lightmaps[index];
            add_baked_image(lightmap_resource(prefix, lightmap_keys[0], index), &atlas.weight, VK_IMAGE_TYPE_2D);
            add_baked_image(lightmap_resource(prefix, lightmap_keys[1], index), &atlas.lighting, VK_IMAGE_TYPE_2D);
            add_baked_image(lightmap_resource(prefix, lightmap_keys[2], index), &atlas.direction, VK_IMAGE_TYPE_2D);
        }
        append_map_decal_resources(plan, frame.decals.get(), prefix);
        buffer(plan, prefix + "/draw", VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, bytes(SceneDrawUniform{}), false);
        buffer(plan,
            prefix + "/exposure",
            VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            bytes(std::array<float, 4>{frame.values.camera_exposure[3], 0, 0, 0}),
            false);
        append_frame_targets(plan, frame, prefix, grid, stencil, true);
        if (frame.local_exposure) {
            append_local_exposure_resources(plan, frame, prefix);
        }
        if (frame.veil) {
            append_veil_resources(plan, frame, prefix);
        }
        PassImage black{
            vulkan::ImageDescription{
                {1, 1}, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT},
            {{0, 0, 1, std::vector<std::byte>(4)}}};
        plan.resources.push_back({prefix + "/black", std::move(black), true});
        std::string environment_background = prefix + "/black", environment_specular = prefix + "/black";
        if (frame.environment) {
            const auto upload = [&](std::string id,
                                    const std::vector<EnvironmentMip> &mips,
                                    diagnostics::Failure &callback_failure) -> bool {
                if (mips.empty()) {
                    callback_failure = diagnostics::Failure{
                        "invalid_content", qcodex::localization::message("message.scene.environment_has_no_mip_data")};
                    return false;
                }
                vulkan::ImageDescription description{{mips.front().width, mips.front().height},
                    VK_FORMAT_R16G16B16A16_SFLOAT,
                    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
                description.mip_levels = static_cast<std::uint32_t>(mips.size());
                PassImage resource{description, {}};
                for (std::size_t level = 0; level < mips.size(); ++level) {
                    resource.uploads.push_back({static_cast<std::uint32_t>(level), 0, 1, mips[level].rgba16});
                }
                plan.resources.push_back({std::move(id), std::move(resource), true});
                return true;
            };
            environment_background = prefix + "/environment-background";
            environment_specular = prefix + "/environment-specular";
            if (!upload(environment_background, {frame.environment->background}, operation_failure)) {
                return false;
            }

            if (frame.environment->specular.empty()) {
                environment_specular = environment_background;
            } else if (!upload(environment_specular, frame.environment->specular, operation_failure)) {
                return false;
            }
        }
        const auto upload_sky = [&](const SkyAtlas &atlas, std::uint32_t index) {
            const auto sky = sky_atlas_prefix(prefix, index);
            auto texture = atlas.texture;
            texture.id = sky + "/sky-atlas";
            plan.resources.push_back(std::move(texture));
            buffer(plan, sky + "/sky-sampling", VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, bytes(atlas.sampling), true);
            if (atlas.motion) {
                auto motion = *atlas.motion;
                motion.id = sky + "/sky-motion";
                plan.resources.push_back(std::move(motion));
                buffer(plan,
                    sky + "/sky-motion-coefficients",
                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                    bytes(std::span(atlas.motion_coefficients)),
                    true);
            }
            if (atlas.panorama) {
                const auto &panorama = *atlas.panorama;
                for (const auto *source : {&panorama.gradient, &panorama.mask, &panorama.angle_lookup}) {
                    auto resource = *source;
                    resource.id = sky + "/" + resource.id;
                    plan.resources.push_back(std::move(resource));
                }
                buffer(plan,
                    sky + "/sky-panorama-mapping",
                    VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                    bytes(panorama.mapping),
                    true);
            }
            if (atlas.mask_blend) {
                auto color = atlas.mask_blend->color;
                auto mask = atlas.mask_blend->mask;
                color.id = sky + "/sky-blend-color";
                mask.id = sky + "/sky-blend-mask";
                plan.resources.push_back(std::move(color));
                plan.resources.push_back(std::move(mask));
                buffer(plan,
                    sky + "/sky-blend-sampling",
                    VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                    bytes(atlas.mask_blend->sampling),
                    true);
            }
            if (atlas.distortion) {
                auto vectors = atlas.distortion->vectors;
                auto blend = atlas.distortion->blend;
                vectors.id = sky + "/sky-distortion-vectors";
                blend.id = sky + "/sky-distortion-blend";
                plan.resources.push_back(std::move(vectors));
                plan.resources.push_back(std::move(blend));
                buffer(plan,
                    sky + "/sky-distortion-sampling",
                    VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                    bytes(atlas.distortion->sampling),
                    true);
            }
        };
        if (frame.sky_atlas) {
            upload_sky(*frame.sky_atlas, 0);
        }
        for (std::uint32_t i = 0; i < frame.sky_alternatives.size(); ++i) {
            upload_sky(*frame.sky_alternatives[i], i + 1);
        }
        if (frame.water_coverage) {
            auto masks = frame.water_coverage->masks;
            masks.id = prefix + "/water-masks";
            plan.resources.push_back(std::move(masks));
            if (frame.water_coverage->heights) {
                auto heights = *frame.water_coverage->heights;
                heights.id = prefix + "/water-heights";
                plan.resources.push_back(std::move(heights));
            }
            buffer(plan,
                prefix + "/water-tiles",
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                bytes(std::span(frame.water_coverage->tiles)),
                true);
            buffer(plan,
                prefix + "/water-layer-pages",
                VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                bytes(frame.water_coverage->layer_pages),
                true);
            if (frame.map_water_transmission && frame.water_coverage->transmission) {
                const auto &transmission = *frame.water_coverage->transmission;
                auto optical_masks = transmission.masks;
                optical_masks.id = prefix + "/water-optical-masks";
                plan.resources.push_back(std::move(optical_masks));
                buffer(plan,
                    prefix + "/water-optical-layers",
                    VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                    bytes(std::span(transmission.layers)),
                    true);
                if (frame.water_static_sun_shadow_reference()) {
                    auto shadow = *transmission.static_sun_depth;
                    shadow.id = prefix + "/" + shadow.id;
                    plan.resources.push_back(std::move(shadow));
                    if (frame.water_moment_sun_shadow_reference()) {
                        const auto edge = frame.map_water_moment_sun_edge;
                        constexpr std::uint32_t layers = 4;
                        vulkan::ImageDescription image{{edge, edge},
                            VK_FORMAT_R16G16B16A16_UNORM,
                            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT};
                        image.array_layers = layers;
                        image.array_view = true;
                        const auto moments = prefix + "/water-static-sun-moments";
                        const auto history = frame.map_water_moment_sun_history;
                        plan.resources.push_back({moments,
                            PassImage{image, {}},
                            false,
                            history ? ResourceLifetime::view_history : ResourceLifetime::frame});
                        const auto compute = source(FrameShader::map_water_sun_moments, "map-water-sun-moments.hlsl");
                        std::vector<PassBinding> bindings{{0, 0, prefix + "/frame"},
                            {0, 10, prefix + "/water-static-sun-depth"},
                            {0, 11, moments}};
                        if (history) {
                            const auto centers = prefix + "/water-static-sun-centers";
                            const auto sequences = prefix + "/water-static-sun-sequences";
                            vulkan::ImageDescription center_image{{layers, 1},
                                VK_FORMAT_R32G32B32A32_SINT,
                                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT};
                            vulkan::ImageDescription sequence_image{{edge / 8, edge / 8},
                                VK_FORMAT_R32_UINT,
                                VK_IMAGE_USAGE_STORAGE_BIT};
                            sequence_image.array_layers = layers;
                            sequence_image.array_view = true;
                            plan.resources.push_back(
                                {centers, PassImage{center_image, {}}, false, ResourceLifetime::view_history});
                            plan.resources.push_back(
                                {sequences, PassImage{sequence_image, {}}, false, ResourceLifetime::view_history});
                            plan.passes.push_back({prefix + "/water-update-sun-centers",
                                PassCompute{compute,
                                    "cs_water_sun_moment_centers",
                                    {1, 1, 1},
                                    {{0, 0, prefix + "/frame"},
                                        {0, 10, prefix + "/water-static-sun-depth"},
                                        {0, 12, centers}}}});
                            bindings.push_back({0, 12, centers});
                            bindings.push_back({0, 13, sequences});
                        }
                        plan.passes.push_back({prefix + "/water-generate-sun-moments",
                            PassCompute{compute,
                                history ? "cs_water_update_sun_moments" : "cs_water_sun_moments",
                                {edge / 8, edge / 8, layers},
                                std::move(bindings)}});
                    }
                }
                if (frame.water_wave_reference()) {
                    buffer(plan,
                        prefix + "/water-waves",
                        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                        bytes(std::span(transmission.waves)),
                        true);
                    const std::array<float, 4> source_time{
                        frame.map_water_wave_time,
                        frame.water_vertex_foam_reference() ? 1.0f : 0.0f,
                        static_cast<float>(transmission.depth_reference_extent),
                        0.0f};
                    const auto &shore = transmission.wave_shore_scale_bias;
                    const std::array wave_frame{source_time, std::array<float, 4>{shore[0], shore[1], 0, 0}};
                    buffer(plan, prefix + "/water-wave-frame", VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, bytes(wave_frame));
                    if (!transmission.wave_shore_segments.empty()) {
                        buffer(plan, prefix + "/water-wave-shore", VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                            bytes(std::span(transmission.wave_shore_segments)), true);
                    }
                    for (auto depth : transmission.wave_depths) {
                        depth.id = prefix + "/" + depth.id;
                        plan.resources.push_back(std::move(depth));
                    }
                }
                if ((frame.water_wave_reference() || frame.water_local_foam_reference()) && transmission.depths) {
                    auto depth = *transmission.depths;
                    depth.id = prefix + "/" + depth.id;
                    plan.resources.push_back(std::move(depth));
                }
                if ((frame.water_vertex_foam_reference() || frame.water_local_foam_reference()) && transmission.foam_colors) {
                    auto foam_colors = *transmission.foam_colors;
                    foam_colors.id = prefix + "/water-foam-colors";
                    plan.resources.push_back(std::move(foam_colors));
                }
                if (frame.water_local_foam_reference()) {
                    const auto &local = *transmission.local_foam;
                    auto phase = local.phase;
                    phase.id = prefix + "/water-foam-phase";
                    plan.resources.push_back(std::move(phase));
                    for (auto atlas : local.masks) {
                        atlas.id = prefix + "/" + atlas.id;
                        plan.resources.push_back(std::move(atlas));
                    }
                    if (frame.water_local_foam_detail_reference()) {
                        for (auto atlas : local.details) {
                            atlas.id = prefix + "/" + atlas.id;
                            plan.resources.push_back(std::move(atlas));
                        }
                    }
                    for (const auto *map : {&local.directions, &local.flows}) {
                        if (*map) {
                            auto texture = **map;
                            texture.id = prefix + "/" + texture.id;
                            plan.resources.push_back(std::move(texture));
                        }
                    }
                    buffer(plan, prefix + "/water-local-foam-profiles", VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                        bytes(std::span(local.profiles)), true);
                    buffer(plan, prefix + "/water-local-foam-tiles", VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                        bytes(std::span(local.tiles)), true);
                    const std::array<float, 4> parameters{frame.map_water_wave_time, local.tile_extent, local.flow_scale, 0.0f};
                    buffer(plan, prefix + "/water-local-foam-frame", VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, bytes(parameters));
                }
                if (frame.water_hg_phase_reference()) {
                    auto phase = *transmission.hg_phase;
                    phase.id = prefix + "/water-hg-phase";
                    plan.resources.push_back(std::move(phase));
                }
                if (frame.water_reflection_brdf_reference()) {
                    auto brdf = *transmission.environment_brdf;
                    brdf.id = prefix + "/water-environment-brdf";
                    plan.resources.push_back(std::move(brdf));
                }
                if (frame.water_thin_film_reference()) {
                    const auto &film = *transmission.thin_film;
                    auto lut = film.lut;
                    lut.id = prefix + "/" + lut.id;
                    plan.resources.push_back(std::move(lut));
                    for (const auto *atlases : {&film.masks, &film.depths}) {
                        for (auto atlas : *atlases) {
                            atlas.id = prefix + "/" + atlas.id;
                            plan.resources.push_back(std::move(atlas));
                        }
                    }
                }
                if (frame.water_moving_normal_reference()) {
                    const auto &motion = *transmission.moving_normals;
                    auto flow = motion.flow;
                    flow.id = prefix + "/water-flow-images";
                    plan.resources.push_back(std::move(flow));
                    auto normals = motion.normal;
                    normals.id = prefix + "/water-moving-normal-images";
                    plan.resources.push_back(std::move(normals));
                    buffer(plan,
                        prefix + "/water-flow-tiles",
                        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                        bytes(std::span(motion.tiles)),
                        true);
                    buffer(plan,
                        prefix + "/water-moving-normal-layers",
                        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                        bytes(std::span(motion.layers)),
                        true);
                    buffer(plan,
                        prefix + "/water-moving-normal-frame",
                        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                        bytes(std::array{motion.frame, std::array<float, 4>{frame.map_water_wave_time, 0, 0, 0}}));
                }
                if (frame.water_reflection_reference()) {
                    const auto layout = water_reflection_depth_layout(frame.extent);
                    plan.resources.push_back({prefix + "/water-reflection-depth",
                        PassBuffer{VkDeviceSize(layout.size) * sizeof(float) * 2,
                            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                            {},
                            false},
                        false,
                        ResourceLifetime::transient});
                    buffer(plan,
                        prefix + "/water-reflection-levels",
                        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                        bytes(layout.levels));
                    for (std::uint32_t index = 0; index < layout.count; ++index) {
                        const auto source_level = layout.levels[index == 0 ? index : index - 1];
                        buffer(plan,
                            prefix + "/water-depth/" + std::to_string(index) + "/level",
                            VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                            bytes(std::array{source_level, layout.levels[index]}));
                    }
                }
            }
        }
        if (frame.color_grade) {
            auto grade = *frame.color_grade;
            grade.id = prefix + "/map-color-grade";
            plan.resources.push_back(std::move(grade));
        }
        if (frame.atmospheric_fog) {
            const auto &fog = *frame.atmospheric_fog;
            auto curve = fog.curve;
            curve.id = prefix + "/map-fog-curve";
            plan.resources.push_back(std::move(curve));
            buffer(plan,
                prefix + "/map-fog-params",
                VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                bytes(std::array{fog.direction_start,
                    fog.extinction_inverse_range,
                    fog.rayleigh_phase,
                    fog.mie_anisotropy,
                    fog.height}));
        }
        if (frame.cloud_shape) {
            const auto &cloud = *frame.cloud_shape;
            auto field = cloud.distance_field;
            field.id = prefix + "/map-cloud-distance";
            plan.resources.push_back(std::move(field));
            buffer(plan,
                prefix + "/map-cloud-params",
                VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                bytes(std::array{cloud.minimum_distance_scale, cloud.extent_step}));
            if (cloud.profile && (frame.map_cloud_density || !cloud.optics || cloud.optics->rgb_noise_lod_scale > 0)) {
                for (const auto *input : {&cloud.profile->type_map, &cloud.profile->profiles}) {
                    auto resource = *input;
                    resource.id = prefix + "/" + resource.id;
                    plan.resources.push_back(std::move(resource));
                }
            }
            if (frame.map_cloud_density && cloud.optics) {
                const auto &optics = *cloud.optics;
                auto noise = optics.noise;
                noise.id = prefix + "/" + noise.id;
                plan.resources.push_back(std::move(noise));
                const auto &occlusion = optics.ambient_occlusion;
                if (occlusion) {
                    auto jitter = occlusion->jitter;
                    jitter.id = prefix + "/" + jitter.id;
                    plan.resources.push_back(std::move(jitter));
                }
                if (frame.map_cloud_directional_scattering && optics.directional_scattering) {
                    const auto &scattering = *optics.directional_scattering;
                    auto phase = scattering.phase_table;
                    phase.id = prefix + "/" + phase.id;
                    plan.resources.push_back(std::move(phase));
                    const auto &color = scattering.color;
                    buffer(plan,
                        prefix + "/map-cloud-direct-params",
                        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                        bytes(std::array{scattering.parameters,
                            std::array{color[0], color[1], color[2], scattering.phase_coefficients ? 1.f : 0.f},
                            scattering.phase_coefficients.value_or(std::array<float, 4>{})}));
                }
                struct CloudParameters {
                    std::array<float, 4> density, frequency, sampling, linear_noise, color_phase, probe_scale;
                    std::array<std::uint32_t, 16> probe;
                };
                const auto probe = optics.world_probe.value_or(CloudWorldProbe{});
                const CloudParameters parameters{optics.density,
                    optics.noise_frequencies_amount,
                    {optics.rgb_noise_lod_scale,
                        optics.linear_noise ? 1.f : 0.f,
                        occlusion ? occlusion->density_scale : 0.f,
                        0.f},
                    optics.linear_noise.value_or(std::array<float, 4>{}),
                    probe.color_phase,
                    {probe.gain, 0x1p-20f, 0.f, 0.f},
                    probe.packed};
                buffer(plan, prefix + "/map-cloud-optics", VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, bytes(parameters));
            }
        }
        VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sampler.minFilter = sampler.magFilter = VK_FILTER_LINEAR;
        sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        sampler.addressModeU = sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sampler.maxLod = VK_LOD_CLAMP_NONE;
        plan.resources.push_back({prefix + "/sampler", sampler});
        sampler.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        plan.resources.push_back({prefix + "/environment-sampler", sampler});
        if (frame.water_moving_normal_reference() || frame.water_local_foam_reference() ||
            frame.water_thin_film_reference()) {
            auto water_sampler = sampler;
            water_sampler.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            plan.resources.push_back({prefix + "/water-repeat-sampler", water_sampler});
        }
        if (frame.map_cloud_density) {
            sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            plan.resources.push_back({prefix + "/cloud-noise-sampler", sampler});
        }
        if (frame.map_weather_depth) {
            append_map_weather_depth(plan, *frame.map_weather_depth, prefix);
        }
        if (frame.global_wind) {
            append_map_wind(plan, *frame.global_wind, prefix);
        }
        const auto *classified_weather = frame.map_classified_weather.get();
        decltype(MapClassifiedWeather::parameters) classified_parameters{};
        if (classified_weather) {
            classified_parameters = classified_weather->parameters;
            for (std::size_t index = 0; index < classified_weather_images.size(); ++index) {
                if (classified_weather->images[index]) {
                    auto image = *classified_weather->images[index];
                    image.id = prefix + classified_weather_images[index];
                    plan.resources.push_back(std::move(image));
                }
            }
            auto weather_sampler = sampler;
            weather_sampler.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            plan.resources.push_back({prefix + "/classified-weather-sampler", weather_sampler, true});
        }
        if (frame.map_weather_noise) {
            auto noise = *frame.map_weather_noise;
            noise.id = prefix + "/classified-weather-noise";
            plan.resources.push_back(std::move(noise));
        } else {
            vulkan::ImageDescription noise{{1, 1}, VK_FORMAT_R8_UNORM,
                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
            noise.array_view = true;
            plan.resources.push_back({prefix + "/classified-weather-noise",
                PassImage{noise, {{0, 0, 1, std::vector<std::byte>(1)}}}, true});
        }
        buffer(plan,
            prefix + "/classified-weather-params",
            VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            bytes(classified_parameters));
        struct ClassifiedRegionUniform {
            std::array<float, 4> depth;
            std::array<std::uint32_t, 4> counts;
            std::array<float, 4> cascade_steps;
            std::array<std::uint32_t, 4> channels;
        };
        ClassifiedRegionUniform region_uniform{};
        if (frame.map_weather_depth) {
            const auto &depth = *frame.map_weather_depth;
            region_uniform.counts[1] = depth.shape[2];
            region_uniform.counts[3] =
                frame.map_classified_weather_pixel_occlusion && frame.map_weather_noise ? depth.shape[3] : 0u;
            region_uniform.depth = {depth.domain[3], depth.inverse_height_span, 0.f, 0.f};
            region_uniform.cascade_steps = depth.steps;
        }
        if (frame.map_weather_regions) {
            const auto &regions = *frame.map_weather_regions;
            auto volumes = regions.volumes;
            volumes.id = prefix + "/" + volumes.id;
            plan.resources.push_back(std::move(volumes));
            auto masks = regions.masks;
            masks.id = prefix + "/" + masks.id;
            plan.resources.push_back(std::move(masks));
            if (classified_weather) {
                region_uniform.counts[0] = regions.count;
                region_uniform.counts[2] = frame.map_classified_weather_secondary_projection ? 1u : 0u;
            }
            region_uniform.channels[0] = frame.map_spatial_puddles ? regions.puddle_count : 0u;
            region_uniform.channels[1] = frame.map_nearest_puddle_projection ? regions.nearest_puddle_count : 0u;
            region_uniform.channels[2] = frame.map_nearest_wetness_projection ? regions.nearest_wetness_count : 0u;
            region_uniform.channels[3] = frame.map_nearest_rain_projection ? regions.nearest_rain_count : 0u;
        } else {
            buffer(plan, prefix + "/classified-weather-volumes", VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                std::vector<std::byte>(sizeof(MapSpatialWeatherVolume)));
            buffer(plan, prefix + "/classified-weather-masks", VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                std::vector<std::byte>(4));
        }
        buffer(plan,
            prefix + "/classified-weather-region-params",
            VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            bytes(region_uniform));
        auto rain_bytes = bytes(std::span<const MapRegionalRainVolume>(frame.map_regional_rain));
        rain_bytes.resize((std::max)(std::size_t{1}, frame.map_regional_rain_capacity) * sizeof(MapRegionalRainVolume));
        buffer(plan,
            map_regional_rain_resource(prefix),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            std::move(rain_bytes),
            frame.map_regional_rain_capacity == 0);
        if (classified_weather && classified_weather->sparse && frame.map_classified_weather_sparse) {
            auto sparse = classified_weather->sparse->tiles;
            sparse.id = prefix + "/" + sparse.id;
            plan.resources.push_back(std::move(sparse));
        } else {
            buffer(plan,
                prefix + "/classified-weather-sparse",
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                std::vector<std::byte>(4));
        }
        std::array<std::array<float, 4>, 4> weather_parameters{};
        if (frame.projected_weather) {
            const auto &weather = *frame.projected_weather;
            auto depth = weather.depth;
            depth.id = prefix + "/" + depth.id;
            plan.resources.push_back(std::move(depth));
            if (weather.rain) {
                auto rain = *weather.rain;
                rain.id = prefix + "/" + rain.id;
                plan.resources.push_back(std::move(rain));
                sampler.addressModeV = sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
                plan.resources.push_back({prefix + "/weather-projection-sampler", sampler});
            }
            for (std::size_t row = 0; row < weather.projection.size(); ++row) {
                weather_parameters[row] = weather.projection[row];
            }
            weather_parameters.back() = weather.sampling;
        }
        buffer(
            plan, prefix + "/weather-projection-params", VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, bytes(weather_parameters));
        return true;
    }
    bool append_camera_composition_resources(PassPlan &plan,
        const ViewConfiguration &frame,
        const std::string &prefix,
        std::array<std::uint32_t, 2> grid,
        bool stencil,
        diagnostics::Failure &failure) {
        if (frame.samples != VK_SAMPLE_COUNT_4_BIT || frame.values.light_count[2] != 4u ||
            grid != std::array<std::uint32_t, 2>{2u, 2u}) {
            failure = {"invalid_render_input", "Camera composition requires its actual four-sample frame and grid"};
            return false;
        }
        buffer(plan, prefix + "/frame", VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, bytes(frame.values), false);
        append_frame_targets(plan, frame, prefix, grid, stencil, false);
        return true;
    }
    RenderPass depth_reconstruction(
        const ViewConfiguration &frame, const std::string &prefix, std::array<std::uint32_t, 2> grid, bool per_sample) {
        PassGraphics pass;
        pass.source = source(FrameShader::depth, "scene_depth.hlsl");
        pass.vertex = "vs_scene_depth";
        pass.fragment = per_sample
            ? (frame.samples == VK_SAMPLE_COUNT_1_BIT ? "fs_sample_depth_single" : "fs_sample_depth_msaa")
            : (frame.samples == VK_SAMPLE_COUNT_1_BIT ? "fs_depth_single" : "fs_depth_msaa");
        pass.extent =
            per_sample ? VkExtent2D{frame.extent.width * grid[0], frame.extent.height * grid[1]} : frame.extent;
        pass.state.colors = {{per_sample ? VK_FORMAT_R32G32_SFLOAT : VK_FORMAT_R32_SFLOAT}};
        pass.colors = {{prefix + (per_sample ? "/sample-depth" : "/scene-depth"), "", VK_ATTACHMENT_LOAD_OP_CLEAR, {}}};
        pass.bindings = {
            {0, 0, prefix + "/frame"}, {0, frame.samples == VK_SAMPLE_COUNT_1_BIT ? 1u : 2u, prefix + "/depth"}};
        pass.draws = {{}};
        RenderPass result{
            prefix + (per_sample ? "/reconstruct-samples" : "/reconstruct-depth"), std::move(pass), {}, 3};
        result.purpose = per_sample ? PassPurpose::opaque_samples : PassPurpose::opaque_depth;
        return result;
    }
    RenderPass visibility_reconstruction(
        const ViewConfiguration &frame, const std::string &prefix, std::array<std::uint32_t, 2> grid) {
        PassGraphics pass;
        pass.source = source(FrameShader::depth, "scene_depth.hlsl");
        pass.vertex = "vs_scene_depth";
        pass.fragment = frame.samples == VK_SAMPLE_COUNT_1_BIT ? "fs_visibility_single" : "fs_visibility_msaa";
        pass.extent = {frame.extent.width * grid[0], frame.extent.height * grid[1]};
        pass.state.colors = {{VK_FORMAT_R32G32B32A32_UINT}};
        pass.colors = {{prefix + "/sample-visibility", "", VK_ATTACHMENT_LOAD_OP_CLEAR, {}}};
        pass.bindings = {{0, frame.samples == VK_SAMPLE_COUNT_1_BIT ? 3u : 4u, prefix + "/visibility"}};
        pass.draws = {{}};
        RenderPass result{prefix + "/reconstruct-visibility", std::move(pass), {}, 3};
        result.purpose = PassPurpose::opaque_visibility;
        return result;
    }
    std::vector<RenderPass> veil_filter_passes(const ViewConfiguration &frame, const std::string &prefix) {
        const auto [finest, coarsest] = veil_layout(frame.extent);
        const auto hdr = composed_hdr(frame, prefix);
        const auto sampler = prefix + "/sampler";
        const auto shader = source(FrameShader::map_veil, "map-veil.hlsl");
        std::vector<RenderPass> passes;
        const auto groups = [&](std::uint32_t level) {
            const auto extent = mip_extent(frame.extent, level);
            return std::array{(extent.width + 7) / 8, (extent.height + 7) / 8, 1u};
        };
        for (std::uint32_t level = 1; level <= coarsest; ++level) {
            const auto output = veil_image(prefix, false, level);
            const auto input = level == 1 ? hdr : veil_image(prefix, false, level - 1);
            const char *entry = "cs_veil_downsample";
            if (level == 1 && finest >= 2) {
                entry = frame.veil->clamp_hdr_input ? "cs_veil_downsample_clamped_hdr" : "cs_veil_downsample_hdr";
            }
            passes.push_back({output + "/pass",
                PassCompute{shader, entry, groups(level), {{0, 0, input}, {0, 2, sampler}, {0, 3, output}}}});
        }
        for (std::uint32_t level = coarsest; level > finest; --level) {
            const auto output = veil_image(prefix, true, level - 1);
            const auto low = veil_image(prefix, level != coarsest, level);
            const auto high = level == 1 ? hdr : veil_image(prefix, false, level - 1);
            passes.push_back({output + "/pass",
                PassCompute{shader,
                    "cs_veil_upsample",
                    groups(level - 1),
                    {{0, 0, low}, {0, 1, high}, {0, 2, sampler}, {0, 3, output}, {0, 4, output + "/filter"}}}});
        }
        return passes;
    }
    std::vector<RenderPass> local_exposure_passes(const ViewConfiguration &frame, const std::string &prefix) {
        const auto extents = exposure_reduction_extents(frame.extent);
        const auto shader = source(FrameShader::map_local_exposure, "map-local-exposure.hlsl");
        const auto hdr = composed_hdr(frame, prefix);
        const auto log_luminance = prefix + "/map-local-exposure/log-luminance";
        std::vector<RenderPass> passes;
        const auto first_meter = exposure_meter(prefix, 0);
        passes.push_back({first_meter + "/measure",
            PassCompute{shader,
                "cs_local_exposure_measure",
                {extents.front().width, extents.front().height, 1},
                {{0, 0, hdr}, {0, 2, first_meter}, {0, 3, log_luminance}}}});
        for (std::size_t level = 1; level < extents.size(); ++level) {
            const auto output = exposure_meter(prefix, level);
            passes.push_back({output + "/reduce",
                PassCompute{shader,
                    "cs_local_exposure_reduce",
                    {extents[level].width, extents[level].height, 1},
                    {{0, 1, exposure_meter(prefix, level - 1)}, {0, 2, output}}}});
        }
        auto guide = log_luminance;
        if (frame.local_exposure->pyramid_guide) {
            const auto sampler = prefix + "/sampler";
            const auto group_count = [&](std::uint32_t level) -> std::array<std::uint32_t, 3> {
                const auto size = mip_extent(frame.extent, level);
                return {(size.width + 7) / 8, (size.height + 7) / 8, 1};
            };
            constexpr auto coarsest = static_cast<std::uint32_t>(exposure_guide_weights.size() - 1);
            for (std::uint32_t level = 1; level <= coarsest; ++level) {
                const auto output = exposure_guide(prefix, false, level);
                passes.push_back({output,
                    PassCompute{shader,
                        "cs_local_exposure_guide_down",
                        group_count(level),
                        {{0, 3, output},
                            {0, 4, guide},
                            {0, 6, sampler},
                            {0, 7, prefix + "/map-local-exposure/guide/down-filter"}}}});
                guide = output;
            }
            for (std::uint32_t level = coarsest; level > 0; --level) {
                const auto output = exposure_guide(prefix, true, level - 1);
                const auto detail = level > 1 ? exposure_guide(prefix, false, level - 1) : log_luminance;
                passes.push_back({output,
                    PassCompute{shader,
                        "cs_local_exposure_guide_up",
                        group_count(level - 1),
                        {{0, 3, output}, {0, 4, guide}, {0, 5, detail}, {0, 6, sampler}, {0, 7, output + "/filter"}}}});
                guide = output;
            }
        }

        PassGraphics adjust;
        adjust.source = source(FrameShader::composite, "composite.hlsl");
        adjust.vertex = "vs_main";
        adjust.fragment = "fs_map_local_exposure";
        adjust.extent = frame.extent;
        adjust.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
        adjust.colors = {{prefix + "/map-local-exposure/hdr", "", VK_ATTACHMENT_LOAD_OP_CLEAR, {}}};
        adjust.bindings = {{0, 0, hdr},
            {0, 2, prefix + "/exposure"},
            {0, 4, prefix + "/frame"},
            {0, 22, guide},
            {0, 23, exposure_meter(prefix, extents.size() - 1)},
            {0, 24, prefix + "/map-local-exposure/params"}};
        adjust.draws = {{}};
        passes.push_back({prefix + "/map-local-exposure/apply", std::move(adjust)});
        return passes;
    }
    RenderPass display_composite(const ViewConfiguration &frame, const std::string &prefix) {
        PassGraphics pass;
        pass.source = source(FrameShader::composite, "composite.hlsl");
        pass.vertex = "vs_main";
        pass.fragment = "fs_main";
        pass.extent = frame.extent;
        pass.state.colors = {{VK_FORMAT_R8G8B8A8_UNORM}};
        pass.colors = {{prefix + "/output", "", VK_ATTACHMENT_LOAD_OP_CLEAR, {}}};
        const auto hdr = composed_hdr(frame, prefix);
        pass.bindings = {{0, 0, frame.local_exposure ? prefix + "/map-local-exposure/hdr" : hdr},
            {0, 1, prefix + "/sampler"},
            {0, 2, prefix + "/exposure"}};
        if (frame.color_grade) {
            pass.fragment = "fs_map_color_grade";
            pass.bindings.push_back({0, 3, prefix + "/map-color-grade"});
        }
        if (frame.veil) {
            const auto [finest, coarsest] = veil_layout(frame.extent);
            pass.fragment = frame.color_grade ? "fs_map_veil_color_grade" : "fs_map_veil";
            pass.bindings.push_back({0, 19, coarsest == 0 ? hdr : veil_image(prefix, coarsest > finest, finest)});
            pass.bindings.push_back({0, 20, prefix + "/map-veil/composite"});
        }
        pass.draws = {{}};
        RenderPass result{prefix + "/composite", std::move(pass)};
        result.purpose = PassPurpose::display_composite;
        return result;
    }
    RenderPass atmospheric_fog_pass(const ViewConfiguration &frame, const std::string &prefix) {
        const auto multisampled = frame.samples != VK_SAMPLE_COUNT_1_BIT;
        PassGraphics pass;
        pass.source = source(FrameShader::composite, "composite.hlsl");
        pass.vertex = "vs_main";
        pass.fragment = multisampled ? "fs_map_fog_msaa" : "fs_map_fog_single";
        pass.extent = frame.extent;
        pass.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
        pass.colors = {{prefix + "/map-fog-hdr", "", VK_ATTACHMENT_LOAD_OP_CLEAR, {}}};
        pass.bindings = {{0, 1, prefix + "/sampler"},
            {0, 4, prefix + "/frame"},
            {0, 5, prefix + "/map-fog-params"},
            {0, 6, prefix + "/map-fog-curve"}};
        if (multisampled) {
            pass.bindings.push_back({0, 8, prefix + "/hdr-msaa"});
            pass.bindings.push_back({0, 9, prefix + "/depth"});
        } else {
            pass.bindings.push_back({0, 0, prefix + "/hdr"});
            pass.bindings.push_back({0, 7, prefix + "/depth"});
        }
        pass.draws = {{}};
        return {prefix + "/map-atmospheric-fog", std::move(pass)};
    }
    RenderPass cloud_shape_pass(const ViewConfiguration &frame, const std::string &prefix) {
        PassGraphics pass;
        pass.source = source(FrameShader::composite, "composite.hlsl");
        pass.vertex = "vs_main";
        const auto &cloud = *frame.cloud_shape;
        const bool ambient_occlusion = frame.map_cloud_density && cloud.optics->ambient_occlusion;
        const bool directional =
            frame.map_cloud_density && frame.map_cloud_directional_scattering && cloud.optics->directional_scattering;
        const bool inspect_profile =
            !frame.map_cloud_density && cloud.profile && (!cloud.optics || cloud.optics->rgb_noise_lod_scale > 0);
        if (directional) {
            pass.fragment = cloud.optics->directional_scattering->jittered_shadow
                ? "fs_map_cloud_occluded_density_with_light"
                : "fs_map_cloud_rgb_density_with_light";
        } else if (ambient_occlusion) {
            pass.fragment = "fs_map_cloud_occluded_density";
        } else if (frame.map_cloud_density) {
            pass.fragment = cloud.optics->rgb_noise_lod_scale > 0 ? "fs_map_cloud_rgb_density" : "fs_map_cloud_density";
        } else {
            pass.fragment = inspect_profile ? "fs_map_cloud_profile" : "fs_map_cloud_shape";
        }
        pass.extent = frame.extent;
        pass.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
        pass.colors = {{prefix + "/map-cloud-hdr", "", VK_ATTACHMENT_LOAD_OP_CLEAR, {}}};
        pass.bindings = {{0, 0, prefix + (frame.atmospheric_fog ? "/map-fog-hdr" : "/hdr")},
            {0, 1, prefix + "/sampler"},
            {0, 4, prefix + "/frame"},
            {0, 10, prefix + "/map-cloud-distance"},
            {0, 11, prefix + "/map-cloud-params"},
            {0, 12, prefix + "/scene-depth"}};
        if (frame.map_cloud_density || inspect_profile) {
            pass.bindings.push_back({0, 13, prefix + "/map-cloud-type-map"});
            pass.bindings.push_back({0, 14, prefix + "/map-cloud-profiles"});
        }
        if (frame.map_cloud_density) {
            pass.bindings.push_back({0, 15, prefix + "/map-cloud-noise"});
            pass.bindings.push_back({0, 16, prefix + "/map-cloud-optics"});
            pass.bindings.push_back({0, 17, prefix + "/cloud-noise-sampler"});
        }
        if (ambient_occlusion) {
            pass.bindings.push_back({0, 18, prefix + "/map-cloud-jitter"});
        }
        if (directional) {
            pass.bindings.push_back({0, 19, prefix + "/map-cloud-phase"});
            pass.bindings.push_back({0, 20, prefix + "/map-cloud-direct-params"});
            pass.bindings.push_back({0, 21, prefix + "/lights"});
        }
        pass.draws = {{}};
        const auto *name = frame.map_cloud_density ? "/map-cloud-density"
            : inspect_profile                      ? "/map-cloud-profile"
                                                   : "/map-cloud-shape";
        return {prefix + name, std::move(pass)};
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
                    {{0, 1, frame.joints_buffer}, {3, 0, mesh.vertices}, {3, 1, positions}}};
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
                                {{3, 16, screen.split_states}, {3, 17, screen.samples}, {3, 18, screen.depth}});
                        }
                        bindings.insert(
                            bindings.end(), {{3, 10, heads}, {3, 11, links}, {3, 12, active}, {3, 13, control}});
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
                        {{0, 0, frame.frame_uniform}, {3, 1, states}},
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
        std::string receiver_target(PassPlan &plan, std::string_view prefix, VkExtent2D extent, std::string_view suffix) {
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
