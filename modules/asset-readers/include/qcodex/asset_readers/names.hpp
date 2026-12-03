#pragma once
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/names/dictionary.hpp>
#include <qcodex/asset/names.hpp>
#include <qcodex/names/exchange.hpp>
namespace qcodex::asset_readers {
    /**
     * @brief 格式名称交换是否支持及未支持的真实原因。
     */
    struct NameExchangeCapability {
        bool supported = false;
        localization::Text reason;
    };
    NameExchangeCapability name_exchange_capability(const source::FormatIdentity &);
    bool require_name_exchange(const source::FormatIdentity &, diagnostics::Failure &);
    std::vector<names::DictionaryFile> dictionary_files();
    asset::NormalizedNameKey asset_name_key(std::uint64_t);
    /**
     * @brief 按提供方规则核验原始名称键和候选文本，未知语义不猜测。
     */
    bool lookup_name(const source::FormatIdentity &,
        const names::IDictionary &,
        std::string_view domain,
        std::uint64_t key,
        names::ResolvedName &operation_output,
        diagnostics::Failure &operation_failure,
        std::span<const std::string> candidates = {},
        std::stop_token = {});
    bool export_name_targets(const source::FormatIdentity &,
        const names::TargetExportRequest &,
        const std::function<bool(names::TargetSelection &, diagnostics::Failure &)> &,
        names::TargetExport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
    bool import_name_results(const source::FormatIdentity &,
        std::string_view,
        bool dry_run,
        const names::ResolveNameTargets &,
        const names::ApplyNameImport &,
        names::ResultsImportReport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
    bool verify_name_imports(const source::FormatIdentity &,
        const names::AppliedImportView &,
        names::VerifyImports &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
    /// @brief 呈现提供方名称导入状态；编码失败返回明确诊断。
    bool name_import_status_json(const names::ImportStatus &, std::string &, diagnostics::Failure &);
    bool read_name_import_status(const source::FormatIdentity &,
        const names::AppliedImportView &,
        names::ImportStatus &,
        diagnostics::Failure &);
    bool load_name_publication(const source::FormatIdentity &,
        std::span<const std::byte> index,
        std::optional<std::string_view> revision,
        const names::ReadPublicationObject &,
        names::PublicationEnvelope &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
} // namespace qcodex::asset_readers
