#pragma once
#include "localization/message.hpp"
#include <qcodex/application/notification.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include "preview/name_updater.hpp"
#include "preview/asset_loader.hpp"
#include "pose_worker.hpp"
#include "catalog/geometry_preview.hpp"
#include <qcodex/catalog/service.hpp>
#include <qcodex/jobs/executor.hpp>
#include <QTimer>
#include <QVariantList>

namespace qcodex::desktop {
    /** @brief 单动作预览会话，持有冻结动画、已应用模型配置、绑定与独立播放状态。 */
    class AnimationController final : public QObject {
        Q_OBJECT
        Q_PROPERTY(bool ready READ ready NOTIFY changed)
        Q_PROPERTY(bool bound READ bound NOTIFY changed)
        Q_PROPERTY(bool busy READ busy NOTIFY changed)
        Q_PROPERTY(bool canPlay READ can_play NOTIFY changed)
        Q_PROPERTY(QVariant playbackStatus READ playback_status NOTIFY changed)
        Q_PROPERTY(QVariantMap timing READ timing NOTIFY changed)
        Q_PROPERTY(double rangeStart READ range_start NOTIFY changed)
        Q_PROPERTY(double rangeEnd READ range_end NOTIFY changed)
        Q_PROPERTY(bool rangeEnabled READ range_enabled WRITE setRangeEnabled NOTIFY changed)
        Q_PROPERTY(QString name READ name NOTIFY changed)
        Q_PROPERTY(QVariant info READ info NOTIFY changed)
        Q_PROPERTY(QVariant error READ error NOTIFY changed)
        Q_PROPERTY(QVariant readError READ read_error NOTIFY changed)
        Q_PROPERTY(QVariant status READ status NOTIFY changed)
        Q_PROPERTY(QVariantList diagnostics READ diagnostics NOTIFY changed)
        Q_PROPERTY(double frame READ frame NOTIFY frameChanged)
        Q_PROPERTY(double length READ length NOTIFY changed)
        Q_PROPERTY(bool playing READ playing NOTIFY frameChanged)
        Q_PROPERTY(bool looping READ looping WRITE setLoop NOTIFY changed)
        Q_PROPERTY(int speedIndex READ speed_index WRITE setSpeed NOTIFY changed)
        Q_PROPERTY(int modeIndex READ mode_index WRITE setMode NOTIFY changed)
        Q_PROPERTY(QVariantList modes READ mode_rows NOTIFY changed)
        Q_PROPERTY(int scopeIndex READ scope_index WRITE setScope NOTIFY changed)
        Q_PROPERTY(QVariantList scopes READ scopes NOTIFY changed)
        Q_PROPERTY(QString requestedName READ requested_display_name NOTIFY changed)
        Q_PROPERTY(QString modelName READ model_name NOTIFY changed)
        Q_PROPERTY(QVariantList events READ events NOTIFY changed)
        Q_PROPERTY(QVariantList activeEvents READ active_events NOTIFY frameChanged)
        Q_PROPERTY(QObject *geometryPreview READ geometry CONSTANT)
    public:
        AnimationController(const preview::Service &, jobs::Executor &, QObject *parent = nullptr);
        ~AnimationController() override;
        void open(source::SourceContext,
            asset::AssetRef,
            QString,
            bool force = false,
            preview::Configuration configuration = {});
        /** @brief 使用配置页发布的完整组装；切换动画保留配置，未验证的采样模式继续拒绝。 */
        void use_configuration(std::shared_ptr<const composition::ModelDocument>,
            PreparedGeometryPreview,
            std::optional<std::size_t> scope,
            asset::AnimPlaybackMode);
        void suspend();
        void refreshNames() {
            names.refresh();
        }
        /// @brief 当前已打开动画的冻结资产引用。
        const asset::AssetRef *original_asset() const {
            return source ? &source->asset : nullptr;
        }
        bool ready() const {
            return bool(this->source);
        }
        bool bound() const {
            return bool(binding);
        }
        bool busy() const {
            return is_busy;
        }
        QString name() const {
            return display_name;
        }
        UiText info() const;
        UiText status() const;
        UiText error() const {
            return !error_text.isEmpty()   ? error_text
                : !binding_error.isEmpty() ? binding_error
                : !pose_error.isEmpty()    ? pose_error
                                           : names_error;
        }
        UiText read_error() const {
            return error_text;
        }
        UiTextList diagnostics() const;
        double frame() const {
            return current_frame;
        }
        double length() const {
            return this->source ? this->source->data.animation.last_frame() : 0;
        }
        /// @brief 完整绑定和当前范围具备持续播放条件；来源 ready 不代表可以播放。
        bool can_play() const;
        UiText playback_status() const;
        /// @brief 保留来源帧域、采样数、末帧和帧率，不按界面范围重算来源时长。
        QVariantMap timing() const;
        double range_start() const {
            return preview_first;
        }
        double range_end() const {
            return preview_last;
        }
        bool range_enabled() const {
            return use_preview_range;
        }
        int scope_index() const;
        QVariantList scopes() const;
        QVariantList mode_rows() const;
        QString requested_display_name() const {
            return requested_name;
        }
        bool playing() const {
            return is_playing;
        }
        bool looping() const {
            return loop_enabled;
        }
        int speed_index() const {
            return selected_speed_index;
        }
        int mode_index() const {
            return selected_mode_index;
        }
        QString model_name() const {
            return selected_model_name;
        }
        QVariantList events() const {
            return event_rows;
        }
        QVariantList active_events() const {
            return active_event_rows;
        }
        QObject *geometry() {
            return &preview_geometry;
        }
        Q_INVOKABLE void reload();
        Q_INVOKABLE void cancel();
        Q_INVOKABLE void clear();
        Q_INVOKABLE void togglePlay();
        Q_INVOKABLE void pause();
        Q_INVOKABLE void rewind();
        Q_INVOKABLE void jumpEnd();
        Q_INVOKABLE void step(int direction);
        /// @brief 暂停并定位完整来源；允许没有模型绑定时检查时间，不触发事件。
        Q_INVOKABLE void seek(double);
        /// @brief 修改当前会话的本地预览范围，不写入动画或模型来源。
        Q_INVOKABLE void setPreviewRange(double first, double last);
        Q_INVOKABLE void setRangeEnabled(bool);
        Q_INVOKABLE void resetRange();
        /// @brief 只改变已应用配置的当前播放范围并重新绑定，不编辑右侧配置草稿。
        Q_INVOKABLE void setScope(int);
        /// @brief 选中源事件；选择与时间定位、正常播放跨越分别保存。
        /// @brief 定位源事件的实际帧坐标，保留原始事件参数，不执行游戏事件。
        /** @brief 投影当前可见范围的真实关键帧，以像素列合并密集键，保留源帧坐标。 */
        Q_INVOKABLE void setSpeed(int);
        Q_INVOKABLE void setMode(int);
        Q_INVOKABLE void setLoop(bool);
        Q_INVOKABLE void setVisible(bool);
    signals:
        void changed();
        void frameChanged();
        void openRequested();
        void previewRequested();

