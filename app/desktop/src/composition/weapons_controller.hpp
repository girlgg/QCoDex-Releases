#pragma once
#include "localization/message.hpp"
#include <qcodex/application/notification.hpp>
#include <qcodex/tasks/result.hpp>
#include "preview/media_document.hpp"
#include "catalog/geometry_preview.hpp"
#include <qcodex/composition/weapons.hpp>
#include <qcodex/catalog/service.hpp>
#include <qcodex/sources/library.hpp>
#include <qcodex/jobs/executor.hpp>
#include <qcodex/preview/service.hpp>
#include <QObject>
#include <QVariantList>
#include <map>
#include "tasks/transfer_tasks.hpp"

namespace qcodex::desktop {
    class WeaponsController final : public QObject {
        Q_OBJECT
        Q_PROPERTY(bool available READ available NOTIFY changed)
        Q_PROPERTY(bool busy READ busy NOTIFY changed)
        Q_PROPERTY(QVariantMap loadingProgress READ loading_progress NOTIFY changed)
        Q_PROPERTY(QVariantList weapons READ weapons NOTIFY rosterChanged)
        Q_PROPERTY(QVariantList attachmentSlots READ attachment_slots NOTIFY optionsChanged)
        Q_PROPERTY(QString selectedIdentity READ selected_identity NOTIFY selectionChanged)
        Q_PROPERTY(bool optionsReady READ options_ready NOTIFY optionsChanged)
        Q_PROPERTY(QVariant status READ status NOTIFY changed)
        Q_PROPERTY(QVariant error READ error NOTIFY changed)
        Q_PROPERTY(QVariantList blocked READ blocked NOTIFY rosterChanged)
        Q_PROPERTY(GeometryPreview *geometryPreview READ preview CONSTANT)
    public:
        WeaponsController(const composition::IWeapons &,
            const sources::Library &,
            const catalog::Service &,
            MediaDocument &,
            jobs::Executor &,
            QObject *parent = nullptr);
        ~WeaponsController() override;
        void set_registration(std::optional<source::Registration>);
        bool available() const {
            return this->registration && this->source.supports(this->registration->installation.identity);
        }
        QVariantMap loading_progress() const {
            return notification_progress(active_notice);
        }
        bool busy() const {
            return is_busy;
        }
        QVariantList weapons() const {
            return rows;
        }
        QVariantList attachment_slots() const;
        QString selected_identity() const {
            return selected && selected->root
                ? QString::fromStdString(selected->root->asset_id + "/" + selected->blueprint_identity)
                : QString{};
        }
        bool options_ready() const {
            return options.has_value();
        }
        UiText status() const {
            return status_text;
        }
        UiText error() const {
            return error_text;
        }
        UiTextList blocked() const {
            return is_blocked;
        }
        GeometryPreview *preview() {
            return &media.geometry();
        }
        /** @brief 捕获列表已有的完整资产引用并启动后台读取；GUI 入口不查询目录或核验文件。 */
        Q_INVOKABLE void loadAsset(const QVariant &reference);
        /** @brief 后台更新已加载名单的名称，保留关系、选择与预览资源；忙碌时合并到下一次结算。 */
        void refreshNames();
        Q_INVOKABLE void refresh();
        Q_INVOKABLE void selectAppearance(const QString &, const QString &language = {});
        Q_INVOKABLE void loadOptions();
        Q_INVOKABLE void selectOption(const QString &slot, const QString &option);
        Q_INVOKABLE void previewWeapon(bool custom = false);
        Q_INVOKABLE void configureWeapon(bool custom = false, bool replace = true);
        Q_INVOKABLE bool addToSequence(bool custom = false, bool replace = false);
        Q_INVOKABLE void cancel();
        Q_INVOKABLE void closePreview();
    signals:
        void changed();
        void namesPublished();
        void rosterChanged();
        void selectionChanged();
        void optionsChanged();
        void sourceRequested(const QString &registration, const composition::ModelSource &, bool replace);
        void configurationRequested(const QString &registration, const composition::ModelSource &, bool replace);

    private:
        void task(UiText,
            std::function<tasks::Result<void>(std::stop_token, const std::shared_ptr<application::Notification> &)>,
            std::function<bool(diagnostics::Failure &)>);
        bool publish(std::shared_ptr<const composition::Weapons>,
            diagnostics::Failure &operation_failure,
            bool preserve_selection = false);
        bool configuration(
            composition::WeaponConfiguration &operation_output, diagnostics::Failure &operation_failure) const;
        const composition::IWeapons &source;
        const sources::Library &games;
        const catalog::Service &catalog;
        jobs::Executor &jobs;

        MediaDocument &media;
        std::optional<source::Registration> registration;
        std::shared_ptr<const composition::Weapons> roster;
        std::map<std::string, std::shared_ptr<const composition::Weapons>> rosters;
        std::optional<composition::WeaponSelection> selected;
        std::optional<composition::WeaponOptions> options;
        QVariantList rows;
        UiTextList is_blocked;
        UiText status_text, error_text;
        std::uint64_t epoch = 0;
        bool is_busy = false, names_pending = false;
        std::uint64_t names_epoch = 0;
        std::shared_ptr<application::Notification> active_notice;
        std::unique_ptr<NotificationUpdates> progress_updates;
        jobs::TaskHandle active_task;
        std::vector<jobs::TaskHandle> pending;
    };
} // namespace qcodex::desktop
