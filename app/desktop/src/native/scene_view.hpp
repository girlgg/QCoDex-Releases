#pragma once
#include <qcodex/pipeline/pipeline.hpp>
#include <qcodex/pipeline/scene_plan.hpp>
#include "native_desktop.hpp"
#include "folder_dialog.hpp"
#include <qcodex/jobs/executor.hpp>
#include <qcodex/preview/lighting.hpp>
#include <qcodex/preview/offline_render.hpp>
#include <qcodex/preview/scene_preparation.hpp>
#include <functional>
#include <map>

struct ImVec2;

namespace qcodex::desktop {
    namespace ui {
        struct ViewportFeedback;
    }

    /** @brief 同一文档的独立相机、后台执行计划和 Vulkan 视图。跨宿主借用窗口提交的完成状态。 */
    class SceneView final {
    public:
        struct Services {
            NativeDesktop &desktop;
            jobs::Executor &jobs;
            std::shared_ptr<vulkan::Context> context;
            std::shared_ptr<shader::CompilerCache> compilation;
            std::shared_ptr<render::DeviceCache> programs;
            std::shared_ptr<render::StagingBudget> staging;
            /// @brief 仅桌面线程发布与复用已准备好的内置环境。外部文件沿用独立来源验证。
            std::shared_ptr<std::array<render::EnvironmentInput, 6>> studios;
            std::function<bool(const preview::LightingOptions &, diagnostics::Failure &)> save_lighting;
        };

