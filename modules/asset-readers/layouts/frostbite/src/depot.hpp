#pragma once

#include "content.hpp"

namespace qcodex::asset_readers::frostbite {
    struct Ebx;
    /// @brief 核验屏幕目标的根对象、原生资源引用与描述布局。
    bool display_descriptor(
        ContentRead &, const asset::AssetRef &, const Ebx &, std::size_t, DisplayDescriptor &, diagnostics::Failure &);
    /** @brief 从保留的原生 set0 字段与绑定表重建表面常量。仅接受不参与排列选择的已核验浮点字段。 */
    bool rebind_surface(const asset::ProviderPayload &,
        const material::InstanceDesc &original,
        const material::InstanceDesc &requested,
        material::InstanceDesc &output,
        diagnostics::Failure &);

    /** @brief 一个原始编译键及所指的 descriptor 与参数正文。区间借用 Depot 正文。 */
    struct DepotEntry {
        std::uint64_t key = 0;
        std::size_t descriptor_offset = 0;
        View parameters;
    };

    /** @brief ShaderBlockDepot 的已核验目录、正文及重定位区。调用期不得释放原字节。 */
    struct DepotView {
        View body, table, relocations;
        bool parse(View, std::string_view resmeta, diagnostics::Failure &);
        bool entry(std::size_t ordinal, DepotEntry &, diagnostics::Failure &) const;
        std::size_t count() const {
            return table.size() / 16;
        }
    };

    /** @brief 参数的 16 字节原始头、计数／存在字段及值区间，均借用同一编译载荷。 */
    struct DepotParameter {
        View header, control, value;
        std::uint32_t type() const {
            return little<std::uint32_t>(header, 8);
        }
        std::uint64_t key() const {
            return little<std::uint64_t>(header, 0);
        }
    };

    /// @brief 将已选排列的材质表与原始载荷按完整身份连接，输出借用二者，仅在成功时有效。
    bool bind_material_parameters(const ExpressionShader &,
        std::span<const DepotParameter>,
        std::vector<MaterialBinding> &,
        diagnostics::Failure &);

    inline constexpr std::uint64_t global_color_collection = 0x5bc5eca6194a232c;
    /** @brief 读取已核验的集合声明与基础参数。未知集合返回空表，不尝试按名称推断。 */
    bool parameter_defaults(ContentRead &read,
        std::uint64_t key,
        const asset::AssetRef &owner,
        const ShaderResource *&table,
        std::vector<DepotParameter> &fields,
        diagnostics::Failure &failure);

    inline constexpr std::uint32_t depot_texture_parameter = 0xcc84d53d;

    /** @brief 遍历已经核验的编译参数记录。未知的原生类型保留具体失败原因。 */
    bool depot_parameters(View, std::vector<DepotParameter> &, diagnostics::Failure &);

    /** @brief 在原槽保存来源或适配缺口，其他读取失败传给调用方。 */
    bool record_section_material_failure(const asset::MeshData &,
        std::string_view mesh_name,
        std::uint64_t base_key,
        std::optional<std::uint64_t> selected_key,
        asset::AppearanceData &,
        diagnostics::Failure issue,
        diagnostics::Failure &);

    /** @brief 由原始模型槽绑定的履带相位。实际匹配的原生表面完成准备后设置 applied。 */
    struct TrackMaterialPhase {
        float value;
        bool applied = false;
    };

    /// @brief 按矩阵顶点程序的 t2、t8 或 t10 更新预览几何，供取景与可见性计算使用。
    bool apply_part_pose(asset::MeshData &, const MeshSectionSource &, std::size_t part_slot);

    /** @brief 在一次来源读取中准备原生编译材质，复用完整纹理引用和实际发生项。 */
    class BundleMaterials {
    public:
        /// @brief 表面选叶对相机深度的核验结论。仅对本次绑定成功且顶点流完整的区段有效。
        enum class CameraDepth {
            unverified,
            paired,
            /// @brief 只有只读深度的贴花技术，不参与独立透明深度区段配对。
            decal_only,
            transparent_only
        };

