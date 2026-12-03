#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/render/pass_renderer.hpp>
namespace qcodex::render {
    bool pass_resource_key(
        const PassResource &, std::string &operation_output, diagnostics::Failure &operation_failure, std::stop_token);
}
