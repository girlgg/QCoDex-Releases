#pragma once

#include "record_layout.hpp"
#include <array>

namespace qcodex::asset_readers::iw_fastfile {
    inline constexpr std::string_view physics_asset_event_slots[] = {"sfx_a", "vfx_a", "sfx_b", "vfx_b"};
    inline constexpr std::string_view physics_asset_effect_children[] = {"effects", "effect_10", "effect_18"};
    inline constexpr std::string_view physics_asset_ff24_arrays[] = {"array_28", "array_30"};
    inline constexpr std::string_view physics_asset_ff25_arrays[] = {"array_10", "array_18", "array_20"};
    inline constexpr std::string_view physics_asset_ff24_children[] = {
        "payload", "array_28", "array_30", "sfx_a", "vfx_a", "sfx_b", "vfx_b", "records"};
    inline constexpr std::string_view physics_asset_ff25_children[] = {
        "payload", "array_10", "array_18", "array_20", "sfx_a", "vfx_a", "sfx_b", "vfx_b", "records", "private_28"};
    inline constexpr std::string_view physics_asset_private_children[] = {
        "array_10", "array_18", "array_20", "array_28"};
    inline constexpr std::string_view model_collision_children[] = {
        "source", "reference_10", "reference_18", "reference_20", "dependencies", "tail"};

    /// @brief 与 model_collision_children 对应的原生子体职责。
    enum class ModelCollisionChild : std::uint8_t {
        source,
        reference_10,
        reference_18,
        reference_20,
        dependencies,
        tail
    };
    inline constexpr auto model_collision_first_reference = static_cast<std::size_t>(ModelCollisionChild::reference_10);
    inline constexpr std::string_view ragdoll_ff24_children[] = {
        "collision_a", "collision_b", "bone_data", "collision_c"};
    inline constexpr std::string_view ragdoll_ff25_children[] = {
        "descriptor", "collision_a", "collision_b", "bone_data"};
    inline constexpr std::string_view ragdoll_descriptor_children[] = {"row_a", "row_b"};

    /// @brief 已验证的父槽、计数与具体行结构。空计数表示单一子记录。
    struct PhysicsAssetArrayLayout {
        std::size_t slot = 0, alignment = 0;
        std::optional<std::size_t> count_at;
        const RecordLayout *row = nullptr;
    };

    /// @brief 私有 XModel 碰撞描述、两个载荷行及源种类选择。
    struct ModelCollisionLayout {
        RecordLayout record, dependency, tail;
        std::array<std::uint32_t, 3> references{};
        std::uint32_t physics_kind = 0, ragdoll_kind = 0, dependency_kind = 0;
        std::uint8_t ragdoll_selector = 0;
        std::size_t alignment = 0, dependency_alignment = 0, tail_alignment = 0;

        /// @brief 返回本次选择字节对应的原生引用类型。
        std::uint32_t source_kind(std::uint8_t selector) const {
            return selector == ragdoll_selector ? ragdoll_kind : physics_kind;
        }
    };

    /// @brief 各原生 Ragdoll 根、FF25 内嵌表及模型碰撞允许的已绑定根宽度。
    struct RagdollLayout {
        RecordLayout root, extended, descriptor;
        /// @brief FF25 指定构建的独立根记录，按来源构建号选择。
        RecordLayout cod25;
        std::uint32_t build_changelist = 0;
        std::size_t bone_stride = 0, descriptor_stride = 0, compact_bound_size = 0;
    };

    /// @brief 受 FF24 外部反射库身份约束的 TAG0 原始页及凸包字段。
    struct LegacyPhysicsPayloadLayout {
        struct HullArray {
            const RecordLayout *element = nullptr;
            std::string type_name;
            std::uint32_t type = 0;
        };
        RecordLayout root, system, body, convex, hull, view, array;
        std::map<std::string, RecordLayout, std::less<>> rows;
        std::map<std::string, HullArray, std::less<>> hull_arrays;
        std::map<std::string, std::uint32_t, std::less<>> item_types, patch_types;
    };

    /// @brief 原生碰撞头的两版结构、常规数组与受类型约束的事件和效果引用。
    struct PhysicsAssetLayouts {
        RecordLayout root, effect, asset_slot, private_record;
        ModelCollisionLayout model_collision;
        RagdollLayout ragdoll;
        LegacyPhysicsPayloadLayout legacy_payload;
        std::map<std::string, RecordLayout, std::less<>> rows;
        std::map<std::string, PhysicsAssetArrayLayout, std::less<>> root_arrays, private_arrays;
        PhysicsAssetArrayLayout effect_array;
        std::uint32_t sound_target = 0, visual_target = 0, effect_target = 0;

        const PhysicsAssetArrayLayout &array(std::string_view name) const {
            return root_arrays.find(name)->second;
        }
    };

    /// @brief 装入碰撞资产的顺序、行声明和原生引用种类，保留文本以计算来源修订。
    bool read_physics_asset_layouts(const std::filesystem::path &config,
        const std::filesystem::path &executable_directory,
        std::string_view filename,
        bool has_private_record,
        std::string &text,
        PhysicsAssetLayouts &output,
        diagnostics::Failure &failure);
}
