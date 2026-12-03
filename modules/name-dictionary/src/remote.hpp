#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/names/dictionary.hpp>
namespace qcodex::names::detail {
    struct Blob {
        std::string path, sha;
        std::size_t size = 0;
    };
    struct RemoteTree {
        std::string commit;
        std::vector<Blob> files;
    };
    bool resolve_source(Source, Source &operation_output, diagnostics::Failure &operation_failure, std::stop_token);
    bool remote_tree(
        const Source &, RemoteTree &operation_output, diagnostics::Failure &operation_failure, std::stop_token);
} // namespace qcodex::names::detail
