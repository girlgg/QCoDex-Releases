#pragma once

#include "directory.hpp"

#include <qcodex/catalog/contracts.hpp>
#include <array>
#include <bitset>
#include <initializer_list>
#include <map>
#include <set>
#include <span>
#include <tuple>
#include <unordered_map>

namespace qcodex::asset_readers::frostbite {
    using Bytes = std::vector<std::uint8_t>;
    using View = std::span<const std::uint8_t>;

    /// @brief Frostbite 的源空间每米单位数，见 docs/preview-capture.md 所列引擎约定。
    inline constexpr float source_units_per_meter = 1.0f;
    /// @brief 工作台相对光强的场景参考比例，供源灯光和发光预览使用。
    inline constexpr float preview_radiance_scale = 1.0f / 100000.0f;
    inline constexpr auto mesh_set_type = "native:frostbite:res:49b156d4";
    inline constexpr auto texture_type = "native:frostbite:res:6bde20ba";
    inline constexpr auto atlas_texture_type = "native:frostbite:res:957c32b1";
    inline constexpr auto ies_resource_type = "native:frostbite:res:0deafe10";
    inline constexpr auto newwave_type = "native:frostbite:res:b2c465f6";
    inline constexpr auto depot_type = "native:frostbite:res:73312045";
    inline constexpr auto shader_state_type = "native:frostbite:res:e2e6955b";
    inline constexpr auto world_type = "native:frostbite:ebx:f41c06cbfa33d81c914158775a0185ef";
    inline constexpr auto layer_type = "native:frostbite:ebx:ad30f93dd314013eddab1a00db057512";
    inline constexpr auto level_layer_type = "native:frostbite:ebx:a10ebe0fa1e907ab9b8084e6e894a792";
    inline constexpr auto prefab_type = "native:frostbite:ebx:134919fc829d1166507c3345a01b1a05";
    inline constexpr auto terrain_data_type = "native:frostbite:ebx:9da33aa890c8a92d18493ef2d0193868";
    inline constexpr auto terrain_streaming_type = "native:frostbite:res:22fe8ac8";
    inline constexpr auto terrain_visual_type = "native:frostbite:res:1ca38e06";
    inline constexpr auto terrain_graph_type = "native:frostbite:res:de540c59";
    inline constexpr auto terrain_decals_type = "native:frostbite:res:15e1f32e";
    inline constexpr auto enlighten_database_type = "native:frostbite:res:70c5cb3e";
    inline constexpr auto chunk_type = "native:frostbite:chunk";

    /** @brief 校验偏移和字节数均落在源范围内。 */
    inline bool contains(View bytes, std::uint64_t at, std::uint64_t length) {
        return at <= bytes.size() && length <= bytes.size() - at;
    }

    /** @brief 读取已核验范围内的无符号小端字段。 */
    template<typename T> T little(View bytes, std::size_t at) {
        T value = 0;
        for (std::size_t n = 0; n < sizeof(T); ++n) {
            value |= static_cast<T>(static_cast<std::uint64_t>(bytes[at + n]) << (8 * n));
        }
        return value;
    }

    std::string hex_bytes(View);
    bool ascii_equal(std::string_view, std::string_view);
    bool decode_resmeta(std::string_view, Bytes &, diagnostics::Failure &);
    std::string resource_key(std::uint64_t);
    bool invalid_content(diagnostics::Failure &, std::string);
    bool unavailable_content(diagnostics::Failure &, std::string);

    /** @brief 本次验证的目录发生项、实际 CAS 范围，以及由该范围解压的完整资源。 */
    struct Body {
        asset::AssetRef ref;
        catalog::CatalogLocation location;
        Bytes bytes;
        std::string name;
    };

    /** @brief 在本次来源租约内已回读的着色程序、排列或绑定，以及其原始正文的摘要。 */
    struct ShaderResource {
        Body body;
        std::string sha256;
    };

