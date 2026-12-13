#pragma once

#include "record_layout.hpp"
#include <array>

namespace qcodex::asset_readers::iw_fastfile {
    inline constexpr std::string_view physics_shape_children[] = {"tag0_payload", "materialsfxtable"};
    inline constexpr std::string_view physics_hull_fields[] = {
        "vertices", "planes", "faces", "indices", "faceLinks", "vertexEdges"};

    /// @brief 形状的几何算法分类，独立于各来源存储的类型字节。
    enum class PhysicsShapeKind {
        convex,
        sphere,
        cylinder,
        box
    };

    struct PhysicsShapeVariant {
        PhysicsShapeKind kind;
        std::uint8_t code;
        std::string tag0_name, label;
    };

    /// @brief 已核验的形状 DATA 布局，包含凸包行、相对槽、动态形状的尾部及原始属性。
    struct PhysicsShapeLayouts {
        RecordLayout object, cylinder, box, hull, relative32, relative64, shapes, relative_slot, scale, property, mass;
        RecordLayout inline_tag0;
        std::array<RecordLayout, 5> hull_rows;
        std::array<std::string, 16> flag_names;
        std::vector<PhysicsShapeVariant> variants;
        std::string inline_sdk_marker;
        std::uint16_t mass_key = 0;
        std::uint32_t cylinder_segment_mask = 0, box_translation_marker = 0, box_translation_flags = 0;
        const RecordLayout &hull_row(std::size_t index) const {
            return hull_rows[index < 4 ? index : 4];
        }
    };

    /// @brief 来源声明中的物理特效管线、形状根及本地 TAG0 载荷引用。
    struct PhysicsFxLayouts {
        RecordLayout pipeline, shape;
        PhysicsShapeLayouts payload;
        std::vector<std::string> integrators;
        std::uint32_t sound_target = 0;
        std::size_t payload_alignment = 0;
    };

    /// @brief 读取物理特效资产的外层布局。Havok 内容校验仍归具体读取器。
    bool read_physics_fx_layouts(const std::filesystem::path &config,
        const std::filesystem::path &executable_directory,
        std::string_view filename,
        std::string &text,
        PhysicsFxLayouts &output,
        diagnostics::Failure &failure);
}
