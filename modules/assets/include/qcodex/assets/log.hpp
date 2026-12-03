#pragma once
#include <qcodex/asset/asset_ref.hpp>
#include <qcodex/diagnostics/log.hpp>

namespace qcodex::assets {
    /**
     * @brief 在最终业务边界记录完整公开资产身份；不解释提供方私有载荷或显示名称。
     * @param[in] context 该边界实际掌握的操作、格式布局或解析上下文。
     * @note 仅在实际失败时调用；取消和已记录失败由 Diagnostics 忽略。
     */
    void log_asset_failure(diagnostics::Severity,
        std::string_view category,
        const diagnostics::Failure &,
        const asset::AssetRef &,
        std::string_view context,
        std::source_location = std::source_location::current()) noexcept;
}
