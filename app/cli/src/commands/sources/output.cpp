#include "output.hpp"
#include <qcodex/cli/commands.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/io/error.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <format>
#include <array>
#include "commands/names/presentation.hpp"

namespace qcodex::cli::source_output {
    struct Component {
        std::string path;
        std::uint64_t size = 0;
        std::optional<std::string> revision;
    };
    struct NativeEntry {
        std::uint64_t ordinal = 0;
        std::string type_id;
        std::optional<std::string> native_key;
        std::optional<NormalizedNamePresentation> normalized_name_key;
        bool identity_verified = false;
        std::optional<std::string> object_key, input_sha256;
    };
    struct WalkDiagnostic {
        std::string code, message;
        std::uint64_t ordinal = 0, consumed_bytes = 0;
    };
    /// @brief 原始本地化字节和已解码文本分别呈现，raw 的 null 与已终止空字符串分别保留。
    struct LocalizedEntry {
        std::uint64_t ordinal = 0;
        std::string key;
        std::optional<std::string> registered_key, raw_hex;
        bool terminated = false;
        std::optional<std::string> text;
        std::optional<DiagnosticPresentation> decode_error;
    };
}
namespace qcodex::cli {
    bool write_source(std::ostream &output, const asset::SourceInspection &source, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &issue) -> bool {
            if (!source.lease) {
                diagnostics::fatal(localization::render(
                    localization::message("message.commands.source_inspection_has_no_publication_lease")));
            }
            if (!source.lease->verify(issue)) {
                return false;
            }
            std::vector<source_output::Component> components;
            for (const auto &component : source.components) {
                source_output::Component row{{}, component.size, component.revision};
                if (!io::encode_path(component.path, row.path, issue)) {
                    return false;
                }
                components.push_back(std::move(row));
            }
            std::vector<source_output::NativeEntry> entries;
            for (const auto &entry : source.native_entries) {
                entries.push_back({entry.ordinal,
                    entry.type_id,
                    entry.native_key,
                    normalized_name_record(entry.normalized_name_key),
                    entry.identity_verified,
                    entry.object_key,
                    entry.input_sha256});
            }
            std::optional<source_output::WalkDiagnostic> diagnostic;
            if (source.identity_diagnostic) {
                const auto &value = *source.identity_diagnostic;
                diagnostic = source_output::WalkDiagnostic{
                    value.code, localization::render(value.message, "en"), value.ordinal, value.consumed_bytes};
            }
            std::string path;
            if (!io::encode_path(source.path, path, issue)) {
                return false;
            }
            const auto result = glz::obj{"schema",
                "qcodex.source-inspection/3",
                "status",
                "ok",
                "identity",
                glz::obj{"provider",
                    source.identity.provider_id,
                    "game",
                    source.identity.family_id,
                    "build",
                    source.identity.format_version},
                "adapter_revision",
                source.adapter_revision,
                "reader_revision",
                source.reader_revision,
                "path",
                path,
                "format",
                source.format,
                "input_sha256",
                source.input_sha256,
                "components",
                components,
                "patched",
                source.patched,
                "effective_body_bytes",
                source.effective_body_bytes,
                "scriptstring_slots",
                source.scriptstring_slots,
                "declared_asset_slots",
                source.declared_asset_slots,
                "index_complete",
                source.index_complete,
                "indexed_body_bytes",
                source.indexed_body_bytes,
                "identity_diagnostic",
                diagnostic,
                "native_entries",
                entries,
                "types",
                source.types,
                "objects",
                source.objects};
            std::string text;
            if (!encode_json(result, text, issue) || !source.lease->verify(issue)) {
                return false;
            }
            output << text << '\n';
            return true;
        });
    }
    bool write_localization(
        std::ostream &output, const asset::SourceLocalization &source, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &issue) -> bool {
            if (!source.lease) {
                diagnostics::fatal(localization::render(
                    localization::message("message.commands.localization_snapshot_has_no_publication_lease")));
            }
            if (!source.lease->verify(issue)) {
                return false;
            }
            std::vector<source_output::Component> components;
            for (const auto &component : source.components) {
                source_output::Component row{{}, component.size, component.revision};
                if (!io::encode_path(component.path, row.path, issue)) {
                    return false;
                }
                components.push_back(std::move(row));
            }
            std::vector<source_output::LocalizedEntry> rows;
            for (const auto &entry : source.entries) {
                source_output::LocalizedEntry row;
                row.ordinal = entry.ordinal;
                row.key = std::format("{:016x}", entry.key);
                if (entry.registered_key) {
                    row.registered_key = std::format("{:016x}", *entry.registered_key);
                }
                row.terminated = entry.raw.has_value();
                row.text = entry.text;
                if (entry.raw) {
                    std::string bytes;
                    for (const auto value : *entry.raw) {
                        bytes += std::format("{:02x}", value);
                    }
                    row.raw_hex = std::move(bytes);
                }
                if (entry.decode_error) {
                    row.decode_error = diagnostic_record(*entry.decode_error);
                }
                rows.push_back(std::move(row));
            }
            std::string path;
            if (!io::encode_path(source.path, path, issue)) {
                return false;
            }
            const auto result = glz::obj{"schema",
                "qcodex.source-localization/1",
                "status",
                "ok",
                "identity",
                glz::obj{"provider",
                    source.identity.provider_id,
                    "game",
                    source.identity.family_id,
                    "build",
                    source.identity.format_version},
                "adapter_revision",
                source.adapter_revision,
                "reader_revision",
                source.reader_revision,
                "path",
                path,
                "format",
                source.format,
                "encoding",
                source.encoding,
                "input_sha256",
                source.input_sha256,
                "components",
                components,
                "patched",
                source.patched,
                "declared_asset_slots",
                source.declared_asset_slots,
                "parsed_asset_slots",
                source.parsed_asset_slots,
                "consumed_bytes",
                source.consumed_bytes,
                "expected_occurrences",
                source.entries.size(),
                "records",
                rows};
            std::string text;
            if (!encode_json(result, text, issue) || !source.lease->verify(issue)) {
                return false;
            }
            output << text << '\n';
            return true;
        });
    }
    bool present_source_context(
        const source::SourceContext &source, SourceContextPresentation &output, diagnostics::Failure &failure) {
        SourceContextPresentation result;
        result.identity = {source.identity.provider_id, source.identity.family_id, source.identity.format_version};
        result.adapter_revision = source.adapter_revision;
        result.scope = source.members.empty() ? "physical" : "installation";
        if (!io::encode_path(source.input, result.input, failure) ||
            !io::encode_path(source.dependency_root, result.dependency_root, failure) ||
            !io::encode_path(source.asset_root, result.asset_root, failure)) {
            return false;
        }
        const auto append = [&](const auto &contexts, auto &rows) {
            for (const auto &context : contexts) {
                SourceContextPresentation row;
                if (!present_source_context(context, row, failure)) {
                    return false;
                }
                rows.push_back(std::move(row));
            }
            return true;
        };
        if (!append(source.members, result.members) || !append(source.ancestor_sources, result.ancestor_sources) ||
            !append(source.shared_sources, result.shared_sources)) {
            return false;
        }
        output = std::move(result);
        return true;
    }
    bool write_source_context(
        std::ostream &output, const source::SourceContext &source, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &issue) {
            SourceContextPresentation context;
            if (!present_source_context(source, context, issue)) {
                return false;
            }
            return write_json(output,
                glz::obj{"schema",
                    "qcodex.source-context/1",
                    "status",
                    "ok",
                    "identity",
                    context.identity,
                    "adapter_revision",
                    context.adapter_revision,
                    "input",
                    context.input,
                    "dependency_root",
                    context.dependency_root,
                    "asset_root",
                    context.asset_root,
                    "scope",
                    context.scope,
                    "members",
                    context.members,
                    "ancestor_sources",
                    context.ancestor_sources,
                    "shared_sources",
                    context.shared_sources},
                issue);
        });
    }

    bool write_providers(
        std::ostream &output, const sources::ReaderRegistry &registry, diagnostics::Failure &operation_failure) {
        return output_result(output, operation_failure, [&](diagnostics::Failure &writer_failure) -> bool {
            for (const auto &descriptor : registry.descriptors()) {
                const auto *status = descriptor.status == source::ProviderStatus::ready ? "ready" : "pending";
                output << descriptor.id << '\t' << qcodex::localization::render(descriptor.display_name) << '\t'
                       << status << '\t' << descriptor.formats.size()
                       << qcodex::localization::render(
                              qcodex::localization::message("message.commands.resource_formats"))
                       << "  " << qcodex::localization::render(descriptor.status_detail) << '\n';
            }
            return true;
        });
    }

} // namespace qcodex::cli
