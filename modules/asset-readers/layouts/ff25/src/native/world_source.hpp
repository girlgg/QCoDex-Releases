#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/localization/message.hpp>
#include "fastfile/zone/zone.hpp"
#include "streams.hpp"
#include "world_evidence.hpp"
namespace qcodex::asset {
    struct SceneFallbackProbes;
    struct DataDiagnostic;
    struct SceneCloudGainField;
    struct SceneSkySvdVariant;
    struct SceneWeatherVolume;
    struct SceneWeatherVolumeBounds;
    struct SceneWeatherDepthNode;
    struct ImageData;
    struct SceneVirtualTextureSource;
    struct SceneTerrainDecalRegion;
    struct SceneTerrainPatchTopology;
    struct SceneTerrainTextureBindings;
    struct SceneGeometry;
    struct AppearanceData;
}
namespace qcodex::asset_readers::ff25::native {
    namespace fastfile {
        class PackageGraph;
    }
    struct FeatureField;
    struct FeatureRecord;
    /// @brief 依据地形自身的来源构建和根长度选择表布局，返回值借用包图。
    const FeatureRecord *terrain_layout(
        const fastfile::PackageGraph &graph, fastfile::zone::View header, diagnostics::Failure &failure);
    /// @brief 校验独立裁切图并借用页目录，目录单边必须与高度叶层一致。
    bool terrain_cutout_directory(const fastfile::PackageGraph &graph,
        fastfile::zone::View header,
        unsigned columns,
        fastfile::ByteSpan &directory,
        diagnostics::Failure &failure);
    /// @brief 冻结经校验的地形覆盖，仅在完整读取后发布。
    bool freeze_world_terrain(const fastfile::PackageGraph &graph,
        fastfile::zone::View header,
        const FeatureRecord &root,
        const fastfile::PackageGraph *cutout_graph,
        fastfile::zone::View cutout_header,
        asset::SceneTerrainTextureBindings &terrain,
        diagnostics::Failure &failure,
        std::stop_token stop);

    /** @brief ComMap 的两份原始灯表及共用的原 ID，字节视图借用来源图。 */
    struct ComMapLightTables {
        fastfile::ByteSpan primary, secondary, ids;
        const FeatureRecord *body_layout = nullptr;
        const FeatureRecord *row_layout = nullptr;
        const FeatureRecord *authored_layout = nullptr;
        const FeatureRecord *id_layout = nullptr;
        bool current_mp = false;

        /// @brief 读取经过范围核对的原灯 ID。
        [[nodiscard]] std::uint16_t id(std::size_t index) const;
    };
    /** @brief 核对 ComMap 表范围，并从两份原始零号记录确定同尺寸灯行的布局。 */
    bool read_com_map_light_tables(const fastfile::PackageGraph &,
        fastfile::zone::View header,
        ComMapLightTables &output,
        diagnostics::Failure &failure);
    /// @brief 从已核验的碰撞图根读取普通环境行数，宽度与原生数组计数声明保持一致。
    std::uint16_t collision_environment_count(const FeatureRecord &layout, fastfile::ByteSpan header);
    /// @brief 借用碰撞图当前来源核验过的原生根布局。
    const FeatureRecord *collision_map_layout(
        const fastfile::PackageGraph &, fastfile::zone::View collision, diagnostics::Failure &);

