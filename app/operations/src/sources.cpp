#include <qcodex/application/sources.hpp>
#include <qcodex/diagnostics/log.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/localization/message.hpp>
#include <algorithm>
#include <qcodex/io/path.hpp>
namespace qcodex::application {
    namespace {
        bool apply_source_encoding(const assets::SourceService &sources,
            source::SourceContext &context,
            std::string_view encoding,
            diagnostics::Failure &failure) {
            asset::SourceAdapterDescription declared_value;
            if (!sources.descriptor(context, declared_value, failure)) {
                return false;
            }
            const auto &choices = declared_value.localization_encodings;
            if (std::ranges::find(choices, encoding) != choices.end()) {
                context.text_encoding = encoding;
                context.text_encoding_from_settings = false;
            }
            for (auto &member : context.members) {
                if (!apply_source_encoding(sources, member, encoding, failure)) {
                    return false;
                }
            }
            for (auto &ancestor : context.ancestor_sources) {
                if (!apply_source_encoding(sources, ancestor, encoding, failure)) {
                    return false;
                }
            }
            return true;
        }
    } // namespace
    bool resolve_source(const sources::ResourceService &formats,
        const sources::Library &library,
        const assets::SourceService &sources,
        const SourceSelection &selection,
        source::SourceContext &output,
        diagnostics::Failure &failure,
        std::stop_token stop) {
        if (selection.path.empty() == selection.registration.empty()) {
            failure = {"invalid_arguments",
                localization::message("message.runtime.select_exactly_one_resource_source_or_registered_installation")};
            return false;
        }
        source::SourceContext context;
        if (selection.registration.empty()) {
            // 已登记目录的完整刷新由 Catalog 一次发现。单文件及显式编码仍需先确定读取器。
            if (selection.allow_unavailable && selection.encoding.empty()) {
                std::error_code error;
                const auto path = std::filesystem::canonical(selection.path, error);
                if (!error) {
                    source::LibrarySnapshot snapshot;
                    if (!library.snapshot(snapshot, failure, stop)) {
                        return false;
                    }
                    const auto root = io::path_key(path);
                    if (std::ranges::find(snapshot.folders, root, &source::InstallationFolder::root) !=
                        snapshot.folders.end()) {
                        source::SourceContext registered;
                        registered.input = registered.asset_root = registered.dependency_root = root;
                        output = std::move(registered);
                        return true;
                    }
                }
            }
            source::SourceContext found_value;
            if (!formats.probe(selection.path, found_value, failure, stop)) {
                return false;
            }
            context = std::move(found_value);
        } else {
            source::Registration found;
            if (!(selection.allow_unavailable ? library.registration(selection.registration, found, failure, stop)
                                              : library.inspect(selection.registration, found, failure, stop))) {
                return false;
            }
            context = std::move(found.installation);
        }
        if (!selection.encoding.empty()) {
            asset::SourceAdapterDescription declared_value;
            if (!sources.descriptor(context, declared_value, failure)) {
                return false;
            }
            if (std::ranges::find(declared_value.localization_encodings, selection.encoding) ==
                declared_value.localization_encodings.end()) {
                failure = {"unsupported_string_encoding",
                    localization::message("message.localized-strings.unsupported_encoding", {selection.encoding})};
                return false;
            }
            if (!apply_source_encoding(sources, context, selection.encoding, failure)) {
                return false;
            }
        }
        output = std::move(context);
        return true;
    }

