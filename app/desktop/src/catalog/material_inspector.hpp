#pragma once
#include "localization/message.hpp"
#include <qcodex/localization/message.hpp>
#include "geometry_preview.hpp"
#include <qcodex/materials/source_materials.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/preview/image_loading.hpp>
#include <qcodex/jobs/executor.hpp>
#include <QAbstractListModel>
#include <QObject>
#include <QString>
#include <QTimer>
#include "preview/name_updater.hpp"

namespace qcodex::catalog {
    class Service;
}
namespace qcodex::materials {
    struct PreparedGeometry;
    struct PreparedImageUploads;
} // namespace qcodex::materials
namespace qcodex::desktop {
    class GeometryPreview;
    class ImageUpgradeLoader;
    using ImageUpgradePatch = preview::MaterialImagePatch;
    struct MaterialInspectionRow {
        UiText group, name, value;
        enum class Link {
            none,
            material,
            texture,
            program,
            source_asset
        } link = Link::none;
        std::uint32_t target = 0;
        materials::ProgramKey program;
        QString resolved_name;
        std::optional<std::uint32_t> inspection_material;
        std::string inspection_binding;
        /// @brief 原始字段和程序证据在高级区域展开，搜索仍可定位。
        bool advanced = false;
        /// @brief 已保留原始图像的离线 64 像素显示副本；解码不可用时为空。
        QString thumbnail;
        /// @brief 关联图像自身的可读名称，不含绑定或诊断文本。
        QString texture_name;
        /// @brief 当前来源收据中可打开的原始记录 ID。
        std::string source_asset_id;
    };
    class MaterialInspectionRows final : public QAbstractListModel {
        Q_OBJECT
        Q_PROPERTY(bool showAdvanced READ show_advanced WRITE set_show_advanced NOTIFY advancedChanged)
        Q_PROPERTY(
            QString displayLanguage READ display_language WRITE set_display_language NOTIFY displayLanguageChanged)
    public:
        enum Role {
            Group = Qt::UserRole + 1,
            Name,
            Value,
            Linked,
            ResolvedName,
            Thumbnail,
            TextureName
        };
        explicit MaterialInspectionRows(QObject *parent = nullptr) : QAbstractListModel(parent) {}
        int rowCount(const QModelIndex &parent = {}) const override {
            return parent.isValid() ? 0 : static_cast<int>(visible.size());
        }
        QVariant data(const QModelIndex &, int) const override;
        QHash<int, QByteArray> roleNames() const override;
        void publish(std::vector<MaterialInspectionRow>);
        void search(QString);
        bool show_advanced() const {
            return advanced_visible;
        }
        void set_show_advanced(bool);

        QString display_language() const {
            return selected_display_language;
        }
        void set_display_language(const QString &);
        void publish_names(const asset::AppearanceData &,
            const std::function<std::optional<QString>(asset::LabelKind, std::uint32_t)> &);
        const MaterialInspectionRow *row(int) const;
    signals:
        void displayLanguageChanged();
        void advancedChanged();

    private:
        void filter();
        std::vector<MaterialInspectionRow> rows;
        std::vector<std::size_t> visible;
        bool advanced_visible = false;
        QString query;
        QString selected_display_language = "en";
    };
    struct EditableMaterialParameter {
        materials::Parameter declaration;
        material::Value value, original;
    };
    class PreviewParameterRows final : public QAbstractListModel {
        Q_OBJECT
    public:
        enum Role {
            Id = Qt::UserRole + 1,
            Label,
            Type,
            Values,
            Labels,
            Token,
            Minimum,
            Maximum,
            Ui,
            Integer,
            Modified,
            Slider
        };
        explicit PreviewParameterRows(QObject *parent = nullptr) : QAbstractListModel(parent) {}
        int rowCount(const QModelIndex &parent = {}) const override {
            return parent.isValid() ? 0 : static_cast<int>(this->rows.size());
        }
        QVariant data(const QModelIndex &, int) const override;
        QHash<int, QByteArray> roleNames() const override;
        void publish(std::vector<EditableMaterialParameter>, QString token);
        const EditableMaterialParameter *parameter(const QString &) const;
        void update(const QString &, material::Value);
        void reset();
        void reset(const QString &);
        const QString &token() const {
            return parameter_token;
        }

