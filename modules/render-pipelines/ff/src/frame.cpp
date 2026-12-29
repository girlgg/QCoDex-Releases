#include <qcodex/forward/irradiance.hpp>
#include "sun.hpp"
#include "particles.hpp"
#include "local_shadows.hpp"
#include <qcodex/forward/reference.hpp>
#include <qcodex/render/scene_source.hpp>
#include <qcodex/render/camera.hpp>
#include <qcodex/material/bundle.hpp>
#include <qcodex/material/surface_shader.hpp>
#include <algorithm>

namespace qcodex::pipeline::ff {
    using namespace render;
    using namespace materials;
    namespace {
        /// @brief 录制可被放弃。历史只在成功提交后交换，姿态数据由视图独占。
        struct TransformFrame {
            std::optional<FrameSnapshot::Continuity> continuity;
            Matrix unjittered_clip{};
            std::vector<Matrix> joints;
            bool animated = false;
            bool jittered = false;
            double map_time = 0, material_time = 0;
            std::optional<std::uint32_t> manual_lod;
            std::vector<MeshViewState> states;
            bool lit = false;
            Matrix clip{};
            Matrix model{};
        };

        /// @brief 仅在成功提交且连续的视图中使用上次投影。颜色和测光分别判定。
        struct History {
            Matrix clip{};
            std::array<std::uint32_t, 4> valid{};
        };

        /// @brief 每个视图维护自己的相机与姿态连续性。静态参考姿态无需复制骨骼。
        class FrameView final : public PreparedView {
            std::uint64_t ordinal = 0;
            TransformFrame previous, pending;
            std::string history_buffer;
            VkExtent2D extent{};
            bool environment;
            std::string lights, exposure, grid_buffer;
            std::shared_ptr<const SceneGeometry> local_scene;
            ParticleFrame particles;
            std::optional<std::uint32_t> weather_row;
            IrradianceView irradiance;
            LightGrid grid;
            SunProjection sun;
            std::vector<Matrix> clips;
            std::vector<std::string> sun_buffers;

            std::string probe_buffer;
            bool probes_ready = false, probes_pending = false;

        public:
            /// @brief 区域和状态随视图计划冻结。只复用已经提交到同一图形队列的结果。
            Terrain terrain;
            QuadDraws quads;
            ModelParticles models;
            ImpactDraws impacts;
            LocalShadows local_shadows;
            std::vector<Matrix> spot_clips;

            std::span<const Matrix> projection_clips() const override {
                return clips;
            }
            std::vector<VkDispatchIndirectCommand> probe_dispatches;

            FrameView(const ViewConfiguration &frame,
                const std::string &prefix,
                std::vector<std::string> &inputs,
                std::shared_ptr<const SceneGeometry> scene)
                : environment(bool(frame.environment)), lights(prefix + "/lights"), exposure(prefix + "/exposure"),
                  weather_row(frame.map_weather_row), sun(*scene, frame) {
                probe_buffer = prefix + "/probe-dispatch";
                for (unsigned level = 0; level < frame.sun_cascades; ++level) {
                    sun_buffers.push_back(prefix + "/ff-sun" + (level ? "-" + std::to_string(level) : ""));
                    inputs.push_back(sun_buffers.back());
                }
                irradiance.prepare(frame, prefix, inputs);
                inputs.push_back(lights);
                inputs.push_back(exposure);
                if (frame.continuous_frames) {
                    extent = frame.extent;
                    history_buffer = prefix + "/ff-history";
                    inputs.push_back(history_buffer);
                }
                if (LightGrid::capacity(frame.extent.width, frame.extent.height, *scene)) {
                    grid_buffer = prefix + "/ff-light-grid";
                    inputs.push_back(grid_buffer);
                }
                local_scene = std::move(scene);
            }
            FrameSnapshot select(const FrameSnapshot &snapshot) override {
                // 相机运动按未抖动投影比较。仅 submitted 将本次选择提升为有效历史。
                pending.unjittered_clip = snapshot.view_projection;
                pending.jittered = false;
                auto result = snapshot;
                if (snapshot.mode != SurfaceMode::lit || snapshot.lighting.material_view) {
                    return result;
                }
                result.map_cloud_directional_gain = local_scene->cloud_directional_gain(snapshot.eye, snapshot.inverse);
                if (history_buffer.empty() || !snapshot.continuity || snapshot.pose || snapshot.rotation) {
                    return result;
                }
                // 对角两相位，单边偏移四分之一像素。逆矩阵同步右乘逆平移。
                pending.jittered = true;
                const float delta = ordinal % 2 ? 0.5f : -0.5f;
                auto shift = identity_matrix;
                shift[12] = delta / float(extent.width);
                shift[13] = -delta / float(extent.height);
                result.view_projection = multiply(shift, snapshot.view_projection);
                shift[12] = -shift[12];
                shift[13] = -shift[13];
                result.inverse = multiply(snapshot.inverse, shift);
                return result;
            }
            void submitted() override {
                std::swap(previous, pending);
                pending.continuity.reset();
                probes_ready = probes_ready || probes_pending;
                probes_pending = false;
                ++ordinal;
            }
            void reset_history(std::uint32_t) override {
                previous.continuity.reset();
                pending.continuity.reset();
                probes_ready = probes_pending = false;
                ordinal = 0;
            }
            bool write(PassRenderer &execution,
                SceneFrame &frame,
                const FrameSnapshot &snapshot,
                const VisibilityView &visibility,
                std::span<const MeshViewState>,
                std::span<const Matrix> joints,
                std::uint32_t,
                bool &,
                diagnostics::Failure &failure) override {
                if (snapshot.mode == SurfaceMode::wire) {
                    failure = {"ff_display_unsupported", "FF does not support wire display"};
                    return false;
                }
                pending.continuity.reset();
                if (!write_reference_frame(execution,
                        frame,
                        snapshot,
                        *local_scene,
                        Technique::forward,
                        environment,
                        ordinal,
                        lights,
                        exposure,
                        failure)) {
                    return false;
                }
                if (local_scene->effects) {
                    sample_particles(
                        *local_scene->effects, snapshot, visibility, weather_row, particles, local_scene->meshes);
                    observations.particles = {{"eligible_components", particles.eligible},
                        {"definitions", particles.definitions},
                        {"unresolved_system_rows", particles.missing_systems},
                        {"read_failed_components", particles.read_failed},
                        {"quality_excluded_components", particles.quality_excluded},
                        {"rejected_components", particles.rejected},
                        {"outside_distance_components", particles.outside},
                        {"initial_rows", particles.initial},
                        {"spatial_rows", particles.spatial},
                        {"conditional_rows", particles.pending},
                        {"disabled_rows", particles.disabled},
                        {"empty_references", particles.missing},
                        {"below_threshold", particles.filtered},
                        {"unverified_module19", particles.option19},
                        {"live", particles.live},
                        {"parent_particles", particles.parents},
                        {"child_instances", particles.children},
                        {"missing_children", particles.missing_children},
                        {"unsupported_children", particles.unsupported_children},
                        {"filtered_children", particles.filtered_children},
                        {"fields", particles.fields},
                        {"field_hits", particles.field_hits},
                        {"child_starts", particles.spawns},
                        {"child_soft_stops", particles.soft_stops},
                        {"child_hard_stops", particles.hard_stops},
                        {"root_births", particles.root_births},
                        {"distance_submitted", particles.distance_submitted},
                        {"distance_fallback", particles.distance_fallback},
                        {"distance_activated", particles.distance_activated},
                        {"child_births", particles.child_births},
                        {"compiled_particles", particles.compiled},
                        {"active_components", particles.active},
                        {"waiting", particles.waiting},
                        {"draining", particles.draining},
                        {"samples", std::uint32_t(particles.quads.size())},
                        {"unresolved_rows_or_components", particles.unsupported}};
                    if (!models.write(execution, *local_scene->effects, visibility, particles, observations, failure) ||
                        !impacts.write(execution, particles, observations, failure) ||
                        !quads.write(execution, visibility, particles, observations, failure)) {
                        return false;
                    }
                }
                if (!irradiance.write(execution, frame, snapshot, visibility, observations, failure)) {
                    return false;
                }
                if (!probe_dispatches.empty()) {
                    probes_pending =
                        !probes_ready && snapshot.lighting.map_baked_lighting && snapshot.lighting.map_baked_volumes;
                    auto commands = probe_dispatches;
                    if (!probes_pending) {
                        for (auto &command : commands) {
                            command.x = 0;
                        }
                    }
                    if (!execution.write_buffer(probe_buffer, std::as_bytes(std::span(commands)), failure)) {
                        return false;
                    }
                }
                if (!sun.write(execution,
                        sun_buffers,
                        frame,
                        snapshot,
                        joints,
                        terrain.receivers(visibility),
                        clips,
                        failure) ||
                    !terrain.write(execution, visibility, frame, snapshot, clips, observations, failure)) {
                    return false;
                }
                clips.insert(clips.end(), spot_clips.begin(), spot_clips.end());
                if (!grid_buffer.empty()) {
                    grid.update(frame, *local_scene, pending.unjittered_clip, observations);
                    if (!local_shadows.write(execution, *local_scene, frame, visibility, grid, observations, failure) ||
                        !execution.write_buffer(grid_buffer, std::as_bytes(std::span(grid.words)), failure)) {
                        return false;
                    }
                }
                pending.continuity = snapshot.continuity;
                pending.model = frame.model;
                pending.animated = snapshot.pose != nullptr;
                pending.joints.clear();
                if (pending.animated && pending.continuity) {
                    pending.joints.assign(joints.begin(), joints.end());
                }
                const bool continuous = previous.continuity && pending.continuity &&
                    pending.continuity->camera == previous.continuity->camera &&
                    pending.continuity->frame == previous.continuity->frame + 1u &&
                    pending.animated == previous.animated && pending.joints.size() == previous.joints.size();
                observations.transforms_changed.reset();
                if (continuous) {
                    observations.transforms_changed = previous.unjittered_clip != pending.unjittered_clip ||
                        previous.model != pending.model || previous.joints != pending.joints;
                }
                if (!history_buffer.empty()) {
                    pending.clip = frame.view_projection;
                    pending.lit = snapshot.mode == SurfaceMode::lit && !snapshot.lighting.material_view;
                    const bool meter = continuous && previous.lit && pending.lit;
                    const bool color = meter && previous.model == pending.model && previous.joints == pending.joints;
                    pending.map_time = snapshot.map_time_seconds;
                    pending.material_time = snapshot.material_time_seconds;
                    pending.manual_lod = snapshot.manual_lod;
                    pending.states.assign(snapshot.states.begin(), snapshot.states.end());
                    // 静止时两相位是同一像素的互补样本，落到不同叶片或背景仍然有效。
                    const bool pair = color && previous.jittered && pending.jittered &&
                        previous.unjittered_clip == pending.unjittered_clip &&
                        previous.manual_lod == pending.manual_lod && previous.map_time == pending.map_time &&
                        previous.material_time == pending.material_time && previous.states == pending.states;
                    const History history{previous.clip, {color, meter, pair, static_cast<std::uint32_t>(ordinal)}};
                    return execution.write_buffer(history_buffer, std::as_bytes(std::span(&history, 1)), failure);
                }
                return true;
            }
        };
        const auto &shaders() {
            static const auto files = [] {
                material::Bundle bundle;
#include "ff_sources.inc"
                return bundle.files;
            }();
            return files;
        }

