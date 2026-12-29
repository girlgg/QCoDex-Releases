#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/source.hpp>
namespace qcodex::exporting::detail {
    struct ModelExport;
    bool write_gltf(const std::filesystem::path &,
        const ModelExport &,
        std::size_t,
        float,
        std::span<const std::vector<std::optional<std::string>>>,
        diagnostics::Failure &operation_failure,
        std::stop_token);
}
