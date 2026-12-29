#pragma once

#include "content.hpp"

namespace qcodex::asset_readers::frostbite {
    inline constexpr std::string_view mesh_asset_types[]{"native:frostbite:ebx:cc41fdfcd8915c98754c51b3d1f641e0",
        "native:frostbite:ebx:e5e20ea976161ff2907a08019229a64d",
        "native:frostbite:ebx:ece52a9517fd5861e538557f91e125b7"};
    inline constexpr std::string_view texture_asset_type = "native:frostbite:ebx:de33c1eee842b5cfce15c428de4d2f08";
    inline constexpr std::string_view atlas_texture_asset_type =
        "native:frostbite:ebx:188554abc4e5c2ce6fd11753d76efae3";
    inline constexpr std::string_view ies_asset_type = "native:frostbite:ebx:8593b3ae92b6d20674b6e3e9c59382c0";
    inline constexpr std::string_view texture_array_asset_type =
        "native:frostbite:ebx:b5d3ac1cade0b933f8e93b03ab3a6347";
    /// @brief 具有独立编译键的原始海洋对象。字段 2e15621f 的偏移从对象起点计算。
    inline bool ocean_layout(std::string_view type, std::string_view signature) {
        return type == "fc690bae072274d88230fcd467a592cf" && signature == "d18bbb1d";
    }
    // 50b83d4..8458、5f1060e..66d。位 2 为混合水体，位 1 为同通道运动，位 0 为泡沫。
    inline constexpr std::array<std::uint64_t, 8> ocean_techniques{0xe5112a3f78f59832ull,
        0x91a63868c6d4ef9aull,
        0x6dc339ad0e22da7bull,
        0x01bd0a6fcf761adfull,
        0x46942da49eca44deull,
        0x12ca899908ba9d03ull,
        0x674e7357ef13e987ull,
        0xbd7eaa5524a99175ull};
    // f5ab2e 置混合枚举为 1。819cba2、819cbdf 的 +b2、+d3 均为零。实际配置可覆盖。
    inline constexpr std::uint64_t ocean_construction_index = 4;

    /** @brief 原生海洋对象按 5c6f81e 配置初值选择的 WaterTree 输入。保留原始偏移供数据查看定位。 */
    struct OceanSource {
        static constexpr std::size_t settings_index = 2;
        static constexpr std::size_t key_offset = 344;
        static constexpr std::size_t overlap_offset = 638;
        static constexpr std::size_t overlap_scale = 192;
        static constexpr std::size_t overlap_shear = 468;
        static constexpr std::size_t overlap_angle = 544;
        static constexpr std::size_t simulation_offset = 621 + settings_index;
        static constexpr std::size_t resolution_offset = 360 + 12;
        std::uint64_t key = 0;
        std::uint32_t region_count = 0;
        std::uint32_t subdivision_mode = 0;
        bool simulation_requested = false;
        bool advection_requested = false;
    };
    /** @brief 场景原始 24 字节连接的来源和目标，位置相对所属 EBX 正文。 */
    struct OceanCascadeLink {
        std::size_t field;
        std::size_t slot;
    };

    /** @brief 水面静态单位块。各边组合在索引表内等距排列，远景面另占末尾 30 项。 */
    struct OceanPatch {
        static constexpr unsigned block_indices = 1536, far_offset = 25 * block_indices;
        std::array<std::array<float, 4>, 293> vertices;
        std::array<std::uint32_t, far_offset + 30> indices;
        /// @brief 不含尾部退化三角形的实际索引数量，不改变 GPU 的绘制跨度。
        std::array<unsigned, 25> used_indices;
    };
    /// @brief 借用按构造顺序生成的不可变几何表。
    const OceanPatch &ocean_patch();