    private:
        std::vector<EditableMaterialParameter> rows;
        QString parameter_token;
    };
    class MaterialInspector final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QAbstractItemModel *rows READ rows CONSTANT)
        Q_PROPERTY(QVariantList originalAssetLinks READ original_asset_links NOTIFY originalAssetLinksChanged)
        Q_PROPERTY(QAbstractItemModel *parameters READ parameters CONSTANT)
        Q_PROPERTY(QAbstractItemModel *textures READ textures CONSTANT)
        Q_PROPERTY(QObject *primitivePreview READ primitive_preview CONSTANT)
        Q_PROPERTY(bool primitiveAvailable READ primitive_available NOTIFY primitiveChanged)
        Q_PROPERTY(bool primitivePreparing READ primitive_preparing NOTIFY primitiveChanged)
        Q_PROPERTY(bool primitiveRequiresGeometry READ primitive_requires_geometry NOTIFY primitiveChanged)
        Q_PROPERTY(QVariant primitiveError READ primitive_error NOTIFY primitiveChanged)
        Q_PROPERTY(int primitiveShape READ primitive_shape WRITE set_primitive_shape NOTIFY primitiveChanged)
        Q_PROPERTY(bool automaticImages READ automatic_images WRITE set_automatic_images NOTIFY automaticImagesChanged)
        Q_PROPERTY(bool geometryImagesUpdating READ geometry_images_updating NOTIFY imagesChanged)
        Q_PROPERTY(QVariant geometryImageStatus READ geometry_image_status NOTIFY imagesChanged)
        Q_PROPERTY(bool imageUpgradeAvailable READ image_upgrade_available NOTIFY imagesChanged)
        Q_PROPERTY(bool imageUpgrading READ image_upgrading NOTIFY imagesChanged)
        Q_PROPERTY(QVariant imageUpgradeStatus READ image_upgrade_status NOTIFY imagesChanged)
        Q_PROPERTY(bool previewPreparing READ preview_preparing NOTIFY previewChanged)
        Q_PROPERTY(bool previewModified READ preview_modified NOTIFY previewChanged)
        Q_PROPERTY(QVariant previewError READ preview_error NOTIFY previewChanged)
        Q_PROPERTY(int supportLevel READ support_level NOTIFY changed)
        Q_PROPERTY(bool opened READ opened NOTIFY changed)
        Q_PROPERTY(bool busy READ busy NOTIFY changed)
        Q_PROPERTY(QVariant title READ title NOTIFY changed)
        Q_PROPERTY(QVariant status READ status NOTIFY changed)
        Q_PROPERTY(QVariant error READ error NOTIFY changed)
        Q_PROPERTY(QVariant detail READ detail NOTIFY changed)
        Q_PROPERTY(QString specification READ specification NOTIFY changed)
        Q_PROPERTY(QString hlsl READ hlsl NOTIFY changed)
        Q_PROPERTY(bool imageAvailable READ image_available NOTIFY changed)
        Q_PROPERTY(QString imageUrl READ image_url NOTIFY changed)
        Q_PROPERTY(QVariantMap imageInfo READ image_info NOTIFY changed)
    public:
        MaterialInspector(std::shared_ptr<const materials::Compiler>,
            jobs::Executor &,
            const catalog::Service &,
            const preview::Service &,
            GeometryPreview &,
            QObject *parent = nullptr);
        ~MaterialInspector() override;
        /** @brief 从已加载网格冻结完整来源；相同来源和槽位仅激活，不重建资源。 */
        bool open_snapshot(const MaterialInspector &, int slot);
        /** @brief 在图像文档内保留材质绑定及原始图像，独立核验来源与请求代次。 */
        void open_image_snapshot(const MaterialInspector &, int row);
        void reset_document();
        Q_INVOKABLE void suspend();
        void publish_geometry(
            const GeometryPreview &, const std::optional<source::SourceContext> &, bool images_only = false);
        void publish_material(
            std::shared_ptr<const asset::SourceMaterial>, source::SourceContext, bool preview = false);
        bool automatic_images() const {
            return load_images_automatically;
        }
        void set_automatic_images(bool);
        void set_image_concurrency(std::uint32_t);
        bool geometry_images_updating() const {
            return is_upgrading_images[0];
        }
        UiText geometry_image_status() const {
            return image_upgrade_status_text[0];
        }
        Q_INVOKABLE void cancelGeometryImageUpgrade();
        void configure_image_updates(int document, bool eligible = true);
        bool image_upgrade_available() const;
        bool image_upgrading() const {
            return is_upgrading_images[this->document];
        }
        UiText image_upgrade_status() const {
            return image_upgrade_status_text[this->document];
        }
        Q_INVOKABLE void upgradeImages();
        Q_INVOKABLE void cancelImageUpgrade();
        QObject *primitive_preview() const;
        bool primitive_available() const {
            return is_primitive_available;
        }
        bool primitive_preparing() const {
            return is_preparing_primitive;
        }
        /// @brief 当前材质依赖基本体无法提供的原始网格或场景数据。
        bool primitive_requires_geometry() const {
            return primitive_needs_geometry;
        }
        UiText primitive_error() const {
            return primitive_error_text;
        }
        int primitive_shape() const {
            return selected_primitive_shape;
        }
        void set_primitive_shape(int);
        QAbstractItemModel *rows() {
            return &row_data;
        }
        /// @brief 当前材质可直接打开的原始资产入口，行号借用当前检查器模型。
        QVariantList original_asset_links() const;
        QAbstractItemModel *parameters() {
            return &parameter_rows;
        }
        QAbstractItemModel *textures() {
            return &texture_rows;
        }
        /// @brief 只按当前文档已保留的纹理绑定导航，不按显示名称重查。
        Q_INVOKABLE void openTexture(int);
        bool preview_preparing() const {
            return is_preparing_preview[this->document];
        }
        bool preview_modified() const;
        UiText preview_error() const;
        Q_INVOKABLE void editParameter(const QString &token, const QString &name, int component, const QString &text);
        Q_INVOKABLE void resetParameters();
        /// @brief 整个向量经来源合同一次验证，合法值合并到当前预览请求。
        Q_INVOKABLE void editParameterValues(const QString &, const QString &, const QVariantList &);
        /// @brief 恢复当前文档的来源初值；不修改原始资产。
        Q_INVOKABLE void resetParameter(const QString &, const QString &);
        /// @brief 拖动结束时立即提交最新合法参数，过期请求不能覆盖本次值。
        Q_INVOKABLE void flushParameters();
        /** @brief 当前实际来源或网格路径的四类支持枚举；-1 表示未检查。 */
        int support_level() const {
            return current_support_level;
        }
        bool opened() const {
            return is_open;
        }
        bool busy() const {
            return is_busy;
        }
        UiText title() const {
            return title_text;
        }
        UiText status() const {
            return status_text;
        }
        UiText error() const {
            return !error_text.isEmpty() ? error_text : this->document == 1 ? names_error : QString{};
        }
        Q_INVOKABLE void refreshNames() {
            this->names.refresh();
        }
        void suspendNames() {
            this->names.cancel();
        }
        void publish_names(int, std::shared_ptr<const PreviewNames>);
        UiText detail() const {
            return detail_text;
        }
        QString specification() const {
            return specification_text;
        }
        QString hlsl() const {
            return hlsl_text;
        }
        Q_INVOKABLE void openGeometry();
        /// @brief 取消本检查器负责的页、参数及基本体准备，保留已发布来源。
        Q_INVOKABLE void cancelPreparation();
        /// @brief 重新准备当前检查页；保留冻结来源、槽位与已确认参数。
        Q_INVOKABLE void reload() {
            request(page, false);
        }
        Q_INVOKABLE void openDocument() {
            request({});
        }
        Q_INVOKABLE void openSlot(int);
        Q_INVOKABLE void openRegistry();
        Q_INVOKABLE void openRow(int);
        Q_INVOKABLE void inspectImage(int mip, int mode);
        /// @brief 检查保留的 mip 与平面，plane 为 -1 时沿用当前层或切片。
        Q_INVOKABLE void inspectImagePlane(int mip, int plane);
        bool image_available() const {
            return is_open && page.kind == Page::texture;
        }
        /// @brief 借用当前贴图绑定的冻结目录引用；依赖保存在当前材质文档的来源收据中。
        const asset::AssetRef *image_original_asset() const;
        QString image_url() const {
            return inspection_image_url;
        }
        QVariantMap image_info() const {
            return inspection_image_info;
        }
        Q_INVOKABLE void search(const QString &value) {
            row_data.search(value);
        }
        Q_INVOKABLE void close();

    private:
        struct Document {
            std::shared_ptr<const asset::SourceReceipt> source;
            std::shared_ptr<const asset::AppearanceData> appearance;
            std::shared_ptr<const materials::PreparedMaterials> prepared, base_prepared;
            std::shared_ptr<const preview::SceneGeometry> base_scene;
            std::shared_ptr<const materials::PreparedImageUploads> base_images;
            QString name;
            std::shared_ptr<const PreviewNames> names;
            std::optional<QString> label(asset::LabelKind, std::uint32_t) const;
            bool preview_enabled = false;
            bool image_auto_attempted = false, image_automatic_eligible = true;
            std::optional<source::SourceContext> installation;
            std::vector<std::shared_ptr<const asset::ISourceLease>> image_leases;
            bool verify(diagnostics::Failure &operation_failure) const {
                if (!source || !source->lease) {
                    operation_failure = diagnostics::Failure{"operation_failed",
                        qcodex::localization::message(
                            "message.material-inspector.retained_document_lease_is_unavailable")};
                    return false;
                }
                if (!source->lease->verify(operation_failure)) {
                    return false;
                }

                if (composition_source) {
                    if (!composition_source->verify(operation_failure)) {
                        return false;
                    }
                }
                for (const auto &lease : image_leases) {
                    if (!lease->verify(operation_failure)) {
                        return false;
                    }
                }
                return true;
            }

            std::shared_ptr<const composition::ModelDocument> composition_source;
            std::vector<PreparedGeometryPreview> composition_parts, base_composition_parts;
            std::vector<std::pair<std::size_t, std::uint32_t>> composition_materials;
            std::uint32_t image_offset(std::size_t part) const {
                std::uint32_t value = 0;
                for (std::size_t i = 0; i < part; ++i) {
                    if (composition_parts[i].materials->appearance) {
                        value += static_cast<std::uint32_t>(composition_parts[i].materials->appearance->images.size());
                    }
                }
                return value;
            }
            std::shared_ptr<const asset::SourceModel> model_source;
            std::shared_ptr<const asset::SourceGeometryPreview> preview_source;
            std::shared_ptr<const asset::SourceScene> scene_source;
            std::shared_ptr<const asset::SourceMaterial> material_source;
            std::map<std::uint32_t, material::Values> overrides;
            std::map<std::uint32_t, std::shared_ptr<const asset::MaterialPreview>> previews;
        };
        struct Page {
            enum Kind {
                root,
                slot,
                instance,
                texture,
                program_detail,
                registry
            } kind = root;
            std::uint32_t index = 0;
            materials::ProgramKey program;
            std::optional<std::uint32_t> material;
            std::string binding;
            std::optional<std::uint32_t> mip;
            std::uint32_t plane = 0;
            int mode = 0;
        };
        struct Result {
            int support_level = -1;
            UiText title;
            QString specification, hlsl;
            UiText status;
            std::vector<MaterialInspectionRow> rows;
            std::vector<EditableMaterialParameter> editable;
            std::optional<std::uint32_t> editor_material, instance_material;
            QString image_url;
            QVariantMap image_info;
        };
        static bool prepare(
            const Document &, Page, const materials::Compiler &, Result &, diagnostics::Failure &, std::stop_token);
        void request(Page, bool keep_editor = false, bool primitive = true);
        void apply_names(int);
        struct PreviewPrepared;
        void publish_preview(int document, std::uint64_t, std::shared_ptr<PreviewPrepared>);
        void try_automatic_images(int document);
        void schedule_map_mips();
        void plan_map_mips();
        void read_map_mips(std::vector<std::uint32_t>);
        void apply_map_mips(std::uint64_t, ImageUpgradePatch);
        void cancel_map_mips();
        void start_image_upgrade(int document, bool automatic);
        struct ImageRound;
        void next_image_batch(int, std::uint64_t);
        void image_batch_presented(int);
        void image_presentation_failed(int document, const diagnostics::Failure &);
        void apply_composition_image_patch(int, std::uint64_t, std::size_t, ImageUpgradePatch);
        void refresh_image_views(int document, std::uint64_t epoch);
        void apply_image_patch(int document, std::uint64_t epoch, ImageUpgradePatch);
        void cancel_images(int document);
        /// @brief 分离整轮；最后一个读取/准备回调释放后结算通知。
        void release_image_round(int document, bool complete = false);
        void start_preview(int document);
        void queue_preview();
        void apply_parameter(const QString &, const QString &, material::Value);
        void start_primitive(int document, std::uint32_t material);
        void cancel_primitive();
        std::shared_ptr<const materials::Compiler> compiler;

        jobs::Executor &executor;
        MaterialInspectionRows row_data, texture_rows;
        QTimer parameter_update;
        std::optional<int> pending_parameter_document;
        PreviewParameterRows parameter_rows;
        const catalog::Service &service;
        GeometryPreview &geometry_host;
        std::unique_ptr<ImageUpgradeLoader> image_loader;
        std::array<std::uint64_t, 2> image_tickets{}, image_epochs{};
        std::array<jobs::TaskHandle, 2> image_tasks;
        std::array<std::shared_ptr<ImageRound>, 2> image_rounds;
        bool load_images_automatically = true;
        std::array<bool, 2> is_upgrading_images{}, image_automatic{};
        std::array<UiText, 2> image_upgrade_status_text;
        struct MapMipView {
            render::VisibilityView camera;
            std::uint32_t pixel_height;
            bool operator==(const MapMipView &) const = default;
        };
        QTimer map_mip_timer;
        std::shared_ptr<const asset::AppearanceData> map_mip_base;
        std::optional<MapMipView> map_mip_view, map_mip_planned;
        std::vector<std::uint32_t> map_mip_levels;
        std::map<std::uint32_t, std::uint32_t> unavailable_map_mips;
        std::map<std::uint32_t, std::shared_ptr<const asset::ISourceLease>> map_mip_leases;
        jobs::TaskHandle map_mip_task;
        std::uint64_t map_mip_epoch = 0, map_mip_ticket = 0;
        bool map_mip_busy = false, map_mips_pinned = false;
        std::unique_ptr<GeometryPreview> primitive_geometry;
        jobs::TaskHandle primitive_task;
        std::uint64_t primitive_epoch = 0, primitive_selection = 0;
        int selected_primitive_shape = 1, primitive_document = 0;
        std::optional<std::uint32_t> primitive_material;
        std::shared_ptr<const asset::SourceReceipt> primitive_source;
        bool is_primitive_available = false, is_preparing_primitive = false;
        bool primitive_needs_geometry = false;
        UiText primitive_error_text;
        Page page;
        std::optional<std::uint32_t> editor_material;
        std::array<jobs::TaskHandle, 2> preview_tasks;
        std::array<std::uint64_t, 2> preview_epochs{};
        std::array<bool, 2> is_preparing_preview{};
        std::array<UiText, 2> preview_errors;
        std::array<std::map<std::pair<QString, int>, UiText>, 2> input_errors;
        Document geometry, material;
        NameUpdater names;
        UiText names_error;
        int current_support_level = -1;
        int document = 0;
        std::optional<int> retained_slot;
        bool is_open = false, is_busy = false;
        QString specification_text, hlsl_text;
        QString inspection_image_url;
        QVariantMap inspection_image_info;
        UiText title_text, detail_text;
        UiText status_text, error_text;
        std::uint64_t epoch = 0;
        jobs::TaskHandle task;
        std::vector<jobs::TaskHandle> tasks;
    signals:
        /// @brief 请求工作区为当前冻结网格来源打开独立材质文档；-1 表示来源总览。
        void slotRequested(int slot);
        /// @brief 请求现有图像文档保留当前可见行的完整绑定来源。
        void imageRequested(int row);
        void originalAssetLinksChanged();
        void sourceAssetRequested(const qcodex::asset::AssetRef &asset);
        void automaticImagesChanged();
        void changed();
        void previewChanged();
        void primitiveChanged();
        void imagesChanged();
    };
} // namespace qcodex::desktop
