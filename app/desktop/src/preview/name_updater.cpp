#include "localization/message.hpp"
#include "tasks/outcome.hpp"
#include <qcodex/asset/display_name.hpp>
#include <qcodex/localization/message.hpp>
#include "name_updater.hpp"
#include <qcodex/diagnostics/cancellation.hpp>
#include <utility>
#include <stdexcept>

namespace qcodex::desktop {
    NameUpdater::NameUpdater(
        const preview::Service &service, jobs::Executor &executor, QObject *context, Completion completion)
        : service(service), executor(executor), completion(std::move(completion)) {
        timer.setInterval(30);
        QObject::connect(&timer, &QTimer::timeout, context, [this] {
            poll();
        });
    }
    NameUpdater::~NameUpdater() {
        shutdown();
    }
    void NameUpdater::shutdown() {
        timer.stop();
        ++epoch;
        pending = false;
        task.cancel();
        task.wait();
        this->result.reset();
        this->source.reset();
        this->installation.reset();
    }
    void NameUpdater::cancel() {
        ++epoch;
        pending = false;
        task.cancel();
    }
    void NameUpdater::clear() {
        cancel();
        this->source.reset();
        this->installation.reset();
    }
    void NameUpdater::set_origin(source::SourceContext installation, preview::Source source) {
        this->installation = std::move(installation);
        this->source = std::move(source);
        refresh();
    }
    void NameUpdater::refresh() {
        if (!this->source) {
            return;
        }
        ++epoch;
        pending = true;
        task.cancel();
        timer.start();
        poll();
    }
    void NameUpdater::poll() {
        if (this->result) {
            if (!task.ready()) {
                return;
            }
            const auto result = std::exchange(this->result, {});
            const auto outcome = task.outcome();
            if (running_epoch == epoch) {
                UiText error;
                if (outcome.state == jobs::State::succeeded && *result) {
                    if (diagnostics::Failure verified_failure;
                        !preview::verify_source(*this->source, verified_failure)) {
                        this->completion({}, ui_text(verified_failure.message));
                    } else {
                        if ((*result)->source->dictionary.error) {
                            error = ui_text((*result)->source->dictionary.error->message);
                        }
                        this->completion(*result, std::move(error));
                    }
                } else if (outcome.failure && outcome.failure->code == "name_source_changed") {
                    ++epoch;
                    pending = true;
                } else if (outcome.state == jobs::State::failed) {
                    error = task_error(outcome,
                        qcodex::desktop::ui_message("message.name-updater.name_refresh_returned_no_result"),
                        false);
                    this->completion({}, std::move(error));
                }
            }
        }
        if (!pending || !this->source) {
            timer.stop();
            return;
        }
        pending = false;
        running_epoch = epoch;
        const auto result = std::make_shared<std::shared_ptr<const PreviewNames>>();
        qcodex::jobs::TaskHandle admitted_value;
        diagnostics::Failure admitted_failure;
        const bool admitted = this->executor.launch(jobs::Lane::io,
            [service = &this->service, installation = *this->installation, source = *this->source, result](
                std::stop_token stop) -> tasks::Result<void> {
            auto value = std::make_shared<PreviewNames>();
            std::shared_ptr<const qcodex::preview::NameView> names;
            if (diagnostics::Failure names_failure;
                !service->refresh_names(installation, source, names, names_failure, stop)) {
                return names_failure;
            }
            value->source = std::move(names);
            value->sources.reserve(value->source->sources.size());
            for (const auto &source : value->source->sources) {
                PreviewLabelSource labels{QString::fromStdString(asset::display_name(source.display_name)), {}};
                if (source.display_names) {
                    const auto &names = *source.display_names;
                    labels.display_names = {{"internalName", QString::fromStdString(names.internal_name)},
                        {"chineseName", names.chinese ? QString::fromStdString(names.chinese->text) : QString{}},
                        {"englishName", names.english ? QString::fromStdString(names.english->text) : QString{}}};
                }
                labels.labels.reserve(source.labels.size());
                for (const auto &label : source.labels) {
                    labels.labels.push_back({label.target,
                        label.value ? std::optional(QString::fromStdString(label.target.kind == asset::LabelKind::bone
                                              ? *label.value
                                              : asset::display_name(*label.value)))
                                    : std::nullopt});
                }
                std::ranges::sort(labels.labels, {}, &PreviewLabel::target);
                value->sources.push_back(std::move(labels));
            }
            if ((stop).stop_requested()) {
                return diagnostics::cancellation_failure();
            }

            *result = std::move(value);
            return {};
        },
            admitted_value,
            admitted_failure);
        if (admitted) {
            task = std::move(admitted_value);
            this->result = result;
        } else {
            this->completion({}, ui_text(admitted_failure.message));
        }
        if (!this->result) {
            timer.stop();
        }
    }
} // namespace qcodex::desktop