    /// @brief 蓝图根。成员组和实际资源由 EBX 内部引用及导入表确定。
    inline constexpr auto object_blueprint_type = "native:frostbite:ebx:105645bf1fdd27373f1752f05b965a84";
    struct Ebx;
    /// @brief 只从已核验容器的连接表读取四个水面级联键，保留同槽多条声明。
    bool ocean_cascade_links(const Ebx &, std::vector<OceanCascadeLink> &, diagnostics::Failure &);
    /** @brief 水面级联的作者值。启用开关和水平位移参数可被实例属性覆盖。 */
    struct OceanCascadeSource {
        float tile_size = 0;
        float horizontal_amplitude = 0;
        /// @brief T+8、c、1c 的作者缺省值，控制泡沫随秒数衰减、起始阈值和幅度分母。
        float foam_half_life = 0, foam_threshold = 0, foam_divisor = 0;
        /// @brief 仅在 S+11b 选择波厚变体时消费 S+110。
        float thickness_scale = 0;
        bool wave_thickness = false;
        /// @brief D+10c 的构造选择和 CPU 波谱实际采用的边长。
        std::uint32_t resolution = 0, cpu_resolution = 0;
        /// @brief D+20 的方向曲线，按原生四通道布局保存。
        std::array<float, 52> curve{};
        std::uint32_t point_count = 0;
        float amplitude = 0, direction_degrees = 0, speed = 0, damping = 0, cutoff = 0;
        bool enabled = false;
    };
    /** @brief 作者参数生成的初始频谱统计，能量按复振幅模平方累计。 */
    struct OceanSpectrumSummary {
        std::uint64_t nonzero = 0, peak_index = 0;
        double energy = 0, peak_energy = 0;
        float max_omega = 0, max_inverse_k = 0;
    };
    /// @brief 按行计算初始谱，仅成功时发布统计。场景可同时取得按行排列的复数振幅。
    bool ocean_initial_spectrum(const OceanCascadeSource &,
        std::stop_token,
        OceanSpectrumSummary &,
        diagnostics::Failure &,
        std::vector<std::array<float, 2>> *amplitudes = nullptr);
    /// @brief 核验水面级联实体布局并读取未覆盖的原始参数。
    bool ocean_cascade_source(const Ebx &, std::size_t object, OceanCascadeSource &, diagnostics::Failure &);
    /// @brief 按 EBXD 对象起点读取海洋构造字段与分区数组，不使用运行时对象的偏移读取磁盘。
    bool ocean_source(const Ebx &, std::size_t object, OceanSource &, diagnostics::Failure &);

