#include <qcodex/diagnostics/log.hpp>
#include "localization/message.hpp"
#include "tasks/transfer_tasks.hpp"
#include <qcodex/localization/message.hpp>
#include "preferences.hpp"
#include "parameters/profile_exchange.hpp"
#include <stdexcept>
#include <qcodex/preview/configuration.hpp>

namespace qcodex::desktop {
    namespace {
        bool save_profiles(const std::filesystem::path &root,
            const parameters::PreviewOptions &options,
            diagnostics::Failure &operation_failure,
            std::stop_token stop = {}) {
            for (const auto &[id, profile] : options.configurations) {
                glz::generic_sorted_u64 values;
                if (!parameters::exchange::encode_preview(profile, values, operation_failure)) {
                    return false;
                }
                if (!preview::save_factory_configuration(
                        root, id, {profile.schema_version, std::move(values)}, operation_failure, stop)) {
                    return false;
                }
            }
            return true;
        }
        UiText failure(const jobs::Outcome &outcome) {
            if (outcome.failure) {
                return ui_text(outcome.failure->message);
            }
            return ui_text(localization::message("message.preferences.read_parameter_settings_were_not_saved"));
        }
    } // namespace
    PreviewPreferences::PreviewPreferences(
        std::filesystem::path configuration_root, jobs::Executor &executor, QObject *parent)
        : QObject(parent), configuration_root(std::move(configuration_root)), executor(executor) {
        delay.setSingleShot(true);
        delay.setInterval(300);
        connect(&delay, &QTimer::timeout, this, &PreviewPreferences::start_save);
    }
    PreviewPreferences::~PreviewPreferences() {
        flush();
    }
    void PreviewPreferences::remember(const std::string &binding,
        const std::string &key,
        const std::string &factory,
        const preview::Configuration &configuration) {
        auto &profiles = this->preferences.configurations;
        auto &choices = this->preferences.choices;
        qcodex::desktop::parameters::ParameterProfile decoded_value;
        if (diagnostics::Failure decoded_failure; !parameters::exchange::decode_preview(
                configuration.schema_version, configuration.values, decoded_value, decoded_failure)) {
            report_error(ui_text(decoded_failure.message));
            return;
        }
        const auto value = std::move(decoded_value);
        const auto old = profiles.find(key);
        const auto choice = choices.find(binding);
        if (old != profiles.end() && old->second == value && choice != choices.end() && choice->second == factory) {
            return;
        }
        profiles[key] = value;
        choices[binding] = factory;
        ++this->revision;
        delay.start();
        emit changed();
    }
    bool PreviewPreferences::saved(std::string_view factory,
        preview::Configuration &operation_output,
        diagnostics::Failure &operation_failure) const {
        qcodex::preview::Configuration validation_value;
        if (!preview::load_factory_configuration(configuration_root, factory, validation_value, operation_failure)) {
            return false;
        }
        operation_output = std::move(validation_value);
        return true;
    }
    void PreviewPreferences::retrySave() {
        delay.stop();
        start_save();
    }
    void PreviewPreferences::start_save() {
        if (saving || this->revision == written) {
            return;
        }
        saving = true;
        inflight = this->revision;
        const auto revision = this->revision, epoch = ++this->epoch;
        const auto snapshot = this->preferences;
        std::erase_if(tasks, [](const auto &h) {
            return h.ready();
        });
        emit changed();
        qcodex::jobs::TaskHandle admitted_value;
        if (diagnostics::Failure admitted_failure; !this->executor.launch(jobs::Lane::io,
                [root = configuration_root, snapshot](std::stop_token stop) -> tasks::Result<void> {
            diagnostics::Failure save_failure;
            if (!save_profiles(root, snapshot, save_failure, stop)) {
                return save_failure;
            }
            return {};
        },
                admitted_value,
                admitted_failure,
                [this, revision, epoch, dispatch = gui_dispatcher(this)](const jobs::Outcome &outcome) {
            dispatch([this, revision, epoch, outcome] {
                if (epoch != this->epoch) {
                    return;
                }
                saving = false;
                if (outcome.state == jobs::State::succeeded) {
                    written = revision;
                    save_error.clear();
                } else {
                    save_error = failure(outcome);
                }
                emit changed();
                if (this->revision != revision && !delay.isActive()) {
                    start_save();
                }
            }, [](diagnostics::Failure) {
            });
        })) {
            saving = false;
            QCODEX_LOG_WARNING("Desktop.PreviewPreferences",
                admitted_failure,
                "configuration={}",
                diagnostics::path_text(configuration_root));
            save_error = ui_text(admitted_failure.message);
            emit changed();
            return;
        }
        task = std::move(admitted_value);
        tasks.push_back(task);
    }
    bool PreviewPreferences::flush() {
        delay.stop();
        ++this->epoch;
        for (const auto &h : tasks) {
            h.wait();
        }
        tasks.clear();
        if (saving) {
            if (task.outcome().state == jobs::State::succeeded) {
                written = inflight;
            }
            saving = false;
        }
        if (written == this->revision) {
            return true;
        }
        if (diagnostics::Failure saved_failure; !save_profiles(configuration_root, this->preferences, saved_failure)) {
            QCODEX_LOG_WARNING("Desktop.PreviewPreferences",
                saved_failure,
                "configuration={} revision={}",
                diagnostics::path_text(configuration_root),
                revision);
            save_error = ui_text(saved_failure.message);
            emit changed();
            return false;
        }
        written = this->revision;
        save_error.clear();
        emit changed();
        return true;
    }
} // namespace qcodex::desktop
