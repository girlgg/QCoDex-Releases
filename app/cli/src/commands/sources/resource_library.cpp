#include "output.hpp"
#include <qcodex/cli/commands.hpp>
#include <qcodex/io/path.hpp>
#include <ostream>

namespace qcodex::cli::resource_output {
    struct Identity {
        std::string build, game, provider;
    };
    struct Diagnostic {
        std::string code, message, path;
    };
    struct Registration {
        std::string adapter_revision, asset_root;
        std::uint64_t created_unix_ms = 0;
        std::string dependency_root, folder_id, id;
        Identity identity;
        std::string input, revision;
        std::string scope;
        std::vector<SourceContextPresentation> members, ancestor_sources, shared_sources;
        std::vector<Diagnostic> diagnostics;
    };
    struct Folder {
        std::vector<Diagnostic> diagnostics;
        std::string display_name, id, input;
        bool discovered = false;
    };
    struct Resources {
        std::uint64_t generation = 0;
        std::vector<Folder> resources;
        std::string schema = "qcodex.resources/3";
        std::optional<std::string> selected;
        std::string status = "ok";
    };
    struct Changed {
        bool changed = false;
        Registration game;
        std::string schema = "qcodex.resource-operation/1", status = "ok";
    };
    struct Updated {
        bool changed = false;
        Registration game;
        std::string id, status = "ok";
    };
    struct Failed {
        std::string code;
        bool committed = false;
        std::string id, message, status = "error";
    };
    /// @brief 刷新报告逐条保留成功、失败和 committed 事实，不将迟到失败伪装为回滚。
    struct Updates {
        std::vector<std::variant<Updated, Failed>> results;
        std::string schema = "qcodex.resource-updates/1", status = "ok";
    };
    struct Removed {
        std::string_view removed;
        std::string schema = "qcodex.resource-operation/1", status = "ok";
    };
}
namespace qcodex::cli {
    namespace {
        bool registration(
            const source::Registration &record, resource_output::Registration &output, diagnostics::Failure &failure) {
            const auto &source = record.installation;
            resource_output::Registration result{source.adapter_revision,
                {},
                record.created_unix_ms,
                {},
                record.folder_id,
                record.id,
                {source.identity.format_version, source.identity.family_id, source.identity.provider_id},
                {},
                record.revision};
            if (!io::encode_path(source.input, result.input, failure) ||
                !io::encode_path(source.dependency_root, result.dependency_root, failure) ||
                !io::encode_path(source.asset_root, result.asset_root, failure)) {
                return false;
            }
            SourceContextPresentation context;
            if (!present_source_context(source, context, failure)) {
                return false;
            }
            result.scope = std::move(context.scope);
            result.members = std::move(context.members);
            result.ancestor_sources = std::move(context.ancestor_sources);
            result.shared_sources = std::move(context.shared_sources);
            for (const auto &diagnostic : record.diagnostics) {
                resource_output::Diagnostic row{diagnostic.code, localization::render(diagnostic.message, "en"), {}};
                if (!io::encode_path(diagnostic.path, row.path, failure)) {
                    return false;
                }
                result.diagnostics.push_back(std::move(row));
            }
            output = std::move(result);
            return true;
        }
    }
    bool write_resources(std::ostream &output, const source::LibrarySnapshot &snapshot, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &writer_failure) {
            resource_output::Resources report{snapshot.generation, {}, "qcodex.resources/3", snapshot.selected, "ok"};
            for (const auto &folder : snapshot.folders) {
                resource_output::Folder result{{}, folder.display_name, folder.id, {}, folder.discovered};
                for (const auto &diagnostic : folder.diagnostics) {
                    resource_output::Diagnostic item{
                        diagnostic.code, localization::render(diagnostic.message, "en"), {}};
                    if (!io::encode_path(diagnostic.path, item.path, writer_failure)) {
                        return false;
                    }
                    result.diagnostics.push_back(std::move(item));
                }
                if (!io::encode_path(folder.root, result.input, writer_failure)) {
                    return false;
                }
                report.resources.push_back(std::move(result));
            }
            return write_json(output, report, writer_failure);
        });
    }
    bool write_registration(
        std::ostream &output, const source::Registration &record, bool changed, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &writer_failure) {
            resource_output::Changed report;
            report.changed = changed;
            if (!registration(record, report.game, writer_failure)) {
                return false;
            }
            return write_json(output, report, writer_failure);
        });
    }
    bool write_updates(std::ostream &output, const source::LibraryUpdates &report, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &writer_failure) {
            resource_output::Updates result;
            bool failed = false;
            for (const auto &item : report.entries) {
                if (item.error_code.empty() && item.change && item.change->game) {
                    resource_output::Updated entry{item.change->changed, {}, item.id, "ok"};
                    if (!registration(*item.change->game, entry.game, writer_failure)) {
                        return false;
                    }
                    result.results.emplace_back(std::move(entry));
                } else {
                    failed = true;
                    result.results.emplace_back(resource_output::Failed{item.error_code,
                        item.change && item.change->committed,
                        item.id,
                        localization::render(item.error_message, "en"),
                        "error"});
                }
            }
            result.status = report.cancelled ? "cancelled" : failed ? "partial" : "ok";
            return write_json(output, result, writer_failure);
        });
    }
    bool write_removed(std::ostream &output, std::string_view id, diagnostics::Failure &failure) {
        return output_result(output, failure, [&](diagnostics::Failure &writer_failure) {
            return write_json(output, resource_output::Removed{id}, writer_failure);
        });
    }
} // namespace qcodex::cli
