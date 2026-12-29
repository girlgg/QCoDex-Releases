#pragma once
#include <qcodex/asset/source.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/export/contracts.hpp>
namespace qcodex::exporting::detail {
    struct ModelExport;
    bool write_fbx(const std::filesystem::path &,
        const ModelExport &,
        float,
        std::span<const std::vector<std::optional<std::string>>>,
        diagnostics::Failure &operation_failure,
        std::stop_token,
        const ProgressSink & = {});
}
