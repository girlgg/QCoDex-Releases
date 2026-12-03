#pragma once
#include "localization/message.hpp"
#include "catalog/geometry_preview.hpp"
#include "sequence_worker.hpp"
#include <qcodex/composition/characters.hpp>
#include <qcodex/composition/weapons.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/sources/library.hpp>
#include <qcodex/jobs/executor.hpp>
#include <qcodex/preview/service.hpp>
#include <QTimer>

namespace qcodex::desktop {
    class SequencePlaybackController final : public QObject {
        Q_OBJECT
        Q_PROPERTY(GeometryPreview *geometryPreview READ preview CONSTANT)
        Q_PROPERTY(bool ready READ ready NOTIFY changed)
        Q_PROPERTY(bool busy READ busy NOTIFY changed)
        Q_PROPERTY(bool playing READ playing NOTIFY timeChanged)
        Q_PROPERTY(bool looping READ looping WRITE setLooping NOTIFY timeChanged)
        Q_PROPERTY(double time READ time NOTIFY timeChanged)
        Q_PROPERTY(double duration READ duration NOTIFY changed)
        Q_PROPERTY(QVariant status READ status NOTIFY changed)
        Q_PROPERTY(QVariant error READ error NOTIFY changed)
        Q_PROPERTY(QVariantList diagnostics READ diagnostics NOTIFY changed)
        Q_PROPERTY(QVariantMap boneTrace READ bone_trace NOTIFY boneTraceChanged)
        Q_PROPERTY(QVariantMap cameraPose READ camera_pose NOTIFY frameEvaluated)
        Q_PROPERTY(QString cameraBone READ camera_bone WRITE setCameraBone NOTIFY cameraBoneChanged)
        Q_PROPERTY(QStringList cameraBones READ camera_bones NOTIFY rigChanged)
        Q_PROPERTY(double evaluatedTime READ evaluated_time_value NOTIFY frameEvaluated)
        Q_PROPERTY(bool audioEnabled READ audio_enabled WRITE setAudioEnabled NOTIFY audioChanged)
        Q_PROPERTY(double audioVolume READ audio_volume WRITE setAudioVolume NOTIFY audioChanged)
        Q_PROPERTY(int audioOccurrences READ audio_occurrences NOTIFY changed)
        Q_PROPERTY(double audioFrame READ audio_frame NOTIFY timeChanged)
        Q_PROPERTY(QVariant audioError READ audio_error NOTIFY audioChanged)
    public:
        SequencePlaybackController(const sources::Library &,
            const catalog::Service &,
            const preview::Service &,
            jobs::Executor &,
            const composition::ICharacters &,
            const composition::IWeapons &,
            std::shared_ptr<const materials::Compiler>,
            QObject *parent = nullptr);
        ~SequencePlaybackController() override;
        void set_project(
            std::optional<sequence::Project>, float time, std::string project_id, bool clear_sources = false);
        void refreshNames() {
            names.refresh();
        }
        void suspendNames() {
            names.cancel();
        }
        std::shared_ptr<const sequence::Scene> editor_scene() const {
            return current_editor_scene;
        }
        GeometryPreview *preview() {
            return &preview_geometry;
        }
        bool ready() const {
            return bool(playback);
        }
        bool busy() const {
            return is_busy;
        }
        bool playing() const {
            return is_playing;
        }
        bool looping() const {
            return loop_enabled;
        }
        double time() const {
            return current_time;
        }
        double duration() const;
        UiText status() const {
            return status_text;
        }
        UiText error() const {
            return error_text.isEmpty() ? names_error : error_text;
        }
        UiTextList diagnostics() const {
            return diagnostic_rows;
        }
        UiText clip_info(const sequence::Clip &) const;
        /** @brief 返回片段范围内的事件及重复周期，时间使用工程秒坐标；仅消费已发布来源。 */
        Q_INVOKABLE QVariantList clipEvents(const QString &clip_id) const;
        /** @brief 返回未裁剪来源中具有唯一原标识的事件，供权重绑定选择。 */
        Q_INVOKABLE QVariantList sourceEventMarkers(const QString &clip_id) const;
        Q_INVOKABLE QVariantMap eventAudio(const QString &clip_id, int index) const;
        Q_INVOKABLE void auditionAudio(const QString &clip_id, int index);
        Q_INVOKABLE void reload();
        Q_INVOKABLE void cancel();
        Q_INVOKABLE void seek(double);
        Q_INVOKABLE void togglePlay();
        Q_INVOKABLE void rewind();
        Q_INVOKABLE void setVisible(bool);
        Q_INVOKABLE void inspectBone(int bone);
        QVariantMap bone_trace() const;
        QVariantMap camera_pose() const;
        QString camera_bone() const {
            return camera_choice;
        }
        QStringList camera_bones() const;
        void setCameraBone(const QString &);
        /// @brief 按已核验的预设标识寻找唯一相机骨骼。
        std::optional<std::uint32_t> camera_index() const;
        /** @brief 将当前发布场景的显示坐标还原为工程原始坐标，用于记录相机位置。 */
        bool camera_position_in_scene(asset::Vec3 &position) const;
        /** @brief 最近一次成功发布姿态的工程秒坐标；尚无姿态时为 -1。 */
        double evaluated_time_value() const {
            return evaluated_time.value_or(-1.f);
        }
        void setLooping(bool);
        void setAudioEnabled(bool);
        void setAudioVolume(double);
        bool audio_enabled() const {
            return sound_enabled;
        }
        double audio_volume() const {
            return sound_volume;
        }
        int audio_occurrences() const;
        double audio_frame() const;
        UiText audio_error() const {
            return sound_error;
        }
    signals:
        void changed();
        void timeChanged();
        void rigChanged();
        void boneTraceChanged();
        void frameEvaluated();
        void cameraBoneChanged();
        void audioChanged();

    private:
        struct Cache;
        const asset::SourceAnimation *clip_source(const sequence::Clip &) const;
        void prepare();
        void submit();
        void poll();
        void start_sound();
        void stop_sound(bool capture_time = false);
        bool play_sound(std::shared_ptr<const audio::Pcm16>, std::size_t first, bool loop);
        const sources::Library &games;
        const catalog::Service &catalog;
        jobs::Executor &jobs;

        std::shared_ptr<const materials::Compiler> compiler;
        const composition::ICharacters &characters;
        const composition::IWeapons &weapons;
        const preview::Service &previews;
        std::string project_id;
        GeometryPreview preview_geometry;
        std::optional<sequence::Project> project;
        std::shared_ptr<const Cache> cache;
        std::shared_ptr<const sequence::Playback> playback;
        std::shared_ptr<const sequence::Scene> current_editor_scene;
        NameUpdater names;
        UiText names_error;
        std::unique_ptr<SequenceWorker> worker;
        std::unique_ptr<audio::Output> sound_output;
        std::shared_ptr<audio::Cursor> sound_cursor;
        std::uint32_t sound_rate = 0;
        bool sound_enabled = true;
        float sound_volume = 1.f;
        UiText sound_error;
        std::optional<std::uint32_t> inspected_bone;
        std::optional<animation::BonePoseTrace> current_bone_trace;
        std::optional<asset::BoneTransform> current_camera;
        QString camera_choice;
        std::optional<float> evaluated_time;
        QTimer timer;
        std::vector<jobs::TaskHandle> pending;
        jobs::TaskHandle task;
        std::uint64_t epoch = 0, revision = 0;
        float current_time = 0;
        bool is_busy = false, is_playing = false, loop_enabled = true, visible = false, scheduled = false;
        UiText status_text, error_text;
        UiTextList diagnostic_rows;
    };
}
