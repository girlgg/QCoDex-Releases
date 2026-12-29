#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "fastfile/package.hpp"
#include <qcodex/asset/model.hpp>
#include <qcodex/asset/material.hpp>
namespace qcodex::asset_readers::ff25::native {
    /// @brief 在本次读取独占的模型中填充原始字段，失败时由调用方丢弃整个结果。
    bool model_export_source(const fastfile::PackageGraph &,
        fastfile::zone::View,
        asset::ModelGeometry &,
        diagnostics::Failure &operation_failure,
        std::stop_token);
}
