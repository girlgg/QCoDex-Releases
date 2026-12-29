#pragma once
#include <qcodex/pipeline/scene_plan.hpp>
#include <qcodex/render/view_plan.hpp>
namespace qcodex::render {
    /** @brief 取得默认及区域天空在同一视图中的稳定独立资源前缀。 */
    std::string sky_atlas_prefix(const std::string &view_prefix, std::uint32_t atlas);
    /** @brief 布置水面反射追踪所用的压紧视深缓冲区。超出着色器索引范围时返回空。 */
    WaterReflectionDepth water_reflection_depth_layout(VkExtent2D extent);
    /** @brief 绑定当前视图的静态投影贴花输入。 */
    void bind_map_decals(std::vector<PassBinding> &, const std::string &frame_prefix);
    /** @brief 复制已准备的贴花资源引用，或为无贴花的视图绑定空表。 */
    void append_map_decal_resources(PassPlan &, const StaticDecalInputs *, const std::string &frame_prefix);
    /// @brief 绑定本视图的烘焙照明；frame_prefix 指向创建纹理与记录的计划作用域。
    void bind_map_baked_lighting(std::vector<PassBinding> &, const std::string &frame_prefix);
    /// @brief 同一采样绑定的记录、低频和高频资源名，供视图内生产者写入。
    std::array<std::string, 3> volume_resources(const std::string &prefix, std::uint32_t volume);
    /// @brief 将一次模型绘制的分区烘焙体绑定到本视图，volume 为已准备索引加一。
    void bind_map_baked_volume(std::vector<PassBinding> &, const std::string &frame_prefix, std::uint32_t volume);
    /// @brief 将本次表面绘制的三个已准备图像绑定到已有光照图槽。
    void bind_map_surface_lightmap(std::vector<PassBinding> &, const std::string &frame_prefix, std::uint32_t atlas);
    /** @brief 绑定当前风页及风纹，缺省复用视图现有空图与采样器。 */
    void bind_map_wind(std::vector<PassBinding> &, const GlobalWindResources *, const std::string &prefix);
    /// @brief 将当前分类层及可用的视图天气深度绑定到前向材质的帧资源槽。
    void bind_map_classified_weather(
        std::vector<PassBinding> &, const MapClassifiedWeather *, bool has_weather_depth, const std::string &prefix);

