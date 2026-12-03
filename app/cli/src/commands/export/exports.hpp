#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/cli/commands.hpp>
namespace qcodex::cli {
    CommandLine parse_exports(std::span<const std::string_view>);
}

namespace qcodex::cli {
    struct Services;
    int run_export_command(std::ostream &, std::ostream &, Services &, const CommandLine &, std::stop_token);
} // namespace qcodex::cli
