#pragma once
#include "localization/message.hpp"
#include <qcodex/application/notification.hpp>
#include <qcodex/jobs/task.hpp>
#include "asset_loader.hpp"
#include "tasks/transfer_tasks.hpp"
#include <qcodex/composition/characters.hpp>
#include <qcodex/composition/weapons.hpp>
#include "parameters.hpp"
#include "catalog/image_provider.hpp"
#include "catalog/geometry_preview.hpp"
#include "catalog/material_inspector.hpp"
#include <qcodex/catalog/service.hpp>
#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include <array>
#include <algorithm>

namespace qcodex::desktop {
    class MediaDocument final : public QObject {
        Q_OBJECT
        Q_PROPERTY(bool available READ available NOTIFY changed)
        Q_PROPERTY(QVariantMap selected READ selected NOTIFY changed)
        Q_PROPERTY(bool inspectionImage READ inspection_image NOTIFY changed)
        Q_PROPERTY(QObject *previewParameters READ preview_parameters CONSTANT)
        Q_PROPERTY(QObject *geometryPreview READ geometry_preview CONSTANT)
        Q_PROPERTY(QObject *materialInspector READ material_inspector CONSTANT)
        Q_PROPERTY(bool materialOriginalMeshAvailable READ material_original_mesh_available NOTIFY changed)
        Q_PROPERTY(bool reading READ reading NOTIFY changed)
        Q_PROPERTY(QVariantMap requestGeneration READ request_generation NOTIFY changed)
        Q_PROPERTY(bool imageReading READ image_reading NOTIFY changed)
        Q_PROPERTY(bool geometryReading READ geometry_reading NOTIFY changed)
        Q_PROPERTY(QString textValue READ text_value NOTIFY changed)
        Q_PROPERTY(bool textLoaded READ text_loaded NOTIFY changed)
        Q_PROPERTY(QVariant textError READ text_error NOTIFY changed)
        Q_PROPERTY(QString imageUrl READ image_url NOTIFY changed)
        Q_PROPERTY(QVariantMap imageInfo READ image_info NOTIFY changed)
        Q_PROPERTY(QVariant imageError READ image_error NOTIFY changed)
        Q_PROPERTY(QVariant geometryError READ geometry_error NOTIFY changed)
        Q_PROPERTY(QVariantMap geometryProgress READ geometry_progress NOTIFY changed)
        Q_PROPERTY(QVariant nameRefreshError READ name_refresh_error NOTIFY changed)
        Q_PROPERTY(QVariantList shapeChoices READ shape_choices NOTIFY changed)
        Q_PROPERTY(int shapeIndex READ shape_index NOTIFY changed)
        Q_PROPERTY(bool surfaceSet READ surface_set NOTIFY changed)
    public:
        enum class Kind {
            model,
            material,
            image,
            map,
            shape
        };
        MediaDocument(Kind,
            const catalog::Service &,
            const preview::Service &,
            PreviewPreferences &,
            jobs::Executor &,
            std::shared_ptr<ImageStore>,
            std::shared_ptr<const materials::Compiler>,
            QObject *parent = nullptr);
        ~MediaDocument() override;
        void open(const source::SourceContext &,
            const asset::AssetRef &,
            QVariantMap,
            const preview::Configuration &,
            int max_edge,
            bool fields = false,
            bool shaders = false,
            std::string_view previewer = {});
        void set_composition_readers(const composition::ICharacters &characters, const composition::IWeapons &weapons) {
            this->characters = &characters;
            this->weapons = &weapons;
        }
        void open_composition(std::string, const source::SourceContext &, composition::ModelSource);
        /** @brief 打开独立网格材质文档，保留源文档不可变来源与槽位身份。 */
        void open_material_slot(const MediaDocument &, int slot);
        /** @brief 使用材质检查绑定打开现有图像文档，不按名称查找资产。 */
        void open_material_image(const MediaDocument &, int row);
        bool inspection_image() const {
            return retained_image;
        }
        bool available() const {
            return retained_image || retained_material || selected_ref.has_value() || composition_selection.has_value();
        }
        QVariantMap selected() const {
            return is_selected;
        }
        /// @brief 当前独立原生文档的冻结引用；派生视图没有独立引用时返回空。
        const asset::AssetRef *original_asset() const {
            if (retained_image) {
                return material_document.image_original_asset();
            }
            if (surface_set()) {
                return selected_ref ? &*selected_ref : nullptr;
            }
            if (kind == Kind::shape) {
                const auto source = geometry_document.preview_source();
                return source ? &source->asset : nullptr;
            }
            return !retained_material && !composition_selection && selected_ref ? &*selected_ref : nullptr;
        }
        /// @brief 独立模型表面集与物理形状共用几何文档，选择规则由本次预览工厂确定。
        bool surface_set() const {
            return kind == Kind::shape && parameters.previewer_id() == "builtin.preview.surface_set";
        }
        QObject *preview_parameters() {
            return &this->parameters;
        }
        QObject *geometry_preview() {
            return &geometry_document;
        }
        QObject *material_inspector() {
            return &material_document;
        }
        GeometryPreview &geometry() {
            return geometry_document;
        }
        /** @brief 本材质文档保留可供独立预览的原始网格。 */
        bool material_original_mesh_available() const {
            return retained_material && static_cast<bool>(geometry_document.scene());
        }
        MaterialInspector &inspector() {
            return material_document;
        }
        bool reading() const {
            return is_reading;
        }
        bool image_reading() const {
            return retained_image ? material_document.busy() : is_reading_image;
        }
        bool geometry_reading() const {
            return is_reading_geometry;
        }
        QVariantMap request_generation() const {
            return {{"text", qulonglong(text_epoch)},
                {"image", qulonglong(image_epoch)},
                {"geometry", qulonglong(geometry_epoch)}};
        }
        QString text_value() const {
            return text_preview ? text_preview->value : QString{};
        }
        bool text_loaded() const {
            return is_text_loaded;
        }
        UiText text_error() const {
            return text_error_text;
        }
        QString image_url() const {
            if (retained_image && !material_document.busy()) {
                return material_document.image_url();
            }
            return retained_image && !material_document.image_url().isEmpty() ? material_document.image_url()
                                                                              : displayed_image_url;
        }
        QVariantMap image_info() const {
            if (retained_image && !material_document.busy()) {
                return material_document.image_info();
            }
            return retained_image && !material_document.image_info().isEmpty() ? material_document.image_info()
                                                                               : image_description;
        }
        UiText image_error() const {
            return retained_image ? material_document.error() : image_error_text;
        }
        /** @brief 当前几何请求的通知事实；新请求替换句柄后不再呈现旧事件。 */
        QVariantMap geometry_progress() const;
        UiText geometry_error() const {
            return geometry_error_text;
        }
        UiText name_refresh_error() const {
            return !geometry_names_error.isEmpty() ? geometry_names_error : image_names_error;
        }
        void refreshNames();
        /** @brief 已加载名单的纯名称视图；只匹配当前冻结选择，不改 AssetRef、配对和预览资源。 */
        void refreshRosterNames(const composition::Characters &);
        void refreshRosterNames(const composition::Weapons &);
        void suspend();
        void resume();
        QVariantList shape_choices() const;
        int shape_index() const {
            return selected_shape;
        }
        /** @brief 切换当前形状版本的可见子网格，保持来源及其它版本的渲染资源。 */
        Q_INVOKABLE void selectShape(int index);
        Q_INVOKABLE void closeDocument();
        Q_INVOKABLE void readConfiguredPreview(int maxEdge = 0);
        Q_INVOKABLE void readMaterial(bool shaders = false);
        Q_INVOKABLE void readMaterialPreview(int maxEdge = 0);
        Q_INVOKABLE void readImage(int mip = -1, int maxEdge = 0);
        Q_INVOKABLE void readModel(int lod = 0, int maxEdge = 0);
        Q_INVOKABLE void readScene(int maxEdge = 0);
        Q_INVOKABLE void cancelText();
        Q_INVOKABLE void cancelImage();
        Q_INVOKABLE void cancelGeometry();
        /// @brief 使用本次几何请求的图像尺寸上限重试，不退回默认无上限读取。
        Q_INVOKABLE void retryGeometry();
    signals:
        void changed();
        void openRequested();

