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
    /// @brief 原反射体立方图像的 EBX 资源引用类型。
    inline constexpr std::string_view reflection_volume_texture_asset_type =
        "native:frostbite:ebx:e834cfc0ad96fc31d1aacd5e7775ebe4";
    /// @brief 反射组件原字段 78b3e11a 引用的 rveg/ 原始数据类型。
    inline constexpr std::string_view reflection_volume_data_asset_type =
        "native:frostbite:ebx:d8f5b676ba99d1e84819bef2845be659";
    /** @brief 已核验反射组件的原始作者模式和两处外部输入。 */
    struct ReflectionVolumeComponent {
        static constexpr std::string_view type = "a38e135c94fefdc2bfe17649b5a63b47";
        static constexpr std::string_view signature = "aacb792e";
        static constexpr std::size_t data_offset = 144, texture_offset = 152, mode_offset = 176;
    };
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
        static constexpr std::string_view entity_signature = "c2362510";
        static constexpr std::string_view type = "57a7a532547aa6d8f3fbaf0fc41b17d9";
        static constexpr std::string_view signature = "fcc8426e";
        static constexpr std::size_t components_offset = 96, model_offset = 304, shader_parameters_offset = 320;
    };
    /** @brief 磁盘模型变体中的原始关节状态组、作用域及状态行布局。 */
    struct VehicleBoneStateLayout {
        static constexpr std::size_t groups = 72;
        static constexpr std::string_view group_type = "b27af84ceac8df047b2ef346e3844441";
        static constexpr std::string_view group_signature = "4fb53121";
        static constexpr std::size_t bindings = 24, skeleton_id = 104, skeleton = 112;
        static constexpr std::string_view binding_type = "2d7bfd18893897445b97ea475575e2a8";
        static constexpr std::string_view binding_signature = "bb44763b";
        static constexpr std::size_t gameplay_bone = 24, states = 32;
        static constexpr std::string_view state_type = "34e478dcb9f6df9af8f0a80411c914e1";
        static constexpr std::string_view state_signature = "fb534ae3";
        static constexpr std::size_t relative_joint = 40, threshold = 44, flags = 48, state_bytes = 50;
    };
    inline constexpr std::string_view aftermath_asset_type = "native:frostbite:ebx:aab603d946eb0a72a3b2ff73c3367b46";
    inline constexpr std::string_view enlighten_asset_type = "native:frostbite:ebx:9e36ed46b4cded79b73ec0be2e1808ea";
    /// @brief 原 RendExportedSettings 根资产，用于查看光照排列引用的原始设置。
    inline constexpr std::string_view render_exported_settings_type =
        "native:frostbite:ebx:276227182767b56f608d1ec3e90a55ca";

    inline constexpr auto object_variation_type = "native:frostbite:ebx:235f2a9c2c2819d359772c072bc47082";
    inline constexpr auto mesh_variation_database_type = "native:frostbite:ebx:2efc3d4a4a26ebf0dc11859c3bc1f373";

    /// @brief 通过原始资产入口启用 RFL2 字段视图的根类型。
    bool rfl2_record_type(std::string_view type);

    /// @brief 读取同安装的共享盘面描述并投影原始字段与可核验的引用。
    bool read_rfl2_record(ContentRead &, const asset::AssetRef &, const struct Ebx &, asset::DataValue &,
        diagnostics::Failure &);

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
        bool registered(View table, std::size_t field) const;
        bool array_extent(std::size_t field, EbxArrayExtent &, diagnostics::Failure &) const;
        bool array(std::size_t field, std::size_t stride, View &, diagnostics::Failure &) const;
        bool string(std::size_t field, std::string_view &, diagnostics::Failure &) const;
        bool internal(std::size_t field, std::size_t &, diagnostics::Failure &) const;
        bool external(std::size_t field, View &, diagnostics::Failure &) const;
        bool export_object(View guid, std::size_t &, diagnostics::Failure &) const;
        bool resource(std::size_t field, std::string &, diagnostics::Failure &) const;
    };

    /** @brief 取得已核验图节点实际引用的编译资源字段。没有已识别的原始字段时输出空值。 */
    bool expression_program_field(const Ebx &, std::size_t, std::optional<std::size_t> &, diagnostics::Failure &);

    bool model_type(std::string_view);
    bool image_type(std::string_view);
    /** @brief 上层模型定义引用的部件记录，保留原始槽序与绑定记录号。 */
    struct ModelBundlePart {
        std::size_t member, part, mesh_field, material_variation_field, cloth_field, skin_overrides_field;
        std::uint32_t binding;
    };
    bool model_bundle_parts(const Ebx &, std::vector<ModelBundlePart> &, diagnostics::Failure &);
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
        const MeshReferenceTransforms *local_motion = nullptr);
    /** @brief 解析 Renderbones 的原始父链、局部矩阵和绑定矩阵，按文件顺序输出参考蒙皮矩阵。 */
    bool render_bones_bind_pose(const Ebx &,
        std::size_t object,
        const CharacterBindPose &,
        std::vector<asset::SceneTransform> &,
        std::vector<std::uint16_t> &inactive_joints,
        diagnostics::Failure &,
        std::stop_token);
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
    bool payload_resource(ContentRead &, const Body &, std::string_view resource_type, Body &, diagnostics::Failure &);
}
