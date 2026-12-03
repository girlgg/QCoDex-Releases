#include <qcodex/localization/message.hpp>
#include <qcodex/application/name_exchange.hpp>
#include <qcodex/asset_readers/names.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/io/error.hpp>
#include <system_error>

namespace qcodex::application {
    namespace {
        bool read_name_input(const std::filesystem::path &path,
            std::string_view code,
            std::vector<std::byte> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            io::ReadOnlyFile file;
            if (!io::ReadOnlyFile::open(path, file, operation_failure)) {
                return false;
            }
            const auto length = file.opened_observation().size;
            if (length > SIZE_MAX) {
                operation_failure = diagnostics::Failure{std::string(code),
                    localization::message("message.name-exchange.import_file_exceeds_the_addressable_range")};
                return false;
            }
            std::vector<std::byte> bytes(static_cast<std::size_t>(length));
            if (!file.read_into(0, bytes, operation_failure, stop)) {
                return false;
            }

            if (!file.verify(operation_failure)) {
                return false;
            }

            operation_output = std::move(bytes);
            return true;
        }
        bool publication_path(const std::filesystem::path &directory,
            std::string_view key,
            std::filesystem::path &operation_output,
            diagnostics::Failure &operation_failure) {
            if (key.empty() || key.find_first_of("\\:") != std::string_view::npos ||
                key.find('\0') != std::string_view::npos) {
                operation_failure = diagnostics::Failure{"publication_invalid",
                    localization::message("message.name-exchange.invalid_publication_object_key")};
                return false;
            }
            for (std::size_t offset = 0; offset <= key.size();) {
                const auto end = key.find('/', offset);
                const auto part =
                    key.substr(offset, end == std::string_view::npos ? key.size() - offset : end - offset);
                if (part.empty() || part == "." || part == "..") {
                    operation_failure = diagnostics::Failure{"publication_invalid",
                        localization::message(
                            "message.name-exchange.publication_object_key_contains_an_invalid_path_component")};
                    return false;
                }
                if (end == std::string_view::npos) {
                    break;
                }
                offset = end + 1;
            }
            std::filesystem::path relative;
            if (!io::decode_path(key, relative, operation_failure)) {
                return false;
            }
            if (relative.is_absolute()) {
                operation_failure = diagnostics::Failure{"publication_invalid",
                    localization::message("message.name-exchange.publication_object_key_cannot_be_absolute")};
                return false;
            }
            std::error_code error;
            const auto root = std::filesystem::canonical(directory, error);
            if (error) {
                operation_failure = diagnostics::Failure{
                    "publication_invalid", io::error_message(error), diagnostics::FailureKind::error, error};
                return false;
            }
            const auto resolved = std::filesystem::canonical(root / relative, error);
            if (error) {
                operation_failure = diagnostics::Failure{
                    "publication_invalid", io::error_message(error), diagnostics::FailureKind::error, error};
                return false;
            }
            auto candidate = resolved.begin();
            for (auto component = root.begin(); component != root.end(); ++component, ++candidate) {
                if (candidate == resolved.end() || *component != *candidate) {
                    operation_failure = diagnostics::Failure{"publication_invalid",
                        localization::message("message.name-exchange.publication_object_escapes_the_root_directory")};
                    return false;
                }
            }
            operation_output = std::move(resolved);
            return true;
        }
        bool write_envelope(const std::filesystem::path &output,
            std::string_view text,
            diagnostics::Failure &operation_failure,
            std::stop_token stop) {
            return io::publish_new_atomically(
                output, [&](const io::StreamWriter &write, diagnostics::Failure &failure) {
                return write(std::as_bytes(std::span(text)), failure);
            }, operation_failure, stop);
        }

    } // namespace
    bool resolve_name_import_source(const sources::ResourceService &formats,
        const sources::Library &library,
        const assets::SourceService &assets,
        SourceSelection selection,
        source::SourceContext &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (selection.path.empty() && selection.registration.empty()) {
            source::LibrarySnapshot snapshot;
            if (!library.snapshot(snapshot, failure, stop)) {
                return false;
            }
            if (!snapshot.selected) {
                failure = {"invalid_arguments",
                    localization::message(
                        "message.name-exchange.missing_source_resource_and_no_registered_game_is_currently_selected")};
                return false;
            }
            selection.registration = *snapshot.selected;
        }
        return resolve_source(formats, library, assets, selection, output, failure, stop);
    }
    bool lookup_name(const source::SourceContext &source,
        const names::DictionaryService &dictionary,
        const NameLookupRequest &request,
        names::ResolvedName &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        return asset_readers::lookup_name(
            source.identity, dictionary, request.domain, request.key, output, failure, request.candidates, stop);
    }

