#pragma once
#include <qcodex/cli/commands.hpp>
namespace qcodex::cli {
    /**
     * @brief 拥有 CLI 语法、早期退出与终端脚本流程，通过注入 Execute 调用业务操作。
     * @note 前端拥有语法和终端脚本流程，通过注入能力执行业务。
     */
    class Frontend final {
    public:
        using Execute = std::function<int(const CommandLine &, std::ostream &, std::ostream &, std::stop_token)>;
        bool prepare(std::span<const std::string_view>, std::filesystem::path default_root, diagnostics::Failure &);
        std::optional<int> early_exit(std::ostream &, std::ostream &) const;
        const std::optional<CommandLine> &command() const {
            return parsed_command;
        }
        const std::filesystem::path &root() const {
            return root_path;
        }
        const std::filesystem::path &renderdoc_installation() const {
            return renderdoc;
        }
        int run(const Execute &);

    private:
        std::filesystem::path root_path, renderdoc, script;
        std::optional<CommandLine> parsed_command;
    };
} // namespace qcodex::cli
