#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/render/environment.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <filesystem>
#include <memory>
#include <qcodex/memory/budget.hpp>
#include <optional>
namespace qcodex::render {
    /**
     * @brief 环境准备结果及可选的只读文件来源所有权，发布前通过 verify 复核。
     */
    struct EnvironmentInput {
        std::shared_ptr<const render::Environment> environment;
        std::shared_ptr<io::ReadOnlyFile> file;
        std::optional<std::filesystem::path> path;
        int studio = 0;
        bool verify(diagnostics::Failure &operation_failure) const {
            if (file) {
                if (!file->verify(operation_failure)) {
                    return false;
                }
            }
            return true;
        }
    };
    bool load_environment(const std::optional<std::filesystem::path> &,
        std::shared_ptr<memory::Budget>,
        EnvironmentInput &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        int studio = 0);
} // namespace qcodex::render
