#include <qcodex/diagnostics/log.hpp>
#include "configuration_save.hpp"
#include "tasks/transfer_tasks.hpp"

namespace qcodex::desktop {
    ConfigurationSave::ConfigurationSave(
        settings::Repository &repository, jobs::Executor &executor, std::function<settings::Section()> snapshot)
        : repository(repository), snapshot(std::move(snapshot)), scope(executor, jobs::Lane::io) {
        delay.setSingleShot(true);
        delay.setInterval(300);
        connect(&delay, &QTimer::timeout, this, &ConfigurationSave::start_save);
    }
    ConfigurationSave::~ConfigurationSave() {
        delay.stop();
        ++epoch;
        // 所有者在其状态仍有效时 flush；此处只结清后台值快照，不再调用借用的取值函数。
        task.wait();
    }
    void ConfigurationSave::changed(bool schedule) {
        ++revision;
        if (schedule) {
            delay.start();
        }
        emit stateChanged();
    }
    void ConfigurationSave::schedule() {
        if (pending()) {
            delay.start();
        }
    }
    void ConfigurationSave::retry() {
        delay.stop();
        start_save();
    }
    void ConfigurationSave::finish(const jobs::Outcome &outcome, std::uint64_t saved_revision) {
        active = false;
        if (outcome.state == jobs::State::succeeded) {
            written_revision = saved_revision;
            error_text.clear();
        } else if (outcome.failure) {
            QCODEX_LOG_WARNING("Desktop.Configuration",
                *outcome.failure,
                "configuration={} revision={}",
                diagnostics::path_text(repository.root()),
                saved_revision);
            error_text = ui_text(outcome.failure->message);
        } else {
            error_text = ui_message("message.viewport-preferences.viewport_settings_were_not_saved");
        }
        emit stateChanged();
    }
    void ConfigurationSave::start_save() {
        if (active || !pending()) {
            return;
        }
        active = true;
        inflight_revision = revision;
        const auto saved_revision = revision, generation = ++epoch;
        const auto value = snapshot();
        task = scope.launch(
            "save-configuration", [repository = &repository, value](jobs::TaskContext &context) -> tasks::Result<void> {
            diagnostics::Failure failure;
            if (!repository->save(value, failure, context.stop_token())) {
                return failure;
            }
            return {};
        });
        emit stateChanged();
        const auto pending_task = task;
        task.when_ready([this, pending_task, saved_revision, generation, dispatch = gui_dispatcher(this)] {
            const auto outcome = pending_task.outcome();
            dispatch([this, saved_revision, generation, outcome] {
                if (generation != epoch) {
                    return;
                }
                finish(outcome, saved_revision);
                if (revision != saved_revision && !delay.isActive()) {
                    start_save();
                }
            }, [](diagnostics::Failure) {
            });
        });
    }
    bool ConfigurationSave::flush() {
        delay.stop();
        ++epoch;
        task.wait();
        if (active) {
            finish(task.outcome(), inflight_revision);
        }
        if (!pending()) {
            return true;
        }
        diagnostics::Failure failure;
        if (!repository.save(snapshot(), failure)) {
            QCODEX_LOG_WARNING("Desktop.Configuration",
                failure,
                "configuration={} revision={}",
                diagnostics::path_text(repository.root()),
                revision);
            error_text = ui_text(failure.message);
            emit stateChanged();
            return false;
        }
        written_revision = revision;
        error_text.clear();
        emit stateChanged();
        return true;
    }
}