    /// @brief 视图所属 World 的绘制、分区及水体声明，借用来源配置。
    struct WorldSourceLayout {
        const FeatureField *draw, *draw_inputs, *probes, *water_system, *water_base_image, *decals;
        std::size_t transient_slots, transient_count, transient_stride;
        std::uint32_t transient_kind;
        bool expanded;
    };
    /// @brief 原候选号及其分区描述引用。首项是静态 World 选用的配对。
    struct WorldReflectionProbeRoute {
        std::uint32_t candidate;
        std::uint16_t partition, descriptor;
        bool first;
    };
    /// @brief 候选表按原键及配对顺序展开。没有配对的候选只计入 empty_count。
    struct WorldReflectionProbeRoutes {
        std::uint32_t candidate_count = 0, empty_count = 0;
        std::vector<WorldReflectionProbeRoute> entries;
    };
    /// @brief 从已核对的 144 B 探针头读取候选表。成功后发布完整配对及计数。
    bool read_world_reflection_probe_routes(const fastfile::PackageGraph &,
        fastfile::zone::View probe_table,
        const FeatureRecord &layout,
        WorldReflectionProbeRoutes &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief World 探针记录中的八面体纹理寻址。分区 0xfff 表示 World 自身的图像表。
    struct WorldProbeOctahedronAddress {
        static constexpr std::uint16_t world_images = 0xfff;
        std::uint16_t partition, image;
        bool relighting_coefficients;
    };
    /// @brief 读取 World 的 52 B 探针行，按 World 探针编号保存原纹理寻址与系数条件位。
    bool read_world_probe_octahedron_addresses(const fastfile::PackageGraph &,
        fastfile::zone::View probe_table,
        const FeatureRecord &layout,
        std::vector<WorldProbeOctahedronAddress> &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief 分区八面体纹理记录。行视图借用持有该分区的来源图。
    struct WorldProbeOctahedronTable {
        std::uint32_t images_per_state, row_count;
        std::optional<fastfile::zone::View> rows;
        const FeatureField *image_rows = nullptr;
    };
    /// @brief 从 World 直属探针头读取 typed14 图像指针表。行视图借用 World 来源图。
    bool read_world_probe_image_table(const fastfile::PackageGraph &,
        fastfile::zone::View probe_table,
        const FeatureRecord &layout,
        WorldProbeOctahedronTable &,
        diagnostics::Failure &);
    /// @brief 从已核对的 40 B 分区探针头读取原图像行分配。
    bool read_world_probe_octahedron_table(const fastfile::PackageGraph &,
        fastfile::zone::View partition_table,
        const FeatureRecord &layout,
        WorldProbeOctahedronTable &,
        diagnostics::Failure &);
    /// @brief 八面体纹理原格式和物理来源。格式零的行不参加原图集上传。
    struct WorldProbeOctahedronInput {
        std::uint8_t format = 0;
        std::uint32_t encoded_bytes = 0;
        std::optional<fastfile::zone::View> resident;
        std::uint64_t stream_key = 0;
    };
    /// @brief 按图像及光照状态定位原纹理来源。只读取元数据和驻留载荷视图，不打开流包。
    bool read_world_probe_octahedron_input(const fastfile::PackageGraph &,
        const WorldProbeOctahedronTable &,
        std::uint32_t image,
        std::uint32_t state,
        WorldProbeOctahedronInput &,
        diagnostics::Failure &);
    /// @brief 读取已核验的 FF25 原 BC6H 八面体 mip 链，保留完整解码后字节摘要。
    bool read_world_probe_octahedron_image(const fastfile::PackageGraph &,
        const WorldProbeOctahedronInput &,
        const StreamReader &,
        asset::ImageData &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief 从已绑定的 144 B 状态行解码原系数体和基底流，保留原流键及各图有效字节摘要。
    bool read_world_sky_svd_variant(const fastfile::PackageGraph &,
        fastfile::zone::View row,
        const asset::AssetRef &world,
        const StreamReader &,
        asset::SceneSkySvdVariant &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief 借用实际物化主体对应的表结构，并核对来源布局。
    bool world_source_layout(
        const fastfile::PackageGraph &, fastfile::zone::View world, WorldSourceLayout &, diagnostics::Failure &);
    /// @brief 借用实际分区来源的根布局。视图必须是已绑定的 World 分区资产。
    const FeatureRecord *world_partition_layout(
        const fastfile::PackageGraph &, fastfile::zone::View, diagnostics::Failure &);
    /// @brief 借用已物化尺寸对应的表面光照图布局。缺少已核验光照字段时返回空。
    const FeatureRecord *world_surface_atlas_layout(const FeatureField &, std::size_t extent);
    /// @brief 从实际绑定的主体借用天气核心结构，偏移相对 World 主体。
    struct WorldWeatherLayout {
        const FeatureRecord *core = nullptr;
        std::size_t offset = 0;
    };
    /// @brief 核验当前来源并定位原生天气核心。
    bool world_weather_layout(
        const fastfile::PackageGraph &, fastfile::zone::View world, WorldWeatherLayout &, diagnostics::Failure &);
    /// @brief 读取 GfxWorld 主体尾部的天气行表，视图借用来源图。每行按原布局保留 224 或 240 字节。
    bool world_weather_rows(const fastfile::PackageGraph &,
        fastfile::zone::View world,
        std::optional<fastfile::zone::View> &rows,
        std::uint32_t &count,
        diagnostics::Failure &);
    /** @brief 稀疏天气的原基准描述符与瓦片行。视图在来源图存活时有效。 */
    struct WorldWeatherSparseTable {
        std::uint32_t grid_offset = 0, count_offset = 0, tiles_offset = 0, control_offset = 0;
        std::uint16_t grid_selector = 0, count = 0;
        std::uint8_t control_byte = 0;
        bool has_scales = false;
        const FeatureRecord *tile_layout = nullptr;
        const FeatureRecord *variant_layout = nullptr;
        std::optional<fastfile::zone::View> tiles;
    };
    /** @brief 核对已识别 World 布局中的稀疏天气声明。 */
    bool read_world_sparse_weather_table(
        const fastfile::PackageGraph &, fastfile::zone::View, WorldWeatherSparseTable &, diagnostics::Failure &);
    /** @brief 原生注册瓦片的来源相对槽、计数与已核验变体布局。 */
    struct WeatherTileSource {
        std::size_t registry_offset = 0, count_offset = 0, variants_offset = 0;
        std::uint16_t registry_slot = 0, count = 0;
        const FeatureRecord *variant_layout = nullptr;
    };
    /// @brief 从当前来源的 WeatherTile 声明取得替换槽和变体表位置。
    bool read_weather_tile_source(
        const fastfile::PackageGraph &, fastfile::zone::View, WeatherTileSource &, diagnostics::Failure &);
    /** @brief 从基准行或 WeatherTile 根核对完整的原变体表范围。 */
    bool read_sparse_weather_variants(const fastfile::PackageGraph &,
        fastfile::zone::View,
        std::size_t offset,
        std::uint16_t count,
        std::size_t stride,
        std::optional<fastfile::zone::View> &,
        diagnostics::Failure &);
    /// @brief 页载荷中的一个二维纹理范围，偏移与长度以字节为单位。
    struct WorldVirtualTextureLayer {
        std::uint32_t width, height, dxgi_format, byte_offset, storage_bytes;
        std::size_t encoded_bytes;
        std::uint8_t native_format;
    };
    /// @brief 一个原生 vtmdata 页槽。保留空槽、流键和借用来源图的驻留视图。
    struct WorldVirtualTexturePage {
        std::uint64_t stream_key = 0;
        std::optional<fastfile::zone::View> resident;
        std::vector<std::optional<WorldVirtualTextureLayer>> layers;
    };
    /// @brief 原颜色索引组，每行有两个页槽。表视图在来源图存活时有效。
    struct WorldVirtualTextureSet {
        std::uint32_t pair_count;
        std::optional<fastfile::zone::View> pairs;
        std::array<std::uint8_t, 2> selector;
    };
    /// @brief 核验原 vtmdata 的颜色索引组及其页槽表，成功时发布全部组。
    bool read_world_virtual_texture_sets(const fastfile::PackageGraph &,
        fastfile::zone::View,
        std::vector<WorldVirtualTextureSet> &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief 从已核验的组读取指定行的两个页槽。保留驻留借用视图和流键，成功时发布整行。
    bool read_world_virtual_texture_pair(const fastfile::PackageGraph &,
        const WorldVirtualTextureSet &,
        std::uint32_t index,
        std::array<WorldVirtualTexturePage, 2> &,
        diagnostics::Failure &);
    /**
     * @brief 将虚拟纹理来源及所选本地图层冻结到场景。
     * @param[in] read_stream 本地 XSUB 读取器。空读取器只保留流式声明。
     * @param[in] all_streamed_pages 读取整组流式页。关闭时只读取最低一级的流式回退页。
     * @note 流式页的内容失败留在该页。取消或来源读取失败时不发布新结果。
     */
    bool read_world_virtual_texture_source(const fastfile::PackageGraph &,
        fastfile::zone::View,
        const asset::AssetRef &,
        const StreamReader &read_stream,
        bool all_streamed_pages,
        asset::SceneVirtualTextureSource &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief 普通放置的颜色标量来源，独立于地形几何与 AVT 层。
    struct WorldColorDistribution {
        float value = -1;
        std::array<float, 4> mapping{};
        std::uint32_t dimension = 0;
        std::optional<fastfile::zone::View> image;
    };
    /// @brief 无运行时强制值时，按文件常量、分布图、禁用的顺序选择。
    bool read_world_color_distribution(
        const fastfile::PackageGraph &, fastfile::zone::View, WorldColorDistribution &, diagnostics::Failure &);

    /// @brief AVT 地形合成使用的原图像表及重排后的层索引。图像表借用输入图，引用标记按原图像表索引保存。
    struct WorldTerrainTextureBindings {
        bool enabled = false;
        std::optional<fastfile::zone::View> image_table;
        std::vector<bool> referenced_images;
        std::vector<std::array<std::optional<std::uint16_t>, 9>> layers;
        std::vector<std::array<std::optional<std::uint16_t>, 6>> procedural_decals;
        /// @brief 48 B 区域行选用的投影贴花参数表图像槽，按原绘制参数的输出顺序排列。
        std::vector<std::array<std::optional<std::uint16_t>, 6>> projected_decals;
    };
    /// @brief 核验 MP／SP 的 stterrain 图像槽声明和启用分支，成功时发布完整源索引。
    bool read_world_terrain_texture_bindings(const fastfile::PackageGraph &,
        fastfile::zone::View,
        WorldTerrainTextureBindings &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief 读取两版地形根声明的高 LOD 原 16 位索引。合法空表发布空 optional。
    bool read_world_terrain_high_lod(const fastfile::PackageGraph &,
        fastfile::zone::View,
        std::optional<asset::SceneTerrainPatchTopology> &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief 解读已核验 stterrain 的驻留贴花区域，保留原槽号和页引用。
    /// @param[in] projected_decal_count 同一地形根已核验的投影贴花定义数。
    /// @param[out] output 成功时发布完整区域槽。没有绑定的区域保留其原槽。
    bool read_world_terrain_decal_regions(const fastfile::PackageGraph &,
        fastfile::zone::View,
        std::size_t projected_decal_count,
        std::vector<asset::SceneTerrainDecalRegion> &output,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief World 原投影选择及高度范围，位置均来自当前 World 盘面布局。
    struct WorldWeatherDepthSource {
        std::size_t selector_slot, minimum_slot, maximum_slot;
        std::uint8_t selector;
        float minimum_z, maximum_z;
    };
    [[nodiscard]] std::optional<WorldWeatherDepthSource> world_weather_depth_source(
        const FeatureRecord &, fastfile::ByteSpan world);
    /// @brief ColMap 原 32×32 网格中有候选的位置。数组视图在调用方持有来源图期间有效。
    struct WorldWeatherDepthTileSlot {
        std::uint32_t index, candidate_count;
        fastfile::zone::View candidates;
        std::size_t tile_offset;
        std::uint32_t tile_kind;
        std::array<float, 2> minimum_xy;
        float extent;
    };
    /// @brief 读出 ColMap 网格的全部非空位置，沿原候选数组保留首项及变体顺序。
    bool read_world_weather_depth_tile_slots(const fastfile::PackageGraph &,
        fastfile::zone::View collision,
        std::vector<WorldWeatherDepthTileSlot> &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief 将已核验瓦片的节点源转换为普通深度树，按原完整状态选用叶节点高度。
    bool read_world_weather_depth_nodes(const fastfile::PackageGraph &,
        fastfile::zone::View tile,
        const StreamReader &,
        std::vector<asset::SceneWeatherDepthNode> &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief 读取已核验天气行的原天气体计数。
    [[nodiscard]] std::uint16_t world_weather_volume_count(const FeatureRecord &, fastfile::ByteSpan row);
    /** @brief 当前 176 B 区域描述符中已核验的浮点量和原图索引。 */
    struct WorldWeatherVolumeDescriptor {
        std::array<float, 3> auxiliary_amounts;
        float classified_layer_amount, lower_layer_amount;
        /// @brief 原覆盖边缘的倒宽，单位为每来源坐标单位。
        float edge_reciprocal_width;
        /// @brief 描述符首字保存优先级和投影标志，0x28 字选择区域层通道。
        std::uint32_t header_word, channel_mask;
        std::array<std::uint32_t, 2> image_indices;
        /// @brief 复制描述符后由原帧组装器重写的第三个图像字段的来源字。
        std::uint32_t source_word_34;
        /** @brief 首个投影组的来源 UV 变换和越界 RGB。原图缺席时单独判断原帧的回退。 */
        std::array<float, 2> first_projection_extent, first_projection_scale, first_projection_offset;
        std::array<float, 3> first_projection_border;
        /** @brief 第二组投影的原二维 UV 范围、缩放、偏移及四个越界通道。 */
        std::array<float, 2> second_projection_extent, second_projection_scale, second_projection_offset;
        std::array<float, 4> second_projection_border;
        std::array<float, 2> rain_projection_extent, rain_projection_scale, rain_projection_offset;
        float rain_projection_border;
    };
    /// @brief 解码长度已核验的 176 B 原区域描述符，保留尚无图像绑定时的原索引。
    [[nodiscard]] WorldWeatherVolumeDescriptor world_weather_volume_descriptor(
        const FeatureRecord &, fastfile::ByteSpan);
    /// @brief 解码长度已核验的 60 B 原有向边界，保留来源坐标和轴。
    [[nodiscard]] asset::SceneWeatherVolumeBounds world_weather_volume_bounds(
        const FeatureRecord &, fastfile::ByteSpan);
    enum class WorldWeatherProjectionGroup : std::uint8_t { first, second };
    /** @brief 天气行的原投影图像表。视图借用来源图，表项按原索引排列。 */
    struct WorldWeatherProjectionTable {
        std::uint32_t count = 0;
        std::size_t slot, stride, image_slot;
        std::uint32_t image_kind, absent_index;
        std::optional<fastfile::zone::View> images;
    };
    bool read_world_weather_projection_table(const fastfile::PackageGraph &,
        const FeatureRecord &layout,
        fastfile::zone::View rows,
        std::size_t row_offset,
        fastfile::ByteSpan row_bytes,
        WorldWeatherProjectionGroup,
        WorldWeatherProjectionTable &,
        diagnostics::Failure &);
    /// @brief 0xffff 或原表空槽成功返回空，图像引用无法验证时报告内容失败。
    bool read_world_weather_projection_image(const fastfile::PackageGraph &,
        const WorldWeatherProjectionTable &,
        std::uint32_t index,
        std::optional<fastfile::zone::View> &,
        diagnostics::Failure &);
    /// @brief 已核对的区域 B 通道生产方式。
    enum class WorldWeatherPuddlePage : std::uint8_t { unsupported, nearest_xy, spatial };
    /** @brief 读取一条原天气行的区域体。边界与描述符均成功时才发布完整原索引序列。
     * @param[in] rows 已验证的 World 天气行表，row_offset 为其中的字节偏移。
     * @param[in] puddle_page 决定积水采用哪一种已核对的来源布局和覆盖方式。
     * @param[out] output 成功时替换，失败时由调用方保留作者计数和实际诊断。
     */
    bool read_world_weather_volumes(const fastfile::PackageGraph &,
        const FeatureRecord &layout,
        fastfile::zone::View rows,
        std::size_t row_offset,
        std::uint16_t count,
        WorldWeatherPuddlePage puddle_page,
        std::vector<asset::SceneWeatherVolume> &output,
        diagnostics::Failure &);
    /** @brief 核验紧凑 MP 二维页的基础湿润及原 Weather 区域准入。
     * @param[in,out] volumes 已读取的完整区域序列。仅在整行通过后发布各区域输入。
     */
    bool read_world_nearest_wetness(const fastfile::PackageGraph &,
        const FeatureRecord &layout,
        fastfile::zone::View rows,
        std::size_t row_offset,
        std::vector<asset::SceneWeatherVolume> &volumes,
        diagnostics::Failure &,
        std::stop_token);
    /** @brief WeatherState 的原持续时长和结束策略。时长换算沿用原 32 位浮点乘积。 */
    struct WorldWeatherClockSource {
        float minutes;
        std::uint32_t milliseconds;
        std::uint8_t end_policy;
        std::uint32_t minutes_slot, end_policy_slot;
        bool compact_mp;
    };
    /// @brief 借用实际根持有者的天气声明，按原生记录选取同尺寸来源变体。
    const FeatureRecord *world_weather_state_layout(
        const fastfile::PackageGraph &, fastfile::zone::View state, diagnostics::Failure &);
    /// @brief 返回已核布局的原时钟字段。零毫秒表示该时长不能参与曲线取样。
    bool world_weather_clock(const fastfile::PackageGraph &,
        fastfile::zone::View state,
        fastfile::ByteSpan fields,
        std::optional<WorldWeatherClockSource> &output,
        diagnostics::Failure &);
    /** @brief 原天气曲线的指定通道。未获支持的节点或空通道返回空序列。
     * @param[in] channel_index 由原 Weather 来源布局给出的通道表内索引。
     * @param[in] cubic_interpolation 该天气消费路径核验的三次插值形式。
     * @param[out] output 完整核验后替换，实际来源读取失败时不发布部分节点。
     */
    bool read_world_precipitation_knots(const fastfile::PackageGraph &,
        fastfile::zone::View curve,
        std::size_t channel_index,
        asset::SceneWeatherRainInterpolation cubic_interpolation,
        std::vector<asset::SceneWeatherRainKnot> &output,
        diagnostics::Failure &);
    /** @brief 现版 MP WeatherState 选择的主降水来源及原缓存的两个通道，用于核对原相位采样。 */
    struct WorldPrimaryPrecipitation {
        std::uint16_t index;
        std::uint64_t native_key;
        bool author_enabled;
        std::uint8_t mode;
        std::uint32_t selection_mask;
        /// @brief 独立的原查询倍率。原通道缓存和逐区渲染直接取用未乘该倍率的采样值。
        float query_scale;
        /// @brief 原曲线描述符声明的采样后转换模式。节点保留原值。
        std::uint8_t value_transform;
        std::array<std::vector<asset::SceneWeatherRainKnot>, 2> channels;
    };
    /** @brief 读取已核为紧凑 MP 布局的 WeatherState 主降水选择。
     * @param[out] output 无主选择时为空，有选择时保留作者开关和模式。
     */
    bool read_world_primary_precipitation(const fastfile::PackageGraph &,
        fastfile::zone::View state,
        fastfile::ByteSpan fields,
        std::optional<WorldPrimaryPrecipitation> &output,
        diagnostics::Failure &);
    /** @brief 现版 MP 一个体实际选中的降雨缓存和累计组，来源由调用方冻结。 */
    struct WorldWeatherRegionRain {
        fastfile::zone::View rain_source, accumulation_source;
        asset::SceneWeatherRegionRain rain;
        std::optional<fastfile::zone::View> precipitation_image;
    };
    /** @brief 沿紧凑 MP World 天气行的并行索引解析区域降雨，并重放原累计相位步进。 */
    bool read_world_region_rain(const fastfile::PackageGraph &,
        const FeatureRecord &layout,
        fastfile::zone::View rows,
        std::size_t row_offset,
        fastfile::ByteSpan row_fields,
        fastfile::zone::View state,
        const WorldWeatherClockSource &,
        std::vector<WorldWeatherRegionRain> &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief World Lit 空间帧槽在 WeatherState 和 WeatherLayer 内的原始分派。
    struct WorldWeatherSpatialRoute {
        std::uint32_t frame_slot, source_slot, group;
        /// @brief 该空间组使用的作者字段。空名称表示随原层引用启用。
        std::string_view author_field;
    };
    // MP 08a2bd34、SP 087f928c。两侧的图组分派一致。
    inline constexpr std::array world_weather_spatial_routes{WorldWeatherSpatialRoute{18, 1, 1, "author_1"},
        WorldWeatherSpatialRoute{19, 1, 2, "author_2"},
        WorldWeatherSpatialRoute{20, 1, 5, {}},
        WorldWeatherSpatialRoute{21, 0, 1, "author_1"},
        WorldWeatherSpatialRoute{22, 0, 2, "author_2"},
        WorldWeatherSpatialRoute{23, 0, 3, "author_3"},
        WorldWeatherSpatialRoute{24, 0, 4, "author_4"},
        WorldWeatherSpatialRoute{25, 0, 5, {}}};
    inline constexpr std::string_view world_weather_image_fields[] = {
        "colour_reflectance", "normal_surface", "coverage", "emission"};
    /// @brief 借用 WeatherLayer 实际来源布局。可报告未验证表面输入的原生版本。
    const FeatureRecord *world_weather_layer_layout(
        const fastfile::PackageGraph &, fastfile::zone::View layer, diagnostics::Failure &);
    /// @brief 已核布局中的指定图组偏移，组序号来自原帧分派。
    std::size_t world_weather_layer_group(const FeatureRecord &, std::uint32_t group);
    /// @brief 返回已核布局中实际选择的四个图像引用的首字节偏移。
    std::size_t world_weather_layer_image_slot(const FeatureRecord &, fastfile::ByteSpan fields, std::size_t group);
    /// @brief 返回已核布局中该空间图组的作者开关，与帧权值独立。
    bool world_weather_layer_enabled(
        const FeatureRecord &, fastfile::ByteSpan fields, const WorldWeatherSpatialRoute &route);
    /// @brief World 环境预设的原始表坐标和模式 8 选择字段，行视图借用来源图。
    struct WorldEnvironmentPresets {
        const FeatureRecord *layout;
        const FeatureRecord *gain_layout;
        std::size_t row_bytes, world_slot, row_count_slot, mode_count_slot, flags_slot;
        std::uint32_t row_count, mode_count;
        std::uint16_t flags;
        fastfile::zone::View owner;
        std::optional<fastfile::zone::View> rows;
    };
    /// @brief 模式 8 使用的原区域表顺序。
    inline constexpr std::array<std::string_view, 4> world_environment_regions{
        "preset_regions_0", "preset_regions_1", "preset_regions_2", "preset_regions_3"};
    /// @brief 原空间查找表，全部视图借用同一环境预设来源图。
    struct WorldEnvironmentSpatialTables {
        std::size_t cell_bytes, index_bytes, shape_bytes, auxiliary_bytes;
        std::size_t grid_offset;
        std::array<std::uint16_t, 3> grid_extent;
        /// @brief 零基空间单元索引，X 轴连续。
        fastfile::ByteSpan grid;
        fastfile::ByteSpan cells, indices, shapes, auxiliaries;
    };
    /// @brief 沿 World 的本地引用读取预设表。无环境主体时清空输出。
    bool read_world_environment_presets(const fastfile::PackageGraph &,
        fastfile::zone::View world,
        std::optional<WorldEnvironmentPresets> &output,
        diagnostics::Failure &);
    /// @brief 按物理计数读取区域行。输出借用同一来源图，空表返回空视图。
    bool read_world_environment_regions(const fastfile::PackageGraph &,
        const WorldEnvironmentPresets &,
        const FeatureField &,
        fastfile::ByteSpan &,
        diagnostics::Failure &);
    /// @brief 核验原空间查找表的来源引用和实际字节范围，成功时发布完整视图。
    bool read_world_environment_spatial_tables(const fastfile::PackageGraph &,
        const WorldEnvironmentPresets &,
        WorldEnvironmentSpatialTables &,
        diagnostics::Failure &);
    /// @brief 无脚本动态实例的参考帧源选择，基底为空表示原模式关闭。
    struct WorldCloudGainReference {
        std::optional<float> fallback_gain;
        bool spatial = false;
    };
    /// @brief 读取普通原回退倍率并检查启用的原空间区是否会改变该值。
    bool read_reference_cloud_directional_gain(const fastfile::PackageGraph &,
        fastfile::zone::View world,
        WorldCloudGainReference &output,
        diagnostics::Failure &);
    /// @brief 解析会改变参考倍率的原空间表，输出中立场景数据和来源身份。
    bool read_spatial_cloud_directional_gain(const fastfile::PackageGraph &,
        fastfile::zone::View world,
        const asset::AssetRef &source,
        float fallback_gain,
        asset::SceneCloudGainField &,
        diagnostics::Failure &,
        std::stop_token);
    /// @brief 借用对应物理来源核验过的 World 包装声明。
    const FeatureRecord *world_shell_layout(
        const fastfile::PackageGraph &, fastfile::zone::View, diagnostics::Failure &);
    /// @brief 沿已核验的 World 包装槽取得实际绑定的源体。
    bool resolve_world_body(const fastfile::PackageGraph &,
        fastfile::zone::View header,
        std::optional<fastfile::zone::View> &,
        diagnostics::Failure &);
    /// @brief 借用具体源体的记录声明，生命周期由来源图持有。
    const FeatureRecord *world_body_layout(
        const fastfile::PackageGraph &, fastfile::zone::View world, diagnostics::Failure &);
    /// @brief 从实际绑定的环境帧持有者借用扩展或普通声明。
    const FeatureRecord *world_environment_layout(
        const fastfile::PackageGraph &, fastfile::zone::View frame, diagnostics::Failure &);
    /// @brief 扩展 World 的原视区表与根边界行。布局、表和根字节均借用来源图。
    struct WorldFallbackProbeRegions {
        const FeatureField *table = nullptr, *root_table = nullptr;
        std::uint32_t layered_destination_slot = 0, first_on_miss_slot = 0;
        /// @brief 分层 World 装配时使用的运行时目标索引。原值 -1 时使用来源行号。
        std::int32_t layered_destination;
        /// @brief 原帧允许普通根视区查找未命中时返回第 0 行。
        bool first_on_miss;
        /// @brief 按原物理顺序借用来源图，保留空边界行的索引。
        fastfile::ByteSpan rows;
        /// @brief 原根视区构造记录，借用 World 主体。前 24 字节为来源最小与最大坐标。
        fastfile::ByteSpan root_bounds;
    };
    /// @brief 读取 World 的根视区来源表。旧布局缺少已核验表时清空输出。
    bool read_world_fallback_probe_regions(const fastfile::PackageGraph &,
        fastfile::zone::View world,
        std::optional<WorldFallbackProbeRegions> &output,
        diagnostics::Failure &);
    /// @brief 从环境帧冻结原半精度字段及光照状态。按活动作者门控读取状态行的高处回退纹理。
    bool read_world_fallback_probes(const fastfile::PackageGraph &,
        fastfile::zone::View world_view,
        fastfile::zone::View frame,
        const asset::AssetRef &world,
        const StreamReader &,
        asset::SceneFallbackProbes &output,
        std::vector<asset::DataDiagnostic> &input_diagnostics,
        diagnostics::Failure &,
        std::stop_token);
    bool validate_world_channels(
        const WorldSnapshot &, const asset::MeshData &, diagnostics::Failure &operation_failure);
    bool validate_world_indices(
        const WorldSnapshot &, const asset::MeshData &, diagnostics::Failure &operation_failure);
    bool validate_world_mesh(const WorldSnapshot &, const asset::MeshData &, diagnostics::Failure &operation_failure);
    bool publish_world_indices(WorldSnapshot &, const asset::MeshData &, diagnostics::Failure &operation_failure);
} // namespace qcodex::asset_readers::ff25::native
