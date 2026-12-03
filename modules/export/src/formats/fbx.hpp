#pragma once
#include <qcodex/asset/source.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/export/contracts.hpp>
namespace qcodex::exporting::detail {
    bool write_fbx(const std::filesystem::path &,
        std::span<const asset::SourceModel>,
        float,
        std::span<const std::vector<std::optional<std::string>>>,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const ProgressSink & = {});
}