    /// @brief 原反射体立方图像的 EBX 资源引用类型。
    inline constexpr std::string_view reflection_volume_texture_asset_type =
        "native:frostbite:ebx:e834cfc0ad96fc31d1aacd5e7775ebe4";
    /// @brief 反射组件原字段 78b3e11a 引用的 rveg/ 原始数据类型。
    inline constexpr std::string_view reflection_volume_data_asset_type =
        "native:frostbite:ebx:d8f5b676ba99d1e84819bef2845be659";
    /// @brief 原生实体工厂区分局部盒体、局部球体和远景。后两者字段布局相同。
    enum class ReflectionVolumeKind {
        box,
        sphere,
        distant
    };
    /** @brief 原生反射组件布局。字段偏移以 EBX 对象起点为基准。 */
    struct ReflectionVolumeLayout {
        ReflectionVolumeKind kind;
        std::size_t data_offset, texture_offset, mode_offset, field_159eebcb;
    };
    /** @brief 按类型和签名选择反射组件字段偏移。 */
    inline const ReflectionVolumeLayout *reflection_volume_layout(std::string_view type, std::string_view signature) {
        static constexpr ReflectionVolumeLayout box{ReflectionVolumeKind::box, 144, 152, 176, 180};
        static constexpr ReflectionVolumeLayout sphere{ReflectionVolumeKind::sphere, 120, 112, 128, 172};
        static constexpr ReflectionVolumeLayout distant{ReflectionVolumeKind::distant, 120, 112, 128, 172};
        if (type == "a38e135c94fefdc2bfe17649b5a63b47" && signature == "aacb792e") {
            return &box;
        }
        if (type == "a0d015ecd887a46ce83887a88071e18f" && signature == "c764b3fd") {
            return &sphere;
        }
        if (type == "fe9e7b5ff23a0c69b1b18217c9a5b661" && signature == "2b04d010") {
            return &distant;
        }
        return nullptr;
    }
    /** @brief 27309814 的 LocalIBLMode 枚举名称，未知值仍按原始整数报告。 */
    inline std::string_view reflection_mode_name(std::uint32_t mode) {
        constexpr std::string_view names[]{"LocalIBLMode_Static", "LocalIBLMode_Dynamic", "LocalIBLMode_Baked"};
        return mode < std::size(names) ? names[mode] : "unknown";
    }
    inline constexpr std::string_view texture_asset_types[]{
        texture_asset_type, texture_array_asset_type, reflection_volume_texture_asset_type};
    inline constexpr std::string_view skeleton_asset_type = "native:frostbite:ebx:83ef3aa41f0c43ee708517f5768a1b34";
    inline constexpr std::string_view model_bundle_type = "native:frostbite:ebx:ce02ce54721d0cac107ee516dbe1e749";
    inline constexpr std::string_view character_asset_type = "native:frostbite:ebx:ec805a46deac2af46bef54304db880fd";
    inline constexpr std::string_view equipment_asset_type = "native:frostbite:ebx:1ca878a81442c94976044edd06b9ed86";
    inline constexpr std::string_view vehicle_blueprint_type = "native:frostbite:ebx:88a0c7301d85d88a8e017d438f60302e";
    /// @brief 载具模型组件引用的原始模型定义。
    inline constexpr std::string_view vehicle_model_definition_type =
        "native:frostbite:ebx:eb8a8ed2b9016705dd720bed201f5a9a";
    /// @brief 原载具模型变体帧所用的物理资产声明。
    inline constexpr std::string_view vehicle_physics_asset_type =
        "native:frostbite:ebx:b76c36a59d5fb15381e91742f577b041";
    /// @brief 载具模型组件引用的原始着色参数集合。
    inline constexpr std::string_view shader_parameter_collection_type =
        "native:frostbite:ebx:6a83dc8d6879b5c1ff56e7edc9f1f508";
    /** @brief 同一 EBX 集合中可被外部模型组件引用的原始参数记录。 */
    struct ShaderParameterMember {
        static constexpr std::string_view type = "9b4e8b228ad50841468d6003d19b9d62";
        static constexpr std::string_view signature = "37622df0";
        static constexpr std::size_t default_offset = 24, slot_offset = 40, parameter_offset = 48;
    };
    /// @brief 载具模型定义及着色参数集合共用的原始槽资产。
    inline constexpr std::string_view vehicle_model_slot_type = "native:frostbite:ebx:bae6994ffb132ece40717bf784ce1f77";
    /// @brief 载具表现组件引用的原表现代理。
    inline constexpr std::string_view vehicle_presentation_proxy_type =
        "native:frostbite:ebx:b31f683888229c58c6298d5d1153932b";
    /// @brief 表现代理选中的原表达式图资产。
    inline constexpr std::string_view presentation_expression_type =
        "native:frostbite:ebx:0289d1c78928a45489e2d30978a602a2";
    /// @brief 原载具运动组件选择的状态机资产。
    inline constexpr std::string_view vehicle_motion_machine_type =
        "native:frostbite:ebx:6990d92ba4dba5b01e90ef5b16d591ba";
    /// @brief 原运动状态引用的模拟控制器资产。
    inline constexpr std::string_view vehicle_motion_controller_type =
        "native:frostbite:ebx:26438cefe3c938c7df28a8e44be5484a";
    /// @brief 模拟控制器引用的原表达式图资产。
    inline constexpr std::string_view simulation_expression_type =
        "native:frostbite:ebx:e52f2c6968be6a6ba6ab0bcbd19fd6d9";
    /// @brief 表达式图实际引用的 SerializedExpressionNodeGraph 资源。
    inline constexpr std::string_view expression_program_type = "native:frostbite:res:7dd4cc89";

