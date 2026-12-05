#include "tasks/outcome.hpp"
#include <qcodex/localization/message.hpp>
#include "localization/message.hpp"
#include "reference_controller.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <utility>

namespace qcodex::desktop {
    namespace {
        UiText failure(const std::optional<diagnostics::Failure> &failure) {
            return task_error(
                failure, qcodex::desktop::ui_message("message.reference-controller.reference_task_returned_no_result"));
        }
    } // namespace
    struct ReferenceController::Work {
        source::SourceContext installation;
        asset::ReferenceRequest request;
        std::optional<asset::AssetRef> preview;
        std::uint64_t epoch = 0;
        std::shared_ptr<application::Notification> observation;
    };
    struct ReferenceController::Result {
        std::shared_ptr<const ReferenceView> view;
        std::optional<catalog::CatalogEntry> entry;
    };
    ReferenceController::ReferenceController(
        const catalog::Service &service, jobs::Executor &executor, Preview preview, QObject *parent)
        : QObject(parent), service(service), executor(executor), preview(std::move(preview)), node_rows(this) {}
    ReferenceController::~ReferenceController() {
        closing = true;
        cancel();
        terminal.reset();
        task.wait();
        result_ready = true;
        advance();
    }
    void ReferenceController::clear_pending() {
        if (!pending) {
            return;
        }
        pending->observation->RequestCancel();
        complete_notification(pending->observation,
            {jobs::State::cancelled, {}},
            qcodex::desktop::ui_message("message.reference-controller.reference_request_wait_cancelled"));
        pending.reset();
    }
    void ReferenceController::cancel() {
        ++this->epoch;
        clear_pending();
        task.cancel();
        if (this->active) {
            this->active->observation->RequestCancel();
        }
        is_busy = false;
        status_text = qcodex::desktop::ui_message(
            "message.reference-controller.reference_query_cancelled_published_relationships_are_preserved");
        emit changed();
    }
    void ReferenceController::cancel_epoch(std::uint64_t epoch) {
        if ((pending && pending->epoch == epoch) ||
            (this->active && this->active->epoch == epoch && epoch == this->epoch)) {
            cancel();
        }
    }
    void ReferenceController::close() {
        is_open = false;
        cancel();
    }
    void ReferenceController::suspend() {
        closing = true;
        close();
    }
    void ReferenceController::resume() {
        closing = false;
    }
    void ReferenceController::set_installation(std::optional<source::SourceContext> installation) {
        close();
        this->installation = std::move(installation);
        history.clear();
        this->root.clear();
        this->view.reset();
        node_rows.replace({});
        selected_index = -1;
        status_text.clear();
        error_text.clear();
        closing = false;
        emit layoutChanged();
        emit selectionChanged();
        emit changed();
    }
    UiText ReferenceController::title() const {
        return this->view ? this->view->title : QString::fromStdString(this->root);
    }
    const ReferenceRow *ReferenceController::selected() const {
        return this->view && selected_index >= 0 && std::size_t(selected_index) < this->view->rows.size()
            ? &this->view->rows[std::size_t(selected_index)]
            : nullptr;
    }
    QString ReferenceController::selected_id() const {
        const auto *row = selected();
        return row ? row->id : QString{};
    }
    UiText ReferenceController::details() const {
        const auto *row = selected();
        return row ? row->details : QString{};
    }
    bool ReferenceController::selected_resolvable() const {
        const auto *row = selected();
        return row && row->has_asset;
    }
    void ReferenceController::selectNode(int row) {
        if (!this->view || row < 0 || std::size_t(row) >= this->view->rows.size()) {
            return;
        }
        selected_index = row;
        emit selectionChanged();
    }
    void ReferenceController::open(const asset::AssetRef &ref) {
        if (closing || !this->installation || this->installation->identity != ref.identity) {
            return;
        }
        history.clear();
        this->root = ref.asset_id;
        this->view.reset();
        node_rows.replace({});
        selected_index = -1;
        is_open = true;
        emit layoutChanged();
        emit selectionChanged();
        query(this->root);
    }
    void ReferenceController::recenter(int row) {
        if (closing || is_busy || !this->view) {
            return;
        }
        if (row >= 0) {
            selectNode(row);
        }
        const auto *item = selected();
        if (!item || !item->has_asset) {
            return;
        }
        const auto id = item->id.toStdString();
        if (id == this->view->graph.root) {
            return;
        }
        history.push_back(this->view->graph.root);
        query(id);
    }
    void ReferenceController::back() {
        if (closing || is_busy || history.empty()) {
            return;
        }
        auto id = std::move(history.back());
        history.pop_back();
        query(std::move(id));
    }
    void ReferenceController::setLimits(int depth, int max_nodes) {
        if (depth < 1 || depth > 4 || max_nodes < 10 || max_nodes > 1000) {
            return;
        }
        traversal_depth = static_cast<std::uint32_t>(depth);
        node_limit = static_cast<std::uint32_t>(max_nodes);
        emit limitsChanged();
    }
    void ReferenceController::refresh(int depth, int max_nodes) {
        if (closing || !is_open || depth < 1 || depth > 4 || max_nodes < 10 || max_nodes > 1000) {
            return;
        }
        setLimits(depth, max_nodes);
        query(this->root);
    }
    void ReferenceController::query(std::string root) {
        if (closing || !this->installation || root.empty()) {
            return;
        }
        auto work = std::make_unique<Work>();
        work->installation = *this->installation;
        work->request = {std::move(root), traversal_depth, node_limit, true, 0};
        enqueue(std::move(work));
    }
    void ReferenceController::previewSelected() {
        const auto *row = selected();
        if (is_busy || !row || !row->has_asset) {
            return;
        }
        preview_asset(*this->view->graph.nodes.at(row->source).asset);
    }
    void ReferenceController::preview_asset(const asset::AssetRef &asset) {
        if (closing || !this->installation || asset.identity != this->installation->identity) {
            return;
        }
        auto work = std::make_unique<Work>();
        work->installation = *this->installation;
        work->preview = asset;
        enqueue(std::move(work));
    }
    void ReferenceController::enqueue(std::unique_ptr<Work> work) {
        ++this->epoch;
        clear_pending();
        task.cancel();
        if (this->active) {
            this->active->observation->RequestCancel();
        }
        work->epoch = this->epoch;
        work->observation = application::Notification::CreateProgress((work->preview
                ? qcodex::desktop::ui_message("message.reference-controller.open_referenced_asset")
                : qcodex::desktop::ui_message("message.reference-controller.discover_query_asset_references"))
                .value());
        bind_notification_cancel(work->observation, [this, epoch = this->epoch] {
            cancel_epoch(epoch);
        });
        pending = std::move(work);
        is_busy = true;
        error_text.clear();
        status_text = this->result
            ? qcodex::desktop::ui_message(
                  "message.reference-controller.waiting_for_the_previous_reference_task_to_finish")
            : qcodex::desktop::ui_message("message.reference-controller.reading_reference_relationships");
        emit changed();
        advance();
    }
    void ReferenceController::advance() {
        if (this->result) {
            if (!result_ready) {
                return;
            }
            terminal.reset();
            result_ready = false;
            auto result = std::exchange(this->result, {});
            auto active = std::move(this->active);
            const auto outcome = task.outcome();
            const auto detail = outcome.state == jobs::State::cancelled
                ? qcodex::desktop::ui_message(
                      "message.reference-controller.reference_request_cancelled_published_relationships_are_preserved")
                : outcome.state == jobs::State::succeeded
                ? qcodex::desktop::ui_message("message.reference-controller.reference_request_completed")
                : failure(outcome.failure);
            complete_notification(active->observation, outcome, detail);
            if (active->epoch == this->epoch && !closing) {
                is_busy = false;
                if (outcome.state == jobs::State::succeeded && result->view) {
                    this->view = std::move(result->view);
                    this->root = this->view->graph.root;
                    node_rows.replace(this->view);
                    selected_index = this->view->root_row;
                    status_text = this->view->status;
                    error_text.clear();
                    emit layoutChanged();
                    emit selectionChanged();
                } else if (outcome.state == jobs::State::succeeded && result->entry) {
                    close();
                    this->preview(*result->entry);
                } else if (outcome.state == jobs::State::failed) {
                    error_text = detail;
                    status_text = qcodex::desktop::ui_message(
                        "message.reference-controller.reference_request_failed_the_previous_graph_is_preserved");
                } else {
                    status_text = detail;
                }
                emit changed();
            }
        }
        if (!pending) {
            return;
        }
        this->active = std::move(pending);
        this->result = std::make_shared<Result>();
        const auto result = this->result;
        const auto observation = this->active->observation;
        qcodex::jobs::TaskHandle admitted_value;
        diagnostics::Failure admitted_failure;
        const bool admitted = this->executor.launch(jobs::Lane::io,
            [service = &this->service,
                installation = this->active->installation,
                request = this->active->request,
                ref = this->active->preview,
                result,
                observation](std::stop_token stop) -> tasks::Result<void> {
            if (ref) {
                observation->SetStage(
                    qcodex::localization::message("message.reference-controller.verifying_referenced_asset"));
                catalog::CatalogEntry entry;
                if (diagnostics::Failure entry_failure;
                    !service->asset(installation, ref->asset_id, entry, entry_failure, stop)) {
                    return entry_failure;
                }
                if (entry.ref != *ref) {
                    return diagnostics::Failure{"source_changed",
                        qcodex::localization::message(
                            "message.reference-controller.the_reference_target_source_changed_update_the_reference_graph")};
                }
                if ((stop).stop_requested()) {
                    return diagnostics::cancellation_failure();
                }

                result->entry = std::move(entry);
            } else {
                observation->SetStage(qcodex::localization::message(
                    "message.reference-controller.discovering_and_reading_published_relationships"));
                asset::ReferenceGraph graph;
                if (diagnostics::Failure graph_failure;
                    !service->references(installation, request, graph, graph_failure, stop)) {
                    return graph_failure;
                }
                observation->SetStage(
                    qcodex::localization::message("message.reference-controller.laying_out_reference_graph"));
                std::shared_ptr<const ReferenceView> view;
                if (diagnostics::Failure view_failure;
                    !prepare_references(std::move(graph), view, view_failure, stop)) {
                    return view_failure;
                }
                result->view = std::move(view);
            }
            return {};
        },
            admitted_value,
            admitted_failure);
        if (admitted) {
            task = std::move(admitted_value);
            observe_job(observation, task);
            terminal = task.observe(gui_dispatcher(this), [this](jobs::Snapshot) {
                result_ready = true;
                advance();
            });
        } else {
            error_text = failure(admitted_failure);
            status_text = qcodex::desktop::ui_message("message.reference-controller.could_not_start_reference_task");
            complete_notification(this->active->observation, {jobs::State::failed, admitted_failure}, error_text);
            this->active.reset();
            this->result.reset();
            is_busy = false;
            emit changed();
        }
    }
} // namespace qcodex::desktop
