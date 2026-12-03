#pragma once
#include <qcodex/names/service.hpp>
#include <qcodex/memory/budget.hpp>
#include <qcodex/io/read_only_file.hpp>

namespace qcodex::names {
    struct DictionaryService::Input {
        DictionaryFile spec;
        std::filesystem::path path;
        std::string blob;
        /// @brief 本地 CSV 由已观察的同一个只读句柄解析并持有到提交。
        std::shared_ptr<const io::ReadOnlyFile> local_file;
    };
    namespace detail {
        struct CsvResult {
            std::string blob;
            std::uint64_t rows = 0;
        };
        using CsvRow = std::function<bool(std::vector<std::string>, diagnostics::Failure &)>;
        bool read_csv(const io::ReadOnlyFile &,
            const std::shared_ptr<memory::Budget> &,
            bool verify_blob,
            CsvResult &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            const CsvRow &);
        bool fingerprint(const io::ReadOnlyFile &,
            std::string &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token);
        bool valid_name(std::string_view, bool &operation_output, diagnostics::Failure &operation_failure);
        bool validate_source(const Source &, diagnostics::Failure &);
        bool is_sha(std::string_view);
    } // namespace detail
} // namespace qcodex::names
