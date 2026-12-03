#pragma once
#include <qcodex/io/path.hpp>
#include <qcodex/io/error.hpp>
namespace qcodex::names::detail {
    inline bool exists(
        const std::filesystem::path &path, bool &operation_output, diagnostics::Failure &operation_failure) {
        std::filesystem::file_status status;
        if (!io::query_status(path, status, operation_failure)) {
            return false;
        }
        operation_output = std::filesystem::exists(status);
        return true;
    }
    inline bool prepare_directory(const std::filesystem::path &path, diagnostics::Failure &operation_failure) {
        std::error_code error;
        std::filesystem::create_directories(path, error);
        if (error) {
            operation_failure = diagnostics::Failure{"name_dictionary_io", io::error_message(error)};
            return false;
        }
        return true;
    }
    inline bool canonical(const std::filesystem::path &path,
        std::filesystem::path &operation_output,
        diagnostics::Failure &operation_failure) {
        std::error_code error;
        auto result = std::filesystem::canonical(path, error);
        if (error) {
            operation_failure = diagnostics::Failure{"name_dictionary_io", io::error_message(error)};
            return false;
        }
        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::names::detail
