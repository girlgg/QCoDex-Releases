#include "localization/message.hpp"
#include "tasks/outcome.hpp"
#include <qcodex/application/export.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/preview/media_previewer.hpp>
// Audio documents and view state have independent lifetimes.
#include "audio_controller.hpp"
#include "export/controller.hpp"
#include "tasks/transfer_tasks.hpp"
#include <QMetaObject>
#include <cmath>
#include <qcodex/diagnostics/cancellation.hpp>

namespace qcodex::desktop {
    namespace {
        UiText outcome_error(const jobs::Outcome &outcome) {
            return task_error(
                outcome, qcodex::desktop::ui_message("message.audio-controller.operation_did_not_complete"));
        }
        std::optional<double> parse(const QString &input) {
            const auto text = input.trimmed();
            if (text.isEmpty() || text.size() > 64) {
                return {};
            }
            const auto parts = text.split(':');
            if (parts.size() > 3) {
                return {};
            }
            double value = 0;
            for (qsizetype n = 0; n < parts.size(); ++n) {
                const auto &part = parts[n];
                if (part.isEmpty()) {
                    return {};
                }
                for (auto c : part) {
                    if (!(c >= '0' && c <= '9') && !(n + 1 == parts.size() && c == '.')) {
                        return {};
                    }
                }
                bool ok = false;
                const auto number = part.toDouble(&ok);
                if (!ok || !std::isfinite(number) || (n > 0 && number >= 60)) {
                    return {};
                }
                value = value * 60 + number;
            }
            return std::isfinite(value) ? std::optional(value) : std::nullopt;
        }
    } // namespace
    AudioController::AudioController(
        const preview::Service &previews, ExportController &exporter, jobs::Executor &jobs, QObject *parent)
        : QObject(parent), exporter(exporter), loader(previews, jobs, this),
          names(previews, jobs, this, [this](std::shared_ptr<const PreviewNames> value, UiText error) {
              names_error = std::move(error);
              if (value && this->source && !value->sources.empty() &&
                  value->source->sources[0].asset == this->source->asset) {
                  names_view = std::move(value);
                  display_name = names_view->sources[0].name;
                  if (requested_ref == this->source->asset) {
                      requested_display_name = display_name;
                  }
              }
              emit changed();
          }) {
        connect(&exporter, &ExportController::changed, this, &AudioController::changed);
        timer.setInterval(20);
        connect(&timer, &QTimer::timeout, this, &AudioController::tick);
    }
    AudioController::~AudioController() {
        names.shutdown();
        timer.stop();
        loader.shutdown();
        playback.clear();
    }
    UiText AudioController::info() const {
        return this->pcm
            ? qcodex::desktop::ui_message("message.audio-controller.hz_channels_pcm16_frames",
                  {this->pcm->sample_rate, this->pcm->channels, this->pcm->samples.size() / this->pcm->channels})
            : QString{};
    }
    UiTextList AudioController::diagnostics() const {
        UiTextList out;
        if (this->pcm) {
            for (const auto &d : std::get<asset::AudioDecoded>(this->source->data).diagnostics) {
                out.push_back(QString::fromStdString(d.code) + QStringLiteral(": ") + ui_text(d.message));
            }
        }
        return out;
    }
    UiText AudioController::state() const {
        return playback.state() == Transport::playing ? qcodex::desktop::ui_message("message.audio-controller.playing")
            : playback.state() == Transport::paused   ? qcodex::desktop::ui_message("message.audio-controller.paused")
                                                      : qcodex::desktop::ui_message("message.audio-controller.stopped");
    }
    QString AudioController::time(double seconds) const {
        if (!std::isfinite(seconds)) {
            seconds = 0;
        }
        const auto ms = static_cast<qulonglong>(std::round((std::max)(0., seconds) * 1000));
        return QStringLiteral("%1:%2.%3")
            .arg(ms / 60000)
            .arg(ms / 1000 % 60, 2, 10, QChar('0'))
            .arg(ms % 1000, 3, 10, QChar('0'));
    }
    double AudioController::selection_start() const {
        return this->pcm ? double(selection ? selection->start : this->anchor.value_or(0)) / this->pcm->sample_rate : 0;
    }
    double AudioController::selection_end() const {
        return this->pcm && selection ? double(selection->end) / this->pcm->sample_rate : 0;
    }
    std::optional<audio::Envelope::Columns> AudioController::peaks(
        int channel, bool overview, std::size_t columns) const {
        if (!this->envelope || channel >= channels() || channel < -1) {
            return {};
        }
        return this->envelope->columns(
            channel, overview ? 0 : visible_start, overview ? duration_seconds : visible_end, columns);
    }
    void AudioController::open(source::SourceContext installation,
        asset::AssetRef ref,
        QString name,
        bool force,
        preview::Configuration configuration) {
        emit openRequested();
        if (!force && requested_ref == ref && requested_configuration == configuration &&
            (is_busy || this->source && this->source->asset == ref)) {
            return;
        }
        cancelLoad();
        pause();
        scrubbing.reset();
        selecting = false;
        requested_installation = installation;
        requested_ref = ref;
        requested_configuration = configuration;
        requested_display_name = name;
        load_error.clear();
        output_error.clear();
        is_busy = true;
        const auto epoch = ++this->epoch;
        using Prepared = preview::AudioDocument;
        auto observation = application::Notification::CreateProgress(
            (qcodex::desktop::ui_message("message.audio-controller.open_audio", {name})).value());
        load_observation = observation;
        preview::Request request;
        request.origin = preview::AssetOrigin{ref};
        request.previewer_id = "builtin.preview.audio";
        request.configuration = std::move(configuration);
        if (diagnostics::Failure prepared_2_failure; ![&]() -> bool {
            PreviewLoad read_1_input_value;
            if (!loader.submit<std::shared_ptr<Prepared>>(installation,
                    std::move(request),
                    observation,
                    [observation](const PreviewInput &input,
                        std::shared_ptr<Prepared> &output,
                        diagnostics::Failure &failure,
                        std::stop_token stop) -> bool {
                auto prepared = std::make_shared<Prepared>();

                observation->SetStage(
                    qcodex::localization::message("message.audio-controller.building_multiresolution_waveform"));
                if (!preview::AudioDocument::prepare(
                        std::get<std::shared_ptr<const asset::SourceAudio>>(input.source), *prepared, failure, stop)) {
                    return false;
                }
                output = std::move(prepared);
                return true;
            },
                    [this, installation, name, epoch, observation](tasks::Result<std::shared_ptr<Prepared>> value) {
                const auto outcome = value ? jobs::Outcome{jobs::State::succeeded, {}} : task_failure(value.error());
                auto prepared = value ? std::move(value).value() : nullptr;
                auto terminal = outcome;
                UiText failure;
                const bool current = epoch == this->epoch;
                if (current) {
                    is_busy = false;
                    if (outcome.state == jobs::State::succeeded && prepared->source) {
                        diagnostics::Failure prepared_1_failure;
                        bool prepared_1 = [&]() -> bool {
                            if (!playback.adopt(std::move(*prepared), prepared_1_failure)) {
                                return false;
                            }
                            this->source = playback.document().source;
                            this->envelope = playback.document().envelope;
                            this->pcm = playback.document().pcm;
                            this->installation = installation;
                            display_name = name;
                            names_error.clear();
                            names.set_origin(installation, this->source);
                            duration_seconds =
                                double(this->pcm->samples.size() / this->pcm->channels) / this->pcm->sample_rate;
                            playhead_position = visible_start = 0;
                            visible_end = duration_seconds;
                            selection.reset();
                            this->anchor.reset();
                            scrubbing.reset();
                            selecting = false;
                            follow_playhead = true;
                            timeline_error.clear();
                            update_ticks();
                            timer.start();
                            emit waveformChanged();
                            emit positionChanged();
                            return true;
                        }();
                        if (!prepared_1) {
                            const auto &e = prepared_1_failure;
                            terminal = task_failure(e);
                            failure = ui_text(e.message);
                        }

                    } else if (outcome.state != jobs::State::cancelled) {
                        failure = outcome_error(outcome);
                    }
                    load_error = failure;
                }
                if (current && outcome.state == jobs::State::succeeded && !failure.isEmpty()) {
                    complete_notification(observation, terminal, failure);
                } else {
                    complete_notification(observation,
                        terminal,
                        !current && outcome.state == jobs::State::succeeded
                            ? qcodex::desktop::ui_message(
                                  "message.animation-controller.request_expired_result_was_not_published")
                            : QString{});
                }
                emit changed();
            },
                    read_1_input_value,
                    prepared_2_failure,
                    load_task)) {
                return false;
            }
            auto read_1 = std::move(read_1_input_value);
            load_task = std::move(read_1);
            observe_job(observation, load_task.task());
            bind_notification_cancel(observation, [this, epoch, job = load_task] {
                job.cancel();
                if (epoch == this->epoch) {
                    cancelLoad();
                }
            });

            return true;
        }()) {
            const auto &e = prepared_2_failure;
            is_busy = false;
            load_error = ui_text(e.message);
            complete_notification(observation, task_failure(e), load_error);
        }

        emit changed();
    }
    void AudioController::reload() {
        if (requested_installation && requested_ref) {
            open(*requested_installation, *requested_ref, requested_display_name, true, requested_configuration);
        }
    }
    void AudioController::cancelLoad() {
        if (!is_busy) {
            return;
        }
        if (load_observation) {
            load_observation->RequestCancel();
        }
        ++this->epoch;
        load_task.cancel();
        is_busy = false;
        load_error = qcodex::desktop::ui_message("message.audio-controller.audio_reading_cancelled");
        emit changed();
    }
    void AudioController::clear() {
        names.clear();
        names_view.reset();
        names_error.clear();
        cancelLoad();
        load_task.close();
        stop();
        playback.clear();
        timer.stop();
        this->source.reset();
        this->pcm.reset();
        this->envelope.reset();
        this->installation.reset();
        requested_installation.reset();
        requested_ref.reset();
        display_name.clear();
        requested_display_name.clear();
        load_error.clear();
        output_error.clear();
        timeline_error.clear();
        duration_seconds = visible_start = visible_end = 0;
        selection.reset();
        this->anchor.reset();
        follow_playhead = true;
        tick_marks.clear();
        emit ticksChanged();
        emit waveformChanged();
        emit changed();
    }
    void AudioController::suspend() {
        names.cancel();
        cancelLoad();
        pause();
        scrubbing.reset();
        selecting = false;
        cancelExport();
    }
    void AudioController::refresh_position() {
        playback.refresh();
        const auto next = playback.position();
        if (next != playhead_position) {
            playhead_position = next;
            emit positionChanged();
        }
    }
    audio::PlaybackRange AudioController::range() const {
        return selection.value_or(audio::PlaybackRange{0, pcm ? pcm->view().frames() : 0});
    }
    bool AudioController::prime() {
        if (diagnostics::Failure failure; !playback.play(playhead_position, range(), failure)) {
            output_error = ui_text(failure.message);
            return false;
        }
        output_error.clear();
        refresh_position();
        return true;
    }
    void AudioController::play() {
        if (!ready() || is_busy || !visible || playing()) {
            return;
        }
        scrubbing.reset();
        selecting = false;
        refresh_position();
        prime();
        emit changed();
    }
    void AudioController::pause() {
        playback.pause();
        refresh_position();
        emit changed();
    }
    void AudioController::stop() {
        playback.stop();
        refresh_position();
        scrubbing.reset();
        selecting = false;
        this->anchor.reset();
        emit changed();
    }
    double AudioController::bounded(double seconds) const {
        return std::isfinite(seconds) ? (std::clamp)(seconds, 0., duration_seconds) : playhead_position;
    }
    void AudioController::seek(double seconds) {
        if (!ready() || is_busy) {
            return;
        }
        const bool resume = scrubbing.value_or(playing());
        scrubbing.reset();
        selection.reset();
        selecting = false;
        timeline_error.clear();
        if (diagnostics::Failure failure; !playback.seek(bounded(seconds), range(), resume, failure)) {
            output_error = ui_text(failure.message);
        }
        refresh_position();
        emit changed();
    }
    void AudioController::seekText(const QString &text) {
        if (const auto value = parse(text)) {
            timeline_error.clear();
            seek(*value);
        } else {
            timeline_error = qcodex::desktop::ui_message(
                "message.audio-controller.enter_seconds_minutes_seconds_or_hours_minutes_seconds");
            emit changed();
        }
    }
    void AudioController::scrub(double seconds, bool finished) {
        if (!ready() || is_busy) {
            return;
        }
        if (!scrubbing) {
            const bool resume = playing();
            pause();
            diagnostics::Failure failure;
            playback.seek(playhead_position, range(), false, failure);
            selecting = false;
            timeline_error.clear();
            scrubbing = resume;
        }
        playhead_position = bounded(seconds);
        if (finished) {
            const bool resume = *scrubbing && visible;
            scrubbing.reset();
            diagnostics::Failure failure;
            playback.seek(playhead_position, range(), resume, failure);
        }
        emit positionChanged();
        emit changed();
    }
    void AudioController::selectRange(double start, double end, bool finished) {
        if (!ready() || is_busy || !std::isfinite(start) || !std::isfinite(end)) {
            return;
        }
        if (!selecting) {
            pause();
            diagnostics::Failure failure;
            playback.seek(playhead_position, range(), false, failure);
            scrubbing.reset();
            this->anchor.reset();
        }
        const auto frames = this->pcm->samples.size() / this->pcm->channels,
                   a = (std::min)(std::size_t(std::round(bounded(start) * this->pcm->sample_rate)), frames),
                   b = (std::min)(std::size_t(std::round(bounded(end) * this->pcm->sample_rate)), frames);
        const auto first = (std::min)(a, b), last = (std::max)(a, b);
        selection = last > first ? std::optional(audio::PlaybackRange{first, last}) : std::nullopt;
        selecting = !finished;
        timeline_error.clear();
        if (finished && selection) {
            diagnostics::Failure failure;
            playback.seek(selection_start(), range(), false, failure);
            refresh_position();
        }
        emit changed();
    }
    void AudioController::markSelection(bool start) {
        if (!ready() || is_busy) {
            return;
        }
        pause();
        refresh_position();
        const auto frame = std::size_t(std::round(playhead_position * this->pcm->sample_rate));
        if (start) {
            clearSelection();
            this->anchor = frame;
        } else {
            const auto first = this->anchor.value_or(selection ? selection->start : 0);
            selectRange(double(first) / this->pcm->sample_rate, double(frame) / this->pcm->sample_rate, true);
        }
        emit changed();
    }
    void AudioController::clearSelection() {
        if (!selection && !this->anchor && !selecting && !scrubbing) {
            return;
        }
        const bool resume = playing();
        refresh_position();
        selection.reset();
        this->anchor.reset();
        selecting = false;
        scrubbing.reset();
        if (resume) {
            prime();
        } else {
            diagnostics::Failure failure;
            playback.seek(playhead_position, range(), false, failure);
        }
        emit changed();
    }
    void AudioController::setLoop(bool value) {
        loop_enabled = value;
        playback.set_loop(value);
        emit changed();
    }
    void AudioController::setFollow(bool value) {
        follow_playhead = value;
        emit changed();
    }
    void AudioController::setVisible(bool value) {
        visible = value;
        if (!value) {
            pause();
            scrubbing.reset();
            selecting = false;
            emit changed();
        }
    }
    void AudioController::set_view(double start, double end) {
        if (!ready() || !std::isfinite(start) || !std::isfinite(end)) {
            return;
        }
        const auto minimum = (std::min)(duration_seconds, 64. / this->pcm->sample_rate),
                   span = (std::clamp)(end - start, minimum, duration_seconds),
                   first = (std::clamp)(start, 0., (std::max)(0., duration_seconds - span));
        if (first == visible_start && first + span == visible_end) {
            return;
        }
        visible_start = first;
        visible_end = first + span;
        update_ticks();
        emit waveformChanged();
    }
    void AudioController::setView(double start, double end) {
        if (!ready() || !std::isfinite(start) || !std::isfinite(end)) {
            return;
        }
        follow_playhead = false;
        set_view(start, end);
        emit changed();
    }
    void AudioController::zoom(double factor, double anchor) {
        if (!ready() || !std::isfinite(factor) || factor <= 0 || !std::isfinite(anchor)) {
            return;
        }
        const auto span = visible_end - visible_start,
                   fraction = (std::clamp)((anchor - visible_start) / (std::max)(span, 0.0000001), 0., 1.),
                   next = span / (std::clamp)(factor, .1, 10.);
        setView(anchor - next * fraction, anchor + next * (1 - fraction));
    }
    void AudioController::fit() {
        setView(0, duration_seconds);
    }
    void AudioController::setRulerWidth(double width) {
        if (std::isfinite(width) && width > 0 && std::abs(width - ruler_width) >= 1) {
            ruler_width = width;
            update_ticks();
        }
    }
    void AudioController::update_ticks() {
        tick_marks.clear();
        const double span = visible_end - visible_start;
        if (span > 0 && ruler_width > 0) {
            if (ruler_width < 180) {
                tick_marks.push_back(QVariantMap{{"fraction", .5}, {"label", time((visible_start + visible_end) / 2)}});
            } else {
                const auto wanted = span / (std::clamp)(std::floor(ruler_width / 95), 2., 32.),
                           magnitude = std::pow(10., std::floor(std::log10(wanted)));
                double step = 10 * magnitude;
                for (auto n : {1., 2., 5., 10.}) {
                    if (n * magnitude >= wanted) {
                        step = n * magnitude;
                        break;
                    }
                }
                double last = -1000;
                const auto first = std::ceil(visible_start / step) * step;
                for (int i = 0; i <= 32; ++i) {
                    const auto value = first + i * step;
                    if (value > visible_end + step * .000001) {
                        break;
                    }
                    const auto fraction = (std::clamp)((value - visible_start) / span, 0., 1.),
                               pixel = (std::clamp)(fraction * ruler_width, 40., ruler_width - 40.);
                    if (pixel - last < 84) {
                        continue;
                    }
                    last = pixel;
                    const auto precision = static_cast<int>((std::clamp)(-std::floor(std::log10(step)), 0., 6.));
                    const auto scale = static_cast<qulonglong>(std::pow(10., precision)),
                               units = static_cast<qulonglong>(std::round((std::max)(0., value) * double(scale))),
                               seconds = units / scale;
                    auto label = QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QChar('0'));
                    if (precision) {
                        label += QStringLiteral(".%1").arg(units % scale, precision, 10, QChar('0'));
                    }
                    tick_marks.push_back(QVariantMap{{"fraction", fraction}, {"label", label}});
                }
            }
            if (tick_marks.empty()) {
                tick_marks.push_back(QVariantMap{{"fraction", .5}, {"label", time((visible_start + visible_end) / 2)}});
            }
        }
        emit ticksChanged();
    }
    void AudioController::tick() {
        const auto previous = playback.state();
        if (const auto failure = playback.poll_error()) {
            output_error = ui_text(failure->code + ": " + failure->message);
            emit changed();
        }
        if (!scrubbing && !selecting) {
            refresh_position();
        }
        if (previous != playback.state()) {
            emit changed();
        }
        if (follow_playhead && ready() && !scrubbing && !selecting) {
            const auto span = visible_end - visible_start;
            if (playhead_position < visible_start ||
                (playhead_position > visible_end - span * .025 && visible_end < duration_seconds)) {
                set_view(playhead_position - span * .1, playhead_position + span * .9);
            }
        }
    }
    void AudioController::openExport() {
        if (!this->installation || !this->source || !ready()) {
            return;
        }
        exporting::Scope scope;
        scope.kind = exporting::ScopeKind::references;
        scope.references.push_back(this->source->asset);
        this->exporter.open(*this->installation, std::move(scope), display_name);
    }
    bool AudioController::export_busy() const {
        return exporter.busy();
    }
    UiText AudioController::export_status() const {
        return exporter.report().isEmpty() ? exporter.status() : exporter.report();
    }
    UiText AudioController::export_error() const {
        return exporter.validation();
    }
    void AudioController::exportAudio(const QUrl &directory, const QString &format, const QString &existing) {
        if (!ready() || !installation) {
            return;
        }
        exporting::Scope scope;
        scope.kind = exporting::ScopeKind::references;
        scope.references = {source->asset};
        exporter.open_selected(*installation, std::move(scope), display_name, directory, format, existing);
    }
    void AudioController::cancelExport() {
        if (exporter.busy()) {
            exporter.cancel();
        }
    }
} // namespace qcodex::desktop
