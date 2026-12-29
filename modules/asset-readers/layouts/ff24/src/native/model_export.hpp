#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "serialization/content.hpp"
#include <qcodex/asset/model.hpp>
#include <qcodex/asset/material.hpp>
namespace qcodex::asset_readers::ff24::native {
    /// @brief 在尚未发布的原始外观中填充材质字段。
    bool material_export_fields(asset::AppearanceData &appearance, diagnostics::Failure &failure, std::stop_token stop);
    /// @brief 在本次读取独占的模型中填充原始字段，失败时由调用方丢弃整个结果。
    bool model_export_source(const serialization::Memory &,
        std::size_t,
        asset::ModelGeometry &,
        diagnostics::Failure &operation_failure,
        std::stop_token);
}