        /// @brief 生成表按帧计划上传一次，所有普通材质共享，不进入原生纹理列表。
        void append_energy_table(PassPlan &plan, const std::string &prefix, bool byte_table) {
#include "ff_energy.inc"
            const std::span<const unsigned char> bytes = energy_bytes;
            const std::span<const unsigned short> halves = energy_halves;
            const auto pixels = byte_table ? std::as_bytes(bytes) : std::as_bytes(halves);
            vulkan::ImageDescription description{{64, 64},
                byte_table ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_R16G16B16A16_SFLOAT,
                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                VK_IMAGE_ASPECT_COLOR_BIT};
            PassImage image{description, {}};
            image.uploads.push_back({0, 0, 1, {pixels.begin(), pixels.end()}});
            plan.resources.push_back({prefix + "/ff-energy", std::move(image), true});
        }

        /// @brief 三个帧内分量和网格编号在同一次光栅化中写出，组合完成后不再保留。
        struct Components {
            std::array<std::string, 4> images;
            static constexpr std::array formats{
                VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8_UNORM, VK_FORMAT_R32_UINT};

            explicit Components(const std::string &prefix)
                : images{prefix + "/ff-diffuse", prefix + "/ff-albedo", prefix + "/ff-distance", prefix + "/ff-owner"} {
            }

            /// @brief 只给实际组装了散射输入的程序增加附件。裁剪表面须有成对的深度覆盖。
            static bool supports(const MaterialProgram &program) {
                return program.surface_response && !program.conditional_surface_response &&
                    std::ranges::any_of(program.instance_schema.textures, [](const auto &slot) {
                    return slot.name == "diffusion" || slot.name == "l1_diffusion" || slot.name == "l2_diffusion" ||
                        slot.name == "l3_diffusion";
                });
            }

            void prepare(PassPlan &plan, PassGraphics &background) const {
                for (std::size_t i = 0; i < images.size(); ++i) {
                    vulkan::ImageDescription description{background.extent,
                        formats[i],
                        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                        VK_IMAGE_ASPECT_COLOR_BIT,
                        background.state.samples};
                    plan.resources.push_back(
                        {images[i], PassImage{description, {}}, false, ResourceLifetime::transient});
                    background.colors.push_back({images[i], "", VK_ATTACHMENT_LOAD_OP_CLEAR, {}});
                    background.state.colors.push_back({formats[i]});
                    background.state.colors.back().blend.colorWriteMask = 0;
                }
            }

            void bind(PassGraphics &pass) const {
                for (std::size_t i = 0; i < images.size(); ++i) {
                    pass.colors.push_back({images[i], "", VK_ATTACHMENT_LOAD_OP_LOAD, {}});
                    pass.state.colors.push_back({formats[i]});
                }
            }

            void resolve(ModelDraws &model) const {
                const auto &frame = model.draft.frame;
                const bool multi = frame.samples != VK_SAMPLE_COUNT_1_BIT;
                PassGraphics pass;
                auto code = std::make_shared<std::string>(multi ? "#define FF_MULTISAMPLE 1\n" : "");
                code->append(shaders().at("screen.hlsl")).append(shaders().at("resolve.hlsl"));
                pass.source = {"ff/resolve.hlsl", std::move(code)};
                pass.vertex = "ff_screen";
                pass.fragment = "ff_resolve";
                pass.extent = frame.extent;
                pass.state.samples = frame.samples;
                pass.state.sample_shading = multi;
                pass.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
                pass.colors = {{model.draft.prefix + (multi ? "/hdr-msaa" : "/hdr"),
                    model.context.hdr_resolve,
                    VK_ATTACHMENT_LOAD_OP_LOAD,
                    {}}};
                for (std::uint32_t i = 0; i < images.size(); ++i) {
                    pass.bindings.push_back({0, i, images[i]});
                }
                pass.bindings.push_back({0, 4, model.draft.prefix + "/visibility"});
                pass.bindings.push_back({0, 5, model.draft.prefix + "/frame"});
                // HDR 已有直接写色表面和分离表面的剩余光，只叠加有效样本的漫反射。
                auto &blend = pass.state.colors.front().blend;
                blend.blendEnable = VK_TRUE;
                blend.srcColorBlendFactor = blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
                blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
                pass.draws = {{}};
                model.plan.passes.push_back({model.draft.prefix + "/ff-combine", std::move(pass)});
            }
        };

        std::size_t grid_capacity(const SceneDraft &draft) {
            return LightGrid::capacity(draft.frame.extent.width, draft.frame.extent.height, *draft.source);
        }

    }
    /// @brief FF24 线性探针与连续视图共享历史颜色。无预通道的玻璃仍可用盒交点。
    static bool screen_reflections(const SceneDraft &draft) {
        const auto &frame = draft.frame;
        return frame.continuous_frames && renderer(frame).linear_probes && frame.map_reflection_lighting &&
            !frame.map_reflection_lighting->surface_ggx;
    }

    void bind_lighting(PassGraphics &pass, const SceneDraft &draft, bool uses_receiver, bool transmission) {
        if (screen_reflections(draft)) {
            pass.bindings.push_back({0, 160, draft.prefix + "/ff-history"});
            pass.bindings.push_back({0, 167, draft.prefix + "/ff-previous"});
            if (uses_receiver) {
                pass.bindings.push_back({0, 161, draft.prefix + "/ff-hits"});
            }
            for (unsigned i = 0; i < 5; ++i) {
                pass.bindings.push_back({0, 162 + i, draft.prefix + "/ff-reflection-" + std::to_string(i)});
            }
        }
        if (uses_receiver && LocalShadows::enabled(draft)) {
            pass.bindings.push_back({0, 152, draft.prefix + "/ff-local-pages"});
        }
        if (uses_receiver && draft.frame.screen_occlusion && draft.frame.continuous_frames) {
            pass.bindings.push_back({0, 145, draft.prefix + "/ff-bounce"});
        }
        if (draft.frame.map_reflection_lighting && draft.frame.map_reflection_lighting->specular_visibility) {
            pass.bindings.push_back({0, 156, draft.prefix + "/map-specular-visibility"});
        }
        pass.bindings.push_back({0, 110, draft.prefix + "/ff-energy"});
        pass.bindings.push_back({0, 111, draft.prefix + "/sampler"});
        pass.bindings.push_back({0, 113, draft.prefix + "/ff-sun"});
        if (!draft.frame.spot_shadow_lights.empty()) {
            if (uses_receiver) {
                pass.bindings.push_back({0, 115, draft.prefix + "/ff-sun-compare"});
            }
            for (unsigned i = 0; i < draft.frame.spot_shadow_lights.size(); ++i) {
                const auto id = draft.prefix + "/ff-spot-" + std::to_string(i);
                pass.bindings.push_back({0, 126 + 2 * i, id});
                pass.bindings.push_back({0, 127 + 2 * i, id + "/depth"});
                if (transmission) {
                    pass.bindings.push_back({0, 137 + i, id + "/depth/transmission"});
                }
            }
        }
        if (grid_capacity(draft)) {
            pass.bindings.push_back({0, 112, draft.prefix + "/ff-light-grid"});
        }
    }