    /// @brief 只在工作台构建阶段持有选定的天气、光照、贴花和水面资源。
    struct ViewConfiguration : pipeline::SceneView {
        /// @brief 独立资产启用自动曝光时按前景视深测光，背景与照明贴图不影响范围。
        bool asset_meter = false;
        ViewConfiguration() = default;
        explicit ViewConfiguration(pipeline::SceneView request) : pipeline::SceneView(std::move(request)) {}
        std::shared_ptr<const SkyAtlas> sky_atlas;
        std::vector<std::shared_ptr<const SkyAtlas>> sky_alternatives;
        std::shared_ptr<const WaterCoverage> water_coverage;
        /** @brief 当前水透射和散射 pass 是否绑定已准备的原方向光相函数。 */
        bool water_hg_phase_reference() const {
            return map_water_hg_phase && map_water_transmission && water_coverage && water_coverage->transmission &&
                water_coverage->transmission->hg_phase.has_value();
        }
        /** @brief 当前水面反射参考是否具备并采样原线性 GGX 查表。 */
        bool water_reflection_brdf_reference() const {
            return water_surface_reference() && water_coverage->transmission->environment_brdf.has_value();
        }
        /** @brief 是否具备前向水面几何所需的原波数据。 */
        bool water_wave_reference() const {
            return map_water_waves && map_water_transmission && water_coverage && water_coverage->transmission &&
                !water_coverage->transmission->waves.empty();
        }
        /** @brief 普通波形路径是否可用原顶点泡沫调整水面反射响应。 */
        bool water_vertex_foam_reference() const {
            return map_water_vertex_foam && water_wave_reference() && water_surface_reference() &&
                water_coverage->transmission->vertex_foam;
        }
        /** @brief 当前水面的局部泡沫片段输入已准备并启用。 */
        bool water_local_foam_reference() const {
            return map_water_local_foam && water_surface_reference() &&
                water_coverage->transmission->local_foam.has_value();
        }
        /** @brief 前向局部泡沫 pass 是否绑定原细节图。 */
        bool water_local_foam_detail_reference() const {
            return map_water_local_foam_detail && water_local_foam_reference() &&
                !water_coverage->transmission->local_foam->details.empty();
        }
        /** @brief 当前反射 pass 是否启用原薄膜输入。 */
        bool water_thin_film_reference() const {
            return map_water_thin_film && water_surface_reference() &&
                water_coverage->transmission->thin_film.has_value();
        }
        /// @brief 正常前向绘制按具备常量原始响应的水面使用屏幕反射参考。
        bool water_reflection_reference() const {
            return map_water_reflection && map_water_transmission && water_coverage && water_coverage->transmission &&
                water_coverage->transmission->constant_surface_response;
        }
        /// @brief 前向水面可用原八面体探针和水面自身的能量表。
        bool water_probe_reflection_reference() const {
            return map_reflection_lighting && !map_reflection_lighting->surface_ggx && map_water_transmission &&
                water_coverage && water_coverage->transmission &&
                water_coverage->transmission->constant_surface_response &&
                water_coverage->transmission->environment_brdf;
        }
        /// @brief 当前水面可从原 World 接光计算探针辐射上限。
        bool water_probe_irradiance_limit_reference() const {
            return water_probe_reflection_reference() && map_sky_irradiance &&
                map_sky_irradiance->parameters.direct_world != 0;
        }
        /** @brief 视图具备执行原太阳直射公式的水面与查表。光源由录制时选择。 */
        bool water_direct_light_reference() const {
            return map_water_direct_lighting && map_water_transmission && water_coverage &&
                water_coverage->transmission && water_coverage->transmission->native_water_sunlight &&
                water_coverage->transmission->constant_surface_response &&
                water_coverage->transmission->environment_brdf;
        }
        /// @brief 已准备静态深度且当前前向水面可使用主光直射。
        bool water_static_sun_shadow_reference() const {
            return map_water_static_sun_shadow && water_direct_light_reference() &&
                water_coverage->transmission->static_sun_depth.has_value();
        }
        /// @brief 原生水面静态深度可用于生成四层矩阴影图。
        bool water_moment_sun_shadow_reference() const {
            return map_water_moment_sun_shadow && water_static_sun_shadow_reference();
        }
        /** @brief 此视图需要准备水面光学反射或原太阳直射。 */
        bool water_surface_reference() const {
            return water_reflection_reference() || water_probe_reflection_reference() || water_direct_light_reference();
        }
        /** @brief 水面反射已具备并启用普通视图原流向法线输入。 */
        bool water_moving_normal_reference() const {
            return map_water_moving_normals && water_surface_reference() &&
                water_coverage->transmission->moving_normals.has_value();
        }
        /// @brief 以 Rec.2020 PQ 作为输入及输出的地图调色体纹理。
        std::shared_ptr<const PassResource> color_grade;
        /// @brief 只在原生前向显示启用的地图 Veil。
        std::optional<VeilConfiguration> veil;
        std::optional<LocalExposureConfiguration> local_exposure;
        std::shared_ptr<const AtmosphericFog> atmospheric_fog;
        std::shared_ptr<const CloudShape> cloud_shape;
        std::shared_ptr<const GlobalWindResources> global_wind;
        std::shared_ptr<const MapWeatherDepth> map_weather_depth;
        /// @brief 区域降雨及表面分类共享的原天气采样噪声。
        std::optional<PassResource> map_weather_noise;
        std::shared_ptr<const ProjectedWeather> projected_weather;
        /// @brief 选定天气行的分类层，缺席时材质禁用此项。
        std::shared_ptr<const MapClassifiedWeather> map_classified_weather;
        /// @brief 分类层和区域积水共用的有向区域缓冲。
        std::shared_ptr<const MapClassifiedWeatherRegions> map_weather_regions;
        /// @brief 本帧将三维区域的 B 通道交给已核验的原生材质。
        bool map_spatial_puddles = false;
        /// @brief 当前天气行按原区域顺序评估的无投影雨页输入。
        std::vector<MapRegionalRainVolume> map_regional_rain;
        /// @brief 单帧所有天气行可使用的最大区域数；0 表示使用不可变空缓冲。
        std::size_t map_regional_rain_capacity = 0;
        /// @brief 在视图规划期间借用已经选择的分区烘焙体。
        std::span<const std::shared_ptr<const BakedVolumeLighting>> baked_volumes;
        /// @brief 在视图规划期间借用的分区图集，资源图保留单独的只读上传。
        std::span<const SurfaceLightmap> surface_lightmaps;
        std::shared_ptr<const StaticDecalInputs> decals;
        /// @brief 在视图规划期间借用几何文档拥有的静态灯光记录。
        std::span<const MapSpotLight> map_spot_lights;
        std::shared_ptr<const PassResource> map_light_profiles;
        std::shared_ptr<const MapAreaLighting> map_area_lighting;
        std::shared_ptr<const MapReflectionLighting> map_reflection_lighting;
        std::shared_ptr<const MapSkyIrradiance> map_sky_irradiance;
    };
    /** @brief 绑定前向地图投影；未启用时绑定已初始化的黑图、sampler 和零投影。 */
    void bind_projected_weather(std::vector<PassBinding> &, const ProjectedWeather *, const std::string &prefix);
    /// @brief 在共享前向材质组绑定探针帧缓冲及只读采样资源。
    void bind_map_reflection(std::vector<PassBinding> &bindings, const std::string &prefix);
    /// @brief 在共享前向材质组绑定原天空间接光的静态帧资源。
    void bind_map_sky_irradiance(std::vector<PassBinding> &, const std::string &prefix);
    /// @brief 返回供帧录制更新的天空间接光参数 buffer 标识。
    std::string map_sky_irradiance_parameters_resource(const std::string &prefix);
    /// @brief 返回当前前向视图的区域降雨缓冲标识。
    std::string map_regional_rain_resource(const std::string &prefix);
    /** @brief 声明全局帧目标、环境和帧数据；材质只提供实际 stencil 及样本网格需求。 */
    bool append_frame_resources(PassPlan &,
        const ViewConfiguration &,
        const std::string &prefix,
        std::array<std::uint32_t, 2> sample_grid,
        bool stencil,
        diagnostics::Failure &);
    /** @brief 为路径背景后的相机合成创建真实四采样附件及独立帧 UBO，灯光和来源图像仍借用本视图。 */
    bool append_camera_composition_resources(PassPlan &,
        const ViewConfiguration &,
        const std::string &prefix,
        std::array<std::uint32_t, 2> sample_grid,
        bool stencil,
        diagnostics::Failure &);
    RenderPass depth_reconstruction(const ViewConfiguration &,
        const std::string &prefix,
        std::array<std::uint32_t, 2> sample_grid,
        bool per_sample);
    RenderPass visibility_reconstruction(
        const ViewConfiguration &, const std::string &prefix, std::array<std::uint32_t, 2> sample_grid);
    /** @brief 在最终显示之前用当前视图的线性 HDR 构造地图 Veil，资源随视图分配。 */
    /// @brief 选择本视图有真实来源的地图环境和显示资源。
    void select_scene_effects(ViewConfiguration &frame, const pipeline::SceneGeometry &geometry);
    /// @brief 用当前水体覆盖和深度布局生成水面绘制。
    RenderPass water_pass(const ViewConfiguration &frame, const std::string &prefix, bool stencil);
    /// @brief 先生成反射深度层级，再以不透明快照执行水面透射。
    std::vector<RenderPass> water_transmission_passes(
        const ViewConfiguration &frame, const std::string &prefix, bool stencil);
    /// @brief 按合成依赖生成雾、云、光晕及局部曝光。
    std::vector<RenderPass> scene_effect_passes(const ViewConfiguration &frame, const std::string &prefix);

