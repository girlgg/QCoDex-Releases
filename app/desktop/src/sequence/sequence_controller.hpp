#include <qcodex/sequences/edit_session.hpp>
#pragma once
#include "localization/message.hpp"
#include <qcodex/application/notification.hpp>
#include <qcodex/tasks/result.hpp>
#include <qcodex/sequences/library.hpp>
#include <qcodex/sequences/timeline.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/sources/library.hpp>
#include <qcodex/jobs/executor.hpp>
#include <QObject>
#include <QUrl>
#include <QVariantList>
#include <functional>
#include <deque>
#include <tuple>
#include <map>
#include "playback_controller.hpp"
#include "rig_bones.hpp"

namespace qcodex::desktop {
    class SequenceController final : public QObject {
        Q_OBJECT
        Q_PROPERTY(bool available READ available NOTIFY changed)
        Q_PROPERTY(int pendingAdditions READ pending_additions NOTIFY additionsChanged)
        Q_PROPERTY(bool canAddSelectedModel READ can_add_model NOTIFY changed)
        Q_PROPERTY(bool canAddSelectedAnimation READ can_add_animation NOTIFY changed)
        Q_PROPERTY(int previewTarget READ preview_target WRITE setPreviewTarget NOTIFY changed)
        Q_PROPERTY(bool transientSession READ transient_session NOTIFY changed)
        Q_PROPERTY(bool assetDragActive READ drag_active NOTIFY dragChanged)
        Q_PROPERTY(bool assetDragIsModel READ drag_is_model NOTIFY dragChanged)
        Q_PROPERTY(QVariantList animationTargets READ animation_targets NOTIFY animationTargetsChanged)
        Q_PROPERTY(bool ready READ ready NOTIFY changed)
        Q_PROPERTY(QVariantList cameraKeys READ camera_keys NOTIFY projectChanged)
        Q_PROPERTY(bool dirty READ dirty NOTIFY changed)
        Q_PROPERTY(bool busy READ busy NOTIFY changed)
        Q_PROPERTY(bool currentGameCompatible READ current_game_compatible NOTIFY changed)
        Q_PROPERTY(bool canUseModel READ can_use_model NOTIFY changed)
        Q_PROPERTY(bool canUseAnimation READ can_use_animation NOTIFY changed)
        Q_PROPERTY(bool canUseEventAudio READ can_use_event_audio NOTIFY changed)
        Q_PROPERTY(QString modelReference READ model_reference NOTIFY selectionChanged)
        Q_PROPERTY(QString animationReference READ animation_reference NOTIFY selectionChanged)
        Q_PROPERTY(bool canLocateModel READ can_locate_model NOTIFY selectionChanged)
        Q_PROPERTY(bool canLocateAnimation READ can_locate_animation NOTIFY selectionChanged)
        Q_PROPERTY(bool canUndo READ can_undo NOTIFY changed)
        Q_PROPERTY(bool canRedo READ can_redo NOTIFY changed)
        Q_PROPERTY(QString name READ name NOTIFY changed)
        Q_PROPERTY(QString documentId READ document_id NOTIFY changed)
        Q_PROPERTY(QVariant status READ status NOTIFY changed)
        Q_PROPERTY(QVariant error READ error NOTIFY changed)
        Q_PROPERTY(QVariantList documents READ documents NOTIFY libraryChanged)
        Q_PROPERTY(QVariantList libraryErrors READ library_errors NOTIFY libraryChanged)
        Q_PROPERTY(QVariantList objects READ objects NOTIFY projectChanged)
        Q_PROPERTY(QVariantList clips READ clips NOTIFY projectChanged)
        Q_PROPERTY(QVariantList tracks READ tracks NOTIFY projectChanged)
        Q_PROPERTY(QVariantMap selectedTrack READ selected_track NOTIFY selectionChanged)
        Q_PROPERTY(QVariantMap selectedObject READ selected_object NOTIFY selectionChanged)
        Q_PROPERTY(QAbstractItemModel *mountBones READ mount_bones CONSTANT)
        Q_PROPERTY(QAbstractItemModel *maskBones READ mask_bones CONSTANT)
        Q_PROPERTY(QVariantList mountTargets READ mount_targets NOTIFY rigChanged)
        Q_PROPERTY(int mountTarget READ mount_target NOTIFY rigChanged)
        Q_PROPERTY(QVariantList scopeChoices READ scope_choices NOTIFY rigChanged)
        Q_PROPERTY(QString selectedScope READ selected_scope NOTIFY selectionChanged)
        Q_PROPERTY(bool rigAvailable READ rig_available NOTIFY rigChanged)
        Q_PROPERTY(QVariantMap selectedClip READ selected_clip NOTIFY selectionChanged)
        Q_PROPERTY(QVariant selectedClipInfo READ selected_clip_info NOTIFY clipInfoChanged)
        Q_PROPERTY(double selectedClipWeight READ selected_clip_weight NOTIFY clipWeightChanged)
        Q_PROPERTY(double time READ time WRITE seek NOTIFY viewChanged)
        Q_PROPERTY(double duration READ duration NOTIFY changed)
        Q_PROPERTY(QVariant confirmationTitle READ confirmation_title NOTIFY confirmationRequested)
        Q_PROPERTY(QVariant confirmationText READ confirmation_text NOTIFY confirmationRequested)
        Q_PROPERTY(bool deleting READ deleting NOTIFY confirmationRequested)
        Q_PROPERTY(SequencePlaybackController *playback READ playback CONSTANT)
    public:
        SequenceController(const sequence::Library &,
            const sources::Library &,
            const catalog::Service &,
            const preview::Service &,
            jobs::Executor &,
            const composition::ICharacters &,
            const composition::IWeapons &,
            std::shared_ptr<const materials::Compiler>,
            QObject *parent = nullptr);
        ~SequenceController() override;
        int pending_additions() const {
            return static_cast<int>(additions.size());
        }
        bool can_add_model() const;
        bool can_add_animation() const;
        bool drag_active() const {
            return drag.has_value();
        }
        bool drag_is_model() const {
            return drag && drag->model;
        }
        QVariantList animation_targets() const {
            return animation_target_rows;
        }
        Q_INVOKABLE bool addSelectedAsset(int lod = 0);
        /// @brief 将资产浏览器中捕获的动画加入当前临时序列，每次创建独立轨道。
        Q_INVOKABLE bool addSelectedToSequence();
        /// @brief 选择当前工作台的单模型或组装作为求值对象。
        Q_INVOKABLE void setPreviewTarget(int kind);
        int preview_target() const {
            return target_kind;
        }
        bool transient_session() const {
            return transient;
        }
        /// @brief 接收已经发布的视口对象，更新临时序列的可用骨架。
        void set_preview_objects(int kind, std::vector<sequence::Object>);
        Q_INVOKABLE QString beginAssetDrag();
        Q_INVOKABLE void endAssetDrag(const QString &);
        Q_INVOKABLE bool acceptsAssetDrop(const QString &, bool animation, const QString &object = {}) const;
        Q_INVOKABLE bool dropAsset(const QString &,
            bool animation,
            const QString &object = {},
            const QString &scope = {},
            double start = 0,
            bool snap = true,
            const QString &track = {});
        Q_INVOKABLE void clearAdditions();
        void set_registration(std::optional<source::Registration>);
        void set_browser_selection(std::optional<source::Registration>,
            std::optional<asset::AssetRef>,
            bool model,
            bool animation,
            bool audio);
        bool current_game_compatible() const;
        bool can_use_model() const;
        bool can_use_animation() const;
        bool can_use_event_audio() const;
        Q_INVOKABLE void setEventAudio(const QString &clip_id, int event, bool clear);
        QString model_reference() const;
        QString animation_reference() const;
        bool can_locate_model() const;
        bool can_locate_animation() const;
        Q_INVOKABLE void setAssetBrowserActive(bool);
        Q_INVOKABLE void chooseReference(int kind);
        Q_INVOKABLE void locateReference(int kind);
        Q_INVOKABLE void useSelectedModel(bool replace = false, int lod = 0);
        Q_INVOKABLE void useSelectedAnimation(bool replace = false);
        SequencePlaybackController *playback() {
            return &this->playback_controller;
        }
        void add_character(const QString &registration, const composition::CharacterSelection &, bool replace = false);
        void add_composition(const QString &registration, const composition::ModelSource &, bool replace = false);
        bool available() const {
            return current.has_value();
        }
        bool ready() const {
            return edit.document().has_value();
        }
        bool dirty() const {
            return edit.dirty();
        }
        bool busy() const {
            return is_busy;
        }
        bool can_undo() const {
            return edit.can_undo();
        }
        bool can_redo() const {
            return edit.can_redo();
        }
        QString name() const {
            return edit.document() ? QString::fromStdString(edit.document()->name) : QString{};
        }
        QString document_id() const {
            return edit.document() ? QString::fromStdString(edit.document()->id) : QString{};
        }
        UiText status() const {
            return status_text;
        }
        UiText error() const {
            return error_text;
        }
        QVariantList documents() const {
            return rows;
        }
        UiTextList library_errors() const {
            return library_error_rows;
        }
        QVariantList objects() const;
        QVariantList clips() const;
        QVariantList tracks() const;
        QVariantMap selected_track() const;
        QVariantList camera_keys() const;
        QVariantMap selected_object() const;
        QVariantMap selected_clip() const;
        UiText selected_clip_info() const;
        double selected_clip_weight() const;
        QAbstractItemModel *mount_bones() {
            return &mount_bone_rows;
        }
        QAbstractItemModel *mask_bones() {
            return &mask_bone_rows;
        }
        QVariantList mount_targets() const {
            return mount_target_rows;
        }
        int mount_target() const {
            return mount_target_index;
        }
        QVariantList scope_choices() const {
            return scope_rows;
        }
        QString selected_scope() const {
            return QString::fromStdString(this->scope);
        }
        bool rig_available() const {
            return has_rig;
        }
        double time() const {
            return current_time;
        }
        double duration() const {
            return edit.document() ? sequence::duration(edit.document()->project) : 5;
        }
        UiText confirmation_title() const;
        UiText confirmation_text() const;
        bool deleting() const;
        Q_INVOKABLE void refresh();
        Q_INVOKABLE void create(const QString &name);
        Q_INVOKABLE void open(const QString &id);
        Q_INVOKABLE void save();
        Q_INVOKABLE void close();
        Q_INVOKABLE void rename(const QString &id, const QString &name);
        Q_INVOKABLE void remove(const QString &id);
        Q_INVOKABLE void importFile(const QUrl &);
        Q_INVOKABLE void cancel();
        Q_INVOKABLE bool requestClose();
        Q_INVOKABLE void confirm(bool save_first);
        Q_INVOKABLE void rejectConfirmation();
        Q_INVOKABLE void selectObject(const QString &);
        Q_INVOKABLE void selectClip(const QString &);
        Q_INVOKABLE void selectTrack(const QString &);
        Q_INVOKABLE void addTrack(const QString &name);
        Q_INVOKABLE void renameTrack(const QString &name);
        Q_INVOKABLE void editTrack(int mode, double weight, bool muted);
        Q_INVOKABLE void setTrackBlendValue(bool point, const QString &);
        Q_INVOKABLE void setTrackParent(const QString &);
        Q_INVOKABLE void reorderTrack(int direction);
        /// @brief 将轨道移到同一级目标轨道的位置。
        Q_INVOKABLE void moveTrack(const QString &id, const QString &destination);
        Q_INVOKABLE void removeTrack();
        Q_INVOKABLE void removeObject();
        Q_INVOKABLE void removeClip();
        Q_INVOKABLE void editObject(int field, double value);
        Q_INVOKABLE void editClip(int field, double value);
        Q_INVOKABLE void toggleClip(bool solo);
        Q_INVOKABLE void reorderClip(int direction);
        Q_INVOKABLE void toggleClipById(const QString &, bool solo);
        Q_INVOKABLE void moveClip(const QString &id, double start, bool snap, const QString &track = {});
        Q_INVOKABLE void trimClip(const QString &id, bool left, double delta, bool snap);
        Q_INVOKABLE void weightKey(bool clear);
        /** @brief 为当前片段保存权重源和淡入／淡出标记；空来源移除绑定。 */
        Q_INVOKABLE void setClipEventWeight(const QString &source_clip, const QStringList &markers);
        Q_INVOKABLE void setClipEventSample(const QString &source_clip, const QString &marker, double before, double after);
        Q_INVOKABLE void selectScope(const QString &);
        Q_INVOKABLE void selectMountTarget(int);
        Q_INVOKABLE void mountBone(const QString &);
        Q_INVOKABLE void toggleMaskBone(const QString &);
        Q_INVOKABLE void clearMask();
        Q_INVOKABLE void setClipBinding(const QString &object, const QString &component);
        /// @brief 为重复骨骼指定优先部件，保留该轨道对其他部件的绑定。
        Q_INVOKABLE void setBindingPreference(const QString &object, const QString &component);
        /// @brief 为当前轨道保留或排除合并骨架中的一支骨骼。
        Q_INVOKABLE void setMaskBranch(const QString &bone, bool exclude);
        Q_INVOKABLE void undo();
        Q_INVOKABLE void redo();
        Q_INVOKABLE void seek(double);
        Q_INVOKABLE void captureCameraKey(const QVariantList &position, const QVariantList &rotation, bool snap);
        Q_INVOKABLE void removeCameraKey(int index);
    signals:
        void projectRequested();
        void dragChanged();
        void additionsChanged();
        void sourceBrowseRequested(int kind);
        void sourceLocateRequested(const QString &registration, const QString &asset, const source::FormatIdentity &);
        void rigChanged();
        void animationTargetsChanged();
        void clipInfoChanged();
        void clipWeightChanged();
        void changed();
        void projectChanged();
        void selectionChanged();
        void libraryChanged();
        void viewChanged();
        void confirmationRequested();
        void closeReady();

