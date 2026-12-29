#pragma once
#include <qcodex/asset/source.hpp>
#include <qcodex/pipeline/scene_geometry.hpp>
#include <qcodex/serialization/json.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <array>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace qcodex::preview::capture_records {
    /// @brief 捕获视图使用的隔离可见性；计数来自实际选中实例范围。
    struct Visibility {
        std::uint64_t mesh = 0;
        std::uint32_t lod = 0;
        std::vector<std::uint64_t> selected_instances_by_lod;
    };
    struct Framing {
        std::string basis;
        std::array<float, 3> center{};
        float radius = 0;
        bool center_overridden = false, radius_overridden = false;
    };
    struct View {
        std::optional<std::uint32_t> edge;
        std::string material_view;
        std::string material_display;
        bool map_sky = false;
        std::optional<std::uint32_t> map_environment_state;
        std::optional<std::uint32_t> map_sky_region, map_sky_atlas;
        std::optional<std::array<float, 2>> map_sky_mask_blend;
        std::optional<float> map_sky_distortion_reference_phase;
        bool map_color_grade = false;
        bool map_veil = false;
        std::optional<float> map_veil_weight;
        bool auto_exposure = false;
        bool map_local_exposure = false;
        bool map_local_exposure_pyramid = false;
        std::optional<float> map_local_exposure_weight, map_local_exposure_log_luminance_deadzone;
        bool map_atmospheric_fog = false;
        /// @brief 实际应用的雾状态编号，0 表示已应用地图默认设置。
        std::optional<std::uint32_t> map_atmospheric_fog_state;
        bool map_water_coverage = false;
        bool map_water_transmission = false;
        bool map_water_reflection = false;
        bool map_water_environment_brdf = false;
        bool map_water_hg_phase = false;
        bool map_water_moving_normals = false;
        bool map_water_vertex_foam = false;
        bool map_water_local_foam = false;
        bool map_water_local_foam_detail = false;
        bool map_water_thin_film = false;
        bool map_water_direct_lighting = false;
        bool map_water_static_sun_shadow = false;
        /// @brief 本帧前向水面绑定了稳定矩阴影纹理。
        bool map_water_moment_sun_shadow = false;
        /// @brief 本帧绑定的矩纹理边长，单位为纹素。未绑定时省略。
        std::optional<std::uint32_t> map_water_moment_sun_edge;
        /// @brief 本帧水面采用原级联矩混合。
        bool map_water_moment_sun_blend = false;
        /// @brief 本帧水面采用原矩阴影瓦片边界采样。
        bool map_water_moment_sun_tile_filter = false;
        /// @brief 为本次离屏图像录制的矩阴影时域更新次数。
        std::uint32_t map_water_moment_sun_history_frames = 0;
        /// @brief 本帧实际绑定的无阴影水面主光模型。
        std::optional<std::string> map_water_direct_model;
        std::optional<float> map_water_sun_radius_radians, map_water_sun_smoothness_scale;
        /// @brief 原覆盖、高度、光学纹理分别使用的每页原层排列，按宽、高、列、行记录。
        std::optional<std::array<std::array<std::uint32_t, 4>, 3>> map_water_layer_pages;
        std::optional<std::size_t> map_water_flow_tiles;
        /// @brief 反射 pass 使用原高度差分法线的已准备水块数。
        std::optional<std::size_t> map_water_height_normal_tiles;
        /// @brief 已准备近水网格顶点泡沫反射的原剖面绑定数。
        std::optional<std::size_t> map_water_vertex_foam_layers;
        std::optional<std::size_t> map_water_local_foam_layers;
        /// @brief 此帧局部泡沫对应的已准备细节光学行数，逐像素距离仍由片段决定。
        std::optional<std::size_t> map_water_local_foam_detail_layers;
        std::optional<std::size_t> map_water_thin_film_tiles;
        std::optional<std::size_t> map_water_smoothness_layers;
        std::optional<std::size_t> map_water_base_surface_layers;
        std::optional<std::size_t> map_water_wave_components;
        /// @brief 波浪顶点实际准备的独立水深水块数。
        std::optional<std::size_t> map_water_wave_depth_tiles;
        /// @brief 波浪顶点实际准备的独立原图布局分组数。
        std::optional<std::size_t> map_water_wave_depth_atlases;
        /// @brief 此帧波浪顶点使用的有岸线区间的水块数及上传的原始线段总数。
        std::optional<std::size_t> map_water_wave_shore_tiles, map_water_wave_shore_segments;
        std::optional<float> map_water_wave_time;
        bool map_cloud_shape = false;
        bool map_cloud_profile = false;
        bool map_cloud_density = false;
        /// @brief 原 World 探针参与当前云入射光参考。
        bool map_cloud_world_probe = false;
        bool map_cloud_ambient_occlusion = false;
        /// @brief 当前光照环境选中的原方向光参与云直射散射。
        bool map_cloud_directional_scattering = false;
        /// @brief 此帧云直射使用的相机空间增益或云体准备值，独立报告原方向光是否发光。
        std::optional<float> map_cloud_directional_gain;
        std::optional<std::uint32_t> map_cloud_density_mode;
        std::optional<float> map_surface_wetness;
        /// @brief 本次前向计划绑定的原槽 25 静态默认强度。逐像素覆盖还取决于原受体和采样。
        std::optional<float> map_classified_weather_default_amount;
        /// @brief 当前作者行的非零原高度强度，供核验原程序仍须消费的输入。
        std::optional<float> map_classified_weather_source_height_amount;
        std::optional<std::uint32_t> map_classified_weather_regions;
        std::optional<std::uint32_t> map_classified_weather_secondary_regions;
        std::optional<bool> map_classified_weather_secondary_projection;
        std::optional<std::uint32_t> map_classified_weather_sparse_tiles;
        std::optional<bool> map_classified_weather_sparse;
        /// @brief 已准备深度级联时，记录本帧是否允许已支持材质执行槽 25 像素比较。
        std::optional<bool> map_classified_weather_pixel_occlusion;
        /// @brief 原相机选择的投影行和实际是否绑定该行的深度图。
        std::optional<std::uint32_t> map_projected_weather_region;
        bool map_projected_weather_depth = false;
        /// @brief 已计算的动态天气深度相机投影，使用来源 Z/XY；它只报告投影参数。
        std::optional<pipeline::SceneGeometry::WeatherDepthView> map_dynamic_weather_depth_view;
        /// @brief 实际帧上传的已核验降雨权重。没有正降雨输入时为空。
        std::optional<float> map_surface_rain_strength;
        /// @brief 所选原区域发布值，供核对空间页绑定前的降雨和积累。
        std::vector<pipeline::SceneRegionalRainSample> prepared_map_regional_rain;
        std::optional<bool> map_regional_rain_pixel_occlusion;
        /// @brief 当前帧准备的正积水区域数。材质覆盖与相机命中由实际像素决定。
        std::size_t map_regional_puddle_regions = 0;
        std::optional<std::uint32_t> map_spatial_puddle_regions;
        std::optional<std::uint32_t> map_nearest_puddle_projected_regions;
        std::optional<std::uint32_t> map_nearest_wetness_regions, map_nearest_wetness_projected_regions;
        std::optional<std::uint32_t> map_nearest_rain_projected_regions;
        /// @brief 当前帧发布的原始基底积水量。
        std::optional<float> map_base_puddles;
        bool map_global_wind = false;
        std::optional<std::uint32_t> map_weather_row;
        std::optional<double> map_weather_time;
        std::optional<float> map_weather_phase;
        /// @brief 启用时可供采用该接口的实际程序读取的静态地图灯数量。
        std::uint32_t map_spot_lights_prepared = 0;
        /// @brief 前向有面积的聚光灯数量，保留对应视图静态灯开关状态。
        std::uint32_t map_area_spot_lights_prepared = 0;
        std::uint32_t map_rectangular_lights_prepared = 0;
        /// @brief 普通前向材质可用的区内采样表行数，包含保留原始索引的空行。
        std::uint32_t map_baked_sample_rows_prepared = 0;
        std::uint32_t map_baked_volume_partitions_prepared = 0;
        std::uint32_t map_static_decal_volumes_prepared = 0;
        std::uint32_t map_static_decal_projected_normals_prepared = 0;
        /// @brief 前向材质计划可使用表面光照图的已准备画面接收网格数。
        std::uint32_t map_lightmap_atlases_prepared = 0;
        /// @brief 当前原 World 光照状态应用的图集照度倍率。
        std::optional<float> map_surface_lightmap_scale;
        std::uint32_t map_reflection_probes_prepared = 0, map_reflection_probes_selected = 0;
        /// @brief 当前视图实际选中并上传的带原照度约束的探针行数。
        std::uint32_t map_reflection_irradiance_limited_selected = 0;
        bool map_sky_irradiance = false;
        bool map_sky_irradiance_blocks = false;
        std::optional<std::uint32_t> map_sky_irradiance_variant;
        /// @brief 天空间接光帧实际绑定的原基底插值 B 状态、权重和八个重建偏置。
        std::optional<std::uint32_t> map_sky_irradiance_basis_state_b;
        std::optional<float> map_sky_irradiance_basis_weight;
        std::optional<std::array<std::array<float, 4>, 2>> map_sky_irradiance_basis_bias;
        /// @brief 同一帧沿原边界分支重算或插值的八个系数。
        std::optional<std::array<std::array<float, 4>, 2>> map_sky_irradiance_boundary;
        /// @brief 报告中的原边界系数是否由本帧探针重投影生成。
        bool map_sky_irradiance_boundary_reprojected = false;
        /// @brief 当前天空间接光资源的静态烘焙体距离半径，单位为来源单位。
        std::optional<std::uint32_t> map_sky_baked_volume_blend_radius;
        /// @brief 天空间接光启用时，本帧绑定的原高处回退纹理状态行，使用零基索引。
        std::optional<std::uint32_t> map_sky_irradiance_fallback_texture_row;
        /// @brief 由前向帧的来源相机实际选择并上传的原回退球谐视区索引。
        std::optional<std::uint32_t> map_sky_irradiance_fallback_region;
        /// @brief 此帧为已选视区上传原回退球谐插值时实际使用的 B 状态编号和权重。
        std::optional<std::uint32_t> map_sky_irradiance_fallback_state_b;
        std::optional<float> map_sky_irradiance_fallback_weight;
        std::uint32_t map_lightmap_receivers_prepared = 0;
        std::uint32_t display_flags = 0;
        float exposure = 0;
        std::array<float, 3> eye{};
        float near_clip_meters = .01f, near_clip_display = 0, far_clip_display = 0;
        float vertical_fov_degrees = 45.f;
        bool reversed_z = true;
        Framing framing;
        std::optional<std::vector<Visibility>> isolated_visibility;
        std::array<float, 16> model_matrix{};
        std::uint32_t width = 0, height = 0, msaa_samples = 0;
    };
    struct Light {
        std::array<float, 4> source{}, axis_u{}, axis_v{}, radiance{};
    };
    struct Lighting {
        std::uint32_t count = 0;
        bool explicit_lights = false, map_directional_reference = false;
        /// @brief 最终灯列表中的零基方向光索引，不代表已产生投影像素。
        std::optional<std::uint32_t> sun_light;
        /// @brief 已使用原主光时，记录提交辐亮度是否包含非零颜色通道。
        std::optional<bool> map_directional_emits;
        std::optional<std::uint32_t> map_directional_region;
        std::optional<std::uint16_t> map_directional_selector;
        std::vector<Light> lights;
    };
    struct EnvironmentMip {
        std::uint32_t width = 0, height = 0;
        std::size_t bytes = 0;
    };
    struct Environment {
        std::string kind;
        std::optional<std::string> path;
        std::uint64_t source_bytes = 0;
        std::string source_sha256;
        std::uint32_t width = 0, height = 0;
        std::vector<EnvironmentMip> specular_mips;
        float rotation_radians = 0, strength = 0;
        bool show_background = false;
    };
    struct Device {
        std::string name;
        std::uint32_t vendor = 0, device = 0;
        std::array<std::uint16_t, 16> uuid{};
        std::uint32_t api_version = 0;
        bool ray_query = false, acceleration_structure = false;
    };
    struct Lane {
        std::uint64_t submitted = 0, completed = 0, succeeded = 0, failed = 0, cancelled = 0, queue_full = 0,
                      stopping_rejections = 0, queue_wait_ns = 0, execute_ns = 0;
        std::size_t queued = 0, running = 0;
    };
    /// @brief 编译所有者的 CPU 累计统计；Preparation 将先前快照合写至 compilation.before。
    struct Compilation {
        std::optional<std::size_t> maximum;
        std::size_t active = 0, peak_active = 0;
        std::uint64_t admitted = 0, memory_hits = 0, cold_attempts = 0, coalesced_waits = 0;
        std::size_t tracked_keys = 0;
        std::uint64_t retired_keys = 0, cold_completed = 0, cold_failed = 0, cold_cancelled = 0, admission_wait_ns = 0,
                      coalesced_wait_ns = 0, cold_compile_ns = 0;
        std::uint64_t retained_bytes = 0;
        std::uint64_t disk_hits = 0, disk_misses = 0, disk_invalid = 0, disk_writes = 0, disk_write_failures = 0,
                      disk_read_ns = 0, disk_write_ns = 0;
        std::string scope =
            "process CPU artifact cache owner attempts;waits may overlap;tracked keys include in-flight and retained results;retained bytes estimate cache references only;not GPU pipeline or driver statistics";
    };
    struct Preparation {
        std::string lane = "backend";
        std::size_t cpu_worker_limit = 0, cpu_workers_created = 0, backend_worker_limit = 0, io_workers_created = 0,
                    io_pool_capacity = 0;
        Compilation compilation;
        Compilation before;
    };
    struct Cache {
        std::uint64_t hits = 0, misses = 0, builds = 0, failed = 0, cancelled = 0, coalesced_waits = 0, build_ns = 0,
                      wait_ns = 0, retired = 0;
        std::size_t entries = 0, pending = 0;
    };
    struct DeviceCache {
        Cache shaders, programs, graphics, compute;
        std::string scope =
            "one actual Vulkan device;cache API lookups include pending/error hits;renderer-local/prior/slot shortcuts are not cache lookups;program build time includes module work";
        bool driver_cache_observed = false;
    };
    struct CacheChange {
        DeviceCache before, after;
    };
    struct Jobs {
        std::map<std::string, Lane, std::less<>> before, after;
        std::string scope =
            "process-shared executor cumulative completed-job counters around preparation/performance;other clients and jobs begun before the snapshot may contribute";
        std::string timing_scope =
            "enqueue to dispatch or queued cancellation;dispatch checks and Work execution exclude Completion callbacks;completed statistics settle before task notification";
    };
    /** @brief 捕获时独立呈现请求/实际降噪器与实际处理代次，不参与材质支持等级。 */
    struct Denoising {
        std::string requested, actual, state;
        std::uint32_t samples = 0;
        std::uint64_t enqueue_ns = 0;
        std::optional<std::uint64_t> filter_ns;
        std::optional<std::uint64_t> sampling_ns, interop_ns, display_ns;
    };
    struct Commands {
        std::uint64_t draw_calls = 0, submitted_triangles = 0, compute_dispatches = 0, path_samples = 0;
        /// @brief 通过 observation_id 与来源缓冲的计划绘制关联，未录制的项不出现。
        std::vector<render::PassStatistics::RecordedDraw> source_draws;
        std::string scope =
            "Native render graph commands after visibility selection, including depth and fullscreen passes; not visible fragment or source mesh counts";
    };
    struct RenderedFrame {
        std::string layout = "rgba8", color_space = "display_srgb", conversion = "display_ready";
        std::uint64_t row_bytes = 0;
        std::int64_t frame_number = 0;
        double time_seconds = 0;
    };
    struct Message {
        bool error = false;
        std::string id, message;
    };
    struct Validation {
        bool enabled = false;
        std::vector<Message> messages;
    };
    struct Capture {
        std::string path;
        std::uint64_t bytes = 0;
        std::uint32_t width = 0, height = 0;
    };
    struct Inspection {
        glz::raw_json conversion;
        bool conversion_ready = false;
        std::vector<std::string> categories;
    };
    /// @brief 诊断占位槽的实际执行状态与原生来源 / 程序。
    struct DiagnosticMaterial {
        std::uint32_t mesh = 0, slot = 0;
        std::string material, algorithm, program, variant, execution_algorithm, native_support;
        std::string code, message, source_id, asset_id, source_revision;
        std::uint64_t source_generation = 0;
        bool diagnostic_draw_omitted = false;
    };
    /// @brief 动态对象照明的区域、采样及实际接口绘制统计。
    struct ProbeLighting {
        std::uint32_t regions = 0, queries = 0, irradiance_draws = 0, sh_draws = 0;
        /// @brief 分块光照实际接入的密集探针和网格切片，活动序号从零起，空值表示未选用网格。
        bool dense_volume = false;
        std::uint32_t grid_slices = 0;
        std::optional<std::uint32_t> active_grid_slice;
        /// @brief 当前帧参与选槽的反射盒数量、驻留槽数和本帧新填入的场景盒编号（从一起）。
        std::uint32_t reflection_candidates = 0, resident_reflections = 0;
        std::optional<std::uint32_t> updated_reflection;
    };
    /// @brief 逐帧影响盒命中及紧凑灯表中的源编号。
    struct LocalLightSelection {
        std::vector<std::uint32_t> shadow_ids;
        std::uint32_t shadow_instances = 0;
        std::uint32_t boxes = 0;
        std::vector<std::uint32_t> ids;
    };
    /// @brief 捕获采用的原生动画来源、骨骼匹配数及两帧请求时间。
    struct AnimationSample {
        std::string asset_id, reader_revision, mode;
        /// @brief 分别对来源修订字符串和两次求值的关节矩阵原始字节计算摘要。
        std::string source_revision_sha256, previous_joints_sha256, joints_sha256;
        double time_seconds, previous_time_seconds, frames_per_second;
        std::size_t identifier_hits, misses, changed_joints = 0;
    };
    struct Report {
        std::optional<AnimationSample> animation;
        LocalLightSelection local_light_selection;
        ProbeLighting probe_lighting;
        std::string schema = "qcodex.preview-capture-result/1", display_name;
        std::string actual_pipeline, actual_renderer, lighting_source, recorded_display, model_format,
            installation_candidate;
        std::optional<std::uint32_t> effective_changelist;
        std::optional<std::size_t> source_variant;
        /// @brief 本视图已规划的相机深度绘制数及分量合成状态。未使用独立表面计划时缺省。
        std::optional<std::uint32_t> camera_prepass_draws;
        std::map<std::string, std::uint32_t> particles;
        /// @brief 活动目录提供的候选、子系统与原生图像槽。归档回放只有运行计数。
        std::shared_ptr<const asset::ParticlePreview> particle_preview;
        /// @brief 按当前外观表序号回查原生键。图像声明集合可能稀疏，不能用引用列表顺序代替。
        std::optional<std::map<std::uint32_t, std::string>> particle_image_keys;
        /// @brief 当前帧所有灯空间投影实际录入的透射绘制数。
        std::optional<std::uint32_t> transmission_draws;
        std::optional<bool> surface_components;
        /// @brief 当前相机及各投影提交的地形块数。没有地形来源时缺省。
        std::optional<std::uint32_t> terrain_patches;
        std::vector<std::uint32_t> terrain_shadow_patches;
        /// @brief 有效高度页表单边格数和去重后的物理层数。
        std::optional<std::uint32_t> terrain_page_side, terrain_page_layers;
        View view;
        glz::raw_json conversion, material_inputs, capture_settings;
        /// @brief 实际 mesh 源 buffer 的宿主上传字节与准备图 descriptor 边；不替代 GPU 完成与可见性。
        std::optional<glz::raw_json> source_buffer_inputs;
        bool gpu_completed = false;
        std::nullptr_t presented = nullptr;
        bool offscreen = true;
        Lighting lighting;
        std::optional<Environment> environment;
        bool conversion_ready = false;
        std::vector<std::string> categories;
        bool device_reused = false;
        Device device;
        std::string technique;
        std::vector<DiagnosticMaterial> diagnostic_materials;
        std::uint64_t upload_submissions = 0;
        std::optional<glz::raw_json> performance;
        Preparation preparation;
        CacheChange device_programs;
        Jobs jobs;
        Commands recorded_commands;
        std::vector<std::uint64_t> visible_by_lod, material_images_by_mip;
        /// @brief 加载前的放置需求，各计原始档号，阴影和相机可以重合。
        std::vector<std::uint64_t> camera_lods, shadow_lods;
        std::uint64_t unbounded_instances = 0, rejected_instances = 0;
        std::uint32_t requested_images = 0, upgraded_images = 0, unmet_images = 0;
        Denoising denoising;
        RenderedFrame rendered_frame;
        Validation validation;
        std::string status;
        std::optional<Capture> capture;
        std::optional<glz::raw_json> raw_outputs;
        std::map<std::string, std::optional<std::uint64_t>, std::less<>> timings;
    };
    struct WriteOptions : serialization::JsonWriteOptions {
        std::uint8_t indentation_width = 2;
        constexpr WriteOptions() {
            prettify = true;
        }
    };
    struct OmitAbsent {
        template<class T>
        static constexpr bool skip_if(const T &value, std::string_view key, const glz::meta_context &) {
            if constexpr (requires { value.has_value(); }) {
                return key != "source_variant" && !value;
            }
            return false;
        }
    };
    /// @brief 完整验证报告后才发布输出；写入失败不会发布残缺 JSON。
    template<class T> bool write(const T &value, std::string &output, diagnostics::Failure &failure) {
        std::string text;
        if (const auto error = glz::write<WriteOptions{}>(value, text); error) {
            failure = {"invalid_capture_report", glz::format_error(error, text)};
            return false;
        }
        if (const auto error = glz::validate_json(text); error) {
            failure = {"invalid_capture_report", glz::format_error(error, text)};
            return false;
        }
        output = std::move(text);
        return true;
    }
}
template<> struct glz::meta<qcodex::preview::capture_records::View> : qcodex::preview::capture_records::OmitAbsent {};
template<> struct glz::meta<qcodex::preview::capture_records::Report> : qcodex::preview::capture_records::OmitAbsent {
    using T = qcodex::preview::capture_records::Report;
    static constexpr auto value = glz::object("schema",
        &T::schema,
        "display_name",
        &T::display_name,
        "animation",
        &T::animation,
        "actual_pipeline",
        &T::actual_pipeline,
        "actual_renderer",
        &T::actual_renderer,
        "lighting_source",
        &T::lighting_source,
        "recorded_display",
        &T::recorded_display,
        "local_light_selection",
        &T::local_light_selection,
        "probe_lighting",
        &T::probe_lighting,
        "camera_prepass_draws",
        &T::camera_prepass_draws,
        "particles",
        &T::particles,
        "particle_preview",
        &T::particle_preview,
        "particle_image_keys",
        &T::particle_image_keys,
        "transmission_draws",
        &T::transmission_draws,
        "surface_components",
        &T::surface_components,
        "terrain_patches",
        &T::terrain_patches,
        "terrain_shadow_patches",
        &T::terrain_shadow_patches,
        "terrain_page_side",
        &T::terrain_page_side,
        "terrain_page_layers",
        &T::terrain_page_layers,
        "model_format",
        &T::model_format,
        "installation_candidate",
        &T::installation_candidate,
        "effective_changelist",
        &T::effective_changelist,
        "source_variant",
        &T::source_variant,
        "view",
        &T::view,
        "conversion",
        &T::conversion,
        "material_inputs",
        &T::material_inputs,
        "capture_settings",
        &T::capture_settings,
        "source_buffer_inputs",
        &T::source_buffer_inputs,
        "gpu_completed",
        &T::gpu_completed,
        "presented",
        &T::presented,
        "offscreen",
        &T::offscreen,
        "lighting",
        &T::lighting,
        "environment",
        &T::environment,
        "conversion_ready",
        &T::conversion_ready,
        "categories",
        &T::categories,
        "device_reused",
        &T::device_reused,
        "device",
        &T::device,
        "technique",
        &T::technique,
        "diagnostic_materials",
        &T::diagnostic_materials,
        "upload_submissions",
        &T::upload_submissions,
        "performance",
        &T::performance,
        "preparation",
        &T::preparation,
        "device_programs",
        &T::device_programs,
        "jobs",
        &T::jobs,
        "visible_by_lod",
        &T::visible_by_lod,
        "material_images_by_mip",
        &T::material_images_by_mip,
        "camera_lods",
        &T::camera_lods,
        "shadow_lods",
        &T::shadow_lods,
        "unbounded_instances",
        &T::unbounded_instances,
        "rejected_instances",
        &T::rejected_instances,
        "requested_images",
        &T::requested_images,
        "upgraded_images",
        &T::upgraded_images,
        "unmet_images",
        &T::unmet_images,
        "recorded_commands",
        &T::recorded_commands,
        "denoising",
        &T::denoising,
        "rendered_frame",
        &T::rendered_frame,
        "validation",
        &T::validation,
        "status",
        &T::status,
        "capture",
        &T::capture,
        "raw_outputs",
        &T::raw_outputs,
        "timings",
        &T::timings);
};
template<> struct glz::meta<qcodex::preview::capture_records::Preparation> {
    using T = qcodex::preview::capture_records::Preparation;
    static constexpr auto write_compilation = [](const T &value) {
        return glz::merge{value.compilation, glz::obj{"before", value.before}};
    };
    static constexpr auto value = glz::object("lane",
        &T::lane,
        "cpu_worker_limit",
        &T::cpu_worker_limit,
        "cpu_workers_created",
        &T::cpu_workers_created,
        "backend_worker_limit",
        &T::backend_worker_limit,
        "io_workers_created",
        &T::io_workers_created,
        "io_pool_capacity",
        &T::io_pool_capacity,
        "compilation",
        glz::custom<&T::compilation, write_compilation>);
};
template<> struct glz::meta<qcodex::preview::capture_records::Lighting> {
    using T = qcodex::preview::capture_records::Lighting;
    static constexpr auto value = glz::object("count",
        &T::count,
        "explicit",
        &T::explicit_lights,
        "sun_light",
        &T::sun_light,
        "map_directional_reference",
        &T::map_directional_reference,
        "map_directional_emits",
        &T::map_directional_emits,
        "map_directional_region",
        &T::map_directional_region,
        "map_directional_selector",
        &T::map_directional_selector,
        "lights",
        &T::lights);
};
