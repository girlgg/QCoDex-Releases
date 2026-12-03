#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/cli/commands.hpp>
namespace qcodex::cli {
    CommandLine parse_composition_graph(std::span<const std::string_view>);
}

namespace qcodex::cli {
    struct Services;
    int run_composition_graph(std::ostream &errors, Services &, const CommandLine &, std::ostream &, std::stop_token);
} // namespace qcodex::cli
