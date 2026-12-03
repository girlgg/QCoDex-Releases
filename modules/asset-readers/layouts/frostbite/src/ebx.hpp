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
    inline constexpr std::string_view texture_asset_types[]{texture_asset_type, texture_array_asset_type};
    inline constexpr std::string_view skeleton_asset_type = "native:frostbite:ebx:83ef3aa41f0c43ee708517f5768a1b34";
    inline constexpr std::string_view model_bundle_type = "native:frostbite:ebx:ce02ce54721d0cac107ee516dbe1e749";
    inline constexpr std::string_view character_asset_type = "native:frostbite:ebx:ec805a46deac2af46bef54304db880fd";
    inline constexpr std::string_view equipment_asset_type = "native:frostbite:ebx:1ca878a81442c94976044edd06b9ed86";
    inline constexpr std::string_view vehicle_blueprint_type = "native:frostbite:ebx:88a0c7301d85d88a8e017d438f60302e";
    inline constexpr std::string_view aftermath_asset_type = "native:frostbite:ebx:aab603d946eb0a72a3b2ff73c3367b46";
    inline constexpr std::string_view enlighten_asset_type = "native:frostbite:ebx:9e36ed46b4cded79b73ec0be2e1808ea";

    /** @brief EBX 磁盘对象和 EFIX 声明。借用 Body 的原始解压字节。 */
    struct Ebx {
        View bytes, file_guid, types, signatures, objects, pointers, resources, imports, import_offsets, type_offsets;
        View arrays;
        std::uint32_t data_end = 0, exported_count = 0, fix_at = 0, fix_end = 0, xx_end = 0;

        bool parse(View, diagnostics::Failure &);
        std::size_t object(std::size_t index) const;
        std::string type(std::size_t object_at) const;
        std::string signature(std::size_t object_at) const;
        bool registered(View table, std::size_t field) const;
        bool array(std::size_t field, std::size_t stride, View &, diagnostics::Failure &) const;
        bool string(std::size_t field, std::string_view &, diagnostics::Failure &) const;
        bool internal(std::size_t field, std::size_t &, diagnostics::Failure &) const;
        bool external(std::size_t field, View &, diagnostics::Failure &) const;
        bool export_object(View guid, std::size_t &, diagnostics::Failure &) const;
        bool resource(std::size_t field, std::string &, diagnostics::Failure &) const;
    };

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
    /** @brief 角色的参考姿态。主蒙皮输出与供附加骨父链寻址的骨架坐标分别保留。 */
    struct CharacterBindPose {
        MeshReferenceTransforms palette;
        std::vector<asset::SceneTransform> worlds;
    };
    /** @brief 从原始骨架及部件声明重算主绑定矩阵。仅发布可核验匹配逆绑定的编号。 */
    bool skeleton_bind_pose(const Ebx &,
        std::size_t object,
        View part_overrides,
        CharacterBindPose &,
        diagnostics::Failure &,
        std::stop_token);
    /** @brief 解析 Renderbones 的原始父链、局部矩阵和绑定矩阵，按文件顺序输出参考蒙皮矩阵。 */
    bool render_bones_bind_pose(const Ebx &,
        std::size_t object,
        const CharacterBindPose &,
        std::vector<asset::SceneTransform> &,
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
