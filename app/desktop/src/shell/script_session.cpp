#include <algorithm>
#include <qcodex/diagnostics/cancellation.hpp>
#include "script_session.hpp"
#include <qcodex/serialization/json.hpp>
#include <qcodex/measurement/scope.hpp>
#include <QJsonArray>
#include <QJsonDocument>
namespace qcodex::desktop::script {
    namespace presentation {
        struct SystemError {
            int value = 0;
            std::string category;
        };
        struct Failure {
            std::string code, message;
            bool cancelled = false;
            std::optional<SystemError> systemError;
        };
    }
} // namespace qcodex::desktop::script
template<> struct glz::meta<qcodex::desktop::script::presentation::Failure> {
    template<class T> static constexpr bool skip_if(const T &value, std::string_view, const glz::meta_context &) {
        if constexpr (requires { value.has_value(); }) {
            return !value;
        }
        return false;
    }
};
namespace qcodex::desktop::script {
    Result Session::Task::snapshot() const {
        const auto core = promise.task().snapshot();
        const auto &result = *last;
        std::optional<presentation::Failure> issue;
        if (result.failure_value) {
            const auto &failure = *result.failure_value;
            issue = presentation::Failure{failure.code,
                localization::render(failure.message, "en"),
                failure.kind == diagnostics::FailureKind::cancelled,
                std::nullopt};
            if (failure.system_error) {
                issue->systemError =
                    presentation::SystemError{failure.system_error.value(), failure.system_error.category().name()};
            }
        }
        const auto state = core.state == jobs::State::succeeded ? "succeeded"
            : core.state == jobs::State::failed                 ? "failed"
            : core.state == jobs::State::cancelled              ? "cancelled"
            : core.state == jobs::State::running                ? "running"
            : core.waiting == jobs::WaitReason::dependency      ? "waiting"
                                                                : "accepted";
        const auto qt_text = QJsonDocument(QJsonArray{result.value}).toJson(QJsonDocument::Compact);
        const std::string encoded =
            result.encoded_value ? *result.encoded_value : qt_text.mid(1, qt_text.size() - 2).toStdString();
        const auto message = localization::render(result.message, "en");
        Result output;
        output.task_status = TaskStatus{id, request, name, state, !core.active(), core.cancel_requested};
        std::string text;
        if (const auto error = glz::write<serialization::JsonWriteOptions{}>(glz::obj{"taskId",
                                                                                 id,
                                                                                 "requestId",
                                                                                 request,
                                                                                 "operation",
                                                                                 name,
                                                                                 "status",
                                                                                 state,
                                                                                 "terminal",
                                                                                 !core.active(),
                                                                                 "cancelRequested",
                                                                                 core.cancel_requested,
                                                                                 "result",
                                                                                 glz::raw_json_view{encoded},
                                                                                 "code",
                                                                                 result.code,
                                                                                 "message",
                                                                                 message,
                                                                                 "failure",
                                                                                 issue},
                text);
            error) {
            return Result(diagnostics::Failure{"invalid_script_report", glz::format_error(error, text)});
        }
        output.encoded_value = std::move(text);
        return output;
    }
    Result Session::submit(std::string name, QJsonObject parameters, std::string request) {
        auto task = std::make_shared<Task>();
        task->sequence = task->promise.task().id();
        task->id = std::to_string(task->sequence);
        task->name = std::move(name);
        task->parameters = std::move(parameters);
        task->request = std::move(request);
        this->tasks.emplace(task->id, task);
        return task->snapshot();
    }
    Result Session::status(std::string_view id) const {
        const auto found = this->tasks.find(id);
        if (found == this->tasks.end()) {
            return Result::failure("unknown_task", std::string(id));
        }
        return found->second->snapshot();
    }
    Result Session::result(std::string_view id) const {
        const auto found = this->tasks.find(id);
        if (found == this->tasks.end()) {
            return Result::failure("unknown_task", std::string(id));
        }
        return *found->second->last;
    }
    Result Session::cancel(std::string_view id) {
        const auto found = this->tasks.find(id);
        if (found == this->tasks.end()) {
            return Result::failure("unknown_task", std::string(id));
        }
        if (!found->second->terminal()) {
            found->second->promise.task().cancel();
        }
        return found->second->snapshot();
    }
    Result Session::control(std::string_view name, const QJsonObject &parameters) {
        const auto task = parameters.value("taskId");
        if (!task.isString()) {
            return Result::failure("invalid_parameters", "taskId must be a string");
        }
        const auto id = task.toString().toStdString();
        if (name == "tasks.cancel") {
            return cancel(id);
        }
        if (name != "tasks.status" && name != "tasks.wait") {
            return Result::failure("unknown_operation", std::string(name));
        }
        auto value = status(id);
        if (value.ok && name == "tasks.wait" && value.task_status && !value.task_status->terminal) {
            value.pending = true;
        }
        return value;
    }
    void Session::poll_application() {
        std::vector<std::shared_ptr<Task>> pending;
        for (const auto &[id, task] : this->tasks) {
            if (!task->terminal()) {
                pending.push_back(task);
            }
        }
        std::ranges::sort(pending, {}, [](const auto &task) {
            return task->sequence;
        });
        for (const auto &task : pending) {
            measurement::Association association([&] {
                return measurement::Correlation{task->id, {}, 0, 0};
            });
            std::optional<Result> completed;
            if (task->promise.context().stop_token().stop_requested()) {
                completed = cancellation_source(task->name, task->parameters, task->context());
                if (!completed) {
                    completed = diagnostics::cancellation_failure();
                }
            }
            task->promise.running();
            task->last = std::make_shared<const Result>(
                completed ? std::move(*completed) : execute(task->name, task->parameters, task->context()));
            if (task->last->pending) {
                task->promise.waiting(jobs::WaitReason::dependency);
            } else {
                task->promise.resolve(task->last);
            }
        }
    }
    void Session::cancel_all() {
        for (const auto &[id, task] : this->tasks) {
            if (!task->terminal()) {
                task->promise.task().cancel();
            }
        }
    }
    bool Session::active() const {
        for (const auto &[id, task] : this->tasks) {
            if (!task->terminal()) {
                return true;
            }
        }
        return false;
    }
}
