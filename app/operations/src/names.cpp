#include <qcodex/application/names.hpp>
namespace qcodex::application {
    DictionaryResult dictionary(const names::DictionaryService &service,
        const DictionaryRequest &request,
        std::stop_token stop,
        const names::ProgressSink &progress,
        const std::optional<DictionaryView> &view) {
        DictionaryResult out;
        const bool needs_key = request.operation == DictionaryOperation::lookup ||
            request.operation == DictionaryOperation::candidates || request.operation == DictionaryOperation::choose;
        if (needs_key && request.keys.empty()) {
            out.failure = diagnostics::Failure{"invalid_arguments", "A dictionary key is required"};
            return out;
        }
        diagnostics::Failure failure;
        switch (request.operation) {
        case DictionaryOperation::sources: {
            names::Sources value;
            if (!service.sources(value, failure, stop)) {
                out.failure = std::move(failure);
                return out;
            }
            out.sources = std::move(value);
            break;
        }
        case DictionaryOperation::select_source:
        case DictionaryOperation::add_source:
        case DictionaryOperation::update_source:
        case DictionaryOperation::remove_source: {
            names::SourceChange change;
            switch (request.operation) {
            case DictionaryOperation::select_source:
                change = service.select_source(request.source_id, stop);
                break;
            case DictionaryOperation::add_source:
                change = service.add_source(request.repository, request.branch, stop, progress);
                break;
            case DictionaryOperation::update_source:
                change = service.update_source(request.source_id, request.repository, request.branch, stop);
                break;
            case DictionaryOperation::remove_source:
                change = service.remove_source(request.source_id, stop);
                break;
            default:
                break;
            }
            out.committed = change.committed;
            out.sources = std::move(change.sources);
            if (change.failure) {
                out.failure = std::move(change.failure);
                return out;
            }
            break;
        }
        case DictionaryOperation::status: {
            if (!view) {
                names::Status value;
                if (!service.status(value, failure, stop)) {
                    out.failure = std::move(failure);
                    return out;
                }
                out.status = std::move(value);
            }
            break;
        }
        case DictionaryOperation::import_directory:
        case DictionaryOperation::sync: {
            auto value = request.operation == DictionaryOperation::sync
                ? service.sync(stop, progress, request.sync)
                : service.import_directory(request.directory, request.commit, stop, progress);
            out.committed = value.committed;
            if (value.failure) {
                out.failure = std::move(value.failure);
                return out;
            }
            out.imported = std::move(value);
            if (out.imported->review) {
                return out;
            }
            break;
        }
        case DictionaryOperation::query: {
            names::Page value;
            if (!service.page(request.query, value, failure, stop)) {
                out.failure = std::move(failure);
                return out;
            }
            out.page = std::move(value);
            break;
        }
        case DictionaryOperation::lookup: {
            std::vector<names::IDictionary::LookupKey> keys;
            for (auto key : request.keys) {
                keys.push_back({request.query.domain, key});
            }
            names::Snapshot value;
            if (!service.lookup(keys, value, failure, stop)) {
                out.failure = std::move(failure);
                return out;
            }
            out.snapshot = std::move(value);
            break;
        }
        case DictionaryOperation::candidates: {
            if (view && view->expected) {
                names::CandidateView value;
                if (!service.inspect(request.keys.front(), value, failure, stop, view->query.domain)) {
                    out.failure = std::move(failure);
                } else if (value.identity != *view->expected) {
                    out.failure = diagnostics::Failure{"name_source_changed", "The name dictionary changed"};
                } else {
                    out.candidates = std::move(value.candidates);
                }
                return out;
            }
            std::vector<std::string> value;
            if (!service.candidates(request.keys.front(), value, failure, stop, request.query.domain)) {
                out.failure = std::move(failure);
                return out;
            }
            out.candidates = std::move(value);
            break;
        }
        case DictionaryOperation::choose: {
            if (view && view->expected) {
                auto value = service.choose_and_refresh(
                    request.keys.front(), request.choice, *view->expected, stop, view->query.domain);
                out.committed = value.committed;
                if (value.failure) {
                    if (value.committed) {
                        out.refresh_failure = std::move(value.failure);
                    } else {
                        out.failure = std::move(value.failure);
                        return out;
                    }
                }
                out.choice = std::move(value);
                break;
            }
            if (!service.choose(request.keys.front(), request.choice, failure, stop, request.query.domain)) {
                out.failure = std::move(failure);
                return out;
            }
            out.committed = true;
            names::Status value;
            if (service.status(value, failure, {})) {
                out.status = std::move(value);
            } else {
                out.refresh_failure = std::move(failure);
            }
            break;
        }
        }
        if (view) {
            names::Browse value;
            auto query = view->query;
            if ((request.operation == DictionaryOperation::choose && out.committed) ||
                (out.imported && out.imported->content_changed)) {
                query.cursor.reset();
            }
            if (out.imported && progress) {
                progress({"refresh", {}, 0, 0});
            }
            const auto *known_status = out.imported ? &out.imported->status : nullptr;
            if (service.browse(query, value, failure, out.committed ? std::stop_token{} : stop, known_status)) {
                out.browse = std::move(value);
            } else if (out.committed) {
                out.refresh_failure = std::move(failure);
            } else {
                out.failure = std::move(failure);
            }
        }
        return out;
    }
} // namespace qcodex::application
