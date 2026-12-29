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
    /// @brief ClipControllerAsset 通过内部动画对象引用 Reloc 资源。
    inline constexpr auto clip_type = "native:frostbite:ebx:39ee4f1b4ab5b3bb73417843ed8f943f";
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
    inline constexpr auto enlighten_shader_database_type = "native:frostbite:res:b15ad3fd";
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

    /// @brief 发射器计算常量字段，偏移与宽度均按 b0 中的字节计。
    struct EmitterConstant {
        std::uint32_t key;
        std::uint16_t offset;
        std::uint16_t width;
        bool operator==(const EmitterConstant &) const = default;
    };

    /** @brief 发射器计算图的来源与 DXIL 身份。尺寸按原生五表的字节数记录，含各自的数量字。 */
    struct EmitterProgram {
        std::string resource_id;
        std::string graph_asset;
        std::string stage_asset;
        std::string uuid;
        std::string stage_sha256;
        /// @brief 图表与计算程序 PSV0 相互核验后的空间 0 寄存器编号。
        std::set<std::uint32_t> srvs, samplers, uavs;
        std::array<std::uint32_t, 3> threads{};
        /// @brief 按目标地址排序的原生 b0 字段，末项是单发射器调度数据。
        std::vector<EmitterConstant> constants;
        std::uint32_t constant_bytes = 0;
        std::array<std::uint32_t, 5> table_sizes{};
    };

    /** @brief 在本次来源租约内已回读的着色程序、排列或绑定，以及其原始正文的摘要。 */
    struct ShaderResource {
        Body body;
        std::string sha256;
    };

    /** @brief 共享状态中一个原生绑定表项。身份和映射按序并行，字节切片借用 ContentRead 缓存。 */
    struct ShaderBinding {
        View identities, mappings;
        /// @brief 常量表按字节计，资源表按描述符计。
        std::uint32_t capacity = 0;
        /// @brief 原生来源 2、0、1、3 分别为材质、视图与绘制、实例、通道。
        std::uint8_t source = 0;
        /// @brief 原生类别 0、1、2 分别为只读资源、可写资源、常量。
        std::uint8_t category = 0;
        /// @brief 0xff 表示实例数据，不对应签名中的寄存器。
        std::uint8_t slot = 0, range = 0;
        std::uint8_t space = 0;
        std::uint16_t register_base = 0, slot_offset = 0, range_type = 0;
    };

    /** @brief 光栅共享体的原始状态与可选附件组。使用源格式码，绘制覆盖前不选定具体附件。 */
    struct ShaderRasterState {
        View packed;
        View profiles;
        /// @brief 共享状态的原生采样器描述，每项八字节，保留质量等级选择码。
        View samplers;
        /// @brief 光栅程序贡献的动态模板参考值，与逐绘制项参考值按位或。
        std::uint8_t stencil_reference = 0;
        /// @brief 来源 K 的面剔除码，1 为正面，2 为背面。
        std::uint8_t cull = 0;
        bool front_ccw = false, depth_clip = false;
        bool depth_test = false, depth_write = false, stencil_test = false;
        /// @brief 比较码按 never 至 always 从零编号。
        std::uint8_t depth_compare = 0;
        bool alpha_to_coverage = false, independent_blend = false;

        /// @brief 借用指定附件的五字节混合记录，非独立混合使用首项。
        View blend(std::size_t target) const {
            return packed.subspan(20 + (independent_blend ? target * 5 : 0), 5);
        }
    };

    /** @brief 原生排列及依赖的只读正文，借用至本次 ContentRead 结束。阶段按 VS、可选 PS 或单 CS 排列。 */
    struct ExpressionShader {
        View permutation, shared, layout, pass, signature, root;
        std::array<View, 3> sets;
        std::array<View, 2> stages;
        /// @brief 完整 DXBC 容器的摘要，跨不同资源键核对同一着色程序。
        std::array<std::string, 2> stage_digests;
        std::vector<ShaderBinding> bindings;
        /// @brief 共享体的参数集合，按原始槽和范围解析，不能用数组顺序推断 cb 寄存器。
        struct Collection {
            std::uint64_t key;
            ShaderBinding table;
            /// @brief 基础来源值，不包含场景或时序覆盖。缺少已核验的基础参数时为空。
            Bytes base;
        };
        std::vector<Collection> collections;
        std::optional<ShaderRasterState> raster;
    };

    /** @brief 一个 set0 描述符或常量缓冲。缺少字段时保留空切片，不能把未提供的值当作零。 */
    struct MaterialBinding {
        ShaderBinding table;
        struct Argument {
            View identity, value;
            /// @brief 目的为常量缓冲字节偏移或只读资源相对序号。
            std::uint32_t destination = 0;
            std::uint8_t type = 0, auxiliary = 0;
            bool present = false;
        };
        std::vector<Argument> arguments;
        /// @brief 仅在所有字段齐全时保存可上传的常量，填充字节清零。
        Bytes constants;
    };

    struct DepotParameter;
    /// @brief 网格区段及放置提供的选择条件，缺席时不补缺省值。
    struct MeshShaderConditions {
        /// @brief 面部浮点位置流所需的最小已核验蒙皮宽度（1、4、6、8），0 表示布局不匹配。
        std::uint8_t face_weights = 0;
        /// @brief 已有匹配的计算程序，绘制时提供预变形流及历史位置。
        bool predeformed = false;
        std::optional<bool> mirrored_transform;
        std::optional<std::uint8_t> bones_per_vertex;
        /// @brief 当前 MeshSet 的原生 LOD 序号，按小端字节供实例字段借用。独立材质没有网格序号。
        std::optional<std::array<std::uint8_t, 4>> lod_index;
        /// @brief 无世界光照图视图用 0，原生单方向视图用 3。仅在核验 Gi 条件回调后参与决策。
        std::uint32_t primary_gi = 0;
        /// @brief 已从散布瓦片的三个半精度行和 TileOffset 还原场景变换。
        bool scatter_transform = false;
        auto operator<=>(const MeshShaderConditions &) const = default;
    };

    /// @brief 单项原生技术的选择结果。缺少外部条件时保留未命中槽，不以首叶代替。
    struct ShaderSelection {
        std::uint64_t technique = 0;
        std::uint32_t record = 0;
        bool compute = false;
        std::optional<std::uint16_t> leaf;
        std::uint64_t permutation = 0;
        /// @brief 从集合基础条目读取的条件身份。该值不代表世界视图应用覆盖后的最终值。
        std::vector<View> collection_defaults;
        /// @brief 已核验的 GiParameterFunctions:primaryGi 输出。独立直射视图没有绑定世界光照贴图。
        std::optional<std::uint32_t> primary_gi;
        /// @brief 由固定 LOD、无地形光照贴图投影的预览视图提供的零值条件。
        std::vector<View> view_zero_conditions;
        /// @brief 预变形位置与刚性绘制启用的条件。
        std::vector<View> view_one_conditions;
        /// @brief 决策路径实际读取的 Mesh:MirroredTransform 条件身份及其值。
        View transform_condition;
        /// @brief 仅记录决策实际访问的 Mesh:BonesPerVertex。
        std::optional<std::uint8_t> bones_per_vertex;
        bool mirrored = false;
        View unresolved_identity;
        std::optional<std::uint64_t> unmatched_value;
        ExpressionShader shader;
        std::vector<MaterialBinding> material_bindings;
        /** @brief set2 的原始写入位置和实际来源。仅已核对宽度的材质值可作为实例基础输入。 */
        struct InstanceField {
            View identity;
            View value;
            std::uint32_t offset = 0;
            std::uint32_t width = 0;
            std::string_view source;
        };
        std::vector<InstanceField> instance_fields;
        /// @brief 按实际像素程序及签名准备的入口。独立于顶点程序和整项技术的可执行状态。
        std::string_view pixel_entry;
        /// @brief 按顶点字节码和实例表步长匹配的入口，每个区段还须单独验证软件流。
        std::string_view vertex_entry;
        /// @brief 原生顶点程序按 12 字节步长从 t1 读取 Float3 位置。
        bool float_position = false;
        /// @brief 人物表面或深度程序只执行第一组权重，与位置精度无关。
        bool four_weights = false;
        /// @brief 发片的深度 UV 为 Float2，表面另有独立副切线。
        bool card_float_uv = false;
        /// @brief 独立双纹理遮罩深度在 t4、t5 读取 UV，省略第二组索引和权重流。
        bool compact_mask = false;
    };

    /** @brief 按已核验的地形几何技术记录编译键、叶、原始绑定和当前可用的执行入口。 */
    std::string terrain_shader_inspection(std::uint64_t key,
        const ShaderSelection *surface,
        std::span<const ShaderSelection> selections,
        const asset::AppearanceData &appearance);

    /// @brief 返回安装内 Data/Win32 下的原始 TOC 相对路径。无有效来源时为空。
    std::filesystem::path shader_toc(const asset::AssetRef &owner, const std::filesystem::path &installation);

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
        /// @brief 以发射器 EBX 的 ResourceRef 定位计算图并核验唯一计算阶段。仅成功后发布来源。
        bool emitter_program(
            const asset::AssetRef &owner, std::string_view rid, EmitterProgram &, diagnostics::Failure &);
        /// @brief 枚举来源 ShaderState 中给定技术的全部终端键，供地形资源核对。
        bool material_permutations(const asset::AssetRef &,
            std::uint64_t material_key,
            std::uint64_t technique,
            std::set<std::uint64_t> &permutations,
            asset::AssetRef &state_owner,
            diagnostics::Failure &);
        /// @brief 逐技术选择有效叶并解析阶段，切片借用本次读取缓存，未命中条件与来源读取失败分开。
        bool select_shaders(const asset::AssetRef &,
            std::uint64_t material_key,
            std::span<const DepotParameter> inputs,
            const MeshShaderConditions &mesh,
            std::vector<ShaderSelection> &,
            bool &key_absent,
            diagnostics::Failure &);
        /// @brief 按排列键读取共享状态、绑定和阶段容器，调用方只在完整核验通过后取得结果。
        bool expression_shader(
            const asset::AssetRef &, std::uint64_t key, bool compute, ExpressionShader &, diagnostics::Failure &);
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
        /// @brief 读取图层直接名称与所属 TOC 内的唯一世界候选，调用方还需核对成员引用。
        bool layer_world(const asset::AssetRef &, Body &, std::string &uri, diagnostics::Failure &);
        /// @brief 枚举当前安装内原始 RigAsset，用于核对动画通道键。
        bool animation_rigs(std::vector<catalog::CatalogEntry> &, diagnostics::Failure &);
        bool occurrence(const catalog::CatalogEntry &, Body &, diagnostics::Failure &);
        /** @brief 按完整映像摘要核验渲染数据布局，成功结果只在当前安装来源租约内复用。 */
        bool verify_render_image(diagnostics::Failure &);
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
        bool render_image_verified = false;
        /** @brief 与本次读取共享源租约的内联目录索引，索引项保留原文内偏移及记录数量。 */
        struct ShaderStateIndex {
            Body file;
            std::uint32_t body_size = 0, records = 0;
            std::unordered_map<std::uint64_t, std::optional<std::pair<std::size_t, std::uint32_t>>> entries;
        };
        bool shader_group(const asset::AssetRef &,
            std::uint64_t material_key,
            const ShaderStateIndex *&,
            View &records,
            diagnostics::Failure &,
            bool *key_absent = nullptr);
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
    /// @brief 按片段、原始通道表和 Rig 定义解码，完整核验后发布。
    bool read_animation(ContentRead &, const asset::AssetRef &, asset::SourceAnimation &, diagnostics::Failure &);
    bool read_skeleton(ContentRead &, const asset::AssetRef &, asset::SourceSkeleton &, diagnostics::Failure &);
    bool read_scene(ContentRead &,
        const asset::AssetRef &,
        const asset::SceneReadOptions &,
        asset::SourceScene &,
        diagnostics::Failure &);
    class BundleMaterials;
    /// @brief 只读取主高度页的液面不依赖地表图集的合成结果。
    inline bool requires_ground_height_only(std::string_view algorithm) {
        return algorithm == "bf.liquid_surface" || algorithm == "bf.ground_stem" || algorithm == "bf.ground_stem_depth";
    }
    /// @brief 世界表面数据与原始颜色页分别绑定。
    inline bool requires_ground_surface(std::string_view algorithm) {
        return algorithm == "bf.ground_grass" || algorithm == "bf.ground_pair" || algorithm == "bf.ground_uv2" ||
            algorithm == "bf.ground_colour_mask_uv2" || algorithm == "bf.ground_dual_uv2" ||
            algorithm == "bf.ground_colour_uv2" || algorithm == "bf.ground_decal" ||
            algorithm == "bf.ground_dual_mask" || algorithm == "bf.ground_dual_detail" ||
            algorithm == "bf.ground_masked_detail" || algorithm == "bf.ground_local_mask" ||
            algorithm == "bf.ground_blend_uv2" || algorithm == "bf.ground_blend" || algorithm == "bf.ground_detail" ||
            algorithm == "bf.ground_mask" || algorithm == "bf.ground_tint_detail" ||
            algorithm == "bf.compact_ground_tint" || algorithm == "bf.ground_tint" || algorithm == "bf.ground_layer" ||
            algorithm == "bf.ground_base" || algorithm == "bf.ground_local";
    }
    /// @brief 颜色图集与合成地表相互独立，仅绑定原始程序实际读取的资源。
    inline bool requires_terrain_colour(std::string_view algorithm) {
        return algorithm == "bf.ground_colour_mask_uv2" || algorithm == "bf.ground_dual_uv2" ||
            algorithm == "bf.ground_colour_uv2" || algorithm == "bf.ground_dual_detail" ||
            algorithm == "bf.terrain_detail" || algorithm == "bf.terrain_uv2" || algorithm == "bf.ground_detail" ||
            algorithm == "bf.ground_mask" || algorithm == "bf.ground_dual_mask";
    }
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
        /// @brief 高度场贴花的文件与实例 GUID。仅用于分组，不表示运行时地址顺序。
        std::array<std::uint8_t, 32> height_decal{};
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
    /// @brief 根据水体顶点程序读取地形主高度树或粗级波浪遮罩树。
    bool ocean_shore_source(
        ContentRead &, const Body &, bool coarse_mask, asset::ProviderPayload &, diagnostics::Failure &);
    struct ScatterSources;
    /** @brief 读取实际地形流送页，核对独立地表声明及同包图层材质来源。 */
    bool read_terrain(ContentRead &,
        const Body &,
        const Body *visual,
        const Body *layer_graph,
        const asset::AssetRef &shader_scope,
        const TerrainDecalSource *decals,
        BundleMaterials &,
        const ScatterSources *scatter,
        bool single_terrain,
        const std::optional<std::array<float, 2>> &terrain_focus_xz,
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
        /// @brief 用户选定的主骨架，仅在整份 LOD 的原始关节均可直接绑定时发布。
        const asset::SkeletonData *animation_skeleton = nullptr;
        /// @brief 附加骨骼保持原始局部绑定时，实际继承的主骨架关节索引。
        std::span<const std::uint16_t> primary_ancestors = {};
        /// @brief 借用当前高清面部 LOD0 的原生顶点顺序增量，单位米，蒙皮前使用。
        std::span<const asset::Vec3> face_offsets = {};
    };
    /// @brief 灯具静态颜色与调光后强度的四个原生浮点字节序列，参与材质缓存身份。
    struct FixtureEmission {
        std::array<std::uint8_t, 16> bytes{};
        /// @brief 已核验的普通实体组没有灯具组件，原生默认参数提供方负责写入。
        bool provider_default = false;
        auto operator<=>(const FixtureEmission &) const = default;
    };
    /// @brief 运行时画布的资源描述，未包含任何像素。
    struct DisplayDescriptor {
        std::string asset;
        std::uint32_t width = 0, height = 0;
    };

    /// @brief 生产者的原始 WebM 帧表观测。时间单位为秒，不代表已解码或选定播放帧。
    struct DisplayMovie {
        std::string asset, chunk;
        std::uint32_t width = 0, height = 0, frames = 0, keyframes = 0;
        float duration = 0;
    };

    /// @brief 由放置的显式连接定位的屏幕来源，保留生产者与目标的不同身份。
    struct DisplayConnection {
        std::string producer_asset;
        DisplayDescriptor target;
        /// @brief 由生产者接口的原始输入连接确认的影片，独立于当前播放状态。
        std::optional<DisplayMovie> movie;
        /// @brief 按画布图层数组保留直接图像及属性入边，空图像不表示图层禁用。
        struct Layer {
            std::size_t object = 0;
            std::uint32_t field_308 = 0;
            std::optional<DisplayDescriptor> image;
            std::vector<std::uint32_t> input_keys;
        };
        std::vector<Layer> layers;
    };

    /** @brief MeshWind 的 64 字节输入中与放置位置无关的分量，按原始位比较，保留有符号零。 */
    struct MeshWindParameters {
        /// @brief 组件局部变换的平移，按原始浮点位保存。
        std::array<std::uint32_t, 3> position;
        /// @brief 两个位置向量的 W，首个按整数原样传递，第二个保存 float 位串。
        std::uint32_t previous_w, current_w;
        /// @brief 输入 +32、+48 的两组积分参数，第三分量已按原生指令取倒数。
        std::array<std::uint32_t, 4> first, second;
        auto operator<=>(const MeshWindParameters &) const = default;
    };

    /** @brief 放置所属风场组件的本地端点数组及当前区段的枝条索引范围。偏移相对 EBX 数据段。 */
    struct WindBranchSource {
        std::string asset, field_120;
        std::size_t component = 0, offset = 0, rows = 0;
        /// @brief 每行四个 16 位分量按原生顺序打包后的摘要，不代表已提交 GPU。
        std::string upload_sha256;
        MeshWindParameters wind;
        /// @brief 按原生行序打包的四通道半精度端点，含零号保留行。
        std::vector<std::uint16_t> endpoints;
        std::size_t indexed_vertices = 0, outside = 0;
        std::uint32_t max_index = 0;
        auto operator<=>(const WindBranchSource &) const = default;
    };

    /** @brief 当前 LOD 区段的前向类别成员关系和原始编译材质键。 */
    struct MeshSectionSource {
        /// @brief 实体 +464 或发射器图 +296 按 LOD 区段提供的编译键，同时选择技术和原始参数组。
        std::optional<std::uint64_t> emitter_compiled_key;
        /// @brief 网格声明及实际放置的条件，奇异变换不提供镜像条件。
        MeshShaderConditions conditions;
        /// @brief 来自放置所属组件或原生默认提供方的 ColorIntensity，缺失时不从场景光源倒推。
        std::optional<FixtureEmission> fixture_emission;
        /// @brief 只传给相应放置的表面，缺席时不假设存在上游画布。
        std::shared_ptr<const DisplayConnection> display_connection;
        /// @brief 只按当前模型组的显式成员绑定，独立网格不按名称推断。
        std::optional<WindBranchSource> wind_branches;
        /// @brief 通过物理声明校验的表面与深度软件流。几何变体共享原始字节，不共享实例变换。
        std::shared_ptr<const material::VertexMaterialInputs> stream_inputs;
        /// @brief MeshSet 部件原始变换按行打包，每项三行，末尾附部件数。仅矩阵索引程序使用。
        std::shared_ptr<const std::vector<std::uint8_t>> part_transforms;
        bool surface = false;
        /// @brief 原始 LOD 第 1 类成员。区段是否可绘制仍需结合所选技术核对。
        bool category_one = false;
        /// @brief 当前绑定中已有同槽、同变体策略的只读透明表面。
        bool transparent_peer = false;
        bool depth = false;
        /// @brief LOD 第 4 类成员，允许与表面或相机深度共用区段。
        bool shadow = false;
        bool additive_variation = false;
        std::uint16_t original_material = 0;
        std::uint64_t compiled_key = 0;
        /// @brief 仅场景参考态使用。按原始顶点序号保存禁用关节的 UInt8 权重和。
        std::vector<std::uint8_t> inactive_joint_weights;
        /// @brief 原生 t1 Half4 与几何位置来自同一物理流。
        bool software_half_position = false;
        /// @brief 植被使用独立的 0x1f 风权重流，深度与表面声明中的位置不同。
        bool software_plant_surface = false;
        bool software_plant_depth = false;
        /// @brief 静态叶片的紧凑位置、法线和 UV 深度流。
        bool software_static_leaf_depth = false;
        /// @brief 风动分层材质的 Half4 位置和 UNORM8 颜色深度流。
        bool software_wind_layer_depth = false;
        /// @brief 风动深度流附带两组 Half2 UV。
        bool software_wind_layer_mask_depth = false;
        /// @brief 无部件深度区段从第三个流读取第一组 Half2，按排列决定是否还取第四个流。
        bool software_shifted_uv = false;
        bool software_shifted_dual_uv = false;
        /// @brief 独立深度布局的 t2 为逐顶点部件号，不是表面法线。
        bool software_part_depth = false;
        /// @brief 部件深度 t3 提供归一化颜色，程序分别读取旋转权重或损伤门控。
        bool software_depth_color = false;
        /// @brief 无部件旋转深度程序的 t1 Half4 位置和 t2 RGBA8 旋转权重。
        bool software_static_rotor_depth = false;
        /// @brief 载具部件的颜色后依次为 t4、t5 两组 Half2 纹理坐标。
        bool software_vehicle_depth = false;
        /// @brief 无上一帧位置流的双组权重面部布局，t3、t4 为独立切线和副切线。
        bool software_face = false;
        /// @brief 深度排列 t2 为四个 16 位骨骼索引，t3 为四个归一化字节权重。
        bool software_skin_depth = false;
        /// @brief 四权重风场深度区段在索引权重之后另有颜色和 Half4 法线。
        bool software_skin_wind_depth = false;
        /// @brief 四权重独立阴影区段的 t4 声明已与原始 Half2 UV 对齐。
        bool software_skin_shadow_uv = false;
        /// @brief 独立人物遮罩深度的两个 Half2 纹理坐标紧随蒙皮影响流。
        bool software_character_mask_uv = false;
        /// @brief 第一人称手臂深度的八权重流后跟一路 Half2。
        bool software_arm_mask_uv = false;
        /// @brief 四或八权重发片的精简深度布局包含独立 Float2 UV。
        bool software_card_float_uv = false;
        /// @brief 带风场的手臂遮罩在颜色和法线流后读取 Half2。
        bool software_arm_wind_mask_uv = false;
        /// @brief 独立人物深度含单独的选择字节流，随后为两路 Half2。
        bool software_character_selector_uv = false;
        /// @brief 徽章深度使用 UNORM8 颜色的蓝通道选择原始覆盖层，随后两路为 Half2。
        bool software_patch_depth = false;
        /// @brief 两组 ushort4 索引及两组 UNORM8 权重的深度声明。
        bool software_eight_depth = false;
        /// @brief 有两组深度流，但声明最多四个影响且第二组权重全零。
        bool software_padded_depth = false;
        /// @brief 角色表面使用两组四权重和 Half4 位置。
        bool software_eight_surface = false;
        /// @brief 表面四权重排列按 t10 和 t12 取索引、权重。
        bool software_skin_surface = false;
        /// @brief 部件号在 t2，UV 在 t4。t3 未被当前深度入口读取。
        bool software_part_uv4 = false;
        /// @brief 独立遮罩深度使用 t2 或带部件号时的 t3，必须与物理 Half2 UV0 一致。
        bool software_depth_uv = false;
        /// @brief 双坐标深度在主 UV 后还声明了 UV1，实际 Half2 流由准备阶段复核。
        bool software_dual_depth_uv = false;
        /// @brief 图集深度记录按 t2 法线、t3 主 UV、t4 选择坐标组织。
        bool software_atlas_depth = false;
        /// @brief 原生 t1 Float3 与几何位置来自同一物理流。
        bool software_float_position = false;
    };
    /// @brief 仅为独立相机深度寻找同原始槽、同变体策略的唯一类别一表面。返回值借用 sections。
    const MeshSectionSource *depth_surface_peer(
        const MeshSectionSource &source, std::span<const MeshSectionSource> sections);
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
        const ClothReference *cloth = nullptr,
        const Body *mesh_asset = nullptr);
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