    /** @brief 原始 Mesh:MirroredTransform 的两个终端，分别对应普通和镜像实例。 */
    struct ShaderMirrorPair {
        std::uint64_t regular;
        std::uint64_t mirrored;
    };

    /** @brief 一次同步内容读取，借用冻结目录，持有实际消费的物理输入。 */
    class ContentRead {
    public:
        ContentRead(const source::SourceContext &, const catalog::IReferences *, std::stop_token);
        bool root(const asset::AssetRef &, Body &, diagnostics::Failure &);
        bool body(const asset::AssetRef &,
            std::string_view type,
            std::string_view key,
            Body &,
            diagnostics::Failure &,
            std::optional<std::uint64_t> expected = {});
        /** @brief 一次按原始键和允许的类型集合解析发生项，沿用同作用域的冲突规则。 */
        bool typed_body(const asset::AssetRef &,
            std::span<const std::string_view> types,
            std::string_view key,
            Body &,
            diagnostics::Failure &,
            std::optional<std::uint64_t> expected = {});
        bool named_body(const asset::AssetRef &,
            std::initializer_list<std::string_view> types,
            std::string_view name,
            Body &,
            diagnostics::Failure &);
        /** @brief 在显式指定或来源 TOC 对应的原始 ShaderState 中核对材质技术终端及参数集合。
         *  @param[in] mirror_pairs 指定镜像终端及其普通终端。镜像终端出现时校验整个原始选择节点。
         */
        bool material_permutations(const asset::AssetRef &,
            std::uint64_t material_key,
            std::uint64_t technique,
            std::set<std::uint64_t> &permutations,
            asset::AssetRef &state_owner,
            diagnostics::Failure &,
            std::uint64_t required_collection = 0,
            std::span<const ShaderMirrorPair> mirror_pairs = {});
        /** @brief 按原始作用域和资源身份回读着色来源；结果借用至本次读取结束。 */
        bool shader_resource(const asset::AssetRef &,
            std::string_view type,
            std::string_view name,
            const ShaderResource *&,
            diagnostics::Failure &);
        bool candidates(std::string_view type,
            std::string_view key,
            std::vector<catalog::CatalogEntry> &,
            diagnostics::Failure &,
            const std::filesystem::path &source = {});
        /** @brief 枚举冻结目录中指定来源和原生组视图里的资源类型。 */
        bool bundle_members(const asset::AssetRef &,
            std::string_view type,
            std::vector<catalog::CatalogEntry> &,
            diagnostics::Failure &);
        bool occurrence(const catalog::CatalogEntry &, Body &, diagnostics::Failure &);
        /** @brief 在本次安装租约内读取具名辅助文件的完整摘要。路径相对于冻结的安装根。 */
        bool installation_file_digest(const std::filesystem::path &, std::string &, diagnostics::Failure &);
        /// @brief 在来源租约内读取不超过 limit 字节的具名安装文件；成功后发布完整内容。
        bool installation_file(const std::filesystem::path &, std::size_t limit, Bytes &, diagnostics::Failure &);
        /** @brief 在同一个来源租约内回读具名安装文件的有限字节区间。 */
        bool installation_file_region(
            const std::filesystem::path &, std::uint64_t offset, std::span<std::byte>, diagnostics::Failure &);
        bool seal(const asset::AssetRef &, asset::SourceReceipt &, diagnostics::Failure &) const;
        std::stop_token stop() const {
            return cancel;
        }
        /// @brief 当前目录绑定的原始游戏安装根，借用至本次内容读取结束。
        const std::filesystem::path &installation_root() const {
            return context.asset_root;
        }

