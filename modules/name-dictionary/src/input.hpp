#pragma once
#include <qcodex/compression/zip.hpp>
#include <qcodex/names/service.hpp>
#include <qcodex/memory/budget.hpp>
#include <qcodex/io/read_only_file.hpp>

namespace qcodex::names {
    struct DictionaryService::Input {
        DictionaryFile spec;
        std::filesystem::path path;
        std::string blob;
        /// @brief 本地词表由已观察的同一个只读句柄解析并持有到提交。
        std::shared_ptr<const io::ReadOnlyFile> local_file;
        bool cdb = false;
        std::optional<compression::ZipEntry> archive_entry;
    };
    namespace detail {
        struct CsvResult {
            std::string blob;
            std::uint64_t rows = 0;
        };
        using CsvRow = std::function<bool(std::vector<std::string>, diagnostics::Failure &)>;
        using NameRow = std::function<bool(std::string_view, std::uint64_t, diagnostics::Failure &)>;
        /// @brief 读取 Saluki CDB 的名称序列；名称借用至回调返回，原始键区仅作结构校验。
        bool read_cdb(const io::ReadOnlyFile &,
            const std::shared_ptr<memory::Budget> &,
            diagnostics::Failure &,
            std::stop_token,
            const NameRow &);
        bool read_cdb(std::span<const std::byte>,
            const std::shared_ptr<memory::Budget> &,
            diagnostics::Failure &,
            std::stop_token,
            const NameRow &);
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