    private:
        struct Addition {
            std::uint64_t id = 0, epoch = 0;
            source::Registration registration;
            std::optional<asset::AssetRef> native;
            std::optional<composition::ModelSource> composition;
            bool animation = false, replace = false, independent_track = false;
            int lod = 0;
            std::uint64_t object = 0, clip = 0, track = 0;
            std::string scope;
            float start = 0;
            std::tuple<std::uint64_t, std::string, std::uint64_t, std::uint64_t> selection;
            std::shared_ptr<application::Notification> observation;
        };
        struct DragSource {
            QString token;
            source::Registration registration;
            asset::AssetRef asset;
            bool model = false, animation = false;
        };
        bool enqueue(Addition);
        bool enqueue_native(bool animation, bool replace, int lod = 0);
        void schedule_additions();
        void pump_additions();
        void start_addition(std::shared_ptr<const Addition>);
        void cancel_addition(std::uint64_t);
        void create_owned(const source::Registration &);
        void refresh_animation_targets();
        std::string model_asset_id() const;
        bool browser_compatible() const;
        struct MountTarget {
            std::uint64_t object;
            std::string scope;
            QString label;
        };
        void refresh_rig();
        void refresh_rig_names();
        bool known_scope(const QString &) const;
        enum class Action {
            none,
            create,
            open,
            close,
            remove,
            import,
            shutdown
        };
        struct Pending {
            Action action = Action::none;
            QString value;
            QUrl file;
        };
        void request(Pending);
        void perform(Pending);
        bool load(sequence::Document, diagnostics::Failure &operation_failure, bool retire = true);
        void reset();
        void after_save();
        void task_document(UiText,
            std::function<tasks::Result<sequence::Document>(std::stop_token)>,
            std::function<bool(sequence::Document, diagnostics::Failure &)>,
            bool writes = false);
        void task(UiText,
            std::function<tasks::Result<void>(std::stop_token)>,
            std::function<bool(diagnostics::Failure &)>,
            bool writes = false,
            std::shared_ptr<application::Notification> observation = {},
            jobs::Lane lane = jobs::Lane::io);
        void update_library();
        bool apply(sequence::Project);
        void changed_project();
        void update_preview_objects();
        sequence::Project playback_project() const;
        bool editable() const {
            return ready() && !is_busy;
        }
        sequence::Clip *clip(sequence::Project &) const;
        sequence::Track *track(sequence::Project &) const;
        sequence::Object *object(sequence::Project &) const;
        const sequence::Library &library;
        const sources::Library &games;
        const catalog::Service &catalog;
        jobs::Executor &jobs;