    private:
        struct Lease;
        /** @brief 与本次读取共享源租约的内联目录索引，索引项保留原文内偏移及记录数量。 */
        struct ShaderStateIndex {
            Body file;
            std::uint32_t body_size = 0, records = 0;
            std::unordered_map<std::uint64_t, std::optional<std::pair<std::size_t, std::uint32_t>>> entries;
        };
        bool index_shader_state(ShaderStateIndex &, diagnostics::Failure &) const;
        bool lookup(catalog::CatalogQuery, std::vector<catalog::CatalogEntry> &, diagnostics::Failure &);
        bool dependency(const asset::AssetRef &,
            catalog::CatalogQuery,
            std::string_view exact_name,
            Body &,
            diagnostics::Failure &,
            std::optional<std::uint64_t> expected);
        bool read(std::span<const catalog::CatalogEntry>,
            const asset::AssetRef &,
            Body &,
            diagnostics::Failure &,
            std::optional<std::uint64_t>);
        bool open(const std::filesystem::path &, const io::ReadOnlyFile *&, diagnostics::Failure &);
        const source::SourceContext &context;
        const catalog::IReferences *references;
        std::stop_token cancel;
        std::shared_ptr<Lease> lease;
        std::shared_ptr<compression::Oodle> decoder;
        std::vector<asset::AssetRef> dependencies;
        std::unordered_multimap<std::string, std::size_t> dependency_indices;
        std::optional<names::SnapshotState> name_dictionary;
        std::map<std::tuple<std::filesystem::path, std::optional<std::string>, std::string>, ShaderStateIndex>
            shader_states;
        std::map<std::tuple<std::filesystem::path, std::optional<std::string>, std::string, std::string>,
            ShaderResource>
            shader_resources;
    };

