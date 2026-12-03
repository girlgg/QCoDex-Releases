#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <string>
#include <stop_token>
#include <filesystem>
#include <optional>

namespace qcodex::renderdoc {
    /**
     * @brief 离线回放的安装、捕获及新输出目录，timeout_ms 为毫秒；limit 只限制输出条数。
     */
    struct ReplayRequest {
        std::filesystem::path installation, capture, output_directory;
        std::optional<std::uint32_t> event;
        std::uint32_t limit = 512, timeout_ms = 120000;
    };
    /**
     * @brief 回放实际结果，success 不代替应用完整渲染工作流验收。
     * @note 使用选定 RenderDoc 安装的内嵌 Python 与内置模块，不向无关系统解释器导入特定版本扩展。
     */
    struct ReplayReport {
        bool success = false;
        /// @brief 已验证的完整 JSON 呈现；失败时保留外部回放摘要，成功时包含已发布摘要路径。
        std::string result_json = "null";
    };
    bool replay(const ReplayRequest &,
        ReplayReport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
} // namespace qcodex::renderdoc