    namespace {
        bool same_record(const source::Registration &a, const source::Registration &b) {
            return a.id == b.id && a.revision == b.revision && a.installation == b.installation;
        }
    } // namespace
    namespace {
        bool mutate_source(const sources::Library &service,
            cache::ICache &memory,
            const SourceUpdate &request,
            SourceUpdateResult &out,
            diagnostics::Failure &failure,
            std::stop_token stop,
            const source::LibraryProgressSink &progress) {
            source::RegistrationChange change;
            switch (request.action) {
            case SourceAction::restore: {
                source::LibrarySnapshot snapshot;
                if (!service.snapshot(snapshot, failure, stop)) {
                    return false;
                }
                const auto preferred = snapshot.selected.value_or(request.id);
                auto target = std::ranges::find(snapshot.folders, preferred, &source::InstallationFolder::id);
                if (target == snapshot.folders.end() && !request.path.empty()) {
                    const auto root = io::path_key(request.path);
                    target = std::ranges::find_if(snapshot.folders, [&](const auto &folder) {
                        return io::path_key(folder.root) == root;
                    });
                }
                if (target == snapshot.folders.end()) {
                    return true;
                }
                change = service.select_indexed(target->id, stop);
                if (!change.game && !change.failure) {
                    change = service.select(target->id, stop, progress);
                }
                if (change.failure && change.failure->code == "game_not_found") {
                    // 登记可能在快照取得后被移除；启动仍可显示当前来源列表。
                    return true;
                }
                break;
            }
            case SourceAction::add:
                change = service.add(request.path, stop, progress);
                break;
            case SourceAction::select:
                change = service.select(request.id, stop, progress);
                break;
            case SourceAction::update:
                change = service.update(request.id, stop, progress);
                break;
            case SourceAction::relocate:
                change = service.relocate(request.id, request.path, stop, progress);
                break;
            case SourceAction::rename:
                change = service.rename(request.id, request.name, stop);
                break;
            case SourceAction::remove:
                change = service.remove(request.id, stop);
                break;
            case SourceAction::load: {
                const auto discovered = service.discover_missing(stop, progress);
                for (const auto &entry : discovered.entries) {
                    if (!entry.error_code.empty()) {
                        const auto issue = entry.change && entry.change->failure
                            ? *entry.change->failure
                            : diagnostics::Failure{entry.error_code,
                                  entry.error_message,
                                  entry.error_code == "cancelled" ? diagnostics::FailureKind::cancelled
                                                                  : diagnostics::FailureKind::error};
                        QCODEX_LOG_WARNING("Sources.Discovery", issue, "resource={}", entry.id);
                        out.discovery_failures.push_back(entry);
                    }
                    if (entry.change) {
                        retire_source_cache(memory, *entry.change);
                        out.committed = out.committed || entry.change->committed;
                        out.changed = out.changed || entry.change->changed;
                    }
                }
                if (discovered.failure) {
                    failure = *discovered.failure;
                    return false;
                }
                if (discovered.cancelled) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                return true;
            }
            default:
                return true;
            }
            retire_source_cache(memory, change);
            out.committed = change.committed;
            out.changed = change.changed;
            out.registration = std::move(change.game);
            if (change.failure) {
                failure = std::move(*change.failure);
                return false;
            }
            return true;
        }
        bool refresh_source_selection(const sources::Library &service,
            const SourceUpdate &request,
            SourceUpdateResult &out,
            bool succeeded,
            diagnostics::Failure &failure,
            std::stop_token stop,
            const source::LibraryProgressSink &progress) {
            const auto view_stop = out.committed ? std::stop_token{} : stop;
            source::LibrarySnapshot snapshot_value;
            if (!service.snapshot(snapshot_value, failure, view_stop)) {
                return false;
            }
            out.snapshot = std::move(snapshot_value);
            for (const auto &entry : out.discovery_failures) {
                for (auto &folder : out.snapshot.folders) {
                    if (folder.id == entry.id) {
                        folder.diagnostics.push_back({folder.root, entry.error_code, entry.error_message});
                    }
                }
            }
            out.ready = true;
            const auto selected = out.snapshot.selected;
            std::optional<source::Registration> current;
            if (selected) {
                source::Registration registration_value;
                if (!service.registration(*selected, registration_value, failure, view_stop)) {
                    return false;
                }
                current = std::move(registration_value);
            }
            const bool same = (!request.previous && !selected) ||
                (request.previous && current && same_record(*request.previous, *current));
            const auto action = request.action;
            out.activate = action == SourceAction::load || (action == SourceAction::restore && succeeded) ||
                (action == SourceAction::select && succeeded) || !same ||
                (out.registration && selected && out.registration->id == *selected &&
                    (action == SourceAction::update || action == SourceAction::relocate));
            if (out.activate && selected) {
                if (out.registration && current && same_record(*out.registration, *current)) {
                    out.active = out.registration;
                } else if (!stop.stop_requested()) {
                    source::Registration active_value;
                    if (!service.inspect(*selected, active_value, failure, stop, progress)) {
                        return false;
                    }
                    out.active = std::move(active_value);
                } else if (!out.committed) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
            }
            if (out.active) {
                for (auto &folder : out.snapshot.folders) {
                    if (folder.id == out.active->folder_id) {
                        folder.diagnostics.insert(
                            folder.diagnostics.end(), out.active->diagnostics.begin(), out.active->diagnostics.end());
                    }
                }
            }
            return true;
        }
    } // namespace
    void retire_source_cache(cache::ICache &memory, const source::RegistrationChange &change) {
        if (!change.committed) {
            return;
        }
        for (const auto &root : change.retired_roots) {
            memory.clear(io::path_scope(root));
        }
    }
    SourceUpdateResult update_source(const sources::Library &service,
        cache::ICache &memory,
        const SourceUpdate &request,
        std::stop_token stop,
        const source::LibraryProgressSink &progress) {
        SourceUpdateResult out;
        diagnostics::Failure failure;
        const bool succeeded = mutate_source(service, memory, request, out, failure, stop, progress);
        if (!succeeded) {
            QCODEX_LOG_ERROR("Sources.Update",
                failure,
                "resource={} source={} action={} committed={}",
                request.id,
                diagnostics::path_text(request.path),
                static_cast<int>(request.action),
                out.committed);
            out.failure = std::move(failure);
        }
        if (stop.stop_requested() && !out.committed) {
            if (!out.failure) {
                out.failure = diagnostics::cancellation_failure();
            }
            return out;
        }
        if (!refresh_source_selection(service, request, out, succeeded, failure, stop, progress)) {
            QCODEX_LOG_ERROR("Sources.Update",
                failure,
                "resource={} source={} action={} committed={} stage=selection-refresh",
                request.id,
                diagnostics::path_text(request.path),
                static_cast<int>(request.action),
                out.committed);
            if (!out.failure) {
                out.failure = std::move(failure);
            } else {
                out.refresh_failure = std::move(failure);
            }
        }
        return out;
    }
} // namespace qcodex::application
