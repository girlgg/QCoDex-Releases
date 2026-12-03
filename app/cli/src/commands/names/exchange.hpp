#pragma once
#include <stop_token>
#include <iosfwd>
namespace qcodex::cli {
    struct CommandLine;
}
namespace qcodex::cli {
    struct Services;
    int run_name_exchange(Services &, const cli::CommandLine &, std::ostream &, std::ostream &, std::stop_token);
} // namespace qcodex::cli