    /** @brief 载具组件组、原表现组件及其表现代理的磁盘布局。 */
    struct VehiclePresentationComponent {
        static constexpr std::string_view group_type = "e510fb4aac74d4162be2efc5a078cda8";
        static constexpr std::string_view group_signature = "779245d2";
        static constexpr std::string_view type = "f2b7af92d7ed596cb1b41d55270872cd";
        static constexpr std::string_view signature = "ca8cef26";
        static constexpr std::string_view proxy_signature = "acb0d849";
        static constexpr std::string_view graph_signature = "10dcaa02";
        static constexpr std::size_t members = 96, proxy = 120, graph = 224;
    };

    /** @brief 已核验的载具实体和原模型组件的磁盘布局。 */
    struct VehicleModelComponent {
        static constexpr std::string_view entity_type = "aafd391be39565c4c24306f97c377628";
        // MP EBX 实际序列化签名与运行时类型表不同，按源实体核验。
        static constexpr std::string_view entity_signature = "c2362510";
        static constexpr std::string_view type = "57a7a532547aa6d8f3fbaf0fc41b17d9";
        static constexpr std::string_view signature = "054551ce";
        static constexpr std::size_t components_offset = 96, model_offset = 312, shader_parameters_offset = 320;
    };
    /** @brief 人物、装备及载具共用的模型定义。偏移按原生字段哈希核对，均相对所属 EBX 对象。 */
    struct ModelDefinitionLayout {
        static constexpr std::string_view signature = "861d84a7";
        static constexpr std::string_view slot_signature = "fa841d7c";
        static constexpr std::string_view variant_signature = "4ba6c741";
        static constexpr std::size_t variants = 40;         // c3819e9c
        static constexpr std::size_t conditions = 56;       // 17fbd7ac
        static constexpr std::size_t unlock = 72;           // 7085d5e0
        static constexpr std::size_t third_person = 96;     // c395eddb
        static constexpr std::size_t high_definition = 152; // e93d55a8
        static constexpr std::size_t cases = 112;           // 4d4c592c
    };
    /** @brief 磁盘模型变体中的原始关节状态组、作用域及状态行布局。 */
    struct VehicleBoneStateLayout {
        static constexpr std::size_t groups = 80; // 8a84f5cc
        static constexpr std::string_view group_type = "b27af84ceac8df047b2ef346e3844441";
        static constexpr std::string_view group_signature = "4fb53121";
        static constexpr std::size_t bindings = 24, skeleton_id = 104, skeleton = 112;
        static constexpr std::string_view binding_type = "2d7bfd18893897445b97ea475575e2a8";
        static constexpr std::string_view binding_signature = "7eb8fd7a";
        static constexpr std::size_t gameplay_bone = 32, states = 40;
        static constexpr std::string_view state_type = "34e478dcb9f6df9af8f0a80411c914e1";
        static constexpr std::string_view state_signature = "fb534ae3";
        static constexpr std::size_t relative_joint = 40, threshold = 44, flags = 48, state_bytes = 50;
    };
    inline constexpr std::string_view aftermath_asset_type = "native:frostbite:ebx:aab603d946eb0a72a3b2ff73c3367b46";
    /** @brief 核验 Enlighten 着色数据库根对象并读取 RES 键及记录数。 */
    bool enlighten_shader_reference(
        const struct Ebx &, std::size_t, std::string &, std::uint32_t &, diagnostics::Failure &);
    inline constexpr std::string_view enlighten_shader_asset_type =
        "native:frostbite:ebx:4351ffa3c9ee080f65d544ff3d9124f2";
    inline constexpr std::string_view enlighten_asset_type = "native:frostbite:ebx:9e36ed46b4cded79b73ec0be2e1808ea";
    /// @brief 原 RendExportedSettings 根资产，用于查看光照排列引用的原始设置。
    inline constexpr std::string_view render_exported_settings_type =
        "native:frostbite:ebx:276227182767b56f608d1ec3e90a55ca";

