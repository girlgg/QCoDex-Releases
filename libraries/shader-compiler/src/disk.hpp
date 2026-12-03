#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/shader/compiler.hpp>
#include <qcodex/memory/budget.hpp>
#include <filesystem>
namespace qcodex::shader {
    bool read_artifact(const std::filesystem::path &,
        const std::shared_ptr<memory::Budget> &,
        std::string_view key,
        std::string_view source_hash,
        const Request &,
        SharedArtifact &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool write_artifact(
        const std::filesystem::path &, const Artifact &, diagnostics::Failure &operation_failure, std::stop_token);
} // namespace qcodex::shader