        BundleMaterials(ContentRead &content,
            const asset::ImageReadOptions &options,
            const asset::AssetRef &shader_scope,
            bool defer_terrain_pages = false)
            : content(content), options(options), shader_scope(shader_scope), defer_terrain_pages(defer_terrain_pages) {
        }
        /// @brief 准备材质并按选中的部件程序更新预览参考几何，保留原始软件流。
        bool bind(const asset::AssetRef &root,
            const asset::AssetRef &owner,
            std::uint64_t key,
            const MeshSectionSource &section,
            std::uint32_t mesh_index,
            asset::MeshData &,
            asset::AppearanceData &,
            diagnostics::Failure &,
            TrackMaterialPhase *track_phase = nullptr,
            bool require_slot_independent = false,
            CameraDepth *camera_depth = nullptr);
        /** @brief 按静态放置命中的网格、原生材质键和区段条件核对单方向视图的决策叶。
         * @param[out] supported 返回已核对单方向两阶段程序、输入绑定及软件流的网格序号。
         */
        bool lightmap_programs(const std::set<std::uint32_t> &meshes,
            asset::AppearanceData &,
            asset::SceneGeometry &,
            std::set<std::uint32_t> &supported,
            diagnostics::Failure &);
        /** @brief 在首次绑定区段前核验并登记一个原始角色徽章包。同一启用字段只接受一个包。 */
        bool add_character_patch(Body source, diagnostics::Failure &);
        /// @brief 按士兵表面参数图声明的标量身份保存本次场景读取的显式输入。
        bool add_character_scalar(std::string_view identity, float value, diagnostics::Failure &);
        /// @brief 发布前确认每个请求至少绑定到一个已选择表面的 set2。
        bool validate_character_scalars(diagnostics::Failure &) const;
        /** @brief 核对网格放置所属包的变体条目与原始材质槽；显式零值可沿实际图层父路径查找。独立观察未指定选择量时仅接受零项或唯一项。 */
        bool bind_placement(const asset::AssetRef &group,
            std::span<const asset::AssetRef *const> ancestors,
            const Ebx &,
            std::optional<std::uint32_t> requested_selector,
            std::string_view selector_asset,
            const MeshSectionSource &,
            std::uint32_t mesh_index,
            asset::MeshData &,
            asset::AppearanceData &,
            diagnostics::Failure &,
            CameraDepth *camera_depth = nullptr);
        /** @brief 从原始地图包的 Depot 及 ShaderState 解析水体或散布材质的技术。输出借用本次读取。 */
        bool map_programs(const asset::AssetRef &owner,
            std::uint64_t key,
            std::vector<ShaderSelection> &output,
            diagnostics::Failure &failure);
        /// @brief 从所选地图材质的 set0 读取 t32 起的连续纹理，保留原生 mip 并按外观表去重。
        bool map_surface_images(const asset::AssetRef &owner,
            std::uint64_t key,
            const ShaderSelection &,
            asset::AppearanceData &,
            std::span<std::uint32_t> indices,
            diagnostics::Failure &);
        /// @brief 多个效果成员共用一次网格绘制前，逐区段核验同包原文、技术记录和选叶一致性。
        bool verify_emitter_binding(const asset::AssetRef &first,
            std::uint64_t first_key,
            const asset::AssetRef &next,
            std::uint64_t next_key,
            const MeshShaderConditions &conditions,
            diagnostics::Failure &failure);
        /// @brief 按发射器编译键选技术并取原始组。字段数记录已读出的原始组，absent 单独标记缺失的 ShaderState 键。仅成功时可使用程序。
        bool emitter_programs(const asset::AssetRef &owner,
            std::uint64_t key,
            const MeshShaderConditions &conditions,
            std::vector<ShaderSelection> &programs,
            std::optional<std::size_t> &field_count,
            bool &absent,
            diagnostics::Failure &failure);
        /** @brief 读取同包编译键的原始参数。返回的字段借用本次读取持有的 Depot 正文。 */
        bool parameters(
            const asset::AssetRef &owner, std::uint64_t key, std::vector<DepotParameter> &, diagnostics::Failure &);
        /**
         * @brief 按同一原始排列和绑定准备可在工作台几何上检查的独立材质。
         * @param[out] prepared 确认原生排列并完成来源准备后写入；未匹配独立程序时保持原值。
         */
        bool standalone(const asset::AssetRef &depot,
            std::uint64_t key,
            std::span<const DepotParameter>,
            asset::AppearanceData &,
            asset::MaterialData &prepared,
            diagnostics::Failure &);