    std::vector<RenderPass> veil_filter_passes(const ViewConfiguration &, const std::string &prefix);
    /** @brief 统计场景亮度并在显示合成前写入局部曝光修正的 HDR。 */
    std::vector<RenderPass> local_exposure_passes(const ViewConfiguration &, const std::string &prefix);
    RenderPass display_composite(const ViewConfiguration &, const std::string &prefix);
    /** @brief 读取真实颜色和深度，在线性 HDR 中对可见表面执行静态雾散射。 */
    RenderPass atmospheric_fog_pass(const ViewConfiguration &, const std::string &prefix);
    /** @brief 用场景深度裁剪前向云密度积分或静态云形检查。 */
    RenderPass cloud_shape_pass(const ViewConfiguration &, const std::string &prefix);
    /** @brief 核验整帧技术限制并准备采样网格及灯光 / 环境帧值；模型变换由场景装配者提供。 */
    bool prepare_view_configuration(ViewConfiguration &, std::array<std::uint32_t, 2> &, diagnostics::Failure &);
    /// @brief 按原区域序号生成额外天空绘制，保留主背景已清除的深度和身份。
    std::vector<RenderPass> alternative_skies(const ViewConfiguration &, const std::string &prefix, PassGraphics);
    /// @brief 构造模型背景及颜色、深度、可见性清除附件。
    PassGraphics model_background(
        const ViewConfiguration &, const std::string &prefix, bool stencil, const std::vector<PassBinding> &bindings);
    /** @brief 核验不透明完成边界，保留 shader 或显式捕获实际消费的深度重建。 */
    bool complete_opaque_depth_requirements(
        PassPlan &, const std::string &prefix, diagnostics::Failure &, std::stop_token, bool capture_sample_depth);
} // namespace qcodex::render