    namespace {
        bool import_results(const catalog::Service &catalog,
            const source::SourceContext &source,
            std::string_view text,
            bool dry_run,
            names::ResultsImportReport &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            return asset_readers::import_name_results(source.identity,
                text,
                dry_run,
                [&](std::string_view domain,
                    std::span<const std::string> hashes,
                    std::vector<names::ResolvedTarget> &targets,
                    diagnostics::Failure &issue) {
                return catalog.resolve_name_targets(source, domain, hashes, dry_run, targets, issue, stop);
            },
                [&](std::span<const names::ImportApplication> apps,
                    const names::FinalizeImport &finalize,
                    names::ResultsImportReport &report,
                    diagnostics::Failure &issue) {
                return catalog.apply_name_import(source, apps, finalize, report, issue, stop);
            },
                output,
                failure,
                stop);
        }
        bool read_applied(const catalog::Service &catalog,
            const source::SourceContext &source,
            names::AppliedImportView &output,
            diagnostics::Failure &failure,
            std::stop_token stop) {
            if (!asset_readers::require_name_exchange(source.identity, failure)) {
                return false;
            }
            return catalog.applied_name_imports(source, output, failure, stop);
        }
    }
    bool export_name_targets(const catalog::Service &catalog,
        const source::SourceContext &source,
        const names::TargetExportRequest &request,
        const std::filesystem::path &path,
        names::TargetExport &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (!asset_readers::export_name_targets(
                source.identity, request, [&](names::TargetSelection &targets, diagnostics::Failure &issue) {
            return catalog.name_targets(source, request, targets, issue, stop);
        }, output, failure, stop)) {
            return false;
        }
        return path.empty() || write_envelope(path, output.json, failure, stop);
    }
    bool import_names(const catalog::Service &catalog,
        const source::SourceContext &source,
        const std::filesystem::path &path,
        bool dry_run,
        names::ResultsImportReport &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (!asset_readers::require_name_exchange(source.identity, failure)) {
            return false;
        }
        std::vector<std::byte> bytes;
        if (!read_name_input(path, "invalid_arguments", bytes, failure, stop)) {
            return false;
        }
        return import_results(catalog,
            source,
            {reinterpret_cast<const char *>(bytes.data()), bytes.size()},
            dry_run,
            output,
            failure,
            stop);
    }
    bool import_name_publication(const catalog::Service &catalog,
        const source::SourceContext &source,
        const std::filesystem::path &directory,
        std::optional<std::string> revision,
        bool dry_run,
        const std::filesystem::path &path,
        PublicationImportReport &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (!asset_readers::require_name_exchange(source.identity, failure)) {
            return false;
        }
        std::vector<std::byte> index;
        if (!read_name_input(directory / L"index.json", "invalid_arguments", index, failure, stop)) {
            return false;
        }
        names::PublicationEnvelope publication;
        if (!asset_readers::load_name_publication(source.identity,
                index,
                revision ? std::optional<std::string_view>(*revision) : std::nullopt,
                [&](std::string_view key, std::vector<std::byte> &bytes, diagnostics::Failure &issue) {
            std::filesystem::path resolved;
            return publication_path(directory, key, resolved, issue) &&
                read_name_input(resolved, "publication_invalid", bytes, issue, stop);
        },
                publication,
                failure,
                stop)) {
            return false;
        }
        if (!path.empty() && !write_envelope(path, publication.envelope, failure, stop)) {
            return false;
        }
        names::ResultsImportReport imported;
        if (!import_results(catalog, source, publication.envelope, dry_run, imported, failure, stop)) {
            return false;
        }
        output = {std::move(imported), std::move(publication)};
        return true;
    }
    bool read_name_import_status(const catalog::Service &catalog,
        const source::SourceContext &source,
        names::ImportStatus &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        names::AppliedImportView applied;
        return read_applied(catalog, source, applied, failure, stop) &&
            asset_readers::read_name_import_status(source.identity, applied, output, failure);
    }
    bool name_import_status_json(const catalog::Service &catalog,
        const source::SourceContext &source,
        std::string &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        names::ImportStatus status;
        if (!read_name_import_status(catalog, source, status, failure, stop)) {
            return false;
        }
        return asset_readers::name_import_status_json(status, output, failure);
    }
    bool verify_name_imports(const catalog::Service &catalog,
        const source::SourceContext &source,
        names::VerifyImports &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        names::AppliedImportView applied;
        return read_applied(catalog, source, applied, failure, stop) &&
            asset_readers::verify_name_imports(source.identity, applied, output, failure, stop);
    }
    bool clear_name_imports(const catalog::Service &catalog,
        const source::SourceContext &source,
        std::string_view envelope,
        names::ClearImports &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (!asset_readers::require_name_exchange(source.identity, failure)) {
            return false;
        }
        return catalog.clear_name_imports(source, envelope, output, failure, stop);
    }
} // namespace qcodex::application
