#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <filesystem>
#include <format>
#include <source_location>
#include <string_view>
#include <utility>

namespace qcodex::diagnostics {
    /** @brief 运行日志只记录实际影响结果的警告和错误；进程故障由 fatal 独立处理。 */
    enum class Severity {
        warning,
        error
    };

    /** @brief 借用调用点信息；也供 Qt 等外部诊断保留其原始源码位置。 */
    struct LogLocation {
        std::string_view file, function;
        std::uint_least32_t line = 0;
        LogLocation(std::source_location location) noexcept
            : file(location.file_name()), function(location.function_name()), line(location.line()) {}
        LogLocation(std::string_view file, std::uint_least32_t line, std::string_view function) noexcept
            : file(file), function(function), line(line) {}
    };

    /**
     * @brief 选择本进程日志目录；首次警告、错误或故障才创建目录和文件。
     * @note 已经打开日志后不更换文件，重复初始化不会丢失记录或生成空文件。
     */
    void set_log_directory(const std::filesystem::path &directory) noexcept;

    /** @brief 将实际来源路径转为 UTF-8 日志文本；转换失败不替换正在报告的业务错误。 */
    std::string path_text(const std::filesystem::path &) noexcept;

    /** @brief 同步写入一条外部诊断；不向终端重复输出，写入失败不改变业务结果。 */
    void log_text(Severity, std::string_view category, LogLocation, std::string_view text) noexcept;

    namespace detail {
        void log_format(Severity,
            std::string_view category,
            LogLocation,
            const Failure *,
            std::string_view pattern,
            std::format_args) noexcept;
    }

    /** @brief 格式实参只求值一次，调用点由宏捕获；格式化及文件失败均不替换业务诊断。 */
    template<class... Args>
    void log_at(Severity severity,
        LogLocation location,
        std::string_view category,
        std::format_string<Args...> pattern,
        Args &&...args) noexcept {
        detail::log_format(severity, category, location, nullptr, pattern.get(), std::make_format_args(args...));
    }
    /** @brief 记录原始失败身份及业务上下文；取消和已记录的同一失败不重复写入。 */
    template<class... Args>
    void log_at(Severity severity,
        LogLocation location,
        std::string_view category,
        const Failure &failure,
        std::format_string<Args...> pattern,
        Args &&...args) noexcept {
        detail::log_format(severity, category, location, &failure, pattern.get(), std::make_format_args(args...));
    }
    inline void log_at(
        Severity severity, LogLocation location, std::string_view category, const Failure &failure) noexcept {
        detail::log_format(severity, category, location, &failure, {}, std::make_format_args());
    }
}

/** @brief 记录实际警告，自动保留源码位置，不改变调用方控制流。 */
#define QCODEX_LOG_WARNING(category, ...) \
    ::qcodex::diagnostics::log_at( \
        ::qcodex::diagnostics::Severity::warning, std::source_location::current(), category, __VA_ARGS__)
/** @brief 记录最终错误，自动保留源码位置，不改变调用方控制流。 */
#define QCODEX_LOG_ERROR(category, ...) \
    ::qcodex::diagnostics::log_at( \
        ::qcodex::diagnostics::Severity::error, std::source_location::current(), category, __VA_ARGS__)