    private:
        bool bind(diagnostics::Failure &operation_failure);
        void submit();
        void tick();
        void rebuild_events();
        void rebind();
        float first_frame() const;
        float last_play_frame() const;
        jobs::Executor &jobs;

        preview::Configuration requested_configuration;
        AssetLoader loader;
        NameUpdater names;
        std::shared_ptr<const PreviewNames> names_view;
        UiText names_error;
        GeometryPreview preview_geometry;
        std::unique_ptr<PoseWorker> worker;
        QTimer timer;
        std::shared_ptr<const asset::SourceAnimation> source;
        std::shared_ptr<const composition::ModelDocument> model;
        PreparedGeometryPreview configured_geometry;
        std::optional<std::string> configured_scope;
        std::shared_ptr<const animation::Binding> binding;
        std::optional<source::SourceContext> installation, requested_installation;
        std::optional<asset::AssetRef> requested_ref;
        PreviewLoad load_task;
        std::shared_ptr<application::Notification> load_observation;
        std::uint64_t load_epoch = 0, generation = 0, revision = 0;
        bool is_busy = false, visible = false, is_playing = false, loop_enabled = true;

        float current_frame = 0, last_frame = 0;
        float preview_first = 0, preview_last = 0;
        bool use_preview_range = false;
        int selected_speed_index = 2;
        int selected_mode_index = static_cast<int>(asset::AnimPlaybackMode::lerp_to_target);
        QString display_name, requested_name, selected_model_name;
        UiText bounds_note, skin_note;
        UiText error_text, binding_status, binding_error, pose_error;
        QVariantList event_rows, active_event_rows;
    };
} // namespace qcodex::desktop