    private:
        struct TextPreview {
            std::shared_ptr<const asset::ISourceLease> lease;
            std::shared_ptr<const void> source;
            QString value;
        };
        template<class T> std::shared_ptr<const TextPreview> prepare_text(std::shared_ptr<const T>, QString) const;
        void read_geometry(bool, int, int);
        void read_material(bool, bool, int = 0);
        void clear_contents(bool keep_display = false);
        /// @brief 新来源请求取消旧工作并替换选择，已发布画面保留到新结果提交或显式关闭。
        void close_document(bool keep_display);
        void reap() {
            std::erase_if(tasks, [](const auto &task) {
                return task.ready();
            });
        }
        void read_composition(int);

        bool retained_material = false, retained_image = false;
        int geometry_max_edge = 0;
        int selected_shape = 0;
        const composition::ICharacters *characters = nullptr;
        const composition::IWeapons *weapons = nullptr;
        std::optional<composition::ModelSource> composition_selection;
        /// @brief 当前组装文档的独立标题视图，不进入冻结选择或来源身份。
        QVariantMap composition_labels;
        std::string composition_registration;
        std::shared_ptr<const preview::Snapshot> composition_snapshot;
        const preview::Service &previews;
        Kind kind;
        const catalog::Service &service;
        jobs::Executor &jobs;

