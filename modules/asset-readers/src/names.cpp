#include <qcodex/asset_readers/names.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/asset_readers/ff24/names.hpp>
#include <qcodex/asset_readers/ff25/names.hpp>
namespace qcodex::asset_readers {
    NameExchangeCapability name_exchange_capability(const source::FormatIdentity &id) {
        if (ff25::supports_name_exchange(id)) {
            return {true, {}};
        }
        return {false,
            localization::message("message.name-exchange.name_exchange_has_not_been_migrated_for_this_provider")};
    }
    bool require_name_exchange(const source::FormatIdentity &id, diagnostics::Failure &failure) {
        const auto capability = name_exchange_capability(id);
        if (capability.supported) {
            return true;
        }
        failure = {"unsupported_build", capability.reason};
        return false;
    }
    std::vector<names::DictionaryFile> dictionary_files() {
        auto files = ff25::dictionary_files();
        const auto count = files.size();
        for (std::size_t n = 0; n < count; ++n) {
            if (files[n].domain == "asset") {
                auto file = files[n];
                file.domain = "native:24:asset";
                file.revision = "iw-fnv1a63-v1";
                file.hash_name = ff24::dictionary_asset_key;
                files.push_back(std::move(file));
            }
        }
        return files;
    }
    asset::NormalizedNameKey asset_name_key(std::uint64_t k) {
        return ff25::asset_name_key(k);
    }
    bool lookup_name(const source::FormatIdentity &id,
        const names::IDictionary &d,
        std::string_view domain,
        std::uint64_t k,
        names::ResolvedName &operation_output,
        diagnostics::Failure &operation_failure,
        std::span<const std::string> c,
        std::stop_token s) {
        if (id.family_id == "fastfile" && id.format_version == "24") {
            return ff24::lookup_name(id, domain, k, operation_output, operation_failure, c, s);
        }
        return ff25::lookup_name(id, d, domain, k, operation_output, operation_failure, c, s);
    }
    bool export_name_targets(const source::FormatIdentity &id,
        const names::TargetExportRequest &r,
        const std::function<bool(names::TargetSelection &, diagnostics::Failure &)> &f,
        names::TargetExport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token s) {
        if (!require_name_exchange(id, operation_failure)) {
            return false;
        }
        return ff25::export_name_targets(id, r, f, operation_output, operation_failure, s);
    }
    bool import_name_results(const source::FormatIdentity &id,
        std::string_view text,
        bool dry,
        const names::ResolveNameTargets &r,
        const names::ApplyNameImport &a,
        names::ResultsImportReport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token s) {
        if (!require_name_exchange(id, operation_failure)) {
            return false;
        }
        return ff25::import_name_results(id, text, dry, r, a, operation_output, operation_failure, s);
    }
    bool verify_name_imports(const source::FormatIdentity &id,
        const names::AppliedImportView &v,
        names::VerifyImports &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token s) {
        if (!require_name_exchange(id, operation_failure)) {
            return false;
        }
        return ff25::verify_name_imports(v, operation_output, operation_failure, s);
    }
    bool name_import_status_json(
        const names::ImportStatus &status, std::string &output, diagnostics::Failure &failure) {
        return ff25::name_import_status(status, output, failure);
    }
    bool read_name_import_status(const source::FormatIdentity &id,
        const names::AppliedImportView &v,
        names::ImportStatus &output,
        diagnostics::Failure &failure) {
        if (!require_name_exchange(id, failure)) {
            return false;
        }
        output = ff25::read_name_import_status(v);
        return true;
    }
    bool load_name_publication(const source::FormatIdentity &id,
        std::span<const std::byte> i,
        std::optional<std::string_view> r,
        const names::ReadPublicationObject &f,
        names::PublicationEnvelope &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token s) {
        if (!require_name_exchange(id, operation_failure)) {
            return false;
        }
        return ff25::load_name_publication(id, i, r, f, operation_output, operation_failure, s);
    }
} // namespace qcodex::asset_readers