    inline constexpr auto object_variation_type = "native:frostbite:ebx:235f2a9c2c2819d359772c072bc47082";
    inline constexpr auto mesh_variation_database_type = "native:frostbite:ebx:2efc3d4a4a26ebf0dc11859c3bc1f373";

    /// @brief 通过原始资产入口启用 RFL2 字段视图的根类型。
    bool rfl2_record_type(std::string_view type);

    /// @brief 读取同安装的共享盘面描述并投影原始字段与可核验的引用。
    bool read_rfl2_record(
        ContentRead &, const asset::AssetRef &, const struct Ebx &, asset::DataValue &, diagnostics::Failure &);

    /// @brief 原始数组起点及元素数，非空数组的 declaration 借用实际 EBXX 表。
    struct EbxArrayExtent {
        std::size_t start = 0;
        std::uint32_t count = 0;
        View declaration;
    };

    /** @brief EBX 磁盘对象和 EFIX 声明。借用 Body 的原始解压字节。 */
    struct Ebx {
        View bytes, file_guid, types, signatures, objects, pointers, resources, imports, import_offsets, type_offsets;
        View arrays, boxes;
        std::uint32_t data_end = 0, exported_count = 0, fix_at = 0, fix_end = 0, xx_end = 0;

        bool parse(View, diagnostics::Failure &);
        std::size_t object(std::size_t index) const;
        std::string type(std::size_t object_at) const;
        std::string signature(std::size_t object_at) const;
        /// @brief 按类型与签名核验 MeshAsset 的资源、材质槽和 Enlighten 基类字段布局。
        bool mesh_layout(std::size_t object_at) const;
        bool registered(View table, std::size_t field) const;
        bool array_extent(std::size_t field, EbxArrayExtent &, diagnostics::Failure &) const;
        bool array(std::size_t field, std::size_t stride, View &, diagnostics::Failure &) const;
        bool string(std::size_t field, std::string_view &, diagnostics::Failure &) const;
        bool internal(std::size_t field, std::size_t &, diagnostics::Failure &) const;
        bool external(std::size_t field, View &, diagnostics::Failure &) const;
        bool export_object(View guid, std::size_t &, diagnostics::Failure &) const;
        bool resource(std::size_t field, std::string &, diagnostics::Failure &) const;
    };

    /// @brief 27309814 中以 +136 指向 MeshAsset 的矩阵部件组。
    inline bool matrix_part_group(std::string_view type, std::string_view signature) {
        return type == "c6bbdda81dc3cb24759ffacff6b35ea1" && signature == "eba48ac6";
    }

    /** @brief 27309814 的模型组 +96 只跟随本地风场组件，核对其端点表与各软件顶点流的关系。 */
    bool wind_branch_sources(ContentRead &content,
        const asset::AssetRef &group,
        const Ebx &ebx,
        std::size_t object,
        const asset::ModelGeometry &geometry,
        std::vector<MeshSectionSource> &sections,
        diagnostics::Failure &failure);

    /// @brief 静态视觉环境预设，必须由源引用或世界成员明确指定。
    inline constexpr std::string_view visual_environment_type = "native:frostbite:ebx:aee1eea628afc38fe224e3fdd35d126a";
    /// @brief 读取显式依赖并复核预设的原始身份。
    bool read_visual_environment(
        ContentRead &, const asset::AssetRef &, asset::ProviderPayload &, diagnostics::Failure &);
    /// @brief 核对 EffectBase 及其成员组，返回借用原始 EBX 的八字节引用数组。
    bool effect_members(const Ebx &, std::size_t, View &, diagnostics::Failure &);

    /// @brief 借用实体或发射器图中的网格导出身份与区段参数键。空目标表示非网格路径。
    struct EmitterMesh {
        View target, keys;
        bool entity_mesh = false, entity_keys = false;
    };
    /// @brief 选择直接发射器的网格与参数表，两者的来源分别核验。
    bool emitter_mesh(const Ebx &, std::size_t, const Ebx &, std::size_t, EmitterMesh &, diagnostics::Failure &);
    /// @brief 各 LOD 在扁平区段键表中的起点和对应网格程序键。
    struct EmitterSections {
        std::array<std::size_t, 6> starts{};
        std::vector<MeshSectionSource> sections;
    };
    /// @brief 读取全部 LOD 的原始网格区段键，顺序与发射器参数表一致。
    bool emitter_mesh_sections(const Body &, EmitterSections &, diagnostics::Failure &);

