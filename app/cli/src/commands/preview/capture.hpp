#pragma once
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
        const materials::Compiler &,
        std::shared_ptr<shader::CompilerCache>,
        const cli::CommandLine &,
        std::stop_token);
}
