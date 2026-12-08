#pragma once
#include <qcodex/measurement/scope.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/preview/offline_render.hpp>
#include "material_slots.hpp"
#include <qcodex/composition/model.hpp>
#include "skeleton_model.hpp"
#include "preview/name_updater.hpp"
#include <qcodex/asset/model.hpp>
#include <qcodex/asset/source.hpp>
#include <qcodex/materials/source_materials.hpp>
#include <qcodex/materials/image_uploads.hpp>
#include <qcodex/preview/scene_geometry.hpp>
#include <qcodex/sequences/scene.hpp>
#include <qcodex/render/geometry.hpp>
#include <QObject>
#include <qcodex/application/notification.hpp>
#include <QVariantMap>
#include <stop_token>

namespace qcodex::desktop {
    struct PreparedGeometryPreview {
        std::shared_ptr<const asset::SourceReceipt> source;
        std::shared_ptr<const render::GeometrySummary> geometry;
        std::shared_ptr<const materials::PreparedMaterials> materials;
        std::shared_ptr<const materials::PreparedImageUploads> images;
        std::shared_ptr<const preview::SceneGeometry> scene;
        QVariantMap info;
        std::vector<MaterialSlotRow> slot_rows;
        std::shared_ptr<const asset::SourceModel> model_source;
        std::shared_ptr<const asset::SourceScene> scene_source;
        std::shared_ptr<const composition::ModelDocument> composition_source;
        std::vector<PreparedGeometryPreview> composition_parts;
        std::vector<std::pair<std::size_t, std::uint32_t>> composition_materials;
        std::shared_ptr<const asset::SourceGeometryPreview> preview_source;
        /// @brief 每个已准备部件对应的组合网格索引，空项表示该部件没有绘制几何。
        std::vector<std::vector<std::uint32_t>> composition_meshes;
    };
    class GeometryPreview final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QObject *skeletonModel READ skeleton_model CONSTANT)
        Q_PROPERTY(QVariantMap info READ info NOTIFY infoChanged)
        Q_PROPERTY(QAbstractItemModel *materialSlots READ material_slots CONSTANT)
    public:
        explicit GeometryPreview(QObject *parent = nullptr)
            : QObject(parent), material_slot_rows(this), skeleton(this) {
            connect(&material_slot_rows, &MaterialSlots::viewChanged, this, &GeometryPreview::viewChanged);
        }
        static void describe_coverage(QVariantMap &, const asset::SourceGeometryPreview &);
        static bool prepare(std::shared_ptr<const asset::SourceModel>,
            const materials::Compiler &,
            PreparedGeometryPreview &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token);
        static bool prepare(std::shared_ptr<const asset::SourceScene>,
            const materials::Compiler &,
            PreparedGeometryPreview &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token);
        static bool prepare(std::shared_ptr<const asset::SourceGeometryPreview>,
            const materials::Compiler &,
            PreparedGeometryPreview &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token,
            bool neutral_inspection = false);
        static void describe_materials(
            QVariantMap &, const materials::PreparedMaterials &, const materials::PreparedImageUploads &);
        /// @brief 来源读取发布后按槽记录实际失败；纯视图快照和参数回填不调用。
        void log_preparation() const;
        /** @brief 替换预览快照，可按材质槽或原生表面序号设置初始显示范围。 */
        void publish(PreparedGeometryPreview value,
            std::optional<std::uint32_t> material_slot = {},
            std::optional<std::uint32_t> surface = {}) {
            names.reset();
            frame_evaluator = {};
            sequence_playback.reset();
            frame_validator = {};
            sampled_pose.reset();
            sampled_bounds.reset();
            hidden_composition_meshes.clear();
            image_appearance.reset();
            map_image_leases.clear();
            this->value = std::move(value);
            set_material_slot_mask(material_slot);
            if (surface) {
                set_surface_mask(*surface);
            }
            if (this->value.materials && this->value.materials->appearance) {
                this->value.info["materialCount"] = qulonglong(this->value.materials->appearance->materials.size());
            }
            if (this->value.geometry && this->value.geometry->bounds && this->value.scene &&
                this->value.scene->source_units_per_meter > 0) {
                const auto &bounds = *this->value.geometry->bounds;
                const auto units = this->value.scene->display_units_per_meter();
                this->value.info["dimensions"] = QStringLiteral("%1 × %2 × %3 m")
                                                     .arg((bounds[1][0] - bounds[0][0]) / units, 0, 'g', 4)
                                                     .arg((bounds[1][1] - bounds[0][1]) / units, 0, 'g', 4)
                                                     .arg((bounds[1][2] - bounds[0][2]) / units, 0, 'g', 4);
            }
            ++current_image_revision;
            if (this->value.composition_source) {
                skeleton.replace(this->value.composition_source);
            } else if (this->value.preview_source) {
                skeleton.replace(this->value.preview_source);
            } else {
                skeleton.replace(this->value.model_source);
            }
            material_slot_rows.publish(
                this->value.info.value(QStringLiteral("assetId")).toString(), std::move(this->value.slot_rows));
            if (this->value.materials && this->value.images) {
                material_slot_rows.publish_material_diagnostics(*this->value.materials, *this->value.images);
            }
            emit infoChanged();
            emit changed();
        }
        bool publish_names(std::shared_ptr<const PreviewNames>, diagnostics::Failure &operation_failure);
        /** @brief 仅替换组装文档标题的显示字段，不修改来源、选择或任何渲染修订。 */
        void publish_composition_names(const QVariantMap &);
        QObject *skeleton_model() {
            return &skeleton;
        }
        auto name_view() const {
            return names;
        }
        void publish_pose(
            std::shared_ptr<const preview::GeometryPose> pose, std::optional<render::SpatialBounds> bounds) {
            const bool changed = sampled_bounds != bounds;
            sampled_pose = std::move(pose);
            sampled_bounds = bounds;
            emit poseChanged();
            if (changed) {
                emit poseBoundsChanged();
            }
        }
        using FrameEvaluator =
            std::function<bool(double, std::shared_ptr<const render::ScenePose> &, diagnostics::Failure &)>;
        void set_frame_evaluator(FrameEvaluator value, std::function<bool(diagnostics::Failure &)> verify = {}) {
            sequence_playback.reset();
            frame_evaluator = std::move(value);
            frame_validator = std::move(verify);
        }
        /** @brief 保存不可变播放来源；每次冻结离线输入都创建独立求值工作区。 */
        void set_sequence_playback(std::shared_ptr<const sequence::Playback> value) {
            frame_evaluator = {};
            frame_validator = {};
            sequence_playback = std::move(value);
            if (sequence_playback && sequence_playback->scene) {
                const auto &scene = sequence_playback->scene;
                skeleton.replace(scene);
            }
        }
        /** @brief 冻结共享不可变来源与渲染输入；新文档独立拥有可变视图状态。 */
        PreparedGeometryPreview snapshot() const {
            auto snapshot = value;
            snapshot.slot_rows = material_slot_rows.snapshot();
            return snapshot;
        }
        bool verify_sources(diagnostics::Failure &operation_failure) const;
        preview::RenderInput freeze_render_input() const;
        auto pose() const {
            return sampled_pose;
        }
        auto pose_bounds() const {
            return sampled_bounds;
        }
        MaterialSlots *material_slots() {
            return &material_slot_rows;
        }
        /** @brief 核对所选材质槽属于当前已发布的几何快照。 */
        bool contains_material_slot(std::uint32_t slot) const {
            return material_slot_rows.contains_slot(slot);
        }
        std::vector<render::MeshViewState> mesh_states() const;
        /// @brief 过滤当前组装快照的部件网格；只触发视图更新并继续使用已准备资源。
        void set_hidden_composition_parts(std::span<const std::size_t>);
        /** @brief 显示原生几何表面的子网格，复用已准备的场景。 */
        bool show_surface(std::optional<std::uint32_t> surface);
        auto receipt() const {
            return this->value.source;
        }
        auto model_source() const {
            return this->value.model_source;
        }
        auto scene_source() const {
            return this->value.scene_source;
        }
        auto preview_source() const {
            return this->value.preview_source;
        }
        const auto &composition_source() const {
            return this->value.composition_source;
        }
        const auto &composition_parts() const {
            return this->value.composition_parts;
        }
        const auto &composition_materials() const {
            return this->value.composition_materials;
        }
        void publish_composition_materials(std::vector<PreparedGeometryPreview> parts,
            std::shared_ptr<const materials::PreparedMaterials> materials,
            std::shared_ptr<const preview::SceneGeometry> scene,
            std::shared_ptr<const materials::PreparedImageUploads> images) {
            this->value.composition_parts = std::move(parts);
            publish_material_preview(std::move(materials), std::move(scene), std::move(images));
        }
        void publish_composition_images(std::vector<PreparedGeometryPreview> parts,
            std::shared_ptr<const materials::PreparedMaterials> materials,
            std::shared_ptr<const materials::PreparedImageUploads> images) {
            QCODEX_MEASURE_SCOPE(Desktop::PublishCompositionImages);
            this->value.composition_parts = std::move(parts);
            publish_images(std::move(materials), std::move(images));
        }
        void publish_material_preview(std::shared_ptr<const materials::PreparedMaterials> materials,
            std::shared_ptr<const preview::SceneGeometry> scene,
            std::shared_ptr<const materials::PreparedImageUploads> images) {
            this->value.materials = std::move(materials);
            this->value.scene = std::move(scene);
            this->value.images = std::move(images);
            ++current_image_revision;
            describe_materials(this->value.info, *this->value.materials, *this->value.images);
            material_slot_rows.publish_material_diagnostics(*this->value.materials, *this->value.images);
            emit infoChanged();
            emit materialsChanged();
        }
        void publish_images(std::shared_ptr<const materials::PreparedMaterials> materials,
            std::shared_ptr<const materials::PreparedImageUploads> images,
            std::shared_ptr<const asset::AppearanceData> streamed_appearance = {},
            std::vector<std::shared_ptr<const asset::ISourceLease>> streamed_leases = {}) {
            QCODEX_MEASURE_SCOPE(Desktop::PublishImages);
            this->value.materials = std::move(materials);
            this->value.images = std::move(images);
            image_appearance = std::move(streamed_appearance);
            if (image_appearance) {
                map_image_leases = std::move(streamed_leases);
            }
            ++current_image_revision;
            if (image_appearance) {
                describe_image_uploads(this->value.info, *this->value.images);
            } else {
                describe_materials(this->value.info, *this->value.materials, *this->value.images);
                material_slot_rows.publish_material_diagnostics(*this->value.materials, *this->value.images);
            }
            emit infoChanged();
            emit imagesChanged();
        }
        std::uint64_t image_revision() const {
            return current_image_revision;
        }
        bool material_presented() const {
            return this->value.source && presented_revision == current_image_revision;
        }
        void notify_material_presented(std::uint64_t revision) {
            if (revision != current_image_revision || presented_revision == revision) {
                return;
            }
            presented_revision = revision;
            emit materialPresented();
        }
        /** @brief GUI 线程报告当前材质发布失败，结束等待该批次的补图请求。 */
        void notify_material_presentation_failed(const diagnostics::Failure &failure) {
            emit materialPresentationFailed(failure);
        }
        /** @brief 渲染阶段沿用本次来源读取的通知身份；只在 GUI 线程替换。 */
        void set_loading_notification(std::shared_ptr<application::Notification> value) {
            loading_notification = std::move(value);
        }
        auto loading_notice() const {
            return loading_notification;
        }
        void cancel_loading() {
            emit loadingCancelled();
        }
        auto geometry() const {
            return this->value.geometry;
        }
        auto materials() const {
            return this->value.materials;
        }
        auto images() const {
            return this->value.images;
        }
        const auto &streamed_image_appearance() const {
            return image_appearance;
        }
        auto scene() const {
            return this->value.scene;
        }
        QVariantMap info() const {
            return this->value.info;
        }
    signals:
        void changed();
        void infoChanged();
        void namesChanged();
        void imagesChanged();
        void viewChanged();
        void materialsChanged();
        void materialPresented();
        void materialPresentationFailed(const diagnostics::Failure &);
        void loadingCancelled();
        void poseChanged();
        void poseBoundsChanged();
        /// @brief 视口的来源空间相机，供本地图文档估计普通纹理需求。
        void mapTextureViewChanged(const render::VisibilityView &, std::uint32_t pixel_height);

    private:
        static void describe_image_uploads(QVariantMap &, const materials::PreparedImageUploads &);
        void set_material_slot_mask(std::optional<std::uint32_t>);
        bool set_surface_mask(std::optional<std::uint32_t>);
        /// @brief 材质文档的独占槽位过滤，独立于模型视口的可见、高亮和独显状态。
        std::optional<std::vector<render::MeshViewState>> mesh_mask;
        std::vector<std::uint32_t> hidden_composition_meshes;
        MaterialSlots material_slot_rows;
        SkeletonModel skeleton;
        PreparedGeometryPreview value;
        std::shared_ptr<const asset::AppearanceData> image_appearance;
        std::vector<std::shared_ptr<const asset::ISourceLease>> map_image_leases;
        std::shared_ptr<application::Notification> loading_notification;
        std::uint64_t current_image_revision = 0, presented_revision = 0;
        std::shared_ptr<const PreviewNames> names;
        std::shared_ptr<const preview::GeometryPose> sampled_pose;
        FrameEvaluator frame_evaluator;
        std::shared_ptr<const sequence::Playback> sequence_playback;
        std::function<bool(diagnostics::Failure &)> frame_validator;
        std::optional<render::SpatialBounds> sampled_bounds;
    };
} // namespace qcodex::desktop