    /** @brief 图设置及实体覆盖选出的四档秒数。连续发射时保留原始负持续时间。 */
    struct EmitterTiming {
        std::size_t settings = 0;
        std::uint32_t mode = 0;
        std::array<float, 4> duration{}, lifetime{};
    };

    /// @brief 核验设置类型并读取每档时长及存活期，成功时输出有效。
    bool emitter_timing(const Ebx &graph,
        std::size_t object,
        const Ebx &effect,
        std::size_t entity,
        EmitterTiming &timing,
        diagnostics::Failure &failure);

    /** @brief 27309814 发射器 t4 的连续参数区，不含外部向量槽和运行时属性。 */
    struct EmitterParameters {
        Bytes packed;
        std::size_t count = 0, matched = 0, unmatched = 0, normalized = 0, cross_type = 0;
    };

    /// @brief 按图声明及实体覆盖顺序准备 +416 起的参数，来源追踪仅在请求时生成。仅成功时使用输出。
    bool emitter_parameters(const Ebx &,
        std::size_t,
        const Ebx &,
        std::size_t,
        EmitterParameters &,
        diagnostics::Failure &,
        std::string *initial = nullptr,
        std::string *bindings = nullptr);

    /// @brief 准备地图成员的四档时钟、参数及两阶段摘要。仅成功时使用输出，前三行由摆放实例替换。
    bool world_emitter_clock(const Ebx &graph,
        std::size_t object,
        const Ebx &effect,
        std::size_t entity,
        std::uint32_t member,
        const EmitterParameters &params,
        const std::pair<std::string, std::string> &programs,
        Bytes &clock,
        diagnostics::Failure &failure);

    /// @brief 核对原始发射器图的模拟或生成阶段、计算着色器及调度宽度。仅成功时使用输出。
    bool emitter_stage(ContentRead &,
        const asset::AssetRef &,
        const Ebx &,
        std::size_t,
        bool,
        EmitterProgram &,
        diagnostics::Failure &);

    /// @brief 借用预设的散射和全局风组件，允许不同成员分别提供。准备结束前必须保留原 EBX。
    struct VisualEnvironmentInputs {
        struct Component {
            const Ebx *ebx = nullptr;
            std::size_t offset = 0;
            std::size_t member = 0;
            bool ambiguous = false;
        };
        Component scattering, wind, character, global_color, effects;

        /// @brief 按原生类型收集组件，同一组件的重复引用只计一次。
        void collect(const Ebx &, std::size_t component, std::size_t member);
        /// @brief 核验唯一来源并准备静态环境参数，不求值运行时预设混合。
        bool prepare(asset::ProviderPayload &, diagnostics::Failure &) const;
    };

    /** @brief 取得已核验图节点实际引用的编译资源字段。没有已识别的原始字段时输出空值。 */
    bool expression_program_field(const Ebx &, std::size_t, std::optional<std::size_t> &, diagnostics::Failure &);

    bool model_type(std::string_view);
    bool image_type(std::string_view);
    /** @brief 上层模型定义引用的部件记录，保留原始槽序与绑定记录号。 */
    struct ModelBundlePart {
        std::size_t member, part, controller_field, mesh_field, material_variation_field, deformations_field,
            cloth_field, skin_overrides_field;
        std::uint32_t binding;
    };
    bool model_bundle_parts(const Ebx &, std::vector<ModelBundlePart> &, diagnostics::Failure &);
    /** @brief 面部姿态集对应的包内网格部件、左右主骨编号和 61..64 左右交替的单轴角度（度）。 */
    struct FaceEyeBinding {
        std::size_t member, part;
        std::array<std::uint32_t, 2> joints;
        /// @brief 姿态 43..50 的原始 XYZW 加性增量，保留源精度。
        std::array<std::array<float, 4>, 8> rotation_deltas;
        std::array<float, 8> degrees;
        bool high_definition = false;
    };
    /** @brief 按原始姿态集与基础姿态解析眼部增量，并交叉核对皮肤绑定。仅成功时写入输出。 */
    bool face_eye_binding(const Ebx &poses,
        std::size_t set,
        const Ebx &base,
        std::size_t rest,
        const Ebx &bundle,
        std::span<const ModelBundlePart> parts,
        FaceEyeBinding &output,
        diagnostics::Failure &failure);