    static void append_lighting(std::string &code, const ViewConfiguration &frame, bool transmission) {
        if (frame.screen_occlusion && frame.continuous_frames) {
            code.append("#define FF_BOUNCE 1\n");
        }
        if (!frame.spot_shadow_lights.empty()) {
            code.append("#define FF_SPOT_SHADOWS 1\n").append(shaders().at("spot.hlsl"));
            std::string lookup;
            for (unsigned i = 0; i < frame.spot_shadow_lights.size(); ++i) {
                const auto id = "ff_spot_" + std::to_string(i);
                code.append(
                    "[[vk::binding(" + std::to_string(126 + 2 * i) + ",0)]] ConstantBuffer<FFSunFrame> " + id + ";\n");
                code.append(
                    "[[vk::binding(" + std::to_string(127 + 2 * i) + ",0)]] Texture2D<float> " + id + "_depth;\n");
                lookup += "if (index+1u==" + id + ".light.x) return ff_spot_filter(" + id + "_depth," + id +
                    ".clip, position, width)";
                if (transmission) {
                    code.append(
                        "[[vk::binding(" + std::to_string(137 + i) + ",0)]] Texture2D<float4> " + id + "_trans;\n");
                    lookup += "*ff_transmitted(" + id + "_trans, mul(" + id + ".clip,float4(position,1)),true)";
                }
                lookup += ";\n";
            }
            code.append(
                "float ff_spot_visibility(uint index,float3 position,float width) {\n" + lookup + "return 1.0; }\n");
        }
        code.append("\n#ifdef FF_LIGHT_GRID\n").append(shaders().at("light_grid.hlsl")).append("\n#endif\n");
        code.append(shaders().at("direct_lighting.hlsl"));
    }

    /// @brief 将帧入口附加到已组装的材质上。独立实例乘数仅在获准的主色子面启用。
    void surface_program(SceneDraft &draft, const MaterialProgram &program, PassGraphics &pass, bool model_particle) {
        auto &source = draft.surface_sources[&program][model_particle ? 2u : 0u];
        if (!source) {
            auto code = std::make_shared<std::string>("#define QCODEX_VERTEX_INSTANCE_INDEX 1\n");
            if (model_particle) {
                code->append("#define QCODEX_INSTANCE_RESPONSE 1\n");
            }
            // 材质阶段末尾会撤销纹理宏，附加入口只能依据该程序实际声明的槽位。
            if (draft.frame.samples != VK_SAMPLE_COUNT_1_BIT) {
                code->append("#define FF_MULTISAMPLE 1\n");
            }
            if (program.defaults.contains("unit_coverage_weight") &&
                std::ranges::find(program.instance_schema.textures, "coverage", &TextureSlot::name) !=
                    program.instance_schema.textures.end()) {
                code->append("#define FF_SLOT_COVERAGE 1\n");
                if (draft.frame.samples == VK_SAMPLE_COUNT_4_BIT) {
                    code->append("#define FF_SLOT_FOUR_SAMPLES 1\n");
                }
                if (draft.frame.continuous_frames) {
                    code->append("#define FF_TEMPORAL_COVERAGE 1\n");
                }
            }
            const auto &frame = draft.frame;
            if (frame.screen_occlusion) {
                code->append("#define FF_OCCLUSION 1\n");
            }
            const bool dynamic_fields = draft.result.updates->observations.probe_regions != 0;
            if (dynamic_fields || frame.map_reflection_lighting || frame.map_sky_irradiance ||
                !frame.baked_volumes.empty() || !frame.surface_lightmaps.empty()) {
                code->append("#define FF_IRRADIANCE 1\n#define QCODEX_MAP_BAKED_VOLUME_SKY 1\n");
                const bool paired_lighting = (dynamic_fields || !frame.baked_volumes.empty()) &&
                    program.defaults.contains("irradiance_interface");
                if (paired_lighting) {
                    code->append("#define QCODEX_VERTEX_SH 1\n");
                }
                if (frame.map_reflection_lighting && frame.map_reflection_lighting->specular_visibility) {
                    code->append("#define FF_SPECULAR_VISIBILITY 1\n");
                }
                if (paired_lighting ||
                    (frame.map_sky_irradiance && frame.map_sky_irradiance->parameters.direct_world) ||
                    (frame.map_reflection_lighting && !frame.map_reflection_lighting->surface_ggx)) {
                    code->append("#define FF_VERTEX_SKY 1\n#define QCODEX_MAP_VERTEX_SKY_IRRADIANCE 1\n");
                }
            }
            if (grid_capacity(draft)) {
                code->append("#define FF_LIGHT_GRID 1\n");
            }
            if (LocalShadows::enabled(draft)) {
                code->append("#define FF_LOCAL_SHADOWS 1\n").append(shaders().at("local_projection.hlsl"));
            }
            if (program.defaults.contains("skip_local_lights")) {
                code->append("#define FF_LOCAL_LIGHT_CONTROL 1\n");
            }
            if (program.defaults.contains("extinction_mode")) {
                code->append("#define FF_EXTINCTION 1\n");
            }
            if (Components::supports(program)) {
                code->append("#define QCODEX_SLOT_SURFACE 1\n");
            }
            if (program.defaults.contains("short_fresnel")) {
                code->append("#define QCODEX_SHORT_FRESNEL (params.short_fresnel != 0u)\n");
            }
            if (renderer(draft.frame).legacy_shading) {
                code->append("#define FF24 1\n");
            }
            if (program.defaults.contains("self_visibility_components")) {
                code->append("#define FF_MODEL_VISIBILITY 1\n");
            }
            code->append("#define FF_CASCADES " + std::to_string(draft.frame.sun_cascades) + "\n");
            const bool transmission = has_transmission(draft);
            if (transmission) {
                code->append("#define FF_TRANSMISSION 1\n");
            }
            if (transmits(program)) {
                code->append("#define FF_TRANSMITTER 1\n");
            }
            code->append(*pass.source.text).append("\n").append(shaders().at("sun.hlsl"));
            code->append("\n").append(shaders().at("coverage.hlsl"));
            code->append("\n").append(shaders().at("caster.hlsl"));
            if (screen_reflections(draft)) {
                code->append("#define FF_SSR 1\n").append(shaders().at("reflection.hlsl"));
            }
            append_lighting(*code, frame, transmission);
            code->append("\n").append(shaders().at("opaque.hlsl"));
            source = std::move(code);
        }
        pass.source = {pass.source.name + "/ff", source};
    }

    namespace {
        bool paired(const SceneDraft &draft, const ModelDraws::Draw &draw) {
            const auto &mesh = draft.source->meshes[draw.mesh];
            return mesh.camera_depth_prepass && draft.materials[draw.material].instance == mesh.material;
        }

        /// @brief 仅为消费轴向深度的屏幕效果建立原尺寸、半尺寸与四分之一尺寸的远深度。
        void append_receiver_depth(ModelDraws &model, const std::shared_ptr<std::string> &source, unsigned levels) {
            const auto &prefix = model.draft.prefix;
            auto extent = model.draft.frame.extent;
            constexpr auto format = VK_FORMAT_R32_SFLOAT;
            std::string previous;
            for (unsigned level = 0; level < levels; ++level) {
                auto image = prefix + "/ff-distance-" + std::to_string(level);
                vulkan::ImageDescription description{extent,
                    format,
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                    VK_IMAGE_ASPECT_COLOR_BIT};
                model.plan.resources.push_back({image, PassImage{description, {}}, false, ResourceLifetime::transient});
                PassGraphics pass;
                pass.source = {"ff/receiver_depth.hlsl", source};
                pass.vertex = "ff_screen";
                pass.fragment = level == 0 ? "ff_depth_base" : "ff_depth_reduce";
                pass.extent = extent;
                pass.state.colors = {{format}};
                pass.colors = {{image, "", VK_ATTACHMENT_LOAD_OP_DONT_CARE, {}}};
                if (level == 0) {
                    pass.bindings = {{0, 0, prefix + "/frame"}, {0, 116, prefix + "/ff-receiver"}};
                } else {
                    pass.bindings = {{0, 118, previous}};
                }
                pass.draws = {{}};
                model.plan.passes.push_back({image + "/generate", std::move(pass)});
                previous = std::move(image);
                extent.width = (extent.width + 1) / 2;
                extent.height = (extent.height + 1) / 2;
            }
        }

