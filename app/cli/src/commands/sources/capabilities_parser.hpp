#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/cli/commands.hpp>
namespace qcodex::cli {
    CommandLine parse_capabilities(std::span<const std::string_view>);
}
