#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/export/contracts.hpp>

namespace qcodex::exporting {
    /**
     * @brief 将完整资产引用编码为工厂参数值；保留原始身份，成功才发布输出。
     */
    bool reference_value(
        const asset::AssetRef &, SettingsValue &operation_output, diagnostics::Failure &operation_failure);
    /// @brief 从动态工厂值核验并读取完整来源引用；成功才发布普通资产身份。
    bool parse_reference_value(const SettingsValue &, asset::AssetRef &, diagnostics::Failure &);

}
