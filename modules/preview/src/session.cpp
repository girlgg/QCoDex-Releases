#include <qcodex/assets/log.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/localization/message.hpp>
#include "runtime.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <chrono>
#include <limits>

namespace qcodex::preview::detail {
    namespace {
        std::atomic<std::uint64_t> next_id = 1;
    }
    SessionState::SessionState(std::shared_ptr<Core> c, source::SourceContext i, Request r)
        : core(std::move(c)), installation(std::move(i)), request(std::move(r)), id(next_id.fetch_add(1)) {}
    void SessionState::event(Event value) {
        if (value.progress && !events.empty() && events.back().progress &&
            value.progress->index() == events.back().progress->index()) {
            const auto *phase = std::get_if<asset::GeometryReadProgress>(&*value.progress);
            if (!phase || phase->phase == std::get<asset::GeometryReadProgress>(*events.back().progress).phase) {
                events.pop_back();
            }
        }
        while (events.size() >= 32) {
            events.pop_front();
        }
        events.push_back(std::move(value));
        changed.notify_all();
    }
    bool SessionState::start(Configuration configuration, diagnostics::Failure &operation_failure) {
        Request next;
        {
            std::lock_guard lock(mutex);
            next = request;
        }
        next.configuration = std::move(configuration);
        if (!assembly) {
            Request normalized;
            if (!core->normalize(installation, std::move(next), normalized, operation_failure)) {
                return false;
            }
            next = std::move(normalized);
        }
        jobs::Promise<std::shared_ptr<const Snapshot>> previous;
        std::stop_source previous_stop;
        jobs::TaskView previous_execution;
        jobs::Promise<void> execution;
        Job job;
        bool replace_loading = false;
        {
            std::lock_guard lock(mutex);
            if (status == Status::closed || core->closing.load()) {
                operation_failure = {"preview_closed", "Preview session is closed"};
                return false;
            }
            if (generation && next.configuration == request.configuration && (status == Status::loading || snapshot)) {
                return true;
            }
            if (!assembly && !std::holds_alternative<AssetOrigin>(request.origin)) {
                operation_failure = {"unsupported_origin", "Changed derived inputs must be reassembled and adopted"};
                return false;
            }
            if (generation == (std::numeric_limits<std::uint64_t>::max)()) {
                operation_failure = {"invalid_preview", "Preview generation overflow"};
                return false;
            }
            replace_loading = status == Status::loading;
            previous = result;
            previous_stop = stop;
            previous_execution = execution_task;
            result = jobs::Promise<std::shared_ptr<const Snapshot>>{};
            stop = std::stop_source{};
            ++generation;
            request.configuration = next.configuration;
            status = Status::loading;
            error.reset();
            snapshot.reset();
            events.clear();
            job = {generation, stop, result};
            execution_task = execution.task().view();
            std::erase_if(workers, [](const auto &task) {
                return task.ready();
            });
            workers.push_back(execution.task().view());
            event({Event::Kind::status, generation, status});
        }
        events_changed.Broadcast();
        // 状态与本代执行身份已发布；任何取消、结算或观察回调均在会话锁外运行。
        job.result.on_cancel([source_stop = job.stop, worker = execution.task().view()]() mutable {
            source_stop.request_stop();
            worker.cancel();
        });
        previous_stop.request_stop();
        if (replace_loading) {
            previous_execution.cancel();
            previous.resolve(diagnostics::cancellation_failure());
        }
        auto self = shared_from_this();
        const auto worker = execution.task();
        worker.when_ready([weak = weak_from_this(), worker, g = job.generation] {
            if (const auto outcome = worker.outcome(); outcome.failure) {
                if (auto state = weak.lock()) {
                    state->finish(g, {}, outcome.failure);
                }
            }
        });
        auto &scope = core->source_reads;
        scope.manage(worker.view());
        core->executor.launch_into(std::move(execution),
            jobs::Lane::resource,
            "preview.read",
            [self, job, current = std::move(next)](jobs::TaskContext &context) -> tasks::Result<void> {
            std::stop_callback cancel(context.stop_token(), [source_stop = job.stop]() mutable {
                source_stop.request_stop();
            });
            job.result.running();
            const auto task = job.result.context();
            context.parent(task.id());
            const measurement::Association association([&] {
                return measurement::Correlation{
                    std::to_string(context.id()), std::to_string(self->id), job.generation, 0};
            });
            {
                std::lock_guard lock(self->mutex);
                if (self->generation == job.generation && self->status == Status::loading) {
                    self->event({Event::Kind::running, job.generation, self->status});
                }
            }
            self->events_changed.Broadcast();
            std::shared_ptr<const Snapshot> prepared;
            diagnostics::Failure failure;
            const ReadProgressSink report = [self, g = job.generation, task](const ReadProgress &value) {
                if (const auto *stream = std::get_if<asset::StreamProgress>(&value)) {
                    task.report({stream->phase == asset::StreamPhase::download ? "download" : "cache",
                        stream->current,
                        "bytes",
                        stream->completed,
                        stream->total});
                }
                {
                    std::lock_guard lock(self->mutex);
                    if (self->generation == g && self->status == Status::loading) {
                        self->event({Event::Kind::progress, g, self->status, value});
                    }
                }
                self->events_changed.Broadcast();
            };
            const auto stop = job.stop.get_token();
            if (self->assembly) {
                auto request = current;
                std::shared_ptr<const composition::ModelDocument> model;
                Request normalized;
                if (!self->assembly(self->installation, request, model, failure, stop, report) ||
                    !self->core->normalize(self->installation, std::move(request), normalized, failure, stop) ||
                    !self->core->adopt(self->installation, normalized, std::move(model), self->id, job.generation, prepared, failure, stop)) {
                    self->finish(job.generation, {}, failure);
                    return failure;
                }
            } else if (!self->core->prepare(self->installation, current, self->id, job.generation, prepared, failure, stop, report)) {
                self->finish(job.generation, {}, failure);
                return failure;
            }
            self->finish(job.generation, std::move(prepared), {});
            return {};
        });
        return true;
    }
    void SessionState::finish(
        std::uint64_t g, std::shared_ptr<const Snapshot> value, std::optional<diagnostics::Failure> failure) {
        jobs::Promise<std::shared_ptr<const Snapshot>> completion;
        std::shared_ptr<const Snapshot> published;
        std::optional<diagnostics::Failure> published_error;
        {
            std::lock_guard lock(mutex);
            if (generation != g || status != Status::loading) {
                return;
            }
            if (value) {
                status = snapshot_status(*value);
                snapshot = std::move(value);
                event({Event::Kind::snapshot, g, status, {}, snapshot});
            } else {
                if (failure && failure->kind != diagnostics::FailureKind::cancelled) {
                    const auto context =
                        std::format("preview session={} generation={} previewer={}", id, g, request.previewer_id);
                    if (const auto *origin = std::get_if<AssetOrigin>(&request.origin)) {
                        assets::log_asset_failure(
                            diagnostics::Severity::error, "Preview", *failure, origin->asset, context);
                    } else {
                        QCODEX_LOG_ERROR(
                            "Preview", *failure, "{} source={}", context, diagnostics::path_text(installation.input));
                    }
                }
                error = std::move(failure);
                status = error && error->kind == diagnostics::FailureKind::cancelled                 ? Status::cancelled
                    : error && (error->code == "source_changed" || error->code == "asset_reindexed") ? Status::stale
                                                                                                     : Status::failed;
            }
            completion = result;
            published = snapshot;
            published_error = error;
            event({Event::Kind::status, g, status, {}, {}, error});
        }
        events_changed.Broadcast();
        if (published) {
            completion.resolve(std::move(published));
        } else {
            completion.resolve(published_error.value_or(diagnostics::cancellation_failure()));
        }
    }
    void SessionState::stop_as(Status value) {
        jobs::Promise<std::shared_ptr<const Snapshot>> completion;
        std::stop_source cancellation;
        jobs::TaskView execution;
        bool cancel_loading = false;
        {
            std::lock_guard lock(mutex);
            if (status == Status::closed || (value == Status::cancelled && status != Status::loading)) {
                return;
            }
            cancel_loading = status == Status::loading;
            completion = result;
            cancellation = stop;
            execution = execution_task;
            snapshot.reset();
            events.clear();
            error.reset();
            status = value;
            event({Event::Kind::status, generation, status});
        }
        events_changed.Broadcast();
        cancellation.request_stop();
        if (cancel_loading) {
            execution.cancel();
            completion.resolve(diagnostics::cancellation_failure());
        }
    }
    bool SessionState::settled() const {
        std::lock_guard lock(mutex);
        return std::ranges::all_of(workers, [](const auto &h) {
            return h.ready();
        });
    }
    void SessionState::wait_idle() const {
        std::vector<jobs::TaskView> tasks;
        {
            std::lock_guard lock(mutex);
            tasks = workers;
        }
        for (const auto &task : tasks) {
            task.wait();
        }
    }
} // namespace qcodex::preview::detail
namespace qcodex::preview {
    Status snapshot_status(const Snapshot &snapshot) {
        auto status = Status::ready;
        if (snapshot.view_id == "builtin.view.data") {
            const auto *record = std::get_if<std::shared_ptr<const asset::SourceRecord>>(&snapshot.source);
            if (record && ((*record)->data_partial || (snapshot.request.original_asset && !(*record)->data))) {
                status = Status::partial;
            }
        }
        if (const auto *projection =
                std::get_if<std::shared_ptr<const asset::SourceGeometryPreview>>(&snapshot.source)) {
            status = (*projection)->scene.meshes.empty()
                ? Status::unavailable
                : ((*projection)->coverage.complete() ? Status::ready : Status::partial);
        }
        if (const auto *scene = std::get_if<std::shared_ptr<const asset::SourceScene>>(&snapshot.source);
            scene && std::ranges::any_of((*scene)->scene.diagnostics, [](const auto &diagnostic) {
            return diagnostic.code == "partial_scene";
        })) {
            status = (*scene)->scene.meshes.empty() && (*scene)->scene.effect_sources.empty() ? Status::unavailable
                                                                                              : Status::partial;
        }
        if (const auto *model = std::get_if<std::shared_ptr<const asset::SourceModel>>(&snapshot.source); model &&
            (*model)->model.skeleton_diagnostic &&
            ((*model)->model.skeleton_diagnostic->code == "skin_palette_unresolved" ||
                (*model)->model.skeleton_diagnostic->code == "part_selection_unresolved")) {
            status = Status::partial;
        }
        if (const auto *source = std::get_if<std::shared_ptr<const asset::SourceMaterial>>(&snapshot.source);
            source && (*source)->material < (*source)->appearance.materials.size()) {
            const auto &adaptation = (*source)->appearance.materials[(*source)->material].adaptation;
            if (adaptation && adaptation->selected < adaptation->candidates.size()) {
                const auto &support = adaptation->candidates[adaptation->selected].support;
                if (support.checked && support.level != material::SupportLevel::complete) {
                    status = Status::partial;
                }
            }
        }
        if (const auto *document = std::get_if<std::shared_ptr<const composition::ModelDocument>>(&snapshot.source)) {
            bool partial = false, drawable = false;
            for (const auto &part : (*document)->parts) {
                partial |= part.placement_error.has_value() || (part.preview && !part.preview->coverage.complete());
                drawable |= !part.placement_error && !part.meshes().empty();
            }
            if (partial) {
                status = drawable ? Status::partial : Status::unavailable;
            }
        }
        return status;
    }
    struct Session::Handle {
        std::shared_ptr<detail::SessionState> state;
        ~Handle() {
            state->stop_as(Status::closed);
        }
    };
    Session::Session(std::shared_ptr<detail::SessionState> state) : handle(std::make_shared<Handle>()) {
        handle->state = std::move(state);
    }
    std::uint64_t Session::id() const {
        return handle ? handle->state->id : 0;
    }
    std::uint64_t Session::generation() const {
        if (!handle) {
            return 0;
        }
        std::lock_guard lock(handle->state->mutex);
        return handle->state->generation;
    }
    bool Session::matches_dependencies(std::span<const asset::AssetRef> dependencies) const {
        if (!handle) {
            return false;
        }
        std::lock_guard lock(handle->state->mutex);
        return std::ranges::equal(handle->state->request.dependency_selections, dependencies);
    }
    Status Session::status() const {
        if (!handle) {
            return Status::closed;
        }
        std::lock_guard lock(handle->state->mutex);
        return handle->state->status;
    }
    std::optional<diagnostics::Failure> Session::error() const {
        if (!handle) {
            return {};
        }
        std::lock_guard lock(handle->state->mutex);
        return handle->state->error;
    }
    jobs::Task<std::shared_ptr<const Snapshot>> Session::task() const {
        if (!handle) {
            jobs::Promise<std::shared_ptr<const Snapshot>> result;
            result.resolve(diagnostics::Failure{"preview_closed", "Preview session is closed"});
            return result.task();
        }
        std::lock_guard lock(handle->state->mutex);
        return handle->state->result.task();
    }
    std::shared_ptr<const Snapshot> Session::snapshot() const {
        if (!handle) {
            return {};
        }
        std::lock_guard lock(handle->state->mutex);
        return handle->state->snapshot;
    }
    delegates::Connection Session::ObserveEvents(delegates::Delegate<void(const Event &)> callback) const {
        if (!handle) {
            return {};
        }
        struct Delivery {
            std::mutex mutex;
            bool draining = false, pending = false;
        };
        const auto delivery = std::make_shared<Delivery>();
        const auto drain = [weak = std::weak_ptr(handle->state), callback = std::move(callback), delivery] {
            {
                const std::lock_guard lock(delivery->mutex);
                delivery->pending = true;
                if (delivery->draining) {
                    return;
                }
                delivery->draining = true;
            }
            for (;;) {
                {
                    const std::lock_guard lock(delivery->mutex);
                    if (!delivery->pending) {
                        delivery->draining = false;
                        return;
                    }
                    delivery->pending = false;
                }
                const auto state = weak.lock();
                if (!state) {
                    continue;
                }
                std::deque<Event> pending;
                {
                    const std::lock_guard lock(state->mutex);
                    pending.swap(state->events);
                }
                for (const auto &event : pending) {
                    callback.ExecuteIfBound(event);
                }
            }
        };
        auto connection = handle->state->events_changed.Subscriptions().Subscribe(drain);
        drain();
        return connection;
    }
    std::vector<Event> Session::events() const {
        if (!handle) {
            return {};
        }
        std::lock_guard lock(handle->state->mutex);
        auto &events = handle->state->events;
        std::vector<Event> result(std::make_move_iterator(events.begin()), std::make_move_iterator(events.end()));
        events.clear();
        return result;
    }
    bool Session::update(Configuration value, diagnostics::Failure &operation_failure) const {
        if (!handle) {
            operation_failure = diagnostics::Failure{
                "preview_closed", qcodex::localization::message("message.session.preview_session_is_closed")};
            return false;
        }
        return handle->state->start(std::move(value), operation_failure);
    }
    bool Session::retry(diagnostics::Failure &failure) const {
        if (!handle) {
            failure = {"preview_closed", "Preview session is closed"};
            return false;
        }
        Configuration configuration;
        {
            std::lock_guard lock(handle->state->mutex);
            configuration = handle->state->request.configuration;
        }
        return handle->state->start(std::move(configuration), failure);
    }
    void Session::cancel() const {
        if (handle) {
            handle->state->stop_as(Status::cancelled);
        }
    }
    void Session::close() const {
        if (handle) {
            handle->state->stop_as(Status::closed);
        }
    }
    bool Session::settled() const {
        return !handle || handle->state->settled();
    }
    void Session::wait_idle() const {
        if (handle) {
            handle->state->wait_idle();
        }
    }
    bool Session::wait(std::shared_ptr<const Snapshot> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop,
        const asset::StreamProgressSink &progress) const {
        if (!handle) {
            operation_failure = diagnostics::Failure{
                "preview_closed", qcodex::localization::message("message.session.preview_session_is_closed")};
            return false;
        }
        for (;;) {
            if (stop.stop_requested()) {
                cancel();
                operation_failure = diagnostics::cancellation_failure();
                return false;
            }
            for (const auto &event : events()) {
                if (progress && event.progress) {
                    if (const auto *stream = std::get_if<asset::StreamProgress>(&*event.progress)) {
                        progress(*stream);
                    }
                }
            }
            std::unique_lock lock(handle->state->mutex);
            const auto &s = *handle->state;
            if (s.status == Status::ready || s.status == Status::partial || s.status == Status::unavailable) {
                if (!s.snapshot) {
                    operation_failure = diagnostics::Failure{"invalid_preview",
                        qcodex::localization::message("message.session.ready_preview_has_no_snapshot")};
                    return false;
                }
                operation_output = s.snapshot;
                return true;
            }
            if (s.status != Status::loading) {
                const auto wait_failure =
                    s.error.value_or(diagnostics::Failure{s.status == Status::closed ? "preview_closed" : "cancelled",
                        localization::message("message.session.preview_session_ended"),
                        s.status == Status::cancelled ? diagnostics::FailureKind::cancelled
                                                      : diagnostics::FailureKind::error});
                operation_failure = wait_failure;
                return false;
            }
            handle->state->changed.wait_for(lock, std::chrono::milliseconds(30));
        }
    }
} // namespace qcodex::preview
