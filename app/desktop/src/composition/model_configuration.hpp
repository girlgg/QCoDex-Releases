#pragma once
#include "catalog/geometry_preview.hpp"
#include "preview/media_document.hpp"
#include <qcodex/composition/configuration.hpp>
#include <qcodex/sources/library.hpp>
#include <qcodex/sequence/project.hpp>
#include <qcodex/jobs/executor.hpp>
#include <QHash>
#include <QSet>
#include <QUrl>

namespace qcodex::desktop {
    class CatalogController;
    class AnimationController;
    /** @brief 本地模型配置编辑器，持有草稿、输入来源和最后一次完整组装，不跟随浏览器选择重建。 */
    class ModelConfigurationController final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QString name READ name WRITE setName NOTIFY changed)
        Q_PROPERTY(QString fileName READ file_name NOTIFY changed)
        Q_PROPERTY(bool busy READ busy NOTIFY changed)
        Q_PROPERTY(bool available READ available NOTIFY changed)
        Q_PROPERTY(bool ready READ ready NOTIFY changed)
        Q_PROPERTY(bool canExportParts READ can_export_parts NOTIFY changed)
        Q_PROPERTY(bool exportingConfiguration READ exporting_configuration NOTIFY changed)
        Q_PROPERTY(bool modified READ modified NOTIFY changed)
        Q_PROPERTY(bool applied READ applied NOTIFY changed)
        Q_PROPERTY(QVariant error READ error NOTIFY changed)
        Q_PROPERTY(QVariantList parts READ parts NOTIFY changed)
        Q_PROPERTY(QVariantList partTree READ part_tree NOTIFY changed)
        Q_PROPERTY(QVariantMap selectedPart READ selected_part NOTIFY changed)
        Q_PROPERTY(QString selectedPartKey READ selected_part_key NOTIFY changed)
        Q_PROPERTY(QVariantMap selected READ selected NOTIFY changed)
        Q_PROPERTY(int selectedIndex READ selected_index NOTIFY changed)
        Q_PROPERTY(QVariantList scopes READ scopes NOTIFY changed)
        Q_PROPERTY(int animationScope READ animation_scope NOTIFY changed)
        Q_PROPERTY(int playbackMode READ playback_mode NOTIFY changed)
        Q_PROPERTY(QObject *geometryPreview READ geometry CONSTANT)
    public:
        ModelConfigurationController(const catalog::Service &,
            const composition::ICharacters &,
            const composition::IWeapons &,
            const preview::Service &,
            jobs::Executor &,
            std::shared_ptr<const materials::Compiler>,
            AnimationController &,
            QObject *parent = nullptr);
        ~ModelConfigurationController() override;
        void set_registration(std::optional<source::Registration>);
        void set_highest_texture_quality(bool enabled) {
            highest_texture_quality = enabled;
        }
        /// @brief 从浏览器已捕获的完整引用添加模型；读取与组装均在后台完成。
        void add_asset(const source::SourceContext &, const asset::AssetRef &, QString, bool replace = false);
        /// @brief 从原生角色或武器配置创建本地输入，保留原生组装选择及真实引用。
        void add_composition(const QString &registration, const composition::ModelSource &, bool replace);
        void use_preview(const PreparedGeometryPreview &, bool replace);
        QString name() const;
        void setName(const QString &);
        QString file_name() const;
        bool busy() const {
            return reading;
        }
        bool available() const {
            return opened;
        }
        bool ready() const {
            return assembled_ready;
        }
        bool can_export_parts() const;
        bool exporting_configuration() const {
            return exporting_parts;
        }
        bool modified() const {
            return saved_revision != revision;
        }
        bool applied() const {
            return applied_revision == revision && assembled_ready;
        }
        UiText error() const {
            return error_text;
        }
        QVariantList parts() const;
        /// @brief 供桌面投影的节点、真实父级与待挂接状态，键在当前配置编辑会话内稳定。
        QVariantList part_tree() const;
        QVariantMap selected_part() const;
        QString selected_part_key() const;
        QVariantMap selected() const;
        int selected_index() const {
            return selection;
        }
        QVariantList scopes() const;
        int animation_scope() const;
        int playback_mode() const {
            return static_cast<int>(draft.playback_mode);
        }
        QObject *geometry() {
            return &geometry_document;
        }
        Q_INVOKABLE void newConfiguration();
        Q_INVOKABLE void show();
        Q_INVOKABLE void discardChanges();
        Q_INVOKABLE void select(int);
        /// @brief component 为 -1 时选择完整输入，否则选择其原生部件。
        Q_INVOKABLE void selectPart(int input, int component);
        /// @brief 切换已发布配置中指定节点的网格显示，仅改变当前配置的视图状态。
        Q_INVOKABLE void togglePartVisibility(int input, int component);
        Q_INVOKABLE void removeSelected();
        /// @brief 成功组装后才替换选中武器的双持状态和预览。
        Q_INVOKABLE void setDualWield(bool);
        Q_INVOKABLE void setBase();
        Q_INVOKABLE void setParent(int);
        /// @brief 为已选择的父模型指定原生挂点，空标识恢复自动匹配。
        Q_INVOKABLE void setAnchor(const QString &);
        /// @brief 按已发布挂接关系投影临时序列对象，保留原生选择与会话内身份。
        std::vector<sequence::Object> sequence_objects() const;
        Q_INVOKABLE void setAnimationScope(int);
        Q_INVOKABLE void setPlaybackMode(int);
        Q_INVOKABLE void retry();
        Q_INVOKABLE void cancel();
        Q_INVOKABLE void useForAnimation();
        Q_INVOKABLE bool exportConfiguration(const QUrl &folder, bool merged);
        Q_INVOKABLE bool saveFile(const QUrl &);
        Q_INVOKABLE bool openFile(const QUrl &);
        /// @brief 当前浏览器模型入口使用真实选择；也供现有桌面反射操作调用。
        Q_INVOKABLE void addSelected(QObject *catalog, bool replace = false);
        Q_INVOKABLE void replaceSelected(QObject *catalog);
        Q_INVOKABLE void addCurrentPreview(bool replace = false);
        void set_model_document(MediaDocument *value) {
            model_document = value;
        }
    signals:
        void changed();
        void openRequested();
        /// @brief 明确编辑或打开配置时请求中央查看组合；单独展开配置面板不改变当前预览。
        void previewRequested();
        void animationRequested();
        /// @brief 新加入输入的读取与挂接报告就绪，可在部件树中定位。
        void partSettled(const QString &key);

    private:
        bool accept_context(const source::SourceContext &);
        bool replace_allowed(bool);
        void rebuild(std::optional<std::pair<std::size_t, bool>> dual_wield = {});
        void edited();
        void select_added_input();
        QString part_key(std::size_t input, int component = -1) const;
        bool part_visible(const std::vector<std::size_t> &) const;
        void publish_part_visibility();
        void update_part_visibility();
        const catalog::Service &catalog;
        const composition::ICharacters &characters;
        const composition::IWeapons &weapons;
        const preview::Service &previews;
        jobs::Executor &jobs;
        std::shared_ptr<const materials::Compiler> compiler;
        AnimationController &animation;
        MediaDocument *model_document = nullptr;
        std::optional<source::Registration> active, bound_registration;
        composition::ModelConfiguration draft;
        std::vector<std::shared_ptr<const composition::ModelDocument>> inputs;
        std::vector<qulonglong> input_keys;
        qulonglong next_input_key = 0;
        composition::ConfigurationAssembly assembly;
        GeometryPreview geometry_document;
        PreparedGeometryPreview prepared;
        /// @brief 当前有效快照的部件身份和可绘制索引，草稿失败时仍与保留画面一致。
        std::vector<QString> published_part_keys;
        QHash<QString, std::vector<std::size_t>> published_nodes;
        QSet<QString> hidden_parts;
        QString unsettled_part;
        jobs::TaskHandle task;
        std::vector<jobs::TaskHandle> pending;
        std::shared_ptr<application::Notification> observation;
        std::uint64_t epoch = 0, revision = 0, saved_revision = 0, applied_revision = UINT64_MAX;
        bool reading = false, assembled_ready = false, opened = false, exporting_parts = false;
        bool highest_texture_quality = true;
        int selection = -1;
        int selected_component = -1;
        QString path;
        UiText error_text;
    };
}