        const composition::ICharacters &characters;
        const composition::IWeapons &weapons;
        std::optional<source::Registration> browser_registration;
        std::optional<asset::AssetRef> browser_asset;
        bool browser_model = false, browser_animation = false, browser_audio = false, asset_browser_active = true;
        std::optional<source::Registration> current;
        sequence::EditSession edit;
        std::array<std::vector<sequence::Object>, 2> preview_objects;
        int target_kind = 1;
        bool transient = false;
        std::uint64_t selected_object_id = 0, selected_clip_id = 0, selected_track_id = 0;
        float current_time = 0;
        bool is_busy = false, close_pending = false, close_approved = false, continue_after_save = false,
             library_refresh_pending = false;
        UiText status_text, error_text;
        QVariantList rows;
        UiTextList library_error_rows;
        Pending pending;
        jobs::TaskHandle current_task;
        std::vector<jobs::TaskHandle> jobs_pending;
        std::shared_ptr<application::Notification> observation;
        std::deque<std::shared_ptr<Addition>> additions;
        std::shared_ptr<const Addition> active_addition;
        std::optional<DragSource> drag;
        std::uint64_t document_epoch = 0, addition_id = 0;
        bool additions_scheduled = false, creating_owned = false;
        RigBones mount_bone_rows, mask_bone_rows;
        std::vector<MountTarget> available_mount_targets;
        QVariantList mount_target_rows, scope_rows, animation_target_rows;
        std::optional<std::pair<std::uint64_t, std::string>> selected_mount_target;
        std::string scope;
        int mount_target_index = 0;
        bool has_rig = false;
        SequencePlaybackController playback_controller;
    };
} // namespace qcodex::desktop
