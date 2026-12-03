#pragma once
#include <qcodex/preview/factory.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <filesystem>
#include <stop_token>
namespace qcodex::preview {
    /**
     * @brief 读取指定预览工厂拥有的版本化配置。
     */
    bool load_factory_configuration(const std::filesystem::path &,
        std::string_view,
        Configuration &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
    /**
     * @brief 保存指定预览工厂的参数配置，不写视口运行时显示状态。
     */
    bool save_factory_configuration(const std::filesystem::path &,
        std::string_view,
        const Configuration &,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
} // namespace qcodex::preview
