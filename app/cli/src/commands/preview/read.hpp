#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/cli/commands.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/preview/service.hpp>
namespace qcodex::cli {
    struct Services;
    int preview_compose(std::ostream &errors, std::ostream &, Services &, const cli::CommandLine &, std::stop_token);
    int preview_command(std::ostream &errors,
        std::ostream &,
        const catalog::Service &,
        const preview::Service &,
        const std::optional<source::SourceContext> &,
        const cli::CommandLine &,
        std::stop_token);
} // namespace qcodex::cli