        /// @brief 用本帧接收面追踪四档粗糙度。临时结果只交给配对主色绘制。
        void append_trace(ModelDraws &model, const std::string &receiver_code) {
            const auto &prefix = model.draft.prefix;
            auto extent = model.draft.frame.extent;
            extent.width = (extent.width + 3) / 4;
            extent.height = (extent.height + 3) / 4;
            const auto image = prefix + "/ff-hits";
            constexpr auto format = VK_FORMAT_R16G16B16A16_SFLOAT;
            vulkan::ImageDescription desc{extent,
                format,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                VK_IMAGE_ASPECT_COLOR_BIT};
            model.plan.resources.emplace_back(image, PassImage{desc, {}}, false, ResourceLifetime::transient);
            auto source = std::make_shared<std::string>(receiver_code);
            source->append(shaders().at("sun.hlsl")).append(shaders().at("reflection_trace.hlsl"));
            PassGraphics pass;
            pass.source = {"ff/reflection_trace.hlsl", source};
            pass.vertex = "ff_screen";
            pass.fragment = "ff_trace";
            pass.extent = extent;
            pass.state.colors = {{format}};
            pass.colors = {{image, "", VK_ATTACHMENT_LOAD_OP_DONT_CARE, {}}};
            pass.bindings = {{0, 0, prefix + "/frame"},
                {0, 116, prefix + "/ff-receiver"},
                {0, 119, prefix + "/ff-distance-1"},
                {0, 120, prefix + "/ff-distance-2"},
                {0, 121, prefix + "/ff-distance-3"},
                {0, 122, prefix + "/ff-distance-0"},
                {0, 123, prefix + "/sampler"},
                {0, 124, prefix + "/ff-history"}};
            pass.draws = {{}};
            model.plan.passes.push_back({image + "/trace", std::move(pass)});
        }

        /// @brief 所有反射读取结束后才更新历史。取透明合成后的 HDR，不包含显示变换和 UI。
        void save_reflections(ModelDraws &model) {
            auto extent = model.draft.frame.extent;
            const auto &prefix = model.draft.prefix;
            auto input = prefix + "/hdr";
            for (unsigned level = 0; level < 5; ++level) {
                extent.width = (extent.width + 1) / 2;
                extent.height = (extent.height + 1) / 2;
                const auto image = prefix + "/ff-reflection-" + std::to_string(level);
                auto source =
                    std::make_shared<std::string>("#define FF_KERNEL " + std::to_string(level ? level - 1 : 0) + "\n");
                source->append(shaders().at("screen.hlsl")).append(shaders().at("reflection_history.hlsl"));
                const auto filter = [&](const std::string &output, const char *entry, ResourceLifetime lifetime) {
                    constexpr auto format = VK_FORMAT_R16G16B16A16_SFLOAT;
                    vulkan::ImageDescription desc{extent,
                        format,
                        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                        VK_IMAGE_ASPECT_COLOR_BIT};
                    model.plan.resources.emplace_back(output, PassImage{desc, {}}, false, lifetime);
                    PassGraphics pass;
                    pass.source = {"ff/reflection_history.hlsl", source};
                    pass.vertex = "ff_screen";
                    pass.fragment = entry;
                    pass.extent = extent;
                    pass.state.colors = {{format}};
                    pass.colors = {{output, "", VK_ATTACHMENT_LOAD_OP_DONT_CARE, {}}};
                    pass.bindings = {{0, 1, input}};
                    if (pass.fragment == "ff_reduce_ring") {
                        pass.bindings.push_back({0, 2, prefix + "/sampler"});
                    }
                    pass.draws = {{}};
                    model.plan.passes.push_back({output + "/filter", std::move(pass)});
                    input = output;
                };
                if (level == 0) {
                    filter(image, "ff_reduce_hdr", ResourceLifetime::view_history);
                } else {
                    filter(image + "/ring", "ff_reduce_ring", ResourceLifetime::transient);
                    filter(image + "/horizontal", "ff_blur_x", ResourceLifetime::transient);
                    filter(image, "ff_blur_y", ResourceLifetime::view_history);
                }
            }
        }

        /// @brief 接收面与可见性按相机样本一一对应。只有配对绘制使用这两个视图私有附件。
        void append_sun_visibility(ModelDraws &model) {
            const auto &prefix = model.draft.prefix;
            const auto &frame = model.draft.frame;
            const bool multi = frame.samples != VK_SAMPLE_COUNT_1_BIT;
            const auto image = prefix + "/ff-sun-visibility";
            const auto format = frame.screen_occlusion ? VK_FORMAT_R32G32_SFLOAT : VK_FORMAT_R32_SFLOAT;
            vulkan::ImageDescription description{frame.extent,
                format,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                VK_IMAGE_ASPECT_COLOR_BIT,
                frame.samples};
            model.plan.resources.push_back({image, PassImage{description, {}}, false, ResourceLifetime::transient});

            auto code = std::make_shared<std::string>(multi ? "#define FF_MULTISAMPLE 1\n" : "");
            const bool contact = frame.sun_contact_shadows && renderer(frame).contact_shadows;
            if (renderer(frame).legacy_shading) {
                code->append("#define FF24 1\n");
            }
            code->append(shaders().at("screen.hlsl")).append(shaders().at("receiver_depth.hlsl"));
            const auto &coverage = model.draft.source->water_coverage;
            // 当前 World 读取器将这份原生树与水面一起准备。只借用投影数据，不启用水面绘制。
            const auto *tree = coverage && coverage->transmission && coverage->transmission->static_sun_depth
                ? &*coverage->transmission->static_sun_depth
                : nullptr;
            const unsigned levels = contact ? 3 : frame.screen_occlusion ? 1 : 0;
            if (levels || screen_reflections(model.draft)) {
                append_receiver_depth(model, code, screen_reflections(model.draft) ? 4u : levels);
                if (screen_reflections(model.draft)) {
                    append_trace(model, *code);
                }
                code = std::make_shared<std::string>(*code);
            }
            if (frame.screen_occlusion) {
                if (frame.continuous_frames) {
                    code->append("#define FF_BOUNCE 1\n");
                }
                code->append("#define FF_OCCLUSION 1\n").append(shaders().at("occlusion.hlsl"));
            }
            if (contact) {
                code->append("#define FF_SUN_CONTACT 1\n");
            }
            if (tree) {
                code->append("#define QCODEX_PROJECTED_SUN 125\n")
                    .append(frame_shader_source(FrameShader::projected_sun));
            }
            code->append("#define FF_CASCADES " + std::to_string(frame.sun_cascades) + "\n");
            const bool transmission = has_transmission(model.draft);
            if (transmission) {
                code->append("#define FF_TRANSMISSION 1\n");
            }
            code->append(shaders().at("sun.hlsl")).append(shaders().at("sun_visibility.hlsl"));
            PassGraphics pass;
            pass.source = {"ff/sun_visibility.hlsl", std::move(code)};
            pass.vertex = "ff_screen";
            pass.fragment = "ff_sun_screen";
            pass.extent = frame.extent;
            pass.state.samples = frame.samples;
            pass.state.sample_shading = multi;
            pass.state.colors = {{format}};
            pass.colors = {{image, "", VK_ATTACHMENT_LOAD_OP_DONT_CARE, {}}};
            pass.bindings = {
                {0, 0, prefix + "/frame"}, {0, 113, prefix + "/ff-sun"}, {0, 116, prefix + "/ff-receiver"}};
            if (frame.screen_occlusion && frame.continuous_frames) {
                description.format =
                    renderer(frame).legacy_shading ? VK_FORMAT_R16G16B16A16_SFLOAT : VK_FORMAT_R32_UINT;
                model.plan.resources.emplace_back(
                    prefix + "/ff-bounce", PassImage{description, {}}, false, ResourceLifetime::transient);
                pass.state.colors.push_back({description.format});
                pass.colors.push_back({prefix + "/ff-bounce", "", VK_ATTACHMENT_LOAD_OP_DONT_CARE, {}});
                pass.bindings.push_back({0, 145, prefix + "/ff-history"});
                pass.bindings.push_back({0, 146, prefix + "/ff-prior-hdr"});
                pass.bindings.push_back({0, 147, prefix + "/ff-previous"});
            }
            bind_sun_depth(pass, prefix, frame.sun_cascades, transmission);
            if (tree) {
                auto resource = *tree;
                resource.id = prefix + "/ff-world-sun";
                pass.bindings.push_back({0, 125, resource.id});
                model.plan.resources.push_back(std::move(resource));
            }
            for (unsigned i = 0; i < levels; ++i) {
                pass.bindings.push_back({0, 118 + i, prefix + "/ff-distance-" + std::to_string(i)});
            }
            pass.draws = {{}};
            model.plan.passes.push_back({prefix + "/ff-sun-screen", std::move(pass)});
        }

        bool append_local_visibility(ModelDraws &model, diagnostics::Failure &failure) {
            const auto &draft = model.draft;
            const auto &prefix = draft.prefix;
            const auto &frame = draft.frame;
            const auto key = prefix + "/ff-local-pages";
            const unsigned x = (frame.extent.width + 31) / 32;
            const unsigned y = (frame.extent.height + 31) / 32;
            const auto slots = static_cast<unsigned>(std::min<std::size_t>(256, frame.map_spot_lights.size()));
            // 表头一字计数，每格一个间接索引。混合页按 R8 紧密打包，限制单个 SSBO 的范围。
            const auto header = 1 + x * y * slots;
            constexpr auto max_words = (128u << 20) / sizeof(std::uint32_t);
            if (header + 256 > max_words) {
                failure = {"invalid_view", "Local visibility table exceeds the storage buffer budget"};
                return false;
            }
            const auto capacity = std::min<std::size_t>(8 * x * y, (max_words - header) / 256);
            PassBuffer buffer{4ull * (header + 256 * capacity),
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT};
            buffer.host_visible = false;
            model.plan.resources.push_back({key, std::move(buffer), false, ResourceLifetime::transient});
            model.plan.passes.push_back({key + "/reset", PassBufferFill{key, 0}});
            auto code = std::make_shared<std::string>();
            if (frame.samples != VK_SAMPLE_COUNT_1_BIT) {
                code->append("#define FF_MULTISAMPLE 1\n");
            }
            code->append("#define FF_PAGE_START " + std::to_string(header) + "u\n")
                .append("#define FF_PAGE_CAPACITY " + std::to_string(capacity) + "u\n")
                .append(scene_shader_source())
                .append(shaders().at("sun.hlsl"))
                .append(shaders().at("spot.hlsl"))
                .append(shaders().at("local_projection.hlsl"))
                .append(shaders().at("local_visibility.hlsl"));
            PassCompute pass{{"ff/local_visibility.hlsl", code},
                "ff_build_pages",
                {x, y, slots},
                {{0, 0, prefix + "/frame"},
                    {0, 17, prefix + "/map-spot-lights"},
                    {0, 112, prefix + "/ff-light-grid"},
                    {0, 115, prefix + "/ff-sun-compare"},
                    {0, 116, prefix + "/ff-receiver"},
                    {0, 150, prefix + "/ff-local-projections"},
                    {0, 151, prefix + "/ff-local-atlas"},
                    {0, 152, key, true}}};
            model.plan.passes.push_back({key, std::move(pass)});
            return true;
        }

