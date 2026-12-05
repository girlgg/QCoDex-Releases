#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <filesystem>
#include <stop_token>

namespace qcodex::catalog { class Service; }
namespace qcodex::composition { struct ModelDocument; }
namespace qcodex::source { struct SourceContext; }

namespace qcodex::exporting {
    enum class AssemblyCastMode { merged, parts };
    enum class ImageQuality;
    bool export_assembly_cast(const catalog::Service &,
        const source::SourceContext &,
        const composition::ModelDocument &,
        const std::filesystem::path &folder,
        AssemblyCastMode,
        ImageQuality,
        std::filesystem::path &destination,
        diagnostics::Failure &,
        std::stop_token);
}
