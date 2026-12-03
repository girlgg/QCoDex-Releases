#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/source.hpp>
namespace qcodex::exporting::detail {
    bool write_gltf(const std::filesystem::path &,
        const asset::SourceModel &,
        float,
        std::span<const std::optional<std::string>>,
        diagnostics::Failure &operation_failure,
        std::stop_token);
}
