#pragma once
#include "localization/message.hpp"
#include <qcodex/application/notification.hpp>
#include "preview/asset_loader.hpp"
#include "preview/name_updater.hpp"
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <qcodex/audio/waveform.hpp>
#include <qcodex/jobs/executor.hpp>
#include <qcodex/preview/audio.hpp>

namespace qcodex::desktop {
    class ExportController;
    class AudioController final : public QObject {
        Q_OBJECT
        Q_PROPERTY(bool ready READ ready NOTIFY changed)
        Q_PROPERTY(bool busy READ busy NOTIFY changed)
        Q_PROPERTY(QString name READ name NOTIFY changed)
        Q_PROPERTY(QString requestedName READ requested_name NOTIFY changed)
        Q_PROPERTY(QVariant info READ info NOTIFY changed)
        Q_PROPERTY(QVariant error READ error NOTIFY changed)
        Q_PROPERTY(QVariantList diagnostics READ diagnostics NOTIFY changed)
        Q_PROPERTY(int sampleRate READ sample_rate NOTIFY changed)
        Q_PROPERTY(int channels READ channels NOTIFY changed)
        Q_PROPERTY(double duration READ duration NOTIFY changed)
        Q_PROPERTY(double minimumViewSpan READ minimum_view_span NOTIFY changed)
        Q_PROPERTY(double position READ position NOTIFY positionChanged)
        Q_PROPERTY(bool playing READ playing NOTIFY changed)
        Q_PROPERTY(QVariant state READ state NOTIFY changed)
        Q_PROPERTY(bool looping READ looping WRITE setLoop NOTIFY changed)
        Q_PROPERTY(bool following READ following WRITE setFollow NOTIFY changed)
        Q_PROPERTY(double viewStart READ view_start NOTIFY waveformChanged)
        Q_PROPERTY(double viewEnd READ view_end NOTIFY waveformChanged)
        Q_PROPERTY(QVariantList ticks READ ticks NOTIFY ticksChanged)
        Q_PROPERTY(bool selectionActive READ selection_active NOTIFY changed)
        Q_PROPERTY(bool selectionPending READ selection_pending NOTIFY changed)
        Q_PROPERTY(double selectionStart READ selection_start NOTIFY changed)
        Q_PROPERTY(double selectionEnd READ selection_end NOTIFY changed)
        Q_PROPERTY(QVariant timeError READ time_error NOTIFY changed)
        Q_PROPERTY(bool exportBusy READ export_busy NOTIFY changed)
        Q_PROPERTY(QVariant exportStatus READ export_status NOTIFY changed)
        Q_PROPERTY(QVariant exportError READ export_error NOTIFY changed)
    public:
        AudioController(const preview::Service &, ExportController &, jobs::Executor &, QObject *parent = nullptr);
        ~AudioController() override;
        void open(source::SourceContext,
            asset::AssetRef,
            QString name,
            bool force = false,
            preview::Configuration configuration = {});
        void suspend();
        void refreshNames() {
            names.refresh();
        }
        bool ready() const {
            return this->source && envelope;
        }
        /// @brief 当前已打开声音的冻结资产引用。
        const asset::AssetRef *original_asset() const {
            return source ? &source->asset : nullptr;
        }
        bool busy() const {
            return is_busy;
        }
        QString name() const {
            return display_name;
        }
        QString requested_name() const {
            return requested_display_name;
        }
        UiText info() const;
        UiText error() const {
            return !load_error.isEmpty() ? load_error : !output_error.isEmpty() ? output_error : names_error;
        }
        UiTextList diagnostics() const;
        /// @brief 已解码 PCM 的采样率，单位 Hz。未打开音频时为 0。
        int sample_rate() const {
            return pcm ? static_cast<int>(pcm->sample_rate) : 0;
        }
        int channels() const {
            return pcm ? static_cast<int>(pcm->channels) : 0;
        }
        double duration() const {
            return duration_seconds;
        }
        double position() const {
            return playhead_position;
        }
        double minimum_view_span() const {
            return pcm ? (std::min)(duration_seconds, 64. / pcm->sample_rate) : 0;
        }
        bool playing() const {
            return playback.state() == preview::AudioTransport::playing;
        }
        UiText state() const;
        bool looping() const {
            return loop_enabled;
        }
        bool following() const {
            return follow_playhead;
        }
        double view_start() const {
            return visible_start;
        }
        double view_end() const {
            return visible_end;
        }
        QVariantList ticks() const {
            return tick_marks;
        }
        bool selection_active() const {
            return selection.has_value();
        }
        bool selection_pending() const {
            return this->anchor.has_value();
        }
        double selection_start() const;
        double selection_end() const;
        UiText time_error() const {
            return timeline_error;
        }
        bool export_busy() const;
        UiText export_status() const;
        UiText export_error() const;
        std::optional<audio::Envelope::Columns> peaks(int channel, bool overview, std::size_t columns) const;
        Q_INVOKABLE void reload();
        Q_INVOKABLE void cancelLoad();
        Q_INVOKABLE void clear();
        Q_INVOKABLE void play();
        Q_INVOKABLE void pause();
        Q_INVOKABLE void stop();
        Q_INVOKABLE void seek(double);
        Q_INVOKABLE void seekText(const QString &);
        Q_INVOKABLE void scrub(double, bool finished);
        /// @brief 设置试听选区。提交非空选区时将游标定位到选区起点。
        Q_INVOKABLE void selectRange(double, double, bool finished = true);
        Q_INVOKABLE void markSelection(bool start);
        Q_INVOKABLE void clearSelection();
        Q_INVOKABLE void setLoop(bool);
        Q_INVOKABLE void setFollow(bool);
        Q_INVOKABLE void setVisible(bool);
        Q_INVOKABLE void setView(double, double);
        Q_INVOKABLE void zoom(double factor, double anchor);
        Q_INVOKABLE void fit();
        Q_INVOKABLE void setRulerWidth(double);
        Q_INVOKABLE QString time(double) const;
        Q_INVOKABLE void openExport();
        Q_INVOKABLE void exportAudio(const QUrl &, const QString &format, const QString &existing);
        Q_INVOKABLE void cancelExport();
    signals:
        void changed();
        void positionChanged();
        void waveformChanged();
        void ticksChanged();
        void openRequested();

