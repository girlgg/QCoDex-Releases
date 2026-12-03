#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/cli/commands.hpp>
namespace qcodex::cli {
    CommandLine parse_name_exports(std::span<const std::string_view>);
    CommandLine parse_name_imports(std::span<const std::string_view>);
    CommandLine parse_name_lookup(std::span<const std::string_view>);
} // namespace qcodex::cli
