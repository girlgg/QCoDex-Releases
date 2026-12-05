#pragma once

#include <qcodex/asset/model.hpp>
#include <qcodex/asset/material.hpp>
#include <span>
#include <string_view>

namespace qcodex::asset_readers::model {
    /** @brief 提供方核验的基础表面输入，图像编号属于当前外观表。 */
    struct BasicMaterialInput {
        std::uint32_t color = 0;
        std::optional<std::uint32_t> normal, tint_mask;
        asset::Vec2 scale{1, 1}, offset{};
        float angle = 0;
        /// @brief 线性染色增益，或启用 nonlinear_tint 时的原生归一化染色系数。
        asset::Vec3 tint{1, 1, 1};
        std::uint32_t reflectance_word = 0, normal_word = 0;
        bool nonlinear_tint = false;
        bool normal_expected = false, tint_mask_expected = false, two_sided = false;
        std::optional<material::BlendMode> blend;
        std::optional<material::DepthMode> depth;
        /// @brief 已识别但未进入基础预览的原生输入和绘制行为。
        std::vector<material::SupportIssue> issues;
    };

    /** @brief 使用已读取的图像发布基础预览候选，原生程序的诊断作为未覆盖功能保留。 */
    std::optional<asset::MaterialResolution> basic_material_preview(const BasicMaterialInput &,
        const asset::MaterialData &,
        std::span<const asset::MaterialImage>,
        const asset::MaterialResolution &native_resolution);

    /** @brief 绑定网格自带主 UV 与切线基底，请求外的原生通道仍无来源。 */
    std::optional<asset::MaterialVertexPreparation> basic_material_vertices(
        const asset::MeshData &, std::uint32_t mesh_index, const material::InstanceDesc &);

    inline constexpr std::string_view basic_material_algorithm = "material.native_slot_preview";
}