    private:
        using Transport = preview::AudioTransport;
        void tick();
        void refresh_position();
        bool prime();
        void set_view(double, double);
        void update_ticks();
        double bounded(double) const;
        audio::PlaybackRange range() const;
        ExportController &exporter;

        AssetLoader loader;
        NameUpdater names;
        std::shared_ptr<const PreviewNames> names_view;
        UiText names_error;
        std::shared_ptr<const asset::SourceAudio> source;
        std::shared_ptr<const audio::Pcm16> pcm;
        std::shared_ptr<const audio::Envelope> envelope;
        std::optional<source::SourceContext> installation, requested_installation;
        std::optional<asset::AssetRef> requested_ref;
        preview::Configuration requested_configuration;
        preview::AudioSession playback;
        QTimer timer;
        bool is_busy = false, visible = false, loop_enabled = false, follow_playhead = true, selecting = false;
        double playhead_position = 0, duration_seconds = 0, visible_start = 0, visible_end = 0, ruler_width = 600;
        std::optional<audio::PlaybackRange> selection;
        std::optional<std::size_t> anchor;
        std::optional<bool> scrubbing;
        QString display_name, requested_display_name;
        UiText load_error, output_error, timeline_error;
        QVariantList tick_marks;
        std::uint64_t epoch = 0;
        PreviewLoad load_task;
        std::shared_ptr<application::Notification> load_observation;
    };
} // namespace qcodex::desktop
