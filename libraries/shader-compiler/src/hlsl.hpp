#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/shader/compiler.hpp>
#include <span>
namespace qcodex::shader {
    /** @brief 内部不可变源文本及其核验摘要；同一批次的多个入口共享所有权。 */
    struct Source {
        std::shared_ptr<const std::string> text;
        std::string sha256;
    };
    /** @brief 由模块准备的完整请求，不接受调用方提供摘要。 */
    struct PreparedRequest {
        std::shared_ptr<const Source> source;
        Request request;
        std::string key;
    };
    bool prepare_request(
        Request, PreparedRequest &, diagnostics::Failure &, std::stop_token = {}, std::shared_ptr<const Source> = {});
    bool compile_prepared(
        const PreparedRequest &, Artifact &, diagnostics::Failure &, std::stop_token = {}, const Progress & = {});
    bool request_identity(std::string_view source_sha256,
        std::string_view entry,
        Stage,
        std::string &operation_output,
        diagnostics::Failure &operation_failure);
    bool reflect_spirv(std::span<const std::uint32_t>,
        std::string_view entry,
        Stage,
        Reflection &operation_output,
        diagnostics::Failure &operation_failure);
} // namespace qcodex::shader