    /// @brief 面部图原始输出顺序为 43..50、300..301、406..411。各部件按名称独立定位 PSD 曲线。
    inline constexpr std::array<std::string_view, 16> eye_pose_names{"NL_61_100",
        "NR_61_100",
        "NL_62_100",
        "NR_62_100",
        "NL_63_100",
        "NR_63_100",
        "NL_64_100",
        "NR_64_100",
        "NL_61_100__NL_63_100",
        "NR_61_100__NR_63_100",
        "NL_61_100__NL_64_100",
        "NR_61_100__NR_64_100",
        "NL_62_100__NL_63_100",
        "NR_62_100__NR_63_100",
        "NL_62_100__NL_64_100",
        "NR_62_100__NR_64_100"};
    /// @brief 前八项参与眼球骨骼和表面变形，后八项只参与高清表面修正。
    using EyeSurfaceWeights = std::array<float, eye_pose_names.size()>;

    /** @brief 以原生 103..106 通道值求出左右眼局部旋转。成功时写入对应主骨变换及表面姿态权重。 */
    bool face_eye_motion(const FaceEyeBinding &eyes,
        const std::array<float, 4> &channels,
        MeshReferenceTransforms &motion,
        EyeSurfaceWeights &pose_weights,
        diagnostics::Failure &failure);
    /// @brief 读取高清 LOD0 主 PSD 的眼部单轴和双轴通道，按 GPU 变形映射展开为蒙皮前米制位置增量。
    bool eye_surface_offsets(const Ebx &,
        std::size_t,
        View,
        View,
        const EyeSurfaceWeights &,
        std::vector<asset::Vec3> &,
        diagnostics::Failure &);
    inline constexpr std::size_t bind_override_bytes = 96;
    /** @brief 读取部件声明的 96 字节绑定覆盖项，认证 EBXX 数组及其实际元素类型。输出借用 EBX。 */
    bool model_bundle_skin_overrides(const Ebx &, const ModelBundlePart &, View &, diagnostics::Failure &);
    /** @brief Aftermath 部件按原始顺序保存的 48 字节行、UInt32 索引和 16 字节 GUID 表。借用 EBX。 */
    struct AftermathParts {
        static constexpr std::size_t row_bytes = 48;
        View rows, indices, guids;
    };
    /** @brief 核对原始部件声明、前 12 个 binary16 分量和每个行索引；GUID 保持其原始身份。 */
    bool aftermath_parts(const Ebx &, std::size_t, AftermathParts &, diagnostics::Failure &, std::stop_token);
    bool skeleton_data(const Ebx &, std::size_t object, asset::SkeletonData &, diagnostics::Failure &, std::stop_token);
    /** @brief 原始参考姿态、可选局部运动及对应主骨蒙皮矩阵。 */
    struct CharacterBindPose {
        MeshReferenceTransforms palette;
        std::vector<asset::SceneTransform> worlds;
        /// @brief 局部运动求值后的骨架坐标。空值时主骨使用 worlds。
        std::vector<asset::SceneTransform> posed_worlds;
    };
    /** @brief 从原始骨架及部件声明重算主绑定矩阵。仅发布可核验匹配逆绑定的编号。 */
    bool skeleton_bind_pose(const Ebx &,
        std::size_t object,
        View part_overrides,
        CharacterBindPose &,
        diagnostics::Failure &,
        std::stop_token,
        const MeshReferenceTransforms *local_motion = nullptr,
        std::span<const std::uint32_t> eye_joints = {});
    /** @brief 解析 Renderbones 的原始父链、局部矩阵和绑定矩阵，按文件顺序输出参考蒙皮矩阵。 */
    bool render_bones_bind_pose(const Ebx &,
        std::size_t object,
        const CharacterBindPose &,
        std::vector<asset::SceneTransform> &,
        std::vector<std::uint16_t> &inactive_joints,
        diagnostics::Failure &,
        std::stop_token,
        std::vector<std::uint16_t> *primary_ancestors = nullptr);
    /// @brief 沿蒙皮网格的原始 Renderbones 引用取得中立姿态及首个主骨架祖先。
    bool mesh_animation_bones(ContentRead &,
        const Body &,
        const CharacterBindPose &,
        std::vector<asset::SceneTransform> &,
        std::vector<std::uint16_t> &,
        diagnostics::Failure &);
    /** @brief 模型变体的原始附件矩阵，以及原始骨架声明映射到的关节。 */
    struct EquipmentAttachment {
        std::uint32_t joint;
        asset::SceneTransform offset;
        /// @brief 原始变体关节记录消费了同一个偏移，蒙皮部件无需重复放置。
        bool used_in_pose = false;
    };
    /** @brief 从装备定义的原始局部姿态、实际变体条件与绑定骨架生成参考姿态矩阵。 */
    bool equipment_pose(const Ebx &definition,
        std::size_t definition_root,
        const Ebx &skeleton,
        std::size_t skeleton_root,
        std::span<const std::size_t> variants,
        std::map<std::size_t, EquipmentAttachment> &attachments,
        MeshReferenceTransforms &,
        diagnostics::Failure &,
        std::stop_token);
    /** @brief 解析网格图中明确声明的骨架引用，保留节点与主蒙皮 palette 的诊断。 */
    bool mesh_graph_skeleton(ContentRead &, const Body &, asset::ModelGeometry &, diagnostics::Failure &);
    inline constexpr auto scatter_asset_type = "native:frostbite:ebx:c18f173020880a200a07cc8a45202aa2";
    inline constexpr auto scatter_database_type = "native:frostbite:res:2ab067b5";