    bool read_record(ContentRead &,
        const asset::AssetRef &,
        bool shared_layout,
        asset::SourceRecord &,
        diagnostics::Failure &,
        bool include_body = false);
    bool read_skeleton(ContentRead &, const asset::AssetRef &, asset::SourceSkeleton &, diagnostics::Failure &);
    bool read_scene(ContentRead &,
        const asset::AssetRef &,
        const asset::SceneReadOptions &,
        asset::SourceScene &,
        diagnostics::Failure &);
    class BundleMaterials;
    /** @brief 一个已核验 TerrainDecals 正槽记录的平面三角形及其原始矩形，均为地形文件坐标。 */
    struct TerrainDecalProjection {
        /** @brief 32 字节烘焙顶点中的 UV 及末尾 binary16 系数。 */
        struct SurfaceVertex {
            asset::Vec2 uv;
            float coefficient;
            /// @brief 原始 +8 的三路 Half 方向，使用时保留着色程序的符号处理。
            asset::Vec3 direction;
        };
        std::uint16_t layer;
        std::uint8_t area_weight;
        float nominal_size;
        std::array<float, 4> bounds;
        std::vector<std::array<asset::Vec2, 3>> triangles;
        std::vector<std::array<SurfaceVertex, 3>> surface_vertices;
        /// @brief 第一个几何桶内的原始记录序号及该记录声明的参数正文。
        std::uint32_t source_record;
        Bytes parameters;
    };
    /** @brief 地图中原始地形贴花事件接收器的放置与首材质字，坐标单位与地形源一致。 */
    struct TerrainDecalPlacement {
        asset::Vec2 xz;
        std::uint32_t first_material;
    };
    /** @brief 同一放置读取的原始地表材质字与响应，响应为解码后的 [0,1] 值。 */
    struct TerrainDecalMaterialSample {
        std::uint32_t material;
        float response;
    };
    /** @brief 一处地形贴花放置选中的原始模板；坐标、尺寸和位移单位沿文件声明。 */
    struct TerrainDecalTemplatePlacement {
        asset::Vec2 xz;
        std::uint64_t material_key = 0;
        std::array<std::uint8_t, 16> layer_guid{};
        float width_jitter = 0, scale = 0, width = 0, gain_jitter = 0, gain = 0, rotation_jitter = 0;
        std::array<std::uint8_t, 4> flags{};
    };
    /** @brief 由文件首选模板重建的原始四边形；两三角形按 0,1,2 与 3,0,2 消费同一顶点。 */
    struct TerrainDecalQuad {
        struct Vertex {
            asset::Vec2 xz, uv, direction;
            std::uint32_t gain_and_width, width_and_scale;
        };
        std::array<Vertex, 4> corners;
        std::array<float, 4> query_bounds;
    };
    /** @brief 在已核验的首选模板和量化中心情景重建两条原始贴花三角形。 */
    bool terrain_decal_quad(const TerrainDecalTemplatePlacement &, asset::Vec2 center, TerrainDecalQuad &);
    /** @brief 从实际地形流送组件 7 与 8 取样，保持输入序号，地形范围外的放置无结果。 */
    bool sample_terrain_decal_materials(View streaming,
        std::span<const TerrainDecalPlacement>,
        std::vector<std::optional<TerrainDecalMaterialSample>> &,
        diagnostics::Failure &,
        std::stop_token);
    /** @brief 已核验几何桶中的负槽记录，保留普通着色键、三条前序图路由及原始 XZ 轮廓。 */
    struct TerrainDecalRasterRecord {
        std::uint64_t material_key;
        /// @brief 按原始调用的模式 0、1、2 保存图键，零值表示该路由没有源图。
        std::array<std::uint32_t, 3> graph_keys;
        float nominal_size;
        std::array<float, 4> bounds;
        std::vector<std::array<asset::Vec2, 3>> triangles;
        /// @brief 原记录是否带有需要另行解释的参数正文。
        bool has_parameters;
        /// @brief 原记录是否还声明了三种前序模式之外的图输入。
        bool has_other_graphs;
    };
    /** @brief 同一地形实体的原始专用图层投影，空槽与未解码记录仍可区分。 */
    struct TerrainDecalSource {
        asset::AssetRef owner;
        std::vector<TerrainDecalProjection> projected;
        std::vector<TerrainDecalRasterRecord> raster;
        std::vector<TerrainDecalTemplatePlacement> templates;
        std::array<std::array<std::uint8_t, 16>, 64> layer_ids{};
        std::uint64_t declared_layers = 0;
        std::size_t unavailable_projections = 0;
        std::size_t unavailable_raster_records = 0;
        bool direct_clip_vertices = true;
    };
    /** @brief 读取实际地形流送页，核对独立地表声明及同包图层材质来源。 */
    bool read_terrain(ContentRead &,
        const Body &,
        const Body *visual,
        const Body *layer_graph,
        const asset::AssetRef &shader_scope,
        const TerrainDecalSource *decals,
        BundleMaterials &,
        const asset::SceneTransform &,
        std::uint32_t partition,
        asset::SceneGeometry &,
        asset::AppearanceData *,
        diagnostics::Failure &);
    /** @brief 核对地形贴花的原始桶、材质槽、局部索引和参数，并读取声明的原始纹理输入。 */
    bool read_terrain_decals(ContentRead &,
        const Body &,
        const asset::ImageReadOptions &,
        TerrainDecalSource &,
        asset::SceneGeometry &,
        diagnostics::Failure &);
    bool read_audio(ContentRead &,
        const asset::AssetRef &,
        const asset::AudioReadOptions &,
        asset::SourceAudio &,
        diagnostics::Failure &);
    /** @brief 在原始资产页列出安装内封装实际声明的 banks 及其 datasets。 */
    bool newwave_banks(View, std::string_view resmeta, asset::DataValue &, diagnostics::Failure &);
    /** @brief 模型组文件明确给出的参考坐标修正，按原始 UInt16 索引寻址。 */
    using MeshReferenceTransforms = std::map<std::uint16_t, asset::SceneTransform>;
    /** @brief 原始蒙皮参考矩阵的来源及其已核验覆盖。 */
    enum class MeshSkinSource {
        model_group,
        character_bind,
        vehicle_bind,
        equipment_pose
    };
    struct MeshSkinPose {
        const MeshReferenceTransforms &transforms;
        MeshSkinSource source;
        /// @brief 借用当前网格独立的 Renderbones 表，按高位标记后的低 15 位索引读取。
        std::span<const asset::SceneTransform> render_bones = {};
        /// @brief 当前参考状态禁用的原生蒙皮索引，含附加骨骼高位标记。
        std::span<const std::uint16_t> inactive_joints = {};
    };
    /** @brief 当前 LOD 区段的前向类别成员关系和原始编译材质键。 */
    struct MeshSectionSource {
        bool surface = false;
        bool depth = false;
        bool additive_variation = false;
        std::uint16_t original_material = 0;
        /// @brief 当前区段实际读取的零基原生 MeshSet LOD。
        std::uint32_t lod = 0;
        std::uint64_t compiled_key = 0;
        /// @brief 与表面区段同原生槽、同面数和同顶点数的唯一深度区段编译键。
        std::optional<std::uint64_t> depth_key;
        /// @brief 原生 0x33/0x0C 字节流所有顶点一致时，保存首字节以供已核验的材质程序选槽。
        std::optional<std::uint8_t> material_selector;
        /// @brief 软件顶点索引 14 显式使用原生默认缓冲，供已核验的顶点程序解释。
        bool software_material_selector_default = false;
        /// @brief 软件顶点索引 14 的非空 0x33 流与普通声明使用相同物理字节。
        bool software_material_selector_bound = false;
        /// @brief 原生 0x33/0x0C 每顶点首字节，按本段顶点顺序保存。
        std::vector<std::uint8_t> vertex_material_selectors;
        /// @brief 已核对的调色板数组程序声明中的 RGBA8 原字，按本段顶点顺序保存。
        std::vector<std::uint32_t> palette_vertex_colors;
        /// @brief 仅场景参考态使用。按原始顶点序号保存禁用关节的 UInt8 权重和。
        std::vector<std::uint8_t> inactive_joint_weights;
        /// @brief 材质实际使用时提取的第二组原始 UV，按本段顶点顺序保存。
        std::vector<asset::Vec2> second_uv;
        /// @brief 原始 0x23 与 0x24 Half2 坐标，供有明确输入布局的材质读取。
        std::array<std::vector<asset::Vec2>, 2> additional_uv;
        /// @brief 原软件顶点声明中 t4、t5 对应的原始 UV 序号。两个槽可指向同一实际属性。
        std::optional<std::array<std::uint8_t, 2>> software_uv_routes;
        /// @brief 原软件 t4–t7 的四组 Half2 UV，可共同引用同一物理属性。
        std::optional<std::array<std::uint8_t, 4>> software_layered_uv_routes;
        /// @brief 原生 t1 Half4 与几何位置来自同一物理流。
        bool software_half_position = false;
        /// @brief 原生 t1 Float3 与几何位置来自同一物理流。
        bool software_float_position = false;
        /// @brief 原软件 t1 的 Half4 位置与 t4 的 Half2 UV0 分别对应预览几何的同一物理输入。
        bool software_half_position_uv0 = false;
        /// @brief 原软件顶点列的 Half4 位置、法线、切线和 Half2 UV0 与预览几何使用同一物理布局。
        bool software_primary_tangent_uv0 = false;
        /// @brief 读取同一物理 UInt16 部件索引的原软件元素，范围由原始区段部件掩码核对。
        std::bitset<16> software_part_streams;
        /// @brief 核对软件 t1 Float3 位置、t2/t3 Half4 法线切线及 t4 Half2 UV0 的物理绑定。
        bool software_float_position_tangent_uv0 = false;
        /// @brief Float3 位置、Half4 法线和 Float2 UV0 与原软件顶点流吻合。
        /// @brief 原始软件位置 Float3 与 Half4 法线使用当前网格的物理流。
        bool software_float_position_normal = false;
        bool software_float_position_normal_uv0 = false;
        /// @brief 按原软件位置、Float2 UV0、显式 Half4 方向和绑定姿态准备三列切线架。
        bool software_explicit_tangent_frame = false;
        /// @brief 软件顶点 t10 的 Half2 UV2 经物理地址核验时，t13 RGBA 的原始 B 字节。
        std::vector<std::uint8_t> software_uv2_color_blue;
        /// @brief 已核验软件顶点元素 8 的 Color0 蓝字节，供原始角色徽章选择。
        std::vector<std::uint8_t> software_patch_color_blue;
        /// @brief 原软件 t8 与原始 0x1F/0x0D 顶点流地址一致时的逐顶点 Alpha。
        std::vector<std::uint8_t> software_primary_color_alpha;
        /// @brief 两条车辆涂层顶点程序读取的原始 t6 UV2、t7 UV3 与普通顶点流一致。
        bool software_coat_uvs = false;
        /// @brief 车辆涂层从软件 t9 的原始 RGBA 读取 R 与 Alpha，按顶点顺序保存。
        std::vector<std::array<std::uint8_t, 2>> software_coat_color;
        /// @brief 软件顶点 t1 的原始局部 Half4 位置高度，在参考姿态和实例变换前读取。
        std::vector<float> software_position_y;
        /// @brief 从原生 t5/t6 Float2 核对的普通 UV 源索引；允许两次读取同一数据流。
        std::optional<std::array<std::uint8_t, 2>> software_float_uv_routes;
        /// @brief 保留原生 0x07 与 0x08 顶点方向列，由实际材质解释其顺序及符号。
        std::array<std::vector<asset::Vec4>, 2> tangent_frame;
        /// @brief 参考姿态的 T、B、N 三列，按原始顶点顺序保存在实例局部空间。
        std::array<std::vector<asset::Vec4>, 3> posed_surface_basis;
    };
    struct ClothReference;
    bool mesh_geometry(ContentRead &,
        const Body &,
        std::uint32_t,
        asset::ModelGeometry &,
        diagnostics::Failure &,
        bool allow_reference_geometry = false,
        const MeshSkinPose *reference = nullptr,
        std::vector<MeshSectionSource> *section_sources = nullptr,
        bool read_material_vertices = false,
        const ClothReference *cloth = nullptr);
    bool read_model(ContentRead &,
        const asset::AssetRef &,
        const asset::ModelReadOptions &,
        asset::SourceModel &,
        diagnostics::Failure &);
    /** @brief 由编译参数的完整 Instance GUID 与 File GUID 解析 Texture 原始 RES。 */
    bool texture_source(ContentRead &, const asset::AssetRef &owner, View ids, Body &, diagnostics::Failure &);
    bool texture_image(
        ContentRead &, const Body &, const asset::ImageReadOptions &, asset::ImageData &, diagnostics::Failure &);
    /** @brief 读取同一来源请求中的原始 IES 光型图像。 */
    bool ies_image(
        ContentRead &, const Body &, const asset::ImageReadOptions &, asset::ImageData &, diagnostics::Failure &);
    /// @brief 编译参数中按原始字节顺序声明的 Instance GUID 与 File GUID。
    using TextureReferences = std::set<std::array<std::uint8_t, 32>>;
    /// @brief 单级原始纹理读取的统计及按原因合并的不可用引用数。
    struct TextureMipReads {
        std::size_t readable = 0;
        std::map<std::string, std::size_t> unavailable;
    };
    /** @brief 按归属作用域核对每个声明和所选 mip，将消费的物理输入纳入本次读租约。 */
    bool read_texture_mips(ContentRead &,
        const asset::AssetRef &owner,
        const TextureReferences &,
        std::optional<std::uint32_t> max_edge,
        TextureMipReads &,
        diagnostics::Failure &);
    /** @brief 同一 Frostbite 原生格式枚举的标准纹理格式及色彩标记。 */
    struct TextureFormat {
        std::uint32_t native, dxgi;
        bool srgb = false;
    };
    const TextureFormat *texture_format(std::uint32_t native);
    bool material_depot(const asset::AssetRef &);
    bool read_material(ContentRead &,
        const asset::AssetRef &,
        const asset::MaterialReadOptions &,
        asset::SourceMaterial &,
        diagnostics::Failure &);
    bool read_image(ContentRead &,
        const asset::AssetRef &,
        const asset::ImageReadOptions &,
        asset::SourceImage &,
        diagnostics::Failure &);
}
