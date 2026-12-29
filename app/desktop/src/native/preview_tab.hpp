#pragma once
#include <qcodex/application/material_services.hpp>
#include <qcodex/pipeline/pipeline.hpp>
#include "model_materials.hpp"
#include "scene_view.hpp"
#include <qcodex/application/notification.hpp>
#include <qcodex/preview/service.hpp>
#include <chrono>
#include <string>
#include <vector>

namespace qcodex::desktop {
    class Inspection;
    class MaterialDetails;
    class MediaPane;
    class OriginalAssetView;
    class RecordInspection;
    class TexturePane;

    /** @brief 在指定任务域准备已冻结来源的渲染输入，供资源和工程视口共用。 */
    jobs::Task<std::shared_ptr<const preview::RenderInput>> start_preview_geometry(jobs::TaskScope &,
        const catalog::Service &,
        const application::MaterialServices &,
        std::shared_ptr<const preview::Snapshot>,
        std::optional<std::uint32_t> material = {},
        std::optional<material::Values> overrides = {});

    /** @brief 父标签内的视口、右区和底区布局；尺寸使用 100% 缩放下的逻辑像素。 */
    class PreviewLayout final {
    public:
        using Draw = std::function<void()>;
        void draw(const Draw &viewport, const Draw &details, const Draw &timeline, std::string_view language);
        void show_timeline();
        void set_details_width(float width);

    private:
        bool details_open = true, timeline_open = true;
        float details_width = 266.0F, timeline_height = 164.0F;
    };

    /** @brief 单个资源标签拥有源会话、观察状态以及独立的右侧和底部标签。 */
    class PreviewTab final {
    public:
        using OpenBoundMaterial = std::function<void(const preview::Snapshot &, ModelMaterials::Binding)>;
        PreviewTab(std::string id,
            std::string label,
            std::optional<asset::AssetRef>,
            preview::Session,
            const SceneView::Services &,
            jobs::TaskScope &,
            const catalog::Service &,
            const application::MaterialServices &,
            std::string language,
            OpenBoundMaterial = {},
            std::optional<ModelMaterials::Binding> = {},
            std::shared_ptr<const source::SourceContext> = {},
            bool original_asset = false);
        ~PreviewTab();
        /// @brief 词库代次或文档变化时批量刷新所有 LOD 的材质名称。
        void poll_material_names(const names::IDictionary &, std::uint64_t epoch);
        void poll(const preview::Service &, bool automatic_images);
        void draw(
            Inspection &, std::span<const std::unique_ptr<PreviewTab>>, const std::function<void()> &render_options);
        void set_language(const std::string &);
        void close();

        std::string id, label;
        std::optional<asset::AssetRef> reference;
        /// @brief 组装去重使用冻结来源和去掉显示名的选择，加载中即可定位。
        std::optional<preview::CompositionOrigin> assembly;
        preview::Session session;
        std::shared_ptr<const preview::Snapshot> snapshot;
        SceneView view;
        /// @brief 原始资产和专用预览在同一发生项下持有不同标签身份。
        const bool original_asset;
        diagnostics::Failure failure;
        std::uint64_t notification_id = 0;
        bool pending_registration = true;
        /// @brief 本轮按原始图像计数。updated 仅包含通过视口发布确认的图像。
        struct ImageReport {
            std::uint64_t notification = 0, total = 0, updated = 0, cached = 0, failed = 0, bytes = 0, batches = 0;
            bool active = false;
        };
        ImageReport image_report;
        /// @brief 同一面板状态供材质列表与桌面脚本操作。
        ModelMaterials model_materials;
        bool reveal_materials = false;
        void apply_material_actions(const ModelMaterials::Actions &);
        bool preparing() const;
        /// @brief 当前流式地图的状态栏文案键，非流式预览返回空指针。
        const char *map_status() const;
        /// @brief 本次按视图读取失败时，文档仍可显示上一批次。返回值仅在下一次轮询前有效。
        const diagnostics::Failure *map_error() const;
        bool has_texture() const;
        std::string document_title() const;
        bool is_bound_material() const {
            return material_binding.has_value();
        }

