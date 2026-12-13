#include <qcodex/measurement/scope.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/assets/log.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/assets/source_service.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <set>
#include <qcodex/io/error.hpp>

namespace qcodex::assets {
    void log_asset_failure(diagnostics::Severity severity,
        std::string_view category,
        const diagnostics::Failure &failure,
        const asset::AssetRef &ref,
        std::string_view context,
        std::source_location location) noexcept {
        diagnostics::log_at(severity,
            location,
            category,
            failure,
            "{} source={} provider={} family={} format_version={} adapter={} reader={} catalog={} source_id={} "
            "asset={} generation={} revision={} type={} ordinal={} native_key={} object={} locator_format={} locator_version={}",
            context,
            diagnostics::path_text(ref.source_path),
            ref.identity.provider_id,
            ref.identity.family_id,
            ref.identity.format_version,
            ref.adapter_revision,
            ref.reader_revision,
            ref.catalog_id,
            ref.source_id,
            ref.asset_id,
            ref.source_generation,
            ref.source_revision,
            ref.type_id,
            ref.ordinal,
            ref.native_key ? std::string_view(*ref.native_key) : std::string_view{},
            ref.object_key ? std::string_view(*ref.object_key) : std::string_view{},
            ref.payload.format,
            ref.payload.version);
    }
    bool SourceService::audit_sources(const source::SourceContext &c,
        std::vector<asset::SourceCandidate> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (c.members.empty()) {
            const asset::ISourceAdapter *provider;
            if (!adapter(c, provider, operation_failure)) {
                return false;
            }
            std::vector<asset::SourceCandidate> result;
            if (!provider->audit_sources(c, result, operation_failure, stop)) {
                return false;
            }
            operation_output = std::move(result);
            return true;
        }
        std::vector<asset::SourceCandidate> result;
        std::set<std::filesystem::path> seen;
        for (const auto &member : c.members) {
            std::vector<asset::SourceCandidate> candidates;
            if (!audit_sources(member, candidates, operation_failure, stop)) {
                return false;
            }
            for (auto &candidate : candidates) {
                if (seen.insert(candidate.path).second) {
                    result.push_back(std::move(candidate));
                }
            }
        }
        operation_output = std::move(result);
        return true;
    }
    bool SourceService::audit(const source::SourceContext &installation,
        const std::filesystem::path &path,
        asset::SourceParseAudit &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::ParseAuditOptions &options,
        std::stop_token stop,
        const catalog::IReferences *references) const {
        if (!installation.members.empty()) {
            const source::SourceContext *read_1;
            if (!context(installation, path, read_1, operation_failure, {}, stop)) {
                return false;
            }
            return audit((*read_1), path, operation_output, operation_failure, options, stop, references);
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const asset::ISourceAdapter *read_2;
        if (!adapter(installation, read_2, operation_failure)) {
            return false;
        }
        const auto &provider = (*read_2);
        qcodex::asset::SourceParseAudit result;
        if (!provider.audit(installation, path, options, result, operation_failure, stop, references)) {
            QCODEX_LOG_ERROR("Source.ParseAudit",
                operation_failure,
                "source={} provider={} family={} format_version={}",
                diagnostics::path_text(path),
                installation.identity.provider_id,
                installation.identity.family_id,
                installation.identity.format_version);
            return false;
        }
        const auto &declared = description(provider);
        if (!result.lease || result.input_sha256.empty() || result.identity != declared.identity ||
            result.adapter_revision != declared.adapter_revision ||
            result.reader_revision != declared.reader_revision) {
            operation_failure =
                diagnostics::Failure{"initialization_defect", "Parsing audit returned an incomplete source identity"};
            return false;
        }
        if (!result.lease->verify(operation_failure)) {
            return false;
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        for (const auto &record : result.audit.records) {
            if (record.status != "failed" && record.status != "partial" && record.status != "input_missing") {
                continue;
            }
            for (const auto &diagnostic : record.diagnostics) {
                QCODEX_LOG_WARNING("Source.ParseAudit",
                    (diagnostics::Failure{diagnostic.code, diagnostic.message}),
                    "source={} provider={} family={} format_version={} reader={} type={} ordinal={} native_key=0x{:016x} checker={} header_bytes={}",
                    diagnostics::path_text(result.path),
                    result.identity.provider_id,
                    result.identity.family_id,
                    result.identity.format_version,
                    result.reader_revision,
                    record.type_id,
                    record.ordinal,
                    record.native_key,
                    record.checker,
                    record.header_bytes);
            }
        }
        operation_output = std::move(result);
        return true;
    }
    const asset::SourceAdapterDescription &SourceService::description(const asset::ISourceAdapter &provider) const {
        for (std::size_t i = 0; i < adapters.size(); ++i) {
            if (adapters[i].get() == &provider) {
                return source_metadata[i].source;
            }
        }
        diagnostics::fatal("Unregistered source adapter");
    }
    bool SourceService::adapter(const source::SourceContext &installation,
        const asset::ISourceAdapter *&output,
        diagnostics::Failure &failure) const {
        for (std::size_t i = 0; i < adapters.size(); ++i) {
            const auto &declared = source_metadata[i].source;
            if (declared.identity == installation.identity) {
                if (declared.adapter_revision != installation.adapter_revision) {
                    failure = {"adapter_mismatch",
                        localization::message("message.source-service.sourcecontext_source_adapter_revisions_differ")};
                    return false;
                }
                output = adapters[i].get();
                return true;
            }
        }
        failure = {"unsupported_source",
            localization::message("message.source-service.no_source_adapter_is_ready_for_this_installation")};
        return false;
    }
    namespace {
        /** @brief 核验提供方结果与冻结引用的一致性，不替代具体数据布局或物理 lease 核验。 */
        bool receipt_matches(
            const asset::SourceReceipt &receipt, const asset::AssetRef &actual, const asset::AssetRef &expected) {
            return receipt.lease && actual == expected && receipt.identity == expected.identity &&
                receipt.adapter_revision == expected.adapter_revision &&
                receipt.reader_revision == expected.reader_revision &&
                io::path_key(receipt.path) == io::path_key(expected.source_path) &&
                receipt.input_sha256 == expected.source_revision;
        }

        bool publishable(const asset::SourceReceipt &receipt, diagnostics::Failure &failure, std::stop_token cancel) {
            QCODEX_MEASURE_SCOPE(Assets::VerifyPublishable);
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            if (!receipt.lease->verify(failure)) {
                return false;
            }
            if (cancel.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            return true;
        }
        bool scope_key(
            const source::SourceContext &c, std::string &operation_output, diagnostics::Failure &operation_failure) {
            const auto &identity = c.identity;
            std::string path;
            if (!io::encode_path(c.asset_root, path, operation_failure)) {
                return false;
            }
            operation_output = std::to_string(path.size()) + ":" + path + ":" + identity.provider_id + ":" +
                identity.family_id + ":" + identity.format_version + ":";
            return true;
        }
    } // namespace
    bool SourceService::context(const source::SourceContext &installation,
        const std::filesystem::path &path,
        const source::SourceContext *&output,
        diagnostics::Failure &failure,
        std::string_view reader,
        std::stop_token cancel,
        const source::FormatIdentity *identity) const {
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        const auto key = io::path_key(path);
        std::vector<const source::SourceContext *> matches, containers;
        const auto collect = [&](const auto &self, const source::SourceContext &member) -> bool {
            if (!member.members.empty()) {
                for (const auto &child : member.members) {
                    if (!self(self, child)) {
                        return false;
                    }
                }
                return true;
            }
            if (identity && member.identity != *identity) {
                return true;
            }
            const asset::ISourceAdapter *provider;
            if (!adapter(member, provider, failure)) {
                return false;
            }
            const auto root = io::path_key(member.asset_root);
            if (&member != &installation && key != root && key.parent_path() != root) {
                const auto relative = key.lexically_relative(root);
                if (!description(*provider).recursive_sources || relative.empty() || *relative.begin() == L"..") {
                    return true;
                }
            }
            if (!reader.empty() && description(*provider).reader_revision != reader) {
                return true;
            }
            matches.push_back(&member);
            if (key == root) {
                containers.push_back(&member);
            }
            return true;
        };
        if (!collect(collect, installation)) {
            return false;
        }
        // A path-only operation addresses the declared physical container itself.
        // Asset reads supply identity and can legitimately address embedded assets in that file.
        if (!identity && reader.empty() && !containers.empty()) {
            matches = std::move(containers);
        }
        if (matches.size() > 1 && !identity) {
            std::vector<const source::SourceContext *> recognized;
            for (const auto *member : matches) {
                const asset::ISourceAdapter *provider;
                if (!adapter(*member, provider, failure)) {
                    return false;
                }
                bool accepts = false;
                if (!provider->recognizes(path, accepts, failure, cancel)) {
                    return false;
                }
                if (accepts) {
                    recognized.push_back(member);
                }
            }
            matches = std::move(recognized);
        }
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        if (matches.size() != 1) {
            failure = {"source_changed",
                localization::message(
                    "message.source-service.resource_does_not_have_an_unambiguous_reader_context_in_this_installation")};
            return false;
        }
        output = matches.front();
        return true;
    }
    bool SourceService::context(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        const source::SourceContext *&output,
        diagnostics::Failure &failure,
        std::stop_token cancel) const {
        return context(installation, ref.source_path, output, failure, ref.reader_revision, cancel, &ref.identity);
    }
    bool SourceService::prepare_read(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        ReadBinding &output,
        diagnostics::Failure &failure,
        std::stop_token cancel) const {
        QCODEX_MEASURE_SCOPE(Assets::PrepareRead);
        ReadBinding selected;
        if (!context(installation, ref, selected.context, failure, cancel) ||
            !adapter(*selected.context, selected.provider, failure)) {
            return false;
        }
        const auto &declared = description(*selected.provider);
        if (ref.identity != selected.context->identity || ref.adapter_revision != declared.adapter_revision ||
            ref.reader_revision != declared.reader_revision || ref.payload.provider_id != ref.identity.provider_id) {
            failure = {"source_changed",
                localization::message("message.source-service.asset_reference_belongs_to_a_different_source_reader")};
            return false;
        }
        output = selected;
        return true;
    }
    bool SourceService::descriptor(const source::SourceContext &installation,
        asset::SourceAdapterDescription &operation_output,
        diagnostics::Failure &operation_failure) const {
        if (installation.members.empty()) {
            const asset::ISourceAdapter *provider;
            if (!adapter(installation, provider, operation_failure)) {
                return false;
            }
            auto result = description(*provider);
            if (!installation.text_encoding.empty() && !result.display_name_reader_revision.empty()) {
                result.display_name_reader_revision += ":encoding=" + installation.text_encoding;
            }
            operation_output = std::move(result);
            return true;
        }
        asset::SourceAdapterDescription result;
        result.identity = installation.identity;
        result.adapter_revision = installation.adapter_revision;
        result.discovery_scope = "installation-resources";
        std::set<std::string> revisions, display_revisions;
        const auto append = [](auto &out, const auto &input) {
            for (const auto &value : input) {
                if (std::ranges::find(out, value) == out.end()) {
                    out.push_back(value);
                }
            }
        };
        for (const auto &member : installation.members) {
            asset::SourceAdapterDescription d;
            if (!descriptor(member, d, operation_failure)) {
                return false;
            }
            append(result.material_type_ids, d.material_type_ids);
            append(result.asset_source_formats, d.asset_source_formats);
            append(result.asset_object_formats, d.asset_object_formats);
            append(result.display_name_domains, d.display_name_domains);
            append(result.localization_encodings, d.localization_encodings);
            if (!d.name_reader_revision.empty()) {
                revisions.insert(d.reader_revision + ":" + d.name_reader_revision);
            }
            if (!d.display_name_reader_revision.empty()) {
                display_revisions.insert(d.reader_revision + ":" + d.display_name_reader_revision);
            }
        }
        if (!revisions.empty()) {
            result.name_reader_revision = "installation-names/1";
            for (const auto &revision : revisions) {
                result.name_reader_revision += ":" + revision;
            }
        }
        if (!display_revisions.empty()) {
            result.display_name_reader_revision = "installation-display-names/1";
            for (const auto &revision : display_revisions) {
                result.display_name_reader_revision += ":" + revision;
            }
        }
        operation_output = std::move(result);
        return true;
    }
    std::optional<SourceMetadata> SourceService::metadata(const source::FormatIdentity &identity) const {
        const auto found = std::ranges::find_if(source_metadata, [&](const auto &value) {
            return value.source.identity == identity;
        });
        return found == source_metadata.end() ? std::nullopt : std::optional<SourceMetadata>(*found);
    }
    const asset::DomainDeclaration *SourceService::domain(
        const source::SourceContext &installation, std::string_view type_id) const {
        if (!installation.members.empty()) {
            for (const auto &member : installation.members) {
                if (const auto *result = domain(member, type_id)) {
                    return result;
                }
            }
            return nullptr;
        }
        std::string normalized(type_id);
        for (auto &c : normalized) {
            if (c >= 'A' && c <= 'Z') {
                c += 32;
            }
        }
        for (const auto &metadata : source_metadata) {
            if (metadata.source.identity == installation.identity) {
                for (const auto &domain : metadata.domains) {
                    if (std::ranges::find(domain.type_ids, normalized) != domain.type_ids.end()) {
                        return &domain;
                    }
                }
            }
        }
        return nullptr;
    }
    bool SourceService::declared_types(const source::SourceContext &installation,
        std::vector<asset::SourceTypeCount> &operation_output,
        diagnostics::Failure &operation_failure) const {
        if (installation.members.empty()) {
            const asset::ISourceAdapter *provider;
            if (!adapter(installation, provider, operation_failure)) {
                return false;
            }
            for (std::size_t i = 0; i < adapters.size(); ++i) {
                if (adapters[i].get() == provider) {
                    operation_output = source_metadata[i].types;
                    return true;
                }
            }
            diagnostics::fatal("Unregistered source adapter");
        }
        std::vector<asset::SourceTypeCount> result;
        std::set<std::string> seen;
        for (const auto &member : installation.members) {
            std::vector<asset::SourceTypeCount> types;
            if (!declared_types(member, types, operation_failure)) {
                return false;
            }
            for (auto &type : types) {
                if (seen.insert(type.type_id).second) {
                    result.push_back(std::move(type));
                }
            }
        }
        operation_output = std::move(result);
        return true;
    }
    bool SourceService::file_names_needed(const source::SourceContext &installation,
        const asset::FileNameTarget &target,
        bool &operation_output,
        diagnostics::Failure &operation_failure) const {
        if (!installation.members.empty()) {
            const source::SourceContext *member;
            if (!context(installation,
                    target.source.path,
                    member,
                    operation_failure,
                    target.source.reader_revision,
                    {},
                    &target.source.identity)) {
                return false;
            }
            return file_names_needed(*member, target, operation_output, operation_failure);
        }

        const asset::ISourceAdapter *provider;
        if (!adapter(installation, provider, operation_failure)) {
            return false;
        }
        const auto &value = *provider;
        const auto &d = description(value);
        const auto &ref = target.source;
        if (ref.identity != installation.identity || ref.adapter_revision != d.adapter_revision ||
            ref.reader_revision != d.reader_revision) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message(
                    "message.source-service.name_target_belongs_to_a_different_source_reader")};
            return false;
        }
        operation_output = value.file_names_needed(target);
        return true;
    }
    bool SourceService::file_names(const source::SourceContext &installation,
        const asset::FileNameTarget &target,
        asset::SourceNames &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) const {
        if (!installation.members.empty()) {
            const source::SourceContext *read_1;
            if (!context(installation,
                    target.source.path,
                    read_1,
                    operation_failure,
                    target.source.reader_revision,
                    cancel,
                    &target.source.identity)) {
                return false;
            }
            return file_names((*read_1), target, operation_output, operation_failure, cancel);
        }

        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const asset::ISourceAdapter *read_2;
        if (!adapter(installation, read_2, operation_failure)) {
            return false;
        }
        const auto &value = (*read_2);
        const auto &d = description(value);
        const auto &ref = target.source;
        if (d.name_reader_revision.empty()) {
            operation_failure = diagnostics::Failure{"unsupported_names",
                qcodex::localization::message("message.source-service.no_file_name_reader_is_registered")};
            return false;
        }
        if (ref.identity != installation.identity || ref.adapter_revision != d.adapter_revision ||
            ref.reader_revision != d.reader_revision) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message(
                    "message.source-service.name_target_belongs_to_a_different_source_reader")};
            return false;
        }
        qcodex::asset::SourceNames result;
        if (!value.file_names(installation, target, result, operation_failure, cancel)) {
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!result.lease || result.identity != ref.identity || result.adapter_revision != d.adapter_revision ||
            result.reader_revision != d.reader_revision || result.name_reader_revision != d.name_reader_revision ||
            result.target != target || io::path_key(result.path) != io::path_key(ref.path) ||
            result.input_sha256 != target.input_sha256) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.source-service.name_result_differs_from_its_indexed_input")};
            return false;
        }
        if (!result.lease->verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool SourceService::display_names(const source::SourceContext &installation,
        std::span<const asset::DisplayNameTarget> targets,
        asset::SourceDisplayNames &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const catalog::IReferences *references,
        const asset::DisplayNameProgressSink &progress) const {
        if (!installation.members.empty()) {
            asset::SourceDisplayNames result;
            for (const auto &member : installation.members) {
                std::vector<asset::DisplayNameTarget> selected;
                for (const auto &target : targets) {
                    const source::SourceContext *owner;
                    if (!context(installation, target.asset, owner, operation_failure, stop)) {
                        return false;
                    }
                    if (owner == &member) {
                        selected.push_back(target);
                    }
                }
                if (selected.empty()) {
                    continue;
                }
                asset::SourceDisplayNames value;
                if (!display_names(member,
                        selected,
                        value,
                        operation_failure,
                        stop,
                        references,
                        [progress, completed = result.entries.size(), total = targets.size()](
                            const asset::DisplayNameProgress &event) {
                    if (progress) {
                        progress({event.phase, event.source, completed + event.completed, total});
                    }
                })) {
                    return false;
                }
                for (auto &entry : value.entries) {
                    result.entries.push_back(std::move(entry));
                }
                for (auto &source : value.sources) {
                    result.sources.push_back(std::move(source));
                }
                for (auto &lookup : value.lookups) {
                    result.lookups.push_back(std::move(lookup));
                }
                for (auto &state : value.membership) {
                    result.membership.push_back(std::move(state));
                }
            }
            operation_output = std::move(result);
            return true;
        }
        if (targets.empty()) {
            operation_output = asset::SourceDisplayNames{};
            return true;
        }
        std::unique_ptr<asset::ISourceDisplayNamesReader> reader;
        if (!open_display_names(installation, targets.front().asset, reader, operation_failure)) {
            return false;
        }
        reader->set_progress(progress);
        return reader->read(targets, operation_output, operation_failure, stop, references);
    }
    namespace {
        class CheckedDisplayNames final : public asset::ISourceDisplayNamesReader {
        public:
            CheckedDisplayNames(source::SourceContext context,
                const asset::ISourceAdapter &provider,
                asset::SourceAdapterDescription declared,
                std::unique_ptr<asset::ISourceDisplayNamesReader> reader)
                : installation(std::move(context)), provider(provider), declared(std::move(declared)),
                  prepared(std::move(reader)) {}
            void set_progress(const asset::DisplayNameProgressSink &progress) override {
                if (prepared) {
                    prepared->set_progress(progress);
                }
            }
            bool read(std::span<const asset::DisplayNameTarget> targets,
                asset::SourceDisplayNames &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token stop,
                const catalog::IReferences *references) override {
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                for (const auto &target : targets) {
                    if (target.asset.identity != installation.identity ||
                        target.asset.adapter_revision != declared.adapter_revision ||
                        target.asset.reader_revision != declared.reader_revision) {
                        operation_failure = diagnostics::Failure{"source_changed",
                            localization::message(
                                "message.source-service.display_name_target_belongs_to_a_different_reader")};
                        return false;
                    }
                }
                asset::SourceDisplayNames result;
                if (prepared) {
                    if (!prepared->read(targets, result, operation_failure, stop, references)) {
                        return false;
                    }
                } else {
                    qcodex::asset::SourceDisplayNames input_value;
                    if (!provider.display_names(
                            installation, targets, input_value, operation_failure, stop, references)) {
                        return false;
                    }
                    result = std::move(input_value);
                };
                for (const auto &source : result.sources) {
                    if (!source.lease || source.identity != installation.identity ||
                        source.adapter_revision != declared.adapter_revision ||
                        source.reader_revision != declared.reader_revision) {
                        operation_failure = diagnostics::Failure{"source_changed",
                            localization::message(
                                "message.source-service.display_name_input_belongs_to_a_different_reader")};
                        return false;
                    }
                    if (!source.lease->verify(operation_failure)) {
                        return false;
                    }
                }
                for (const auto &entry : result.entries) {
                    if (std::ranges::none_of(targets, [&](const auto &target) {
                        return target.asset == entry.asset;
                    })) {
                        operation_failure = diagnostics::Failure{"source_changed",
                            localization::message(
                                "message.source-service.display_name_result_differs_from_its_requested_occurrence")};
                        return false;
                    }
                }
                if ((stop).stop_requested()) {
                    operation_failure = diagnostics::cancellation_failure();
                    return false;
                }

                operation_output = std::move(result);
                return true;
            }

        private:
            source::SourceContext installation;
            const asset::ISourceAdapter &provider;
            asset::SourceAdapterDescription declared;
            std::unique_ptr<asset::ISourceDisplayNamesReader> prepared;
        };
    } // namespace
    bool SourceService::open_display_names(const source::SourceContext &installation,
        const asset::AssetRef &anchor,
        std::unique_ptr<asset::ISourceDisplayNamesReader> &operation_output,
        diagnostics::Failure &operation_failure) const {
        const source::SourceContext *member;
        if (!context(installation, anchor, member, operation_failure)) {
            return false;
        }
        const asset::ISourceAdapter *provider;
        if (!adapter(*member, provider, operation_failure)) {
            return false;
        }
        std::unique_ptr<asset::ISourceDisplayNamesReader> reader;
        if (!provider->open_display_names(*member, anchor, reader, operation_failure)) {
            return false;
        }
        operation_output =
            std::make_unique<CheckedDisplayNames>(*member, *provider, description(*provider), std::move(reader));
        return true;
    }

    bool SourceService::discover(const source::SourceContext &installation,
        SourceDiscovery &output,
        diagnostics::Failure &failure,
        std::stop_token cancel) const {
        return discover_selected(installation, {}, false, output, failure, cancel);
    }
    bool SourceService::discover_selected(const source::SourceContext &installation,
        std::span<const std::string> types,
        bool filter_types,
        SourceDiscovery &output,
        diagnostics::Failure &failure,
        std::stop_token cancel) const {
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        SourceDiscovery result;
        if (installation.members.empty()) {
            const asset::ISourceAdapter *provider;
            if (!adapter(installation, provider, failure)) {
                return false;
            }
            diagnostics::Failure discovery_failure;
            asset::SourceCandidates discovered;
            const bool found = filter_types
                ? provider->discover_types(installation, types, discovered, discovery_failure, cancel)
                : provider->discover(installation, discovered, discovery_failure, cancel);
            if (!found) {
                if (discovery_failure.kind == diagnostics::FailureKind::cancelled) {
                    failure = std::move(discovery_failure);
                    return false;
                }
                result.failures.push_back({installation, std::move(discovery_failure), {}});
            } else {
                result.candidates = std::move(discovered.candidates);
                for (auto &file : discovered.failures) {
                    result.failures.push_back({installation, std::move(file.failure), std::move(file.path)});
                }
                result.completed_sources = 1;
            }
        } else {
            for (const auto &member : installation.members) {
                std::vector<std::string> selected;
                if (filter_types) {
                    std::vector<asset::SourceTypeCount> declared;
                    if (!declared_types(member, declared, failure)) {
                        return false;
                    }
                    for (const auto &type : types) {
                        if (std::ranges::find(declared, type, &asset::SourceTypeCount::type_id) != declared.end()) {
                            selected.push_back(type);
                        }
                    }
                    if (selected.empty()) {
                        continue;
                    }
                }
                SourceDiscovery found;
                if (!discover_selected(member, selected, filter_types, found, failure, cancel)) {
                    return false;
                }
                std::string prefix;
                if (!scope_key(member, prefix, failure)) {
                    return false;
                }
                for (auto &candidate : found.candidates) {
                    candidate.provider_key = prefix + candidate.provider_key;
                    if (!io::encode_path(
                            candidate.path.lexically_relative(installation.input), candidate.display_name, failure)) {
                        return false;
                    }
                    result.candidates.push_back(std::move(candidate));
                }
                for (auto &unavailable : found.failures) {
                    result.failures.push_back(std::move(unavailable));
                }
                result.completed_sources += found.completed_sources;
            }
        }
        if (cancel.stop_requested()) {
            failure = diagnostics::cancellation_failure();
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool SourceService::observe(const source::SourceContext &installation,
        const std::filesystem::path &path,
        asset::SourceCandidate &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) const {
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!installation.members.empty()) {
            const source::SourceContext *member;
            if (!context(installation, path, member, operation_failure, {}, cancel)) {
                return false;
            }
            asset::SourceCandidate result;
            if (!observe(*member, path, result, operation_failure, cancel)) {
                return false;
            }
            std::string prefix;
            if (!scope_key(*member, prefix, operation_failure)) {
                return false;
            }
            result.provider_key = prefix + result.provider_key;
            std::string name;
            if (!io::encode_path(result.path.lexically_relative(installation.input), name, operation_failure)) {
                return false;
            }
            result.display_name = std::move(name);
            operation_output = std::move(result);
            return true;
        }
        const asset::ISourceAdapter *provider;
        if (!adapter(installation, provider, operation_failure)) {
            return false;
        }
        asset::SourceCandidate result;
        if (!provider->observe(installation, path, result, operation_failure, cancel)) {
            return false;
        }
        operation_output = std::move(result);
        return true;
    }
    bool SourceService::discover_types(const source::SourceContext &installation,
        std::span<const std::string> types,
        SourceDiscovery &output,
        diagnostics::Failure &failure,
        std::stop_token cancel) const {
        return discover_selected(installation, types, true, output, failure, cancel);
    }
    bool SourceService::record_available(const source::SourceContext &installation, const asset::AssetRef &ref) const {
        ReadBinding binding;
        diagnostics::Failure failure;
        return prepare_read(installation, ref, binding, failure, {}) && binding.provider->record_available(ref);
    }

    bool SourceService::record(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        asset::SourceRecord &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const catalog::IReferences *references) const {
        ReadBinding binding;
        if (!prepare_read(installation, ref, binding, operation_failure, stop)) {
            return false;
        }
        const auto &value = *binding.provider;

        qcodex::asset::SourceRecord out;
        if (!value.record(*binding.context, ref, out, operation_failure, stop, references)) {
            return false;
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!receipt_matches(out, out.asset, ref)) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message(
                    "message.source-service.record_result_differs_from_its_asset_occurrence")};
            return false;
        }
        if (!publishable(out, operation_failure, stop)) {
            return false;
        }

        operation_output = std::move(out);
        return true;
    }
    bool SourceService::record_shared(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        std::shared_ptr<const asset::SourceRecord> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const catalog::IReferences *references,
        bool include_body) const {
        ReadBinding binding;
        if (!prepare_read(installation, ref, binding, operation_failure, stop)) {
            return false;
        }
        const auto &value = *binding.provider;

        std::shared_ptr<const qcodex::asset::SourceRecord> out;
        if (!value.record_shared(*binding.context, ref, out, operation_failure, stop, references, include_body)) {
            return false;
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!out || !receipt_matches(*out, out->asset, ref)) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message(
                    "message.source-service.record_result_differs_from_its_asset_occurrence")};
            return false;
        }
        if (!publishable(*out, operation_failure, stop)) {
            return false;
        }

        operation_output = std::move(out);
        return true;
    }
    bool SourceService::text(const source::SourceContext &installation,
        const asset::AssetRef &reference,
        asset::SourceText &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel) const {
        ReadBinding binding;
        if (!prepare_read(installation, reference, binding, operation_failure, cancel)) {
            return false;
        }
        const auto &value = *binding.provider;

        qcodex::asset::SourceText result;
        if (!value.text(*binding.context, reference, result, operation_failure, cancel)) {
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!receipt_matches(result, result.asset, reference) || result.entry.ordinal != reference.ordinal) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.source-service.text_result_differs_from_its_asset_occurrence")};
            return false;
        }
        if (!publishable(result, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    SourceService::SourceService(std::vector<std::unique_ptr<asset::ISourceAdapter>> adapters)
        : adapters(std::move(adapters)) {
        for (std::size_t n = 0; n < this->adapters.size(); ++n) {
            if (!this->adapters[n]) {
                diagnostics::fatal("Null source adapter");
            }
            const auto d = this->adapters[n]->descriptor();
            if (d.identity.provider_id.empty() || d.identity.family_id.empty() || d.identity.format_version.empty() ||
                d.adapter_revision.empty() || d.reader_revision.empty()) {
                diagnostics::fatal("Incomplete source adapter identity");
            }
            for (std::size_t p = 0; p < n; ++p) {
                if (source_metadata[p].source.identity == d.identity) {
                    diagnostics::fatal("Duplicate source adapter identity");
                }
            }
            SourceMetadata metadata{d, this->adapters[n]->declared_types(), this->adapters[n]->domains()};
            std::set<std::string> types, claimed, domains;
            for (const auto &type : metadata.types) {
                if (!type.type_id.starts_with(d.identity.provider_id + ":") || !types.insert(type.type_id).second) {
                    diagnostics::fatal("Invalid or duplicate declared source type");
                }
            }
            for (auto &domain : metadata.domains) {
                if (domain.id.empty() || domain.type_ids.empty() || domain.contract.empty() ||
                    !domains.insert(domain.id).second ||
                    (domain.capability.preview == asset::DomainClass::unsupported &&
                        (!domain.reason || domain.reason->empty()))) {
                    diagnostics::fatal("Invalid source domain declaration");
                }
                std::ranges::sort(domain.type_ids);
                for (const auto &type : domain.type_ids) {
                    if (!types.contains(type) || !claimed.insert(type).second) {
                        diagnostics::fatal("Source type has unknown or multiple domain ownership");
                    }
                }
            }
            if (types != claimed) {
                diagnostics::fatal("Source type has no domain declaration");
            }
            std::ranges::sort(metadata.domains, {}, &asset::DomainDeclaration::id);
            source_metadata.push_back(std::move(metadata));
        }
    }
    bool SourceService::image_available(
        const source::SourceContext &installation, const asset::AssetRef &reference) const {
        ReadBinding binding;
        diagnostics::Failure failure;
        return prepare_read(installation, reference, binding, failure, {}) &&
            binding.provider->image_available(reference);
    }

    bool SourceService::image(const source::SourceContext &installation,
        const asset::AssetRef &reference,
        asset::SourceImage &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::ImageReadOptions &options,
        std::stop_token cancel,
        const catalog::IReferences *references) const {
        ReadBinding binding;
        if (!prepare_read(installation, reference, binding, operation_failure, cancel)) {
            return false;
        }
        const auto &value = *binding.provider;

        qcodex::asset::SourceImage result;
        if (!value.image(*binding.context, reference, options, result, operation_failure, cancel, references)) {
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!receipt_matches(result, result.asset, reference)) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.source-service.image_result_differs_from_its_asset_occurrence")};
            return false;
        }
        if (!publishable(result, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool SourceService::image_shared(const source::SourceContext &installation,
        const asset::AssetRef &reference,
        std::shared_ptr<const asset::SourceImage> &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::ImageReadOptions &options,
        std::stop_token cancel,
        const catalog::IReferences *references) const {
        ReadBinding binding;
        if (!prepare_read(installation, reference, binding, operation_failure, cancel)) {
            return false;
        }
        const auto &value = *binding.provider;

        std::shared_ptr<const qcodex::asset::SourceImage> result;
        if (!value.image_shared(*binding.context, reference, options, result, operation_failure, cancel, references)) {
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!result || !receipt_matches(*result, result->asset, reference)) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.source-service.image_result_differs_from_its_asset_occurrence")};
            return false;
        }
        if (!publishable(*result, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool SourceService::model_available(const source::SourceContext &installation, const asset::AssetRef &ref) const {
        ReadBinding binding;
        diagnostics::Failure failure;
        return prepare_read(installation, ref, binding, failure, {}) && binding.provider->model_available(ref);
    }

    bool SourceService::geometry_preview(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        const asset::GeometryPreviewOptions &options,
        asset::GeometryPreviewSource &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const catalog::IReferences *references) const {
        QCODEX_MEASURE_SCOPE(Assets::GeometryPreview);
        ReadBinding binding;
        if (!prepare_read(installation, ref, binding, operation_failure, stop)) {
            return false;
        }
        const auto &provider = *binding.provider;

        qcodex::asset::GeometryPreviewSource result;
        if (!provider.geometry_preview(*binding.context, ref, options, result, operation_failure, stop, references)) {
            return false;
        }
        if (!std::visit([&](const auto &value) -> bool {
            if (!value || !receipt_matches(*value, value->asset, ref)) {
                operation_failure =
                    diagnostics::Failure{"source_changed", "Geometry preview differs from its source occurrence"};
                return false;
            }
            if constexpr (requires { value->coverage; }) {
                if (!value->validate(operation_failure)) {
                    return false;
                }

            } else if constexpr (requires { value->model; }) {
                if (!value->model.validate(operation_failure)) {
                    return false;
                }

            } else if (!value->scene.validate(operation_failure)) {
                return false;
            }
            return publishable(*value, operation_failure, stop);
        }, result)) {
            return false;
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool SourceService::open_model_materials(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        std::unique_ptr<asset::IModelMaterialsReader> &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const catalog::IReferences *references) const {
        ReadBinding binding;
        return prepare_read(installation, ref, binding, failure, stop) &&
            binding.provider->open_model_materials(*binding.context, ref, output, failure, stop, references);
    }
    bool SourceService::model_materials(const source::SourceContext &installation,
        std::span<const asset::AssetRef> refs,
        asset::ModelMaterialBatch &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const catalog::IReferences *references,
        asset::IModelMaterialsReader *prepared) const {
        if (refs.empty()) {
            failure = {"invalid_arguments", "A model material batch must contain a source occurrence"};
            return false;
        }
        ReadBinding binding;
        if (!prepare_read(installation, refs.front(), binding, failure, stop)) {
            return false;
        }
        for (const auto &ref : refs) {
            if (ref.identity != refs.front().identity || ref.source_id != refs.front().source_id ||
                ref.source_path != refs.front().source_path || ref.source_revision != refs.front().source_revision ||
                ref.source_generation != refs.front().source_generation ||
                ref.reader_revision != refs.front().reader_revision) {
                failure = {"invalid_arguments", "Model material batch contains different source identities"};
                return false;
            }
        }
        std::unique_ptr<asset::IModelMaterialsReader> local;
        if (!prepared) {
            if (!binding.provider->open_model_materials(
                    *binding.context, refs.front(), local, failure, stop, references)) {
                return false;
            }
            prepared = local.get();
        }
        asset::ModelMaterialBatch result;
        if (!prepared->read(refs, result, failure, stop)) {
            return false;
        }
        if (!result.lease || result.models.size() != refs.size()) {
            failure = {"source_changed", "Model material batch differs from its frozen input"};
            return false;
        }
        for (std::size_t n = 0; n < refs.size(); ++n) {
            if (result.models[n].asset != refs[n] || !receipt_matches(result, refs[n], refs[n])) {
                failure = {"source_changed", "Model material result differs from its source occurrence"};
                return false;
            }
        }
        if (!publishable(result, failure, stop)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool SourceService::model(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        asset::SourceModel &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::ModelReadOptions &options,
        std::stop_token cancel,
        const catalog::IReferences *references) const {
        QCODEX_MEASURE_SCOPE(Model::Read);
        ReadBinding binding;
        if (!prepare_read(installation, ref, binding, operation_failure, cancel)) {
            return false;
        }
        const auto &value = *binding.provider;

        qcodex::asset::SourceModel result;
        if (!value.model(*binding.context, ref, options, result, operation_failure, cancel, references)) {
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!receipt_matches(result, result.asset, ref)) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.source-service.model_result_differs_from_its_asset_occurrence")};
            return false;
        }
        if (!publishable(result, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool SourceService::model_shared(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        std::shared_ptr<const asset::SourceModel> &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::ModelReadOptions &options,
        std::stop_token cancel,
        const catalog::IReferences *references) const {
        QCODEX_MEASURE_SCOPE(Model::ReadShared);
        ReadBinding binding;
        if (!prepare_read(installation, ref, binding, operation_failure, cancel)) {
            return false;
        }
        const auto &value = *binding.provider;

        std::shared_ptr<const qcodex::asset::SourceModel> result;
        if (!value.model_shared(*binding.context, ref, options, result, operation_failure, cancel, references)) {
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!result || !receipt_matches(*result, result->asset, ref)) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.source-service.model_result_differs_from_its_asset_occurrence")};
            return false;
        }
        if (!publishable(*result, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool SourceService::animation_available(
        const source::SourceContext &installation, const asset::AssetRef &ref) const {
        ReadBinding binding;
        diagnostics::Failure failure;
        return prepare_read(installation, ref, binding, failure, {}) && binding.provider->animation_available(ref);
    }

    bool SourceService::animation(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        asset::SourceAnimation &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::AnimationReadOptions &options,
        std::stop_token cancel,
        const catalog::IReferences *references) const {
        ReadBinding binding;
        if (!prepare_read(installation, ref, binding, operation_failure, cancel)) {
            return false;
        }
        const auto &value = *binding.provider;

        if (!value.animation_available(ref)) {
            operation_failure = diagnostics::Failure{"unsupported_type",
                qcodex::localization::message("message.source-service.asset_has_no_animation_content_reader")};
            return false;
        }
        qcodex::asset::SourceAnimation result;
        if (!value.animation(*binding.context, ref, options, result, operation_failure, cancel, references)) {
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!receipt_matches(result, result.asset, ref)) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.source-service.animation_result_differs_from_asset_occurrence")};
            return false;
        }
        if (!result.data.validate(operation_failure)) {
            return false;
        }

        if (!publishable(result, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool SourceService::animation_shared(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        std::shared_ptr<const asset::SourceAnimation> &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::AnimationReadOptions &options,
        std::stop_token cancel,
        const catalog::IReferences *references) const {
        ReadBinding binding;
        if (!prepare_read(installation, ref, binding, operation_failure, cancel)) {
            return false;
        }
        const auto &value = *binding.provider;

        if (!value.animation_available(ref)) {
            operation_failure = diagnostics::Failure{"unsupported_type",
                qcodex::localization::message("message.source-service.asset_has_no_animation_content_reader")};
            return false;
        }
        std::shared_ptr<const qcodex::asset::SourceAnimation> result;
        if (!value.animation_shared(*binding.context, ref, options, result, operation_failure, cancel, references)) {
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!result || !receipt_matches(*result, result->asset, ref)) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.source-service.animation_result_differs_from_asset_occurrence")};
            return false;
        }
        if (!result->data.validate(operation_failure)) {
            return false;
        }

        if (!publishable(*result, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool SourceService::skeleton(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        asset::SourceSkeleton &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const catalog::IReferences *references) const {
        ReadBinding binding;
        if (!prepare_read(installation, ref, binding, operation_failure, cancel)) {
            return false;
        }
        const auto &value = *binding.provider;

        if (!value.model_available(ref)) {
            operation_failure = diagnostics::Failure{"unsupported_type",
                qcodex::localization::message("message.source-service.asset_has_no_model_content_reader")};
            return false;
        }
        qcodex::asset::SourceSkeleton result;
        if (!value.skeleton(*binding.context, ref, result, operation_failure, cancel, references)) {
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!receipt_matches(result, result.asset, ref)) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.source-service.skeleton_result_differs_from_asset_occurrence")};
            return false;
        }
        if (!result.skeleton.validate(operation_failure)) {
            return false;
        }

        if (!publishable(result, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool SourceService::audio_available(const source::SourceContext &installation, const asset::AssetRef &ref) const {
        ReadBinding binding;
        diagnostics::Failure failure;
        return prepare_read(installation, ref, binding, failure, {}) && binding.provider->audio_available(ref);
    }

    bool SourceService::audio(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        asset::SourceAudio &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const catalog::IReferences *references,
        const asset::AudioReadOptions &options) const {
        ReadBinding binding;
        if (!prepare_read(installation, ref, binding, operation_failure, cancel)) {
            return false;
        }
        const auto &value = *binding.provider;

        if (!value.audio_available(ref)) {
            operation_failure = diagnostics::Failure{"unsupported_type",
                qcodex::localization::message("message.source-service.asset_has_no_audio_content_reader")};
            return false;
        }
        qcodex::asset::SourceAudio result;
        if (!value.audio(*binding.context, ref, result, operation_failure, cancel, references, options)) {
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!receipt_matches(result, result.asset, ref)) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.source-service.audio_result_differs_from_asset_occurrence")};
            return false;
        }
        if (!asset::validate_audio(result.data, operation_failure)) {
            return false;
        }

        if (!publishable(result, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool SourceService::audio_shared(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        std::shared_ptr<const asset::SourceAudio> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const catalog::IReferences *references,
        const asset::AudioReadOptions &options) const {
        ReadBinding binding;
        if (!prepare_read(installation, ref, binding, operation_failure, cancel)) {
            return false;
        }
        const auto &value = *binding.provider;

        if (!value.audio_available(ref)) {
            operation_failure = diagnostics::Failure{"unsupported_type",
                qcodex::localization::message("message.source-service.asset_has_no_audio_content_reader")};
            return false;
        }
        std::shared_ptr<const qcodex::asset::SourceAudio> result;
        if (!value.audio_shared(*binding.context, ref, result, operation_failure, cancel, references, options)) {
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!result || !receipt_matches(*result, result->asset, ref)) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.source-service.audio_result_differs_from_asset_occurrence")};
            return false;
        }
        if (!asset::validate_audio(result->data, operation_failure)) {
            return false;
        }

        if (!publishable(*result, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool SourceService::material_available(
        const source::SourceContext &installation, const asset::AssetRef &ref) const {
        ReadBinding binding;
        diagnostics::Failure failure;
        return prepare_read(installation, ref, binding, failure, {}) && binding.provider->material_available(ref);
    }

    bool SourceService::scene_available(const source::SourceContext &installation, const asset::AssetRef &ref) const {
        ReadBinding binding;
        diagnostics::Failure failure;
        return prepare_read(installation, ref, binding, failure, {}) && binding.provider->scene_available(ref);
    }

    bool SourceService::scene(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        asset::SourceScene &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::SceneReadOptions &options,
        std::stop_token cancel,
        const catalog::IReferences *references) const {
        ReadBinding binding;
        if (!prepare_read(installation, ref, binding, operation_failure, cancel)) {
            return false;
        }
        const auto &value = *binding.provider;

        if (!value.scene_available(ref)) {
            operation_failure = diagnostics::Failure{"unsupported_type",
                qcodex::localization::message("message.source-service.asset_has_no_scene_content_reader")};
            return false;
        }
        qcodex::asset::SourceScene result;
        if (!value.scene(*binding.context, ref, options, result, operation_failure, cancel, references)) {
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!receipt_matches(result, result.asset, ref)) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.source-service.scene_result_differs_from_its_asset_occurrence")};
            return false;
        }
        if (!publishable(result, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool SourceService::scene_shared(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        std::shared_ptr<const asset::SourceScene> &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::SceneReadOptions &options,
        std::stop_token cancel,
        const catalog::IReferences *references) const {
        ReadBinding binding;
        if (!prepare_read(installation, ref, binding, operation_failure, cancel)) {
            return false;
        }
        const auto &value = *binding.provider;

        if (!value.scene_available(ref)) {
            operation_failure = diagnostics::Failure{"unsupported_type",
                qcodex::localization::message("message.source-service.asset_has_no_scene_content_reader")};
            return false;
        }
        std::shared_ptr<const qcodex::asset::SourceScene> result;
        if (!value.scene_shared(*binding.context, ref, options, result, operation_failure, cancel, references)) {
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!result || !receipt_matches(*result, result->asset, ref)) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.source-service.scene_result_differs_from_its_asset_occurrence")};
            return false;
        }
        if (!publishable(*result, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool SourceService::material(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        asset::SourceMaterial &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::MaterialReadOptions &options,
        std::stop_token cancel,
        const catalog::IReferences *references) const {
        ReadBinding binding;
        if (!prepare_read(installation, ref, binding, operation_failure, cancel)) {
            return false;
        }
        const auto &value = *binding.provider;

        qcodex::asset::SourceMaterial result;
        if (!value.material(*binding.context, ref, options, result, operation_failure, cancel, references)) {
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!receipt_matches(result, result.asset, ref) || result.material >= result.appearance.materials.size()) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message(
                    "message.source-service.material_result_differs_from_its_asset_occurrence")};
            return false;
        }
        if (!publishable(result, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool SourceService::material_shared(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        std::shared_ptr<const asset::SourceMaterial> &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::MaterialReadOptions &options,
        std::stop_token cancel,
        const catalog::IReferences *references) const {
        ReadBinding binding;
        if (!prepare_read(installation, ref, binding, operation_failure, cancel)) {
            return false;
        }
        const auto &value = *binding.provider;

        std::shared_ptr<const qcodex::asset::SourceMaterial> result;
        if (!value.material_shared(*binding.context, ref, options, result, operation_failure, cancel, references)) {
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!result || !receipt_matches(*result, result->asset, ref) ||
            result->material >= result->appearance.materials.size()) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message(
                    "message.source-service.material_result_differs_from_its_asset_occurrence")};
            return false;
        }
        if (!publishable(*result, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool SourceService::inspect(const source::SourceContext &game,
        const std::filesystem::path &path,
        asset::SourceInspection &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const asset::SourceProgressSink &progress) const {
        if (!game.members.empty()) {
            const source::SourceContext *member;
            if (!context(game, path, member, operation_failure, {}, cancel)) {
                return false;
            }
            return inspect(*member, path, operation_output, operation_failure, cancel, progress);
        }

        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        for (const auto &adapter : this->adapters) {
            const auto &d = description(*adapter);
            if (d.identity != game.identity) {
                continue;
            }
            if (d.adapter_revision != game.adapter_revision) {
                operation_failure = diagnostics::Failure{"adapter_mismatch",
                    qcodex::localization::message(
                        "message.source-service.sourcecontext_source_adapter_revisions_differ")};
                return false;
            }
            qcodex::asset::SourceInspection result;
            if (!adapter->inspect(game, path, result, operation_failure, cancel, progress)) {
                return false;
            }
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (result.identity != game.identity || result.adapter_revision != game.adapter_revision ||
                result.reader_revision != d.reader_revision || !result.lease || result.input_sha256.empty()) {
                operation_failure = diagnostics::Failure{"initialization_defect",
                    qcodex::localization::message(
                        "message.source-service.source_adapter_returned_an_incomplete_or_different_source_identity")};
                return false;
            }
            if (!result.native_entries.empty() || result.index_complete) {
                if (result.native_entries.size() != result.declared_asset_slots ||
                    result.indexed_body_bytes > result.effective_body_bytes) {
                    operation_failure = diagnostics::Failure{"initialization_defect",
                        qcodex::localization::message(
                            "message.source-service.source_identity_walk_differs_from_declared_directory_extent")};
                    return false;
                }
                for (std::size_t n = 0; n < result.native_entries.size(); ++n) {
                    const auto &entry = result.native_entries[n];
                    if (entry.ordinal != n || entry.type_id.empty() || (!entry.identity_verified && entry.native_key)) {
                        operation_failure = diagnostics::Failure{"initialization_defect",
                            qcodex::localization::message(
                                "message.source-service.source_identity_entry_is_unverified_or_out_of_order")};
                        return false;
                    }
                }
                if (result.index_complete &&
                    (result.identity_diagnostic || std::ranges::any_of(result.native_entries, [](const auto &entry) {
                    return !entry.identity_verified;
                }))) {
                    operation_failure = diagnostics::Failure{"initialization_defect",
                        qcodex::localization::message(
                            "message.source-service.source_adapter_claimed_an_incomplete_native_walk_as_complete")};
                    return false;
                }
            }
            std::set<std::string> objects;
            for (std::size_t n = 0; n < result.objects.size(); ++n) {
                const auto &object = result.objects[n];
                if (object.ordinal != n || object.key.empty() || object.format.empty() ||
                    !objects.insert(object.key).second) {
                    operation_failure = diagnostics::Failure{"initialization_defect",
                        qcodex::localization::message(
                            "message.source-service.source_objects_are_out_of_order_or_have_duplicate_identities")};
                    return false;
                }
            }
            for (const auto &entry : result.native_entries) {
                if (entry.object_key &&
                    (!objects.contains(*entry.object_key) || !entry.input_sha256 || entry.input_sha256->empty())) {
                    operation_failure = diagnostics::Failure{"initialization_defect",
                        qcodex::localization::message(
                            "message.source-service.embedded_occurrence_has_no_source_object_or_content_revision")};
                    return false;
                }
            }
            if (!result.lease->verify(operation_failure)) {
                return false;
            }

            operation_output = std::move(result);
            return true;
        }
        operation_failure = diagnostics::Failure{"unsupported_source",
            qcodex::localization::message(
                "message.source-service.no_source_reader_is_ready_for_this_exact_installation_identity")};
        return false;
    }
    namespace {
        class IndexSink final : public asset::ISourceIndexSink {
        public:
            IndexSink(asset::ISourceIndexSink &next, std::stop_token stop, std::span<const std::string> types = {})
                : next(next), stop(stop), types(types) {}
            bool begin(const asset::SourceIndex &source, diagnostics::Failure &failure) override {
                return next.begin(source, failure);
            }
            bool unit(const asset::SourceIndexUnit &value, diagnostics::Failure &failure) override {
                return next.unit(value, failure);
            }
            bool entry(asset::SourceIdentityEntry value, diagnostics::Failure &failure) override {
                if ((this->stop).stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }

                const bool ordered = this->types.empty() ? value.ordinal == entries
                                                         : (!previous_entry || value.ordinal > *previous_entry);
                if (!ordered || value.type_id.empty() || (!value.identity_verified && value.native_key) ||
                    (!this->types.empty() && std::ranges::find(this->types, value.type_id) == this->types.end())) {
                    failure = {"initialization_defect",
                        qcodex::localization::message(
                            "message.source-service.source_identity_entry_is_unverified_or_out_of_order")};
                    return false;
                }
                if (value.object_key && (!value.input_sha256 || value.input_sha256->empty())) {
                    failure = {"initialization_defect",
                        qcodex::localization::message(
                            "message.source-service.embedded_occurrence_has_no_content_revision")};
                    return false;
                }
                previous_entry = value.ordinal;
                ++entries;
                walked += value.identity_verified;
                return this->next.entry(std::move(value), failure);
            }
            bool object(asset::SourceObject value, diagnostics::Failure &failure) override {
                if ((this->stop).stop_requested()) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }

                const bool ordered = this->types.empty() ? value.ordinal == objects
                                                         : (!previous_object || value.ordinal > *previous_object);
                if (!ordered || value.key.empty() || value.format.empty()) {
                    failure = {"initialization_defect",
                        qcodex::localization::message("message.source-service.source_object_is_empty_or_out_of_order")};
                    return false;
                }
                previous_object = value.ordinal;
                ++objects;
                return this->next.object(std::move(value), failure);
            }
            std::uint64_t entries = 0, objects = 0, walked = 0;

        private:
            asset::ISourceIndexSink &next;
            std::stop_token stop;
            std::span<const std::string> types;
            std::optional<std::uint64_t> previous_entry, previous_object;
        };
    } // namespace
    bool SourceService::index(const source::SourceContext &game,
        const std::filesystem::path &path,
        asset::ISourceIndexSink &sink,
        asset::SourceIndex &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const asset::SourceProgressSink &progress) const {
        if (!game.members.empty()) {
            const source::SourceContext *member;
            if (!context(game, path, member, operation_failure, {}, stop)) {
                return false;
            }
            return index(*member, path, sink, operation_output, operation_failure, stop, progress);
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const asset::ISourceAdapter *implementation;
        if (!adapter(game, implementation, operation_failure)) {
            return false;
        }
        const auto &provider = *implementation;
        const auto &declared = description(provider);
        IndexSink checked(sink, stop);
        qcodex::asset::SourceIndex result;
        if (!provider.index(game, path, checked, result, operation_failure, stop, progress)) {
            return false;
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!result.indexed_types.empty() || result.selected_types_complete || result.identity != game.identity ||
            result.adapter_revision != game.adapter_revision || result.reader_revision != declared.reader_revision ||
            !result.lease || result.input_sha256.empty()) {
            operation_failure = diagnostics::Failure{"initialization_defect",
                qcodex::localization::message(
                    "message.source-service.source_adapter_returned_an_incomplete_or_different_source_identity")};
            return false;
        }
        if (checked.entries || result.index_complete) {
            if (checked.entries != result.declared_asset_slots ||
                result.indexed_body_bytes > result.effective_body_bytes) {
                operation_failure = diagnostics::Failure{"initialization_defect",
                    qcodex::localization::message(
                        "message.source-service.source_identity_walk_differs_from_declared_directory_extent")};
                return false;
            }
            if (result.index_complete && (result.identity_diagnostic || checked.walked != checked.entries)) {
                operation_failure = diagnostics::Failure{"initialization_defect",
                    qcodex::localization::message(
                        "message.source-service.source_adapter_claimed_an_incomplete_native_walk_as_complete")};
                return false;
            }
        }
        if (!result.lease->verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool SourceService::index_types(const source::SourceContext &game,
        const std::filesystem::path &path,
        std::span<const std::string> types,
        asset::ISourceIndexSink &sink,
        asset::SourceIndex &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const asset::SourceProgressSink &progress) const {
        if (!game.members.empty()) {
            const source::SourceContext *member_context;
            if (!context(game, path, member_context, operation_failure, {}, stop)) {
                return false;
            }
            const auto &member = *member_context;
            std::vector<asset::SourceTypeCount> declared;
            if (!declared_types(member, declared, operation_failure)) {
                return false;
            }
            std::vector<std::string> selected;
            for (const auto &type : types) {
                if (std::ranges::find(declared, type, &asset::SourceTypeCount::type_id) != declared.end()) {
                    selected.push_back(type);
                }
            }
            return index_types(member, path, selected, sink, operation_output, operation_failure, stop, progress);
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (types.empty()) {
            operation_failure = diagnostics::Failure{"invalid_arguments",
                qcodex::localization::message("message.source-service.filtered_indexing_requires_declared_types")};
            return false;
        }
        const asset::ISourceAdapter *implementation;
        if (!adapter(game, implementation, operation_failure)) {
            return false;
        }
        const auto &provider = *implementation;
        const auto &declared = description(provider);
        IndexSink checked(sink, stop, types);
        qcodex::asset::SourceIndex result;
        if (!provider.index_types(game, path, types, checked, result, operation_failure, stop, progress)) {
            return false;
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!std::ranges::equal(result.indexed_types, types) || result.identity != game.identity ||
            result.adapter_revision != game.adapter_revision || result.reader_revision != declared.reader_revision ||
            !result.lease || result.input_sha256.empty()) {
            operation_failure = diagnostics::Failure{"initialization_defect",
                qcodex::localization::message(
                    "message.source-service.filtered_index_differs_from_its_requested_coverage_or_source")};
            return false;
        }
        if (checked.entries != result.declared_asset_slots || result.indexed_body_bytes > result.effective_body_bytes ||
            (result.selected_types_complete && checked.walked != checked.entries)) {
            operation_failure = diagnostics::Failure{"initialization_defect",
                qcodex::localization::message(
                    "message.source-service.filtered_index_claimed_an_incomplete_selected_walk_as_complete")};
            return false;
        }
        if (result.index_complete && (result.identity_diagnostic || checked.walked != checked.entries)) {
            operation_failure = diagnostics::Failure{"initialization_defect",
                qcodex::localization::message(
                    "message.source-service.filtered_index_claimed_an_incomplete_full_native_walk_as_complete")};
            return false;
        }
        for (const auto &type : result.types) {
            if (std::ranges::find(types, type.type_id) == types.end()) {
                operation_failure = diagnostics::Failure{"initialization_defect",
                    qcodex::localization::message("message.source-service.filtered_index_declared_an_unrelated_type")};
                return false;
            }
        }
        if (!result.lease->verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool SourceService::localize(const source::SourceContext &game,
        const std::filesystem::path &path,
        asset::SourceLocalization &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const asset::SourceProgressSink &progress,
        const asset::LocalizationReadOptions &options) const {
        if (!game.members.empty()) {
            const source::SourceContext *read_1;
            if (!context(game, path, read_1, operation_failure, {}, cancel)) {
                return false;
            }
            return localize((*read_1), path, operation_output, operation_failure, cancel, progress, options);
        }

        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        auto selected = options;
        if (selected.encoding.empty()) {
            selected.encoding = game.text_encoding;
        }
        for (const auto &adapter : this->adapters) {
            const auto &d = description(*adapter);
            if (d.identity != game.identity) {
                continue;
            }
            if (d.adapter_revision != game.adapter_revision) {
                operation_failure = diagnostics::Failure{"adapter_mismatch",
                    qcodex::localization::message(
                        "message.source-service.sourcecontext_source_adapter_revisions_differ")};
                return false;
            }
            qcodex::asset::SourceLocalization result;
            if (!adapter->localize(game, path, result, operation_failure, cancel, progress, selected)) {
                QCODEX_LOG_ERROR("Source.Localize",
                    operation_failure,
                    "source={} provider={} family={} format_version={} encoding={}",
                    diagnostics::path_text(path),
                    game.identity.provider_id,
                    game.identity.family_id,
                    game.identity.format_version,
                    selected.encoding);
                return false;
            }
            if ((cancel).stop_requested()) {
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }

            if (result.identity != game.identity || result.adapter_revision != game.adapter_revision ||
                result.reader_revision != d.reader_revision || !result.lease || result.input_sha256.empty() ||
                result.parsed_asset_slots > result.declared_asset_slots ||
                (!selected.encoding.empty() && result.encoding != selected.encoding)) {
                operation_failure = diagnostics::Failure{"initialization_defect",
                    qcodex::localization::message(
                        "message.source-service.source_localization_returned_an_incomplete_or_different_identity")};
                return false;
            }
            std::optional<std::uint64_t> previous;
            for (const auto &entry : result.entries) {
                if (entry.ordinal >= result.parsed_asset_slots || (previous && entry.ordinal <= *previous) ||
                    (entry.text && entry.decode_error) || (entry.text && !entry.raw) ||
                    (entry.raw && !entry.text && !entry.decode_error)) {
                    operation_failure = diagnostics::Failure{"initialization_defect",
                        qcodex::localization::message(
                            "message.source-service.localization_entries_lost_source_order_or_decoding_status")};
                    return false;
                }
                previous = entry.ordinal;
            }
            if (!result.lease->verify(operation_failure)) {
                return false;
            }

            for (const auto &entry : result.entries) {
                if (entry.decode_error) {
                    QCODEX_LOG_WARNING("Source.Localize",
                        (diagnostics::Failure{entry.decode_error->code, entry.decode_error->message}),
                        "source={} provider={} family={} format_version={} reader={} encoding={} ordinal={} key=0x{:016x}",
                        diagnostics::path_text(result.path),
                        result.identity.provider_id,
                        result.identity.family_id,
                        result.identity.format_version,
                        result.reader_revision,
                        result.encoding,
                        entry.ordinal,
                        entry.key);
                }
            }
            operation_output = std::move(result);
            return true;
        }
        operation_failure = diagnostics::Failure{"unsupported_source",
            qcodex::localization::message(
                "message.source-service.no_localization_reader_is_ready_for_this_exact_installation_identity")};
        return false;
    }
} // namespace qcodex::assets

namespace qcodex::assets {
    bool SourceService::preview(const asset::SourceReceipt &source,
        const asset::AppearanceData *appearance,
        std::span<const asset::MeshData> meshes,
        const asset::SceneGeometry *scene,
        std::uint32_t index,
        const material::InstanceDesc &authored,
        asset::MaterialPreviewPurpose purpose,
        asset::MaterialPreview &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) const {
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!appearance || index >= appearance->materials.size() || !source.lease) {
            operation_failure = diagnostics::Failure{"required_input_missing",
                qcodex::localization::message("message.source-service.preview_material_source_is_unavailable")};
            return false;
        }
        const asset::ISourceAdapter *provider = nullptr;
        for (const auto &value : this->adapters) {
            const auto &d = description(*value);
            if (d.identity == source.identity && d.adapter_revision == source.adapter_revision &&
                d.reader_revision == source.reader_revision) {
                provider = value.get();
                break;
            }
        }
        if (!provider) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message("message.source-service.preview_belongs_to_a_different_source_reader")};
            return false;
        }
        if (!source.lease->verify(operation_failure)) {
            return false;
        }

        qcodex::asset::MaterialPreview result;
        if (!provider->material_preview(
                source, *appearance, index, authored, purpose, meshes, scene, result, operation_failure, stop)) {
            return false;
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (result.material != index || result.instance.algorithm != authored.algorithm ||
            result.instance.program != authored.program) {
            operation_failure = diagnostics::Failure{"invalid_content",
                qcodex::localization::message(
                    "message.source-service.preview_preparation_changed_its_selected_material")};
            return false;
        }
        std::set<std::uint32_t> seen;
        for (const auto &vertex : result.vertices) {
            if (vertex.mesh_index >= meshes.size() || !vertex.selected || !seen.insert(vertex.mesh_index).second) {
                operation_failure = diagnostics::Failure{"invalid_content",
                    qcodex::localization::message(
                        "message.source-service.preview_vertex_result_has_a_different_mesh_identity")};
                return false;
            }
            if (vertex.inputs) {
                if (!vertex.inputs->validate(meshes[vertex.mesh_index].positions.size(), operation_failure)) {
                    return false;
                }
            }
        }
        if (!source.lease->verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
    bool SourceService::material_preview(const asset::SourceModel &source,
        std::uint32_t index,
        const material::InstanceDesc &authored,
        asset::MaterialPreview &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        asset::MaterialPreviewPurpose purpose,
        const asset::AppearanceData *images) const {
        return preview(source,
            images ? images : (source.appearance ? &*source.appearance : nullptr),
            purpose == asset::MaterialPreviewPurpose::geometry ? std::span<const asset::MeshData>(source.model.meshes)
                                                               : std::span<const asset::MeshData>{},
            nullptr,
            index,
            authored,
            purpose,
            operation_output,
            operation_failure,
            stop);
    }
    bool SourceService::material_preview(const asset::SourceScene &source,
        std::uint32_t index,
        const material::InstanceDesc &authored,
        asset::MaterialPreview &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        asset::MaterialPreviewPurpose purpose,
        const asset::AppearanceData *images) const {
        return preview(source,
            images ? images : (source.appearance ? &*source.appearance : nullptr),
            purpose == asset::MaterialPreviewPurpose::geometry ? std::span<const asset::MeshData>(source.scene.meshes)
                                                               : std::span<const asset::MeshData>{},
            purpose == asset::MaterialPreviewPurpose::geometry ? &source.scene : nullptr,
            index,
            authored,
            purpose,
            operation_output,
            operation_failure,
            stop);
    }
    bool SourceService::material_preview(const asset::SourceGeometryPreview &source,
        std::uint32_t index,
        const material::InstanceDesc &authored,
        asset::MaterialPreview &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        asset::MaterialPreviewPurpose purpose,
        const asset::AppearanceData *images) const {
        return preview(source,
            images ? images : (source.appearance ? &*source.appearance : nullptr),
            purpose == asset::MaterialPreviewPurpose::geometry ? std::span<const asset::MeshData>(source.scene.meshes)
                                                               : std::span<const asset::MeshData>{},
            purpose == asset::MaterialPreviewPurpose::geometry ? &source.scene : nullptr,
            index,
            authored,
            purpose,
            operation_output,
            operation_failure,
            stop);
    }
    bool SourceService::material_preview(const asset::SourceMaterial &source,
        std::uint32_t index,
        const material::InstanceDesc &authored,
        asset::MaterialPreview &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        asset::MaterialPreviewPurpose,
        const asset::AppearanceData *images) const {
        return preview(source,
            images ? images : &source.appearance,
            {},
            nullptr,
            index,
            authored,
            asset::MaterialPreviewPurpose::material_instance,
            operation_output,
            operation_failure,
            stop);
    }
} // namespace qcodex::assets

namespace qcodex::assets {
    bool SourceService::material_image(const source::SourceContext &installation,
        const asset::SourceReceipt &source,
        const asset::AppearanceData &appearance,
        std::uint32_t index,
        asset::SourceMaterialImage &operation_output,
        diagnostics::Failure &operation_failure,
        const asset::ImageReadOptions &options,
        std::stop_token stop,
        const catalog::IReferences *references) const {
        if (!installation.members.empty()) {
            const source::SourceContext *read_1;
            if (!context(installation,
                    source.path,
                    read_1,
                    operation_failure,
                    source.reader_revision,
                    stop,
                    &source.identity)) {
                return false;
            }
            return material_image(
                (*read_1), source, appearance, index, operation_output, operation_failure, options, stop, references);
        }

        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const asset::ISourceAdapter *read_2;
        if (!adapter(installation, read_2, operation_failure)) {
            return false;
        }
        const auto &provider = (*read_2);
        const auto &descriptor = description(provider);
        if (source.identity != installation.identity || source.adapter_revision != descriptor.adapter_revision ||
            source.reader_revision != descriptor.reader_revision || !source.lease) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message(
                    "message.source-service.image_resource_belongs_to_a_different_retained_reader")};
            return false;
        }
        if (index >= appearance.images.size()) {
            operation_failure = diagnostics::Failure{"invalid_image_resource",
                qcodex::localization::message("message.source-service.image_resource_index_exceeds_its_document")};
            return false;
        }
        const auto &expected = appearance.images[index];
        if (!source.lease->verify(operation_failure)) {
            return false;
        }

        qcodex::asset::SourceMaterialImage result;
        if (!provider.material_image(
                installation, source, expected, index, options, result, operation_failure, stop, references)) {
            return false;
        }
        if ((stop).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        const auto &a = expected.description;
        const auto &b = result.image.description;
        if (!result.lease || result.identity != source.identity || result.adapter_revision != source.adapter_revision ||
            result.reader_revision != source.reader_revision || result.input_sha256 != source.input_sha256 ||
            result.image_index != index || result.image.payload != expected.payload ||
            result.image.source_asset_id != expected.source_asset_id || a.logical_key != b.logical_key ||
            a.width != b.width || a.height != b.height || a.depth != b.depth || a.array_layers != b.array_layers ||
            a.mip_count != b.mip_count || a.dxgi_format != b.dxgi_format || a.internal_format != b.internal_format ||
            a.dimension != b.dimension || a.srgb != b.srgb) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message(
                    "message.source-service.image_resource_result_differs_from_its_retained_snapshot")};
            return false;
        }
        if (!source.lease->verify(operation_failure)) {
            return false;
        }

        if (!result.lease->verify(operation_failure)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::assets

namespace qcodex::assets {
    bool SourceService::references_available(
        const source::SourceContext &installation, const asset::AssetRef &ref) const {
        ReadBinding binding;
        diagnostics::Failure failure;
        return prepare_read(installation, ref, binding, failure, {}) && binding.provider->references_available(ref);
    }
    bool SourceService::references(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        asset::SourceReceipt &output,
        diagnostics::Failure &failure,
        std::stop_token stop,
        const catalog::IReferences *references) const {
        ReadBinding binding;
        if (!prepare_read(installation, ref, binding, failure, stop)) {
            return false;
        }
        asset::SourceReceipt result;
        if (!binding.provider->references(*binding.context, ref, result, failure, stop, references)) {
            return false;
        }
        if (!receipt_matches(result, ref, ref) || !result.reference_discovery) {
            failure = {
                "source_changed", "Native reference result differs from its frozen source or has no discovery graph"};
            return false;
        }
        if (!publishable(result, failure, stop)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool SourceService::native_asset(const source::SourceContext &installation,
        const asset::AssetRef &ref,
        asset::SourceNative &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token cancel,
        const catalog::IReferences *references) const {
        ReadBinding binding;
        if (!prepare_read(installation, ref, binding, operation_failure, cancel)) {
            return false;
        }
        const auto &source = *binding.provider;

        qcodex::asset::SourceNative result;
        if (!source.native_asset(*binding.context, ref, result, operation_failure, cancel, references)) {
            return false;
        }
        if ((cancel).stop_requested()) {
            operation_failure = diagnostics::cancellation_failure();
            return false;
        }

        if (!receipt_matches(result, result.asset, ref) || result.files.empty()) {
            operation_failure = diagnostics::Failure{"source_changed",
                qcodex::localization::message(
                    "message.source-service.native_result_differs_from_its_source_occurrence")};
            return false;
        }
        for (const auto &file : result.files) {
            std::span<const std::uint8_t> validation;
            if (!file.data.bytes(validation, operation_failure)) {
                return false;
            }
        }
        if (!publishable(result, operation_failure, cancel)) {
            return false;
        }

        operation_output = std::move(result);
        return true;
    }
} // namespace qcodex::assets
