#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/material.hpp>
#include <qcodex/asset/model.hpp>
#include <span>

namespace qcodex::materials {
    /**
     * @brief 按共享 program 的声明输入准备预览几何，不修改原始模型导出数据。
     * @note 只使用已发布模型坐标；空模型记录预览校准不可用，沿用场景 / 仅材质路径。不从这些值推断原生实例朝向或来源资格。
     */
    bool apply_preview_geometry(const asset::ModelGeometry *model,
        std::span<const asset::ModelMaterialBinding> slots,
        std::uint32_t material_index,
        material::InstanceDesc &instance,
        diagnostics::Failure &operation_failure);
} // namespace qcodex::materials