    private:
        struct SourceProgress;
        struct ImageRound;
        std::unique_ptr<ImageRound> image_round;
        void finish_images(bool cancelled, const diagnostics::Failure &error = {});
        void poll_upgrades(const preview::Service &, const std::shared_ptr<const preview::RenderInput> &);
        /// @brief 资源预览自己的骨骼选择与展开状态，搜索只改变可见行。
        struct SkeletonTree {
            struct Row {
                std::uint32_t bone, depth;
                bool branch, ancestor_only;
            };
            std::string search;
            std::vector<bool> expanded;
            std::vector<Row> rows;
            std::optional<std::uint32_t> selected;
            bool rows_dirty = true, reveal = false;
            std::optional<std::uint32_t> hovered;
        };
        void begin_notice();
        void end_notice();
        void set_progress(application::NotificationProgress);
        void poll_load_progress();
        void poll_material_images(const preview::Service &, bool automatic);
        void cancel_material_images();
        ui::ViewportFeedback load_feedback() const;
        void draw_details(Inspection &, std::span<const std::unique_ptr<PreviewTab>>);
        void draw_skeleton(const asset::SkeletonData &);
        void draw_physics(Inspection &, const pipeline::CollisionDisplay &, bool reveal);
        /// @brief 依据原始父索引投影可见行，搜索临时展开命中项的父级路径。
        void update_skeleton_rows(const asset::SkeletonData &);
        void draw_timeline();
        void bind_animation(const PreviewTab &);
        void evaluate_pose();
        const asset::SourceAnimation *animation() const;
        const asset::SkeletonData *skeleton() const;
        std::string text(std::string_view) const;

        SceneView::Services graphics;
        jobs::TaskScope &jobs;
        const catalog::Service &catalog;
        application::MaterialServices pipelines;
        std::string language;
        PreviewLayout layout;
        SkeletonTree skeleton_tree;
        OpenBoundMaterial open_bound_material;
        std::optional<ModelMaterials::Binding> material_binding;
        std::optional<std::uint32_t> inspected_material;
        std::shared_ptr<const source::SourceContext> source_installation;
        std::unique_ptr<MaterialDetails> material_details;
        jobs::Task<names::Snapshot> material_names;
        std::uint64_t label_epoch = 0;
        jobs::Task<std::shared_ptr<const preview::RenderInput>> material_update;
        jobs::Task<std::shared_ptr<const preview::RenderInput>> image_update;
        std::shared_ptr<const preview::RenderInput> staged_images;
        bool images_attempted = false;
        std::optional<preview::MapMipView> map_view;
        /// @brief 取景候选至同一相机的下一次请求之间暂持，仅包含提供方允许交接的状态。
        std::shared_ptr<const asset::SourceGeometryPreview::MapState> map_transfer;
        std::chrono::steady_clock::time_point map_settles;
        material::Values material_draft, material_overrides;
        diagnostics::Failure material_failure;
        bool material_width_set = false;
        std::unique_ptr<MediaPane> media;
        std::unique_ptr<RecordInspection> record_inspection;
        std::unique_ptr<OriginalAssetView> original_asset_view;
        std::unique_ptr<TexturePane> texture_pane;
        application::NotificationTask notice;
        std::shared_ptr<SourceProgress> source_progress;
        application::NotificationProgress load_progress;
        std::uint64_t load_generation = 0;
        delegates::Connection events;
        jobs::Task<std::shared_ptr<const preview::RenderInput>> geometry;
        jobs::Task<std::shared_ptr<const render::ScenePose>> pose_task;
        std::shared_ptr<const asset::SourceModel> animation_model;
        std::optional<animation::Binding> binding;
        std::string binding_name;
        diagnostics::Failure animation_failure;
        float frame = 0;
        int last_visible_frame = -1;
        bool playing = false, pose_dirty = false, closed = false;
    };
}
