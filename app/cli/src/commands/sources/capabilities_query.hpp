#pragma once
#include <iosfwd>
#include <qcodex/diagnostics/failure.hpp>
#include <stop_token>
namespace qcodex::cli {
    struct CommandLine;
}
namespace qcodex::cli {
    struct Services;
    int capabilities_command(
        std::ostream &errors, std::ostream &, const Services &, const cli::CommandLine &, std::stop_token);
} // namespace qcodex::cli