        std::shared_ptr<ImageStore> images;
        AssetLoader loader;
        PreviewParameters parameters;
        std::shared_ptr<const materials::Compiler> materials;
        GeometryPreview geometry_document;
        MaterialInspector material_document;
        NameUpdater geometry_names, image_names;
        std::shared_ptr<const PreviewNames> image_names_view;
        std::optional<source::SourceContext> installation;
        std::optional<asset::AssetRef> selected_ref;
        QVariantMap is_selected;
        std::vector<jobs::TaskHandle> tasks;
        jobs::TaskHandle text_task, composition_task;
        PreviewLoad image_task, material_task, geometry_task;
        std::shared_ptr<application::Notification> text_observation, image_observation, geometry_observation;
        std::unique_ptr<NotificationUpdates> geometry_updates;
        std::uint64_t text_epoch = 0, image_epoch = 0, geometry_epoch = 0;
        bool closing = false, is_reading = false, is_text_loaded = false, is_reading_image = false,
             is_reading_geometry = false;
        std::shared_ptr<const TextPreview> text_preview;
        QString displayed_image_url;
        UiText image_names_error;
        UiText text_error_text, image_error_text, geometry_error_text, geometry_names_error;
        QVariantMap image_description;
    };
    class MediaWorkspace final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QObject *model READ model CONSTANT)
        Q_PROPERTY(QObject *material READ material CONSTANT)
        Q_PROPERTY(QObject *image READ image CONSTANT)
        Q_PROPERTY(QObject *map READ map CONSTANT)
        Q_PROPERTY(QObject *shape READ shape CONSTANT)
    public:
        MediaWorkspace(const catalog::Service &,
            const preview::Service &,
            PreviewPreferences &,
            jobs::Executor &,
            std::shared_ptr<ImageStore>,
            std::shared_ptr<const materials::Compiler>,
            QObject *parent = nullptr);
        QObject *model() {
            return &model_document;
        }
        QObject *material() {
            return &material_document;
        }
        QObject *image() {
            return &stored_image;
        }
        QObject *map() {
            return &map_document;
        }
        QObject *shape() {
            return &shape_document;
        }
        MediaDocument &document(MediaDocument::Kind);
        Q_INVOKABLE void openRegistry() {
            emit registryRequested();
        }
        void refreshNames();
        void suspend();
        void resume();
        std::array<MediaDocument *, 5> documents() {
            return {&model_document, &material_document, &stored_image, &map_document, &shape_document};
        }
    signals:
        void openRequested(int panel);
        void registryRequested();

    private:
        MediaDocument model_document, material_document, stored_image, map_document, shape_document;
    };
}
