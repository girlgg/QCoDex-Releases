#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include "transaction.hpp"
#include <qcodex/asset/native_files.hpp>

namespace qcodex::exporting::detail {
    bool encode_text(Transaction &,
        const std::filesystem::path &,
        std::string_view role,
        std::string,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool encode_json(Transaction &,
        const std::filesystem::path &,
        std::string_view role,
        std::string json_text,
        bool pretty,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    bool encode_binary(Transaction &,
        const std::filesystem::path &,
        std::string_view role,
        asset::SourceByteRange,
        std::string metadata_json,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    /// @brief 有界读取完整二进制正文，校验声明字节数后登记；不创建第二层格式注册。
    bool encode_binary_payload(const BinaryPayload &,
        Transaction &,
        const std::filesystem::path &,
        std::string_view role,
        std::string metadata,
        diagnostics::Failure &,
        std::stop_token);
} // namespace qcodex::exporting::detail
