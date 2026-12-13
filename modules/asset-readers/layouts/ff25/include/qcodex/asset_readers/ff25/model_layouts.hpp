#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <filesystem>
#include <memory>

namespace qcodex::asset_readers::ff25 {
    struct ModelLayouts;

    /// @brief 从应用配置目录装入本进程共用的 FF25 模型布局；错误在使用该布局时报告。
    std::shared_ptr<const ModelLayouts> load_model_layouts(
        const std::filesystem::path &config, const std::filesystem::path &executable_directory);
    /// @brief 核验 FF25 布局包的全部已接入声明，失败返回原始诊断。
    bool validate_model_layouts(const ModelLayouts &, diagnostics::Failure &);
}
