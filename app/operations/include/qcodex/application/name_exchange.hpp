#pragma once
#include <qcodex/application/sources.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/names/service.hpp>
namespace qcodex::application {
    /**
     * @brief 名称核验的域、原始整数键与待验证候选文本。
     */
    struct NameLookupRequest {
        std::string domain;
        std::uint64_t key = 0;
        std::vector<std::string> candidates;
    };
    /**
     * @brief 名称结果导入报告及对应发布信封，分别保留应用成果和来源约束。
     */
    struct PublicationImportReport {
        names::ResultsImportReport imported;
        names::PublicationEnvelope publication;
    };
    /// @note 仅当名称导入命令省略来源时解析当前选中登记。
    bool resolve_name_import_source(const sources::ResourceService &,
        const sources::Library &,
        const assets::SourceService &,
        SourceSelection,
        source::SourceContext &,
        diagnostics::Failure &,
        std::stop_token = {});
    bool lookup_name(const source::SourceContext &,
        const names::DictionaryService &,
        const NameLookupRequest &,
        names::ResolvedName &,
        diagnostics::Failure &,
        std::stop_token = {});
    bool export_name_targets(const catalog::Service &,
        const source::SourceContext &,
        const names::TargetExportRequest &,
        const std::filesystem::path &,
        names::TargetExport &,
        diagnostics::Failure &,
        std::stop_token = {});
    bool import_names(const catalog::Service &,
        const source::SourceContext &,
        const std::filesystem::path &,
        bool dry_run,
        names::ResultsImportReport &,
        diagnostics::Failure &,
        std::stop_token = {});
    bool import_name_publication(const catalog::Service &,
        const source::SourceContext &,
        const std::filesystem::path &,
        std::optional<std::string>,
        bool dry_run,
        const std::filesystem::path &,
        PublicationImportReport &,
        diagnostics::Failure &,
        std::stop_token = {});
    bool read_name_import_status(const catalog::Service &,
        const source::SourceContext &,
        names::ImportStatus &,
        diagnostics::Failure &,
        std::stop_token = {});
    bool name_import_status_json(const catalog::Service &,
        const source::SourceContext &,
        std::string &,
        diagnostics::Failure &,
        std::stop_token = {});
    bool verify_name_imports(const catalog::Service &,
        const source::SourceContext &,
        names::VerifyImports &,
        diagnostics::Failure &,
        std::stop_token = {});
    bool clear_name_imports(const catalog::Service &,
        const source::SourceContext &,
        std::string_view envelope,
        names::ClearImports &,
        diagnostics::Failure &,
        std::stop_token = {});
} // namespace qcodex::application