        explicit SceneView(Services, std::string language);
        ~SceneView();
        /// @brief 终止视口工作，停止后不再绘制。窗口帧仍持有已提交的执行器。
        void request_shutdown();
        /// @brief 仅在后台任务和窗口持有的帧全部退休后允许移交场景。
        bool drained() const;
        /// @brief 在桌面线程回收已停止展示且不再被窗口借用的地图执行器，返回是否可再申请一批。
        bool collect_map_frames();
        /// @brief 界面线程移除描述符，已退休的大型场景由后台释放。
        void release_retired(jobs::TaskScope &, std::shared_ptr<const preview::Snapshot>);
        void set_document(std::shared_ptr<const preview::RenderInput>);
        const auto &published_input() const {
            return document;
        }
        const auto &staging_error() const {
            return candidate_failure;
        }
        pipeline::Kind current_pipeline() const {
            return document ? document->geometry.scene->pipeline->kind() : pipeline::Kind::qcodex;
        }
        /// @brief 同一快照的补图候选复核后才发布，空值撤销待发布输入。
        void stage_input(std::shared_ptr<const preview::RenderInput>);
        bool has_pending_input() const {
            return static_cast<bool>(pending_input);
        }
        void set_pose(std::shared_ptr<const render::ScenePose>);
        /// @brief 更新当前文档的网格显示状态，下一帧沿用已准备的几何和材质。
        void set_mesh_states(std::vector<render::MeshViewState>);
        /** @brief 绘制 3D 视口及画面内工具，侧栏和底栏由父标签布局。 */
        void draw(const std::function<void()> &render_options = {},
            std::string_view empty_message = {},
            const ui::ViewportFeedback *feedback = nullptr);
        /// @brief 当前文档的首帧准备状态。视口从已显示的文档调整尺寸时仍为 ready。
        enum class LoadStage {
            idle,
            preparing,
            passes,
            uploading,
            verifying,
            first_frame,
            ready
        };
        LoadStage load_stage() const;
        /// @brief 返回当前阶段已完成和计划的 pass 数或上传字节数。
        std::pair<std::uint64_t, std::uint64_t> load_counts(LoadStage) const;
        static std::string_view load_stage_label(LoadStage);
        /// @brief 释放已切换或关闭的视口占用的相机输入。
        void stop_navigation();
        void finish_frame();
        /** @brief 实际视图提交的状态，文档变化后只公布新视图的完成事实。 */
        struct Frame {
            std::uint64_t number = 0, generation = 0, revision = 0;
            std::uint32_t viewport = 0;
            bool uploaded = false, complete = false, presented = false;
            /// @brief 已显示执行器首帧槽的累计上传字节和设备复用数量。
            std::uint64_t upload_bytes = 0, device_reuses = 0;
            std::string recorded_display;
            /// @brief 本视图帧实际录制的绘制、三角形列表图元和计算分派数，不含窗口合成。
            std::uint64_t draw_calls = 0, triangles = 0, compute_dispatches = 0;
            /// @brief 主视图按 LOD 统计的可见网格实例数，同一实例的不同网格分别计数。
            std::vector<std::uint64_t> visible_by_lod;
            /// @brief 只保存该帧实际录制时的特效观测，避免混入下一帧的数据。
            std::map<std::string, std::uint32_t> particles;
            std::optional<pipeline::ParticleFocus> particle_focus;
            double particle_time = 0;
        };
        Frame frame_state() const;
        /// @brief 获取与主视图绘制相同的来源空间相机及实际像素高度。
        bool visibility_camera(render::VisibilityView &, std::uint32_t &height) const;
        /// @brief 准入失败后允许让出一次取景执行器。保留相机和来源，等帧退休后重试。
        bool release_overview();
        /// @brief 若精确读取仍失败或取消，恢复取景绘制。
        void restore_overview();
        const diagnostics::Failure &error() const;
        bool set_camera(std::optional<float> yaw,
            std::optional<float> pitch,
            std::optional<float> zoom,
            std::optional<float> vertical_fov,
            std::optional<preview::PreparedGeometry::MapFocus> focus,
            std::optional<float> effect_time = {});
        /// @brief 同步骨骼树的原始骨骼编号，空值清除高亮。
        void highlight_bone(std::optional<std::uint32_t>);
        /// @brief 消费视口单击命中的关节或骨段。
        std::optional<std::uint32_t> take_bone_pick();
        /// @brief 物理列表与视口共用一基绘制序号，零表示清除。
        void select_collision(std::uint32_t);
        std::uint32_t selected_collision() const {
            return collision_selection;
        }
        /// @brief 在物理页定位视口选中的刚体或约束。
        bool take_collision_pick();
        /// @brief 在当前格式允许的范围内切换渲染器，保留几何与相机。
        bool set_renderer(std::string_view id);
        /// @brief 已发布执行器的版本，首次准备期间为空。
        std::string_view current_renderer() const;
        std::string_view renderer_choice() const {
            return renderer;
        }
        /// @brief 当前显示模式允许使用的 BF 时域运动除数。零表示不启用。
        float temporal_motion_divisor() const;
        /// @brief 仅返回当前 Lit 视图已启用的快门倍率与已应用的焦距参数。
        float motion_shutter() const;
        std::optional<std::array<float, 5>> circular_dof() const;
        void set_lighting(const preview::LightingOptions &);
        void set_display(render::SurfaceMode, std::uint32_t flags);
        bool wire_available() const {
            return current_pipeline() != pipeline::Kind::ff;
        }
        render::SurfaceMode display_mode() const {
            return surface_mode;
        }
        std::uint32_t overlays() const {
            return display_flags;
        }
        /** @brief 冻结当前视图和已核验的几何，用于离线任务。 */
        bool freeze_render(VkExtent2D, preview::RenderInput &, diagnostics::Failure &) const;
        void set_language(std::string value) {
            language = std::move(value);
        }

