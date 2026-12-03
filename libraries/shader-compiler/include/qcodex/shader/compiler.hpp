#pragma once
#include <qcodex/shader/artifact.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <functional>
#include <stop_token>
#include <string_view>
#include <utility>

namespace qcodex::shader {
    /**
     * @brief 拥有不可变 HLSL 源文本、入口名和阶段；同一文本可由多个入口共享。
     */
    struct Request {
        std::string source_name;
        /// @brief 请求及计划共享拥有的文本；持有期间不得通过其他别名修改。
        std::shared_ptr<const std::string> source;
        Request() = default;
        Request(std::string name, std::string text, std::string entry, Stage stage)
            : Request(std::move(name), std::make_shared<const std::string>(std::move(text)), std::move(entry), stage) {}
        Request(std::string name, std::shared_ptr<const std::string> text, std::string entry, Stage stage)
            : source_name(std::move(name)), source(std::move(text)), entry_point(std::move(entry)), stage(stage) {}
        std::string entry_point;
        Stage stage = Stage::vertex;
    };
    /** @brief 调用线程即将执行的实际阶段；validating 分别在反射前和 strip 后报告。 */
    enum class Phase {
        preparing,
        compiling,
        extracting,
        robustness,
        validating,
        reflecting,
        stripping
    };
    using Progress = std::function<void(Phase)>;
    /**
     * @brief 通过 DXC 把 HLSL 编译为 Vulkan 1.3 SPIR-V，并执行边界处理、验证与反射。
     * @param[in] request 源码、入口及阶段。
     * @param[out] operation_output 完整编译成功后发布的产物。
     * @param[out] operation_failure 失败或取消原因。
     * @param[in] cancel 阶段边界检查的取消令牌。
     * @param[in] progress 在调用线程报告实际编译阶段的回调。
     */
    bool compile(const Request &request,
        Artifact &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel = {},
        const Progress &progress = {});
    /// @brief 固定依赖、实际编译选项与自有转换兼容版本的稳定身份，借用进程常驻字符串。
    /// @note 不包含 checkout 路径、构建时间或程序版本；磁盘文件 schema 独立维护。
    std::string_view compiler_revision();
}
