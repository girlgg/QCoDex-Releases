#pragma once

#include "content.hpp"

#include <set>
#include <tuple>

namespace qcodex::asset_readers::frostbite {
    struct Ebx;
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

    inline constexpr std::uint32_t depot_texture_parameter = 0xcc84d53d;
    inline constexpr std::string_view base_color_algorithm = "engine.material_base_color";
    inline constexpr std::string_view pigment_algorithm = "builtin.authored_pigment";
    inline constexpr std::string_view character_patch_surface_algorithm = "builtin.character_patch_surface";
    inline constexpr std::string_view terrain_receiver_algorithm = "builtin.terrain_atlas_receiver";
    inline constexpr std::string_view terrain_detail_receiver_algorithm = "builtin.terrain_atlas_detail_receiver";
    inline constexpr std::string_view terrain_detail_above_ground_algorithm = "builtin.terrain_detail_above_ground";
    inline constexpr std::string_view terrain_atlas_decal_algorithm = "builtin.terrain_atlas_decal";
    inline constexpr std::string_view terrain_backdrop_foliage_algorithm = "builtin.terrain_backdrop_foliage";
    inline constexpr std::string_view backdrop_water_algorithm = "builtin.backdrop_water";
    inline constexpr std::string_view contrail_algorithm = "builtin.contrail_local_radiance";
    inline constexpr std::string_view hair_algorithm = "builtin.hair_card_color";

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

    /** @brief 核对可执行的原始相机深度排列；独立模型可保留其他辅助区段的原槽。
     *  @param[in] key 已按当前原始外观选择的编译键。
     *  @param[in] keep_inactive 独立模型允许保留未启用的辅助材质槽。
     */
    bool bind_auxiliary_section(ContentRead &,
        const asset::AssetRef &shader_scope,
        const asset::MeshData &,
        const MeshSectionSource &,
        std::uint64_t key,
        std::uint32_t mesh_index,
        asset::AppearanceData &,
        diagnostics::Failure &,
        bool keep_inactive);

    /** @brief 由原始模型槽绑定的履带相位。实际匹配的原生表面完成准备后设置 applied。 */
    struct TrackMaterialPhase {
        float value;
        bool applied = false;
    };

    /** @brief 在一次来源读取中准备原生编译材质，复用完整纹理引用和实际发生项。 */
    class BundleMaterials {
    public:
        BundleMaterials(
            ContentRead &content, const asset::ImageReadOptions &options, const asset::AssetRef &shader_scope)
            : content(content), options(options), shader_scope(shader_scope) {}
        bool bind(const asset::AssetRef &root,
            const asset::AssetRef &owner,
            std::uint64_t key,
            const MeshSectionSource &section,
            std::uint32_t mesh_index,
            const asset::MeshData &,
            asset::AppearanceData &,
            diagnostics::Failure &,
            TrackMaterialPhase *track_phase = nullptr);
        /** @brief 在本次角色读取中准备显式选择的原始徽章部件包。绑定第一个区段前调用。 */
        bool character_patches(std::span<const std::string>, diagnostics::Failure &);
        /** @brief 核对网格放置所属包的变体条目与原始材质槽；缺省变体可沿实际图层父路径向上查找。 */
        bool bind_placement(const asset::AssetRef &group,
            std::span<const asset::AssetRef *const> ancestors,
            const Ebx &,
            std::uint32_t selector,
            std::string_view selector_asset,
            const MeshSectionSource &,
            std::uint32_t mesh_index,
            const asset::MeshData &,
            asset::AppearanceData &,
            diagnostics::Failure &);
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

        /** @brief 准备已核验的角色法线程序。未匹配时保留原输出。 */
        bool character_normals(const asset::AssetRef &depot,
            std::uint64_t key,
            std::span<const DepotParameter>,
            asset::AppearanceData &,
            asset::MaterialData &,
            diagnostics::Failure &);

    private:
        struct Bundle;
        /** @brief 只有绑定到具体网格时才可解释的原始区段输入。 */
        struct MeshContext {
            const MeshSectionSource &section;
            const Bundle &source_bundle;
            const asset::MeshData &mesh;
            std::optional<std::uint8_t> fabric_selector;
            std::optional<float> track_phase;
        };
        /** @brief 共有材质结果及原始区段才会消费的顶点绑定要求。 */
        struct ProgramPreparation {
            asset::MaterialData material;
            std::vector<asset::Vec4> palette;
            bool software_primary_uv = false;
            /// @brief 当前毛发排列由原生 t5 Float2 读取普通 UV0。
            bool software_float_primary_uv = false;
        };
        bool prepare_program(const asset::AssetRef &depot,
            std::uint64_t key,
            std::span<const DepotParameter>,
            const MeshContext *,
            asset::AppearanceData &,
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
            /// @brief 已求值的颜色或覆盖，按同一三角形的原生选择字提供给实际表面程序。
            std::vector<asset::Vec4> palette;
            /// @brief 按当前终端的原生软件顶点声明核对透射算法所用的 UV0。
            bool software_primary_uv = false;
            /// @brief 当前毛发排列由原生 t5 Float2 读取普通 UV0。
            bool software_float_primary_uv = false;
        };
        struct Bundle {
            std::vector<Body> bodies;
            std::map<std::uint64_t, Source> entries;
            std::map<std::tuple<std::uint64_t,
                         std::optional<std::uint8_t>,
                         std::optional<std::uint64_t>,
                         std::uint32_t,
                         bool,
                         bool,
                         bool,
                         bool,
                         bool,
                         bool,
                         bool,
                         std::optional<float>>,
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
        /** @brief 原始部件包的发生项及该包中已核验的颜色／光滑度和切线法线引用。 */
        struct CharacterPatch {
            asset::AssetRef source;
            std::array<ExportIdentity, 2> textures;
        };
        std::array<std::optional<CharacterPatch>, 4> patches;
        std::map<BundleIdentity, Bundle> bundles;
        std::map<BundleIdentity, Variations> variation_tables;
        std::map<TextureIdentity, std::uint32_t> images_by_reference;
        std::map<std::string, std::uint32_t> images_by_source;
    };
}
