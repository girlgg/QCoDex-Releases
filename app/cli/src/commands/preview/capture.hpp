#pragma once
#include <qcodex/application/material_services.hpp>
#include <qcodex/pipeline/pipeline.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/cli/application.hpp>
#include <qcodex/cli/commands.hpp>
namespace qcodex::materials {
    class Compiler;
}
namespace qcodex::shader {
    class CompilerCache;
}
namespace qcodex::cli {
    int capture_preview_command(std::ostream &errors,
        std::ostream &,
        Services &,
        const application::MaterialServices &,
        const cli::CommandLine &,
        std::stop_token);
}