    private:
        struct Execution;
        struct CameraBasis;
        /// @brief 最近可供窗口采样的视口输出，执行器保有图像及 ImGui 描述符。
        struct DisplayedFrame {
            std::shared_ptr<Execution> owner;
            std::uint32_t slot = 0;
            std::uint64_t number = 0;
        };
        void prepare(VkExtent2D, const render::FrameSnapshot &);
        void update_preparation();
        void draw_lighting();
        bool request_environment();
        void start_environment(std::optional<std::filesystem::path>, int studio);
        void poll_environment();
        void pick(ImVec2 origin, ImVec2 area);
        void remember_displayable_frame();
        void retire_candidate();
        bool frames_idle() const;
        void release_frames(jobs::TaskScope &, std::shared_ptr<const preview::Snapshot>, bool closing);
        render::FrameSnapshot camera(VkExtent2D) const;
        CameraBasis camera_basis(float aspect) const;
        void draw_axes(ImVec2 origin, float scale, const CameraBasis &);
        bool draw_controls(ImVec2 origin, ImVec2 area, const std::function<void()> &);
        void navigate(ImVec2 origin, ImVec2 area, bool controls_hovered);
        void frame_view(bool overview = false);

        Services services;
        std::string language;
        diagnostics::Failure candidate_failure;
        std::shared_ptr<const preview::RenderInput> document, pending_input;
        std::shared_ptr<const render::ScenePose> pose;
        std::shared_ptr<const std::vector<render::MeshViewState>> mesh_states;
        preview::ScenePreparation preparation;
        std::shared_ptr<render::PassPlan::Progress> progress;
        std::shared_ptr<Execution> candidate, shown;
        DisplayedFrame displayed_frame;
        /// @brief 窗口回调可能仍持有旧帧。描述符留在桌面，场景与输入交给后台释放。
        std::vector<std::shared_ptr<Execution>> retiring_frames;
        jobs::TaskScope frame_releases;
        bool validating = false, first_frame_ready = false;
        bool overview_released = false;
        VkExtent2D requested{};
        render::Point3 center{}, offset{};
        render::SceneLighting lighting;
        std::optional<std::uint32_t> highlighted_bone, picked_bone;
        bool collision_only = false, picked_collision = false;
        std::uint32_t collision_selection = 0;
        float bone_opacity = .2F;
        int light_index = 0;
        jobs::TaskScope environment_jobs;
        jobs::Task<render::EnvironmentInput> environment_task;
        render::EnvironmentInput environment;
        std::shared_ptr<FolderDialog> environment_dialog;
        diagnostics::Failure environment_failure;
        void reset_plan();
        std::string renderer = "auto";
        float exposure_compensation = 0;
        /// @brief 仅随当前文档视图保留，切换检查模式不丢失输入。
        float bf_temporal_motion_divisor = 0;
        float bf_motion_shutter = 0;
        /// @brief 编辑未完成的距离组合不进入帧计划。
        std::array<float, 5> focus_edit{};
        std::optional<std::array<float, 5>> applied_focus;
        /// @brief 时间轴保持在本视图，模拟状态由场景拥有。
        double effect_time() const;
        void draw_effect_controls();
        double playback_offset = 0, playback_speed = 1;
        std::uint64_t playback_generation = 0;
        std::optional<double> stop_emission;
        std::optional<std::uint32_t> solo_component;
        double playback_origin = 0;
        std::optional<double> frozen_effect_time;
        preview::LightingOptions lighting_options = preview::default_lighting();
        diagnostics::Failure save_failure;
        std::string preset_name;
        std::string requested_hdr;
        int requested_studio = -1;
        render::SurfaceMode surface_mode = render::SurfaceMode::lit;
        std::uint32_t display_flags = 0;
        std::uint64_t view_revision = 0, frame_number = 0;
        /// @brief 取景尺度独立于裁剪使用的世界半径。
        float focus_radius = 1.0F, fov = 45.0F;
        float radius = 1.0F, angle = -0.9F, elevation = 0.5F, distance_scale = 1.0F;
        float movement_speed = 1.0F;
        int camera_axis = -1, drag_button = -1, last_draw_frame = -1;
        std::uint32_t relative_window = 0;
        diagnostics::Failure failure;
    };
}