        /** @brief FF24 局部介质沿相机射线积分，按接收面深度合入不透明 HDR。 */
        void append_volume(ModelDraws &model) {
            const auto &draft = model.draft;
            const auto &frame = draft.frame;
            const auto &boxes = draft.source->medium_boxes;
            if (boxes.empty() || !frame.map_atmospheric_fog || !grid_capacity(draft) ||
                draft.result.updates->observations.camera_prepass_draws.value_or(0) == 0 ||
                !renderer(frame).local_media || frame.material_display != pipeline::MaterialDisplay::native) {
                return;
            }
            const auto &prefix = draft.prefix;
            const auto field = prefix + "/ff-volume";
            const auto media = prefix + "/ff-media";
            auto &plan = model.plan;
            PassBuffer input;
            input.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
            for (const auto &box : boxes) {
                const auto row = [&](const auto &v, float w) {
                    const std::array<float, 4> values{v[0], v[1], v[2], w};
                    const auto bytes = std::as_bytes(std::span(values));
                    input.initial.insert(input.initial.end(), bytes.begin(), bytes.end());
                };
                row(box.center, box.extinction);
                row(box.half_extent, 1.f / std::max(box.fade_distance, 0.0001f));
                row(box.axes[0], box.anisotropy);
                row(box.axes[1], 0);
                row(box.axes[2], 0);
            }
            input.size = input.initial.size();
            plan.resources.emplace_back(media, std::move(input), true);
            // 以场景灯号寻址，视图紧凑列表每帧可能改变顺序。
            const auto permissions = prefix + "/ff-volume-lights";
            std::vector<std::uint32_t> words(1 + draft.source->light_regions.size() / 32);
            for (std::size_t i = 0; i < draft.source->light_regions.size(); ++i) {
                if (draft.source->light_regions[i].volume_scattering) {
                    words[i / 32] |= 1u << (i % 32);
                }
            }
            const auto mask = std::as_bytes(std::span(words));
            PassBuffer lights{mask.size(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT};
            lights.initial.assign(mask.begin(), mask.end());
            plan.resources.emplace_back(permissions, std::move(lights), true);
            vulkan::ImageDescription desc{{144 * 16, 96 * 8},
                VK_FORMAT_R16G16B16A16_SFLOAT,
                VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT};
            plan.resources.emplace_back(field,
                PassImage{desc, {}},
                false,
                frame.continuous_frames ? ResourceLifetime::view_history : ResourceLifetime::transient);
            auto code = std::make_shared<std::string>(scene_shader_source());
            code->append(shaders().at("light_grid.hlsl"));
            PassCompute pass{{"ff/volume.hlsl", code},
                "ff_volume",
                {18, 12, 1},
                {{0, 0, prefix + "/frame"},
                    {0, 17, prefix + "/map-spot-lights"},
                    {0, 112, prefix + "/ff-light-grid"},
                    {0, 153, field, true},
                    {0, 154, media},
                    {0, 155, permissions}}};
            if (LocalShadows::enabled(draft)) {
                code->append("\n#define FF_LOCAL_SHADOWS 1\n").append(shaders().at("local_projection.hlsl"));
                pass.bindings.push_back({0, 115, prefix + "/ff-sun-compare"});
                pass.bindings.push_back({0, 150, prefix + "/ff-local-projections"});
                pass.bindings.push_back({0, 151, prefix + "/ff-local-atlas"});
            }
            if (frame.continuous_frames) {
                code->append("\n#define FF_VOLUME_HISTORY 1\n");
                pass.bindings.push_back({0, 145, prefix + "/ff-history"});
            }
            code->append("\n").append(shaders().at("volume.hlsl"));
            plan.passes.push_back({field, std::move(pass)});

            const bool multi = frame.samples != VK_SAMPLE_COUNT_1_BIT;
            auto compose = std::make_shared<std::string>("#define FF_VOLUME_COMPOSE 1\n");
            if (multi) {
                compose->append("#define FF_MULTISAMPLE 1\n");
            }
            compose->append(scene_shader_source())
                .append(shaders().at("screen.hlsl"))
                .append(shaders().at("volume.hlsl"));
            PassGraphics resolve;
            resolve.source = {"ff/volume-resolve.hlsl", compose};
            resolve.vertex = "ff_screen";
            resolve.fragment = "ff_volume_resolve";
            resolve.extent = frame.extent;
            resolve.state.samples = frame.samples;
            resolve.state.sample_shading = multi;
            resolve.state.colors = {{VK_FORMAT_R16G16B16A16_SFLOAT}};
            resolve.colors = {
                {prefix + (multi ? "/hdr-msaa" : "/hdr"), model.context.hdr_resolve, VK_ATTACHMENT_LOAD_OP_LOAD, {}}};
            auto &blend = resolve.state.colors.front().blend;
            blend.blendEnable = VK_TRUE;
            blend.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
            blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            blend.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
            blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            resolve.bindings = {{0, 0, prefix + "/frame"},
                {0, 116, prefix + "/ff-receiver"},
                {0, 153, field},
                {0, 154, prefix + "/sampler"}};
            resolve.draws = {{}};
            plan.passes.push_back({field + "/compose", std::move(resolve)});
        }

        // 独立接收只覆盖不写相机预通道的许可不透明世界。绝不替换绘制材质或主色深度比较。
        bool supplemental_receiver(const SceneDraft &draft, const ModelDraws::Draw &draw) {
            const auto &mesh = draft.source->meshes[draw.mesh];
            const auto &instance = draft.materials[draw.material].instance;
            return !mesh.camera_depth_prepass && instance == mesh.material &&
                instance->state.alpha == AlphaMode::opaque && instance->program->surface_response &&
                !instance->program->conditional_surface_response && world_mark_receiver(*draft.source->effects, mesh);
        }

        bool append_world_receivers(ModelDraws &model,
            std::span<const ModelDraws::Draw> opaque,
            ImpactDraws &impacts,
            diagnostics::Failure &failure) {
            auto &draft = model.draft;
            if (!impacts.births || impacts.preview || impacts.world_meshes == impacts.paired_meshes) {
                return true;
            }
            const auto prefix = draft.prefix + "/world";
            const auto receiver = prefix + "/ff-receiver";
            const auto depth = prefix + "/depth";
            constexpr auto format = VK_FORMAT_R32G32_SFLOAT;
            for (const auto &draw : opaque) {
                if (!supplemental_receiver(draft, draw)) {
                    continue;
                }
                PassGraphics pass;
                if (!model.graphics(draw, pass, failure)) {
                    return false;
                }
                const auto &instance = *draft.materials[draw.material].instance;
                surface_program(draft, *instance.program, pass);
                const auto load =
                    impacts.supplemental_draws++ == 0 ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
                if (load == VK_ATTACHMENT_LOAD_OP_CLEAR) {
                    const auto allocate =
                        [&](const std::string &id, VkFormat type, VkImageUsageFlags usage, VkImageAspectFlags aspect) {
                        vulkan::ImageDescription desc{draft.frame.extent, type, usage, aspect, draft.frame.samples};
                        model.plan.resources.emplace_back(id, PassImage{desc, {}}, false, ResourceLifetime::transient);
                    };
                    allocate(receiver,
                        format,
                        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                        VK_IMAGE_ASPECT_COLOR_BIT);
                    allocate(depth,
                        VK_FORMAT_D32_SFLOAT,
                        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                        VK_IMAGE_ASPECT_DEPTH_BIT);
                }
                pass.fragment = "ff_mark_receiver";
                pass.state.sample_shading = pass.state.samples != VK_SAMPLE_COUNT_1_BIT;
                pass.state.depth_test = true;
                pass.state.depth_write = true;
                pass.state.depth_compare = VK_COMPARE_OP_GREATER_OR_EQUAL;
                pass.state.depth_format = VK_FORMAT_D32_SFLOAT;
                pass.state.stencil_format = VK_FORMAT_UNDEFINED;
                pass.state.stencil.reset();
                pass.state.colors = {{format}};
                pass.colors = {{receiver, {}, load, {}}};
                pass.depth = PassDepth{depth, load, 0};
                if (!model.publish(0, draw, std::move(pass), draw.name + "/mark-receiver", failure)) {
                    return false;
                }
            }
            if (impacts.supplemental_draws) {
                impacts.append(model, shaders().at("impact.hlsl"), true);
            }
            return true;
        }

        bool prepass(ModelDraws &model, Terrain &terrain, ImpactDraws &impacts, diagnostics::Failure &failure) {
            std::uint32_t count = 0;
            const auto receiver = model.draft.prefix + "/ff-receiver";
            std::map<const MaterialProgram *, std::shared_ptr<const std::string>> receiving;
            constexpr auto format = VK_FORMAT_R32G32_SFLOAT;
            const auto allocate = [&]() {
                vulkan::ImageDescription description{model.draft.frame.extent,
                    format,
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                    VK_IMAGE_ASPECT_COLOR_BIT,
                    model.draft.frame.samples};
                model.plan.resources.push_back(
                    {receiver, PassImage{description, {}}, false, ResourceLifetime::transient});
            };
            if (terrain.active()) {
                allocate();
                terrain.camera(model, true);
                ++count;
            }
            for (const auto &draw : model.ordered(depth_only_phase)) {
                PassGraphics pass;
                if (!model.graphics(draw, pass, failure)) {
                    return false;
                }
                if (draw.phase == depth_only_phase) {
                    if (!model.publish(depth_only_phase, draw, std::move(pass), draw.name, failure)) {
                        return false;
                    }
                    continue;
                }
                const auto &instance = *model.draft.materials[draw.material].instance;
                surface_program(model.draft, *instance.program, pass);
                if (!count) {
                    allocate();
                }
                ++count;
                const auto &source = *model.draft.source;
                if (!impacts.batches.empty() && source.effects &&
                    world_mark_receiver(*source.effects, source.meshes[draw.mesh])) {
                    ++impacts.receiver_draws;
                    auto &code = receiving[&*instance.program];
                    if (!code) {
                        code = std::make_shared<const std::string>(
                            "#define FF_WORLD_MARK_RECEIVER 1\n" + *pass.source.text);
                    }
                    pass.source.text = code;
                }
                pass.fragment = "ff_prepass";
                pass.state.sample_shading = pass.state.samples != VK_SAMPLE_COUNT_1_BIT;

                pass.state.depth_test = true;
                pass.state.depth_write = true;
                pass.state.depth_compare = VK_COMPARE_OP_GREATER_OR_EQUAL;
                pass.state.alpha_to_coverage = false;
                pass.state.colors = {pass.state.colors.at(1), {format}};
                const auto load = count == 1 ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
                pass.colors = {pass.colors.at(1), {receiver, "", load, {}}};
                if (!model.publish(0, draw, std::move(pass), draw.name + "/ff-prepass", failure)) {
                    return false;
                }
            }
            if (count != 0) {
                if (LocalShadows::enabled(model.draft) && !append_local_visibility(model, failure)) {
                    return false;
                }
                append_sun_visibility(model);
            }
            model.draft.result.updates->observations.camera_prepass_draws = count;
            return true;
        }

        /// @brief 从材质实例读取已组装的表面功能，未声明时保持关闭。
        std::uint32_t surface_mode(const materials::Instance &instance, const char *name) {
            const auto &params = instance.description.params;
            const auto found = params.find(name);
            const auto *mode =
                found == params.end() ? nullptr : std::get_if<std::vector<std::uint32_t>>(&found->second);
            return mode && !mode->empty() && instance.program->surface_response ? mode->front() : 0u;
        }

        /// @brief 保留来源绘制顺序，仅在表面都有局部响应合同时启用分量组合。
        bool append_opaque(ModelDraws &model,
            ImpactDraws &impacts,
            Terrain &terrain,
            bool &energy_ready,
            diagnostics::Failure &failure) {
            auto &draft = model.draft;
            const auto opaque = model.ordered(0);
            const auto separates = [&](const auto &draw) {
                const auto &instance = *draft.materials[draw.material].instance;
                return Components::supports(*instance.program) &&
                    (instance.state.alpha == AlphaMode::opaque ||
                        (instance.state.alpha == AlphaMode::cutout && paired(draft, draw)));
            };
            const bool split = std::ranges::any_of(opaque, separates);
            draft.result.updates->observations.surface_components = split;
            const bool transmission = has_transmission(draft);
            Components components(draft.prefix);
            auto background = model_background(draft.frame, draft.prefix, draft.stencil, model.context.frame_bindings);
            // 有分量合成时，首次单样本 HDR 消费在 ff-combine 之后。
            // 保留多样本颜色直到合成，避免每次切换附件组合都解析整张图。
            if (split) {
                background.colors.front().resolve_image.clear();
            }
            auto skies = alternative_skies(draft.frame, draft.prefix, background);
            if (split) {
                components.prepare(model.plan, background);
            }
            RenderPass clear{draft.prefix + "/clear", std::move(background)};
            clear.purpose = PassPurpose::view_clear;
            model.plan.passes.push_back(std::move(clear));
            for (auto &sky : skies) {
                model.plan.passes.push_back(std::move(sky));
            }
            if (!prepass(model, terrain, impacts, failure)) {
                return false;
            }
            impacts.append(model, shaders().at("impact.hlsl"));
            if (!append_world_receivers(model, opaque, impacts, failure)) {
                return false;
            }
            std::map<const std::string *, std::shared_ptr<const std::string>> receivers;
            if (terrain.active()) {
                append_energy_table(model.plan, draft.prefix, renderer(draft.frame).legacy_shading);
                energy_ready = true;
                terrain.camera(model, false, split ? "" : model.context.hdr_resolve);
            }
            for (const auto &draw : opaque) {
                PassGraphics pass;
                if (!model.graphics(draw, pass, failure)) {
                    return false;
                }
                const auto &instance = *draft.materials[draw.material].instance;
                if (split) {
                    pass.colors.front().resolve_image.clear();
                }
                const bool separate = separates(draw);
                const bool uses_receiver = paired(draft, draw);
                if (instance.program->surface_response && !instance.program->conditional_surface_response) {
                    if (!energy_ready) {
                        append_energy_table(model.plan, draft.prefix, renderer(draft.frame).legacy_shading);
                        energy_ready = true;
                    }
                    surface_program(draft,
                        *instance.program,
                        pass,
                        draft.source->meshes[draw.mesh].dynamic_capacity &&
                            surface_mode(instance, "instance_response"));
                    bind_lighting(pass, draft, uses_receiver, transmission);
                    if (surface_mode(instance, "self_visibility_components")) {
                        pass.vertex = "ff_visibility_vertex";
                    }
                    const bool supplemental = impacts.supplemental_draws && supplemental_receiver(draft, draw);
                    if ((uses_receiver && impacts.active && !impacts.preview) || supplemental) {
                        auto &source = receivers[pass.source.text.get()];
                        if (!source) {
                            source = std::make_shared<const std::string>(
                                "#define FF_IMPACT_RECEIVER 1\n" + *pass.source.text);
                        }
                        pass.source.text = source;
                        const auto target = supplemental ? draft.prefix + "/world" : draft.prefix;
                        pass.bindings.push_back({0, 180, target + "/impact-color"});
                        pass.bindings.push_back({0, 181, target + "/impact-normal"});
                        pass.bindings.push_back({0, 182, target + "/impact-surface"});
                    }
                    if (uses_receiver) {
                        pass.bindings.push_back({0, 117, draft.prefix + "/ff-sun-visibility"});
                        pass.fragment = separate ? "ff_paired_opaque" : "ff_paired_direct";
                        pass.state.sample_shading = pass.state.samples != VK_SAMPLE_COUNT_1_BIT;
                    } else {
                        bind_sun_depth(pass, draft.prefix, draft.frame.sun_cascades, transmission);
                        if (supplemental) {
                            pass.fragment = separate ? "ff_mark_opaque" : "ff_mark_direct";
                            pass.state.sample_shading = pass.state.samples != VK_SAMPLE_COUNT_1_BIT;
                        } else {
                            pass.fragment = separate ? "ff_opaque" : "ff_direct";
                        }
                    }
                }
                if (separate) {
                    // 原版的主色分量可按样本寻址，这里以同样本附件保留边界信息。
                    pass.state.sample_shading = pass.state.samples != VK_SAMPLE_COUNT_1_BIT;
                    components.bind(pass);
                }
                if (uses_receiver) {
                    pass.state.depth_write = false;
                    pass.state.depth_test = true;
                    pass.state.depth_compare = VK_COMPARE_OP_EQUAL;
                    pass.state.colors.at(1).blend.colorWriteMask = 0;
                }
                if (!model.publish(0, draw, std::move(pass), draw.name, failure)) {
                    return false;
                }
            }
            if (split) {
                components.resolve(model);
            }
            return true;
        }

        /// @brief 单 HDR 消光与其余混合绘制共用距离顺序。第二个源不占可见性附件。
        bool append_blended(ModelDraws &model, bool &energy_ready, diagnostics::Failure &failure) {
            auto &draft = model.draft;
            const bool transmission = has_transmission(draft);
            for (const auto &draw : model.ordered(2)) {
                PassGraphics pass;
                if (!model.graphics(draw, pass, failure)) {
                    return false;
                }
                const auto &instance = *draft.materials[draw.material].instance;
                const auto mode = surface_mode(instance, "extinction_mode");
                if (mode) {
                    if (!energy_ready) {
                        append_energy_table(model.plan, draft.prefix, renderer(draft.frame).legacy_shading);
                        energy_ready = true;
                    }
                    surface_program(draft, *instance.program, pass);
                    bind_lighting(pass, draft, false, transmission);
                    bind_sun_depth(pass, draft.prefix, draft.frame.sun_cascades, transmission);
                    pass.colors.resize(1);
                    pass.state.colors.resize(1);
                    pass.fragment = "ff_single_source";
                    if (mode == 3u) {
                        for (auto &binding : pass.bindings) {
                            if (binding.group == 0 && binding.binding == 6) {
                                binding.resource = draft.prefix + "/scene";
                            }
                        }
                    }
                    if (mode == 2u || mode == 3u || mode == 4u) {
                        pass.fragment = "ff_dual_source";
                        auto &blend = pass.state.colors.front().blend;
                        blend.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR;
                        blend.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA;
                    }
                }
                if (!model.publish(2, draw, std::move(pass), draw.name, failure)) {
                    return false;
                }
            }
            return true;
        }

        /// @brief 将地图创作调色和 SDR 变换合并到对数寻址的显示表，避免全分辨率重复求样条。
        void append_display_lut(PassPlan &plan, const std::string &prefix, bool grade) {
            vulkan::ImageDescription desc{
                {64, 64}, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT};
            desc.type = VK_IMAGE_TYPE_3D;
            desc.depth = 64;
            const auto key = prefix + "/ff-display-lut";
            plan.resources.emplace_back(key, PassImage{desc, {}}, false, ResourceLifetime::transient);
            auto code = std::make_shared<std::string>(frame_shader_source(FrameShader::composite));
            PassCompute build{{"ff/display_lut.hlsl", code}, "ff_generate_display", {16, 16, 16}, {{0, 25, key, true}}};
            if (grade) {
                code->append("\n#define FF_MAP_GRADE 1\n");
                build.bindings.push_back({0, 1, prefix + "/sampler"});
                build.bindings.push_back({0, 3, prefix + "/map-color-grade"});
            }
            code->append("\n").append(shaders().at("display_lut.hlsl"));
            plan.passes.push_back({key, std::move(build)});
        }

        /// @brief 共享显示入口外保留 FF 深度和可见性检查。
        RenderPass display(PassPlan &plan,
            const std::string &prefix,
            const ViewConfiguration &frame,
            const SceneGeometry &scene,
            bool map_sdr) {
            auto output = display_composite(frame, prefix);
            output.name = prefix + "/ff-display";
            auto &pass = std::get<PassGraphics>(output.value);
            auto code = std::make_shared<std::string>();
            if (frame.auto_exposure) {
                code->append("#define FF_AUTO_EXPOSURE 1\n");
                if (frame.asset_meter) {
                    code->append("#define FF_ASSET_METER 1\n");
                }
            }
            if (map_sdr) {
                append_display_lut(plan, prefix, bool(frame.color_grade));
                code->append("#define FF_MAP_SDR 1\n");
                if (frame.veil) {
                    code->append("#define FF_MAP_VEIL 1\n");
                }
                std::erase_if(pass.bindings, [](const PassBinding &binding) {
                    return binding.binding == 3;
                });
                pass.bindings.push_back({0, 25, prefix + "/ff-display-lut"});
                if (frame.auto_exposure && scene.exposure_curve) {
                    const auto &curve = *scene.exposure_curve;
                    const auto &x = curve.scene_ev;
                    const auto &y = curve.target_ev;
                    const std::array values{x[0], x[1], x[2], curve.minimum_ev, y[0], y[1], y[2], curve.maximum_ev};
                    const auto bytes = std::as_bytes(std::span(values));
                    PassBuffer buffer{bytes.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT};
                    buffer.initial.assign(bytes.begin(), bytes.end());
                    const auto key = prefix + "/ff-exposure-curve";
                    plan.resources.emplace_back(key, std::move(buffer), true);
                    code->append("#define FF_EXPOSURE_CURVE 1\n");
                    if (frame.continuous_frames) {
                        code->append("#define FF_ADAPTED_GAIN 1\n");
                    } else {
                        pass.bindings.push_back({0, 26, key});
                        code->append(shaders().at("exposure_curve.hlsl"));
                    }
                }
            }
            code->append(shaders().at("sun.hlsl")).append("\n");
            code->append(frame_shader_source(FrameShader::composite));
            code->append("\n#define FF_COMPOSE ").append(pass.fragment).append("\n");
            code->append(shaders().at("display.hlsl"));
            pass.source = {"ff-display.hlsl", std::move(code)};
            pass.fragment = "ff_display";
            pass.bindings.push_back({0, 113, prefix + "/ff-sun"});
            pass.bindings.push_back({0, 114, prefix + "/ff-sun-depth"});
            return output;
        }
        /// @brief 连续视图独占已提交的测光与颜色。读上一帧，先写独立附件，再复制至历史。
        void append_display(PassPlan &plan,
            const std::string &prefix,
            const ViewConfiguration &frame,
            const SceneGeometry &scene,
            bool transparent) {
            const auto mask = prefix + "/ff-transparent-history";
            if (frame.continuous_frames && transparent) {
                // 在雾和光晕前比较透明绘制前后的亮度，避免把大气变化算成透明运动。
                const VkExtent2D size{(frame.extent.width + 3) / 4, (frame.extent.height + 3) / 4};
                vulkan::ImageDescription desc{
                    size, VK_FORMAT_R32_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT};
                plan.resources.emplace_back(mask, PassImage{desc, {}}, false, ResourceLifetime::transient);
                const auto shader = std::make_shared<std::string>("#define FF_TRANSPARENT_HISTORY 1\n");
                shader->append(shaders().at("temporal.hlsl"));
                PassCompute pass{{"ff/history-mask.hlsl", shader},
                    "ff_transparent_history",
                    {(size.width + 7) / 8, (size.height + 7) / 8, 1},
                    {{0, 8, prefix + "/scene"}, {0, 9, prefix + "/hdr"}, {0, 10, mask, true}}};
                plan.passes.push_back({mask, std::move(pass)});
            }
            for (auto &effect : scene_effect_passes(frame, prefix)) {
                plan.passes.push_back(std::move(effect));
            }
            const bool map_sdr = scene.map_scene && renderer(frame).map_sdr;
            auto tone = display(plan, prefix, frame, scene, map_sdr);
            if (!frame.continuous_frames) {
                plan.passes.push_back(std::move(tone));
                return;
            }
            const auto history = prefix + "/ff-history";
            PassBuffer buffer;
            buffer.size = sizeof(History);
            buffer.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
            plan.resources.emplace_back(history, std::move(buffer));
            auto &graphics = std::get<PassGraphics>(tone.value);
            const auto code = std::make_shared<std::string>(shaders().at("screen.hlsl"));
            if (transparent) {
                code->append("\n#define FF_TRANSPARENT_HISTORY 1\n");
            }
            const bool adapt_curve = map_sdr && frame.auto_exposure && scene.exposure_curve;
            if (adapt_curve) {
                code->append("\n#define FF_EXPOSURE_CURVE 1\n").append(shaders().at("exposure_curve.hlsl"));
            }
            if (map_sdr) {
                code->append("\n#define FF_MAP_SDR 1\n");
            }
            code->append("\n").append(shaders().at("temporal.hlsl"));
            const PassSource source{"ff/temporal.hlsl", code};
            if (frame.auto_exposure) {
                auto &bindings = graphics.bindings;
                auto input = std::ranges::find(bindings, 23u, &PassBinding::binding);
                const auto adapted = prefix + "/ff-adapted";
                vulkan::ImageDescription desc{{1, 1},
                    VK_FORMAT_R32G32_SFLOAT,
                    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
                plan.resources.emplace_back(adapted, PassImage{desc, {}}, false, ResourceLifetime::view_history);
                PassCompute adapt{
                    source, "ff_adapt", {1, 1, 1}, {{0, 0, history}, {0, 1, input->resource}, {0, 2, adapted}}};
                if (adapt_curve) {
                    adapt.bindings.push_back({0, 26, prefix + "/ff-exposure-curve"});
                }
                input->resource = adapted;
                plan.passes.push_back({prefix + "/ff-adapt", std::move(adapt)});
            }
            const auto current = prefix + "/ff-current";
            const auto next = prefix + "/ff-next";
            const auto previous = prefix + "/ff-previous";
            vulkan::ImageDescription color{frame.extent,
                VK_FORMAT_R8G8B8A8_UNORM,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT};
            plan.resources.emplace_back(current, PassImage{color, {}}, false, ResourceLifetime::transient);
            color.format = VK_FORMAT_R16G16B16A16_SFLOAT;
            color.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
            plan.resources.emplace_back(next, PassImage{color, {}}, false, ResourceLifetime::transient);
            color.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
            plan.resources.emplace_back(previous, PassImage{color, {}}, false, ResourceLifetime::view_history);
            graphics.colors.front().image = current;
            tone.purpose = PassPurpose::general;
            plan.passes.push_back(std::move(tone));
            PassGraphics resolve;
            resolve.source = source;
            resolve.vertex = "ff_screen";
            resolve.fragment = "ff_temporal";
            resolve.extent = frame.extent;
            resolve.state.colors = {{VK_FORMAT_R8G8B8A8_UNORM}, {VK_FORMAT_R16G16B16A16_SFLOAT}};
            resolve.colors = {{prefix + "/output"}, {next}};
            resolve.bindings = {{0, 0, history},
                {0, 3, prefix + "/frame"},
                {0, 4, current},
                {0, 5, previous},
                {0, 6, prefix + "/scene-depth"},
                {0, 7, prefix + "/sampler"}};
            if (transparent) {
                resolve.bindings.push_back({0, 11, mask});
            }
            resolve.draws = {{}};
            plan.passes.push_back({prefix + "/ff-temporal", std::move(resolve)});
            plan.passes.back().purpose = PassPurpose::display_composite;
            plan.passes.push_back({prefix + "/ff-store", PassImageCopy{next, previous}});
        }
    }
    bool FastfileRenderer::build_frame(std::shared_ptr<const SceneGeometry> source_geometry,
        const PreparedImageUploads &uploads,
        SceneView request,
        std::string prefix,
        SceneDraft &draft,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        std::shared_ptr<const SceneGeometryRecipe> recipe) const {

        if (!source_geometry || !source_geometry->pipeline || source_geometry->pipeline->kind() != Kind::ff ||
            prefix.empty() || !request.extent.width || !request.extent.height) {
            operation_failure = {"ff_scene_invalid", "FF requires a prepared FF scene and a nonempty view"};
            return false;
        }
        if (request.technique != Technique::forward || request.material_display != MaterialDisplay::native) {
            operation_failure = {"ff_view_unsupported", "FF supports forward rendering with native materials only"};
            return false;
        }
        if (request.sun_cascades < 1 || request.sun_cascades > 3) {
            operation_failure = {"ff_sun_cascades", "FF requires one to three sun cascades"};
            return false;
        }
        draft.source = std::move(source_geometry);
        draft.recipe = std::move(recipe);
        draft.prefix = prefix;
        draft.frame = ViewConfiguration(std::move(request));
        auto &frame = draft.frame;
        // FF 地图只走前向光栅，不要求按光追着色器的固定字节偏移读取静态顶点。
        draft.share_static_attributes = draft.source->map_scene;
        frame.values.model = draft.source->display_model;
        frame.map_spot_lights = draft.source->map_spot_lights;
        if (!draft.source->light_regions.empty() &&
            draft.source->light_regions.size() != frame.map_spot_lights.size()) {
            operation_failure = {"invalid_view", "Incomplete local light regions"};
            return false;
        }
        // 独立资产由灯架决定是否测光。地图保留原场景曝光与适应曲线。
        frame.asset_meter = !draft.source->owns_lighting() && frame.auto_exposure;
        select_scene_effects(frame, *draft.source);
        frame.map_light_profiles = draft.source->map_light_profiles;
        prepare_scene_irradiance(frame, *draft.source);
        frame.baked_volumes = draft.source->baked_volumes;
        frame.surface_lightmaps = draft.source->surface_lightmaps;
        if (!prepare_view_configuration(frame, draft.grid, operation_failure)) {
            return false;
        }
        auto &result = draft.result;
        auto updates = std::make_unique<FrameView>(frame, prefix, result.execution.frame_inputs, draft.source);
        auto &terrain = updates->terrain;
        auto &quads = updates->quads;
        auto &models = updates->models;
        auto &impacts = updates->impacts;
        auto &spot_clips = updates->spot_clips;
        auto &local_shadows = updates->local_shadows;
        auto &dispatches = updates->probe_dispatches;
        result.updates = std::move(updates);
        ModelDraws model(draft, cancel);
        if (!model.begin(uploads, operation_failure)) {
            return false;
        }
        models.prepare(draft);
        quads.prepare(model, uploads);
        impacts.prepare(model, uploads);
        if (std::ranges::any_of(draft.draws, [&](const auto &draw) {
            return draw.phase == receiver_overlay_phase || camera_composition(*draft.materials[draw.material].instance);
        })) {
            operation_failure = {
                "ff_surface_unsupported", "FF cannot draw camera composition or deferred receiver overlays"};
            return false;
        }
        if (const auto words = grid_capacity(draft)) {
            PassBuffer mask;
            mask.size = words * sizeof(std::uint32_t);
            mask.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
            model.plan.resources.push_back({prefix + "/ff-light-grid", std::move(mask)});
        }
        auto &planner = *model.planner;
        auto &passes = model.plan.passes;
        if (!planner.append_inputs(operation_failure)) {
            return false;
        }
        if (draft.source->terrain) {
            std::string code(
                "#define QCODEX_MAP_VERTEX_SKY_IRRADIANCE 1\n#define FF_VERTEX_SKY 1\n#define FF_IRRADIANCE 1\n");
            if (grid_capacity(draft)) {
                code.append("#define FF_LIGHT_GRID 1\n");
            }
            const auto transmission = has_transmission(draft);
            if (transmission) {
                code.append("#define FF_TRANSMISSION 1\n");
            }
            code.append(scene_shader_source())
                .append("\n")
                .append(material::surface_input_source())
                .append("\n")
                .append(material::surface_response_source())
                .append("\n")
                .append(shaders().at("sun.hlsl"));
            if (frame.samples != VK_SAMPLE_COUNT_1_BIT) {
                code.append("\n#define FF_MULTISAMPLE 1\n");
            }
            if (frame.screen_occlusion) {
                code.append("\n#define FF_OCCLUSION 1\n");
            }
            if (legacy_shading) {
                code.append("\n#define FF24 1\n");
            }
            append_lighting(code, frame, transmission);
            code.append("\n").append(shaders().at("terrain.hlsl"));
            if (!terrain.prepare(model, std::move(code), operation_failure, cancel)) {
                return false;
            }
        }
        bool energy_ready = false;
        if (!append_probe_fields(model, quads, shaders().at("probe_field.hlsl"), dispatches, operation_failure) ||
            !append_sun(model, terrain, spot_clips, operation_failure) ||
            !local_shadows.prepare(model, operation_failure) ||
            !append_opaque(model, impacts, terrain, energy_ready, operation_failure)) {
            return false;
        }
        if (frame.screen_occlusion && frame.continuous_frames &&
            result.updates->observations.camera_prepass_draws.value_or(0) > 0) {
            const auto prior = prefix + "/ff-prior-hdr";
            vulkan::ImageDescription desc{frame.extent,
                VK_FORMAT_R16G16B16A16_SFLOAT,
                VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT};
            model.plan.resources.emplace_back(prior, PassImage{desc, {}}, false, ResourceLifetime::view_history);
            passes.push_back({prefix + "/ff-save-radiance", PassImageCopy{prefix + "/hdr", prior}});
        }
        passes.push_back(depth_reconstruction(frame, prefix, draft.grid, false));
        passes.push_back(depth_reconstruction(frame, prefix, draft.grid, true));
        passes.push_back(visibility_reconstruction(frame, prefix, draft.grid));
        if (!planner.append_opaque_groups(operation_failure)) {
            return false;
        }
        if (quads.has_color) {
            quads.extinction(model, shaders().at("quad.hlsl"));
        }
        append_volume(model);
        const bool transparent =
            frame.map_water_transmission || std::ranges::any_of(draft.draws, [&](const auto &draw) {
            return draw.phase == 1 ||
                (draw.phase == 2 &&
                    (frame.continuous_frames ||
                        surface_mode(*draft.materials[draw.material].instance, "extinction_mode") == 3u));
        });
        if (transparent) {
            passes.push_back({prefix + "/opaque-snapshot", PassImageCopy{prefix + "/hdr", prefix + "/scene"}, {}, 3});
        }
        for (auto &pass : water_transmission_passes(frame, prefix, draft.stencil)) {
            passes.push_back(std::move(pass));
        }
        if (!planner.append_additive_groups(operation_failure) || !model.append(1, operation_failure) ||
            !append_blended(model, energy_ready, operation_failure)) {
            return false;
        }
        if (quads.has_color) {
            if (!energy_ready && std::ranges::any_of(quads.batches, [](const auto &entry) {
                return entry.second.material.normal != UINT32_MAX && !entry.second.material.rgb_normal;
            })) {
                append_energy_table(model.plan, draft.prefix, renderer(draft.frame).legacy_shading);
            }
            quads.composite(model,
                shaders().at("quad.hlsl"),
                shaders().at("quad_light.hlsl"),
                grid_capacity(draft) ? std::string_view(shaders().at("light_grid.hlsl")) : std::string_view{});
        }
        if (quads.has_offset) {
            quads.offset(model, shaders().at("quad.hlsl"), shaders().at("displacement.hlsl"));
        }
        if (screen_reflections(draft) && result.updates->observations.camera_prepass_draws.value_or(0) > 0) {
            save_reflections(model);
        }
        append_display(model.plan, prefix, frame, *draft.source, transparent);
        if (frame.raw_outputs) {
            const std::vector<ProcessingGroup> *groups;
            if (!planner.groups(groups, operation_failure)) {
                return false;
            }
            draft.captured_groups = *groups;
        }
        model.planner.reset();
        result.execution.passes = std::move(model.plan);
        return model.complete(operation_failure);
    }
}