    private:
        /// @brief 由已选原生阶段共同决定的软件流读取方式。
        enum class MeshProgram {
            none,
            rigid_decal,
            static_decal,
            rigid_detail,
            static_detail,
            static_coating_array,
            rigid_coating_array,
            rigid_panel,
            static_panel,
            rigid_paint,
            static_paint,
            rigid_coating,
            static_coating,
            rigid_projected,
            static_projected,
            rigid_layered,
            weighted_layered,
            rigid_weighted_layered,
            scroll_mask,
            pool,
            glazed,
            projected_palette,
            constant_surface,
            uv_split,
            static_layered,
            static_layered_1,
            rigid_layered_mask,
            static_backdrop,
            static_tint,
            rigid_tint,
            skin_tint,
            water_screen,
            forward_opaque,
            gated_opaque,
            forward_effect,
            selector_alpha,
            rigid_glass,
            static_glass,
            pane,
            atlas,
            atlas_depth,
            static_layered_mask,
            static_weapon,
            skin_vehicle,
            skin_coating_array,
            wind_uv4,
            wind_layer_mask_depth,
            skin_layered,
            skin_uv4,
            skin_blade,
            static_height_layer,
            skin_weapon,
            skin_fiber,
            skin_face,
            skin_character,
            static_character,
            skin_decal,
            vehicle_shadow,
            part_vehicle_depth,
            skin_glass,
            skin_canopy,
            skin_meniscus,
            skin_visor,
            skin_gauges,
            skin_lens,
            static_lens,
            static_radial_glass,
            skin_depth,
            skin_eight_depth,
            static_depth,
            part_depth,
            static_mask_depth,
            part_mask_depth,
            part_mask_depth_uv4,
            rigid_layered_1,
            stem,
            leaf,
            stem_depth,
            leaf_depth,
            leaf_shadow,
            wind_cable,
            wind_cloth
        };
        /** @brief 共有材质结果及原始区段才会消费的顶点绑定要求。 */
        struct ProgramPreparation {
            bool key_absent = false;
            asset::MaterialData material;
            MeshProgram mesh_program = MeshProgram::none;
            CameraDepth camera_depth = CameraDepth::unverified;
        };
        /// @brief 同一编译键可能由不同职责的区段引用，执行准备与诊断按区段职责隔离。
        enum class SectionUsage {
            surface,
            depth,
            depth_shadow,
            shadow,
            auxiliary
        };
        bool prepare_program(const asset::AssetRef &depot,
            std::uint64_t key,
            std::span<const DepotParameter>,
            asset::AppearanceData &,
            SectionUsage,
            const MeshSectionSource &section,
            ProgramPreparation &,
            diagnostics::Failure &);
        using BundleIdentity = std::pair<std::filesystem::path, std::optional<std::string>>;
        using ExportIdentity = std::array<std::uint8_t, 32>;
        using TextureIdentity = std::pair<BundleIdentity, ExportIdentity>;
        using VariationKey = std::pair<ExportIdentity, std::uint32_t>;
        struct Variation {
            std::vector<std::array<std::uint8_t, 16>> slots;
            std::string asset_id;
            std::uint32_t row = 0;
            /// @brief 原始 1cd9194c 传入实例标志，不改变条目键或已声明材质槽。
            std::uint8_t instance_flag = 0;
            bool ambiguous = false;
        };
        using Variations = std::map<VariationKey, Variation>;
        struct Source {
            std::size_t body;
            View parameters;
            bool ambiguous = false;
        };
        struct PreparedMaterial {
            std::uint32_t index;
            MeshProgram mesh_program = MeshProgram::none;
            CameraDepth camera_depth = CameraDepth::unverified;
        };
        struct Bundle {
            std::vector<Body> bodies;
            std::map<std::uint64_t, Source> entries;
            std::map<std::tuple<std::uint64_t,
                         bool,
                         SectionUsage,
                         MeshShaderConditions,
                         std::optional<FixtureEmission>,
                         std::shared_ptr<const DisplayConnection>,
                         std::optional<WindBranchSource>>,
                PreparedMaterial>
                materials;
        };
        bool bundle(const asset::AssetRef &, Bundle *&, diagnostics::Failure &);
        static bool resolve(const Bundle &, std::uint64_t key, const Source *&, diagnostics::Failure &);
        bool variation_table(const asset::AssetRef &, const Variations *&, diagnostics::Failure &);
        /** @brief 按当前预览边长读取原始图像。需要隐式 LOD 的调用可保留所选级开始的原始 mip 链。 */
        bool images(const asset::AssetRef &,
            std::span<const View>,
            asset::AppearanceData &,
            std::span<std::uint32_t>,
            diagnostics::Failure &,
            bool retain_native_mips = false);
        ContentRead &content;
        const asset::ImageReadOptions &options;
        const asset::AssetRef &shader_scope;
        /// @brief 仅 LevelData 允许推迟颜色页绑定，完成全部地形读取后再发布材质。
        bool defer_terrain_pages;
        /** @brief 原始部件包的发生项及该包中已核验的颜色／光滑度和切线法线引用。 */
        struct CharacterPatch {
            asset::AssetRef source;
            std::array<ExportIdentity, 2> textures;
        };
        struct CharacterScalar {
            std::array<std::uint8_t, 4> bytes;
            bool bound = false;
        };
        std::map<std::string, CharacterScalar> character_scalars;
        std::array<std::optional<CharacterPatch>, 4> patches;
        std::map<BundleIdentity, Bundle> bundles;
        std::map<BundleIdentity, Variations> variation_tables;
        std::map<TextureIdentity, std::uint32_t> images_by_reference;
        std::map<std::string, std::uint32_t> images_by_source;
    };
}