    /// @brief 同一散布类型在一个网格 LOD 中的原始材质区段。
    struct ScatterSection {
        std::uint32_t lod, section;
        std::uint64_t base_key, compiled_key;
    };

    /// @brief 顺序与瓦片实例类型号一致，变体选择量与散布材质加数分别保留。
    struct ScatterMesh {
        std::string path, guid, resource;
        /// @brief 记录末尾的原始类型 GUID，供 Aftermath 部件表引用，与网格文件 GUID 独立。
        std::string type_guid;
        std::uint32_t selector, sample_count;
        std::uint64_t material_offset;
        std::vector<ScatterSection> sections;
    };

    /** @brief 解析原始散布数据库，按文件 GUID 和资源引用核验各级网格。
     * @param[out] meshes 仅在整个数据库与网格引用核验通过后发布。
     */
    bool scatter_meshes(
        ContentRead &read, const Body &database, std::vector<ScatterMesh> &meshes, diagnostics::Failure &failure);

    /// @brief 原始散布类型和去重的编译材质技术。程序切片借用当前读取及材质包。
    struct ScatterSources {
        /// @brief 数据库 EBX 的完整来源，供散布网格和编译参数在同一包内重读。
        asset::AssetRef owner;
        std::vector<ScatterMesh> meshes;
        std::map<std::uint64_t, std::vector<ShaderSelection>> programs;
    };
    /** @brief 仅发布已核验的完整数据库及其区段程序，不产生可见实例。 */
    bool scatter_sources(ContentRead &,
        BundleMaterials &,
        const asset::AssetRef &,
        const Ebx &,
        std::size_t root,
        ScatterSources &,
        diagnostics::Failure &);

    bool payload_resource(ContentRead &, const Body &, std::string_view resource_type, Body &, diagnostics::Failure &);
}
