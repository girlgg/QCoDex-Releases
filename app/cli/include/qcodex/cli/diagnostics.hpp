#pragma once
#include <qcodex/application/diagnostics.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/memory/budget.hpp>
#include <qcodex/cache/contracts.hpp>
#include <filesystem>
#include <optional>
#include <span>
#include <stop_token>
#include <string_view>
#include <iosfwd>
namespace qcodex::renderdoc {
    class Capture;
}
namespace qcodex::measurement {
    class Session;
}
namespace qcodex::cli {
    struct CommandLine;
    /**
     * @brief CLI 支持的捕获、回放与性能会话动作。
     */
    enum class DiagnosticOperation {
        memory_status,
        renderdoc_status,
        replay,
        measurement_start,
        measurement_stop,
        measurement_report,
        layout_package_check
    };
    /**
     * @brief 诊断命令参数，timeout_ms 为毫秒，event 为可选回放事件号。
     */
    struct DiagnosticArguments {
        DiagnosticOperation operation = DiagnosticOperation::renderdoc_status;
        std::filesystem::path installation, capture, output, tools, layout_package;
        std::optional<std::uint32_t> event;
        std::uint32_t limit = 512, timeout_ms = 120000;
        std::string label;
        /// @brief memory-status 显式回收当前空闲缓存，再报告实际账本。
        bool reclaim = false;
    };
    CommandLine parse_diagnostics(std::span<const std::string_view>);
    /**
     * @brief 借用标准输出和错误流，流的所有者覆盖命令执行寿命。
     */
    struct TerminalIO {
        std::ostream &output, &errors;
    };
    /**
     * @brief CLI 诊断适配所需会话与回放配置。
     */
    struct DiagnosticServices {
        application::DiagnosticServices sessions;
        std::shared_ptr<memory::Budget> memory;
        std::shared_ptr<cache::ICache> cache;
    };
    int run_diagnostics(const DiagnosticServices &, const DiagnosticArguments &, TerminalIO, std::stop_token);
} // namespace qcodex::cli
