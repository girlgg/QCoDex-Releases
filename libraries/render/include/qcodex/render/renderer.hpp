#pragma once
#include <qcodex/render/pass_renderer.hpp>
#include <qcodex/render/output_capture.hpp>

namespace qcodex::render {
    struct MapReflectionLighting;
    struct MapRegionalRainVolume;
    struct MapSkyIrradiance;
    /**
     * @brief 骨架调试显示的关节、骨段实例及可用边界。
     */
    struct SkeletonDisplay {
        std::vector<SceneInstance> joints, bones;
        std::optional<SpatialBounds> bounds;
    };
    /**
     * @brief 当前场景的关节矩阵和骨架展示数据。
     */
    struct ScenePose {
        /// @brief 顶部三行为 W × inverse(B)，末行保存原符号 xyzw 旋转；不是通用齐次矩阵。
        std::vector<Matrix> joints;
        SkeletonDisplay skeleton;
        /// @brief 此帧隐藏的骨骼绘制组，升序且唯一。
        std::vector<std::uint32_t> hidden_bones;
    };
    /**
     * @brief 一次同步录制的相机、灯光、显示和姿态输入快照。
     * @note states、pose、rotation 仅借用到 record 返回；异步来源冻结及所有权由 Preview / 提交所有者持有。
     */
    struct FrameSnapshot {
        Matrix view_projection = identity_matrix, inverse = identity_matrix;
        Point3 eye{};
        std::optional<std::uint32_t> manual_lod;
        std::span<const MeshViewState> states;
        SurfaceMode mode = SurfaceMode::lit;
        SceneLighting lighting;
        std::uint32_t display_flags = 0;
        const ScenePose *pose = nullptr;
        const Matrix *rotation = nullptr;
        /// @brief 本次最多执行的 path sample 数；0 仅刷新有效历史的显示，无有效历史时仍先生成一个样本。
        std::uint32_t maximum_path_samples = UINT32_MAX;
        /// @brief 单次帧请求覆盖降噪偏好；不参与原始累积身份。
        std::optional<DenoiseOptions> denoise;
        /// @brief 目标采样数用于保证最终降噪，不能保存为采样历史。
        std::uint32_t path_sample_target = UINT32_MAX;
        /// @brief 零为无选中，其余为当前碰撞图层的 1 基稳定绘制索引。
        std::uint32_t collision_selection = 0;
        /// @brief 当前视口的地图天空样本，缺省保留准备视图的取样位置。
        std::optional<float> map_sky_sample;
        /// @brief 本次地图环境动画时间，单位秒。
        double map_time_seconds = 0;
        /// @brief 本次前向视图使用的基底湿度、降雨权重及基底积水；缺省沿用准备视图。
        std::optional<std::array<float, 3>> map_surface_weather;
        /// @brief 显式原环境状态使用的天空图集，最大值表示该状态无可用天空。
        std::optional<std::uint32_t> map_sky_atlas_override;
        /// @brief 原相机位置与视向计算出的云直射倍率；缺省沿用准备视图。
        std::optional<float> map_cloud_directional_gain;
        /// @brief 覆盖本帧区域降雨，空范围清除此视图的区域。未提供时维持准备值。
        /// @note 数据借用到 record 返回。
        std::optional<std::span<const MapRegionalRainVolume>> map_regional_rain;
        /// @brief 材质预览的时间轴采样，单位秒。
        double material_time_seconds = 0;
        /// @brief 场景特效播放秒数，独立于天气覆盖和表面材质的历史连续性判断。
        double effect_time_seconds = 0;
        /// @brief 独立特效的重播代次、停止根发射的时间和单独显示的根组件。时间单位为秒。
        std::uint64_t effect_generation = 0;
        std::optional<double> effect_stop_seconds;
        std::optional<std::uint32_t> effect_component;
        /// @brief 地图放置门槛与发射器质量独立，缺省均取最高档。
        std::uint32_t effect_detail = 3, effect_quality = 3;
        /// @brief 控制动态特效参与当前视图，不修改天气或表面响应。
        bool map_effects = true;
        /// @brief 骨骼原始零基索引。即使关闭整架显示也可单独定位。
        std::optional<std::uint32_t> selected_bone;
        /// @brief 普通可见骨骼的不透明度，范围 [0, 1]。
        float bone_opacity = .2F;
        /// @brief 隐藏表面，仅绘制参考姿态的物理几何。
        bool collision_only = false;
        /// @brief 连续显示的帧号和相机分组。离散捕获未提供时不借用上一帧姿态。
        struct Continuity {
            std::uint32_t frame;
            int camera;
        };
        std::optional<Continuity> continuity;
    };
    /**
     * @brief 渲染网格引用的缓冲区键、放置绑定及顶点 / 索引数量。
     */
    struct RenderMesh {
        std::string vertices, indices, instances;
        InstanceBinding placement;
        std::uint64_t vertex_count = 0, index_count = 0;
        std::optional<std::uint32_t> visibility_bone;
    };
    /**
     * @brief 多视图共享的不可变几何来源与放置拓扑。
     * @note BufferSource 保留原始通道并提供有界分块上传读取，不为上传重新展开完整顶点存储。
     */
    struct RenderScene {
        std::vector<PassResource> resources;
        std::vector<RenderMesh> meshes;
        /// @brief 与 ScenePose::joints 相同的刚体调色板 ABI；参考姿态为单位矩阵 / 单位旋转。
        std::vector<Matrix> reference_joints;
        SkeletonDisplay skeleton;
        Matrix display_model = identity_matrix;
    };
    /**
     * @brief 视图相关的 pass 排序条目，包含中心点、几何和实例索引。
     */
    struct ViewSortEntry {
        std::uint32_t pass;
        Point3 center;
        std::uint32_t geometry, instance;
    };
    /**
     * @brief 建立一个独立渲染视图所需的 pass、范围及资源键计划。
     */
    /** @brief 需要随目标视图帧更新的网格 uniform 与经核验的地图材质路径。 */
    struct SceneDrawBinding {
        std::string uniform;
        std::uint32_t mesh_index = 0;
        bool projected_weather = false;
        /// @brief 该绘制引用的视图光照记录，零保持实例自身的选择。
        std::uint32_t illumination_sample = 0;
    };
    /** @brief 管线只借用本次录制的帧参数和已选帧槽，不拥有命令、提交或同步对象。 */
    class FrameUpdate {
    public:
        virtual ~FrameUpdate() = default;
        /// @brief 在本帧主视图及额外投影视图可见范围确定后、录制前检查约束可见绘制的管线要求。
        virtual bool validate_visibility(const DrawVisibility &, diagnostics::Failure &) const {
            return true;
        }
        /// @brief write 成功后借用本帧额外视图的显示空间裁剪矩阵，顺序与绘制的 projection_index 一致。
        virtual std::span<const Matrix> projection_clips() const {
            return {};
        }
        /// @brief 按最终可见性及姿态写入当前槽，reset 表示旧的累计内容不再兼容。
        virtual bool write(PassRenderer &,
            SceneFrame &,
            const FrameSnapshot &,
            const VisibilityView &,
            std::span<const MeshViewState>,
            std::span<const Matrix>,
            std::uint32_t display_flags,
            bool &reset,
            diagnostics::Failure &) = 0;
    };

    struct RenderViewPlan {
        PassPlan passes;
        DenoiseOptions denoise;
        std::string denoise_buffer;
        std::uint32_t path_batch_samples = 0;
        SceneFrame frame;
        VkExtent2D extent{};
        Technique technique = Technique::forward;
        std::string output, frame_uniform, joints_buffer, skeleton_joints_buffer, skeleton_bones_buffer;
        /// @brief 存在附加帧 pass 时供它判断本帧有无动画姿态。
        std::string skin_frame_control;
        /// @brief 有值时每次录制同步当前帧到独立四采样相机 UBO，路径主帧仍为单采样。
        std::string camera_composition_frame_uniform;
        std::vector<SceneDrawBinding> draw_uniforms;
        std::vector<std::vector<ViewSortEntry>> sort_ranges;
        /// @brief 单帧前向 Lit 捕获的冻结视锥。提供时只为该视锥可能执行的 pass 分配资源。
        std::optional<VisibilityView> fixed_visibility;
        /// @brief 即使固定视锥裁剪了使用方，逐帧写入仍需要的资源。
        std::vector<std::string> frame_inputs;
    };
    /**
     * @brief 一个视图及其提交所有者持有的可变执行状态。
     * @note 每个 frame slot 仅在实际提交 fence 退休后复用；不能跨文档共享 descriptor 或图像状态。
     */
    struct RenderView {
        SceneFrame frame;
        VkExtent2D extent{};
        Technique technique = Technique::forward;
        bool ready = false;
        std::string output, frame_uniform, joints_buffer, skeleton_joints_buffer, skeleton_bones_buffer;
        std::string skin_frame_control;
        /// @brief 有值时每次录制同步当前帧到独立四采样相机 UBO，路径主帧仍为单采样。
        std::string camera_composition_frame_uniform;
        std::vector<SceneDrawBinding> draw_uniforms;
        std::vector<std::vector<ViewSortEntry>> sort_ranges;
        std::vector<std::unique_ptr<PassRenderer>> frame_executions;
        /// @brief 各帧槽按 draw_uniforms 顺序保存已写入的高亮值，空值表示尚未成功同步。
        std::vector<std::vector<std::optional<bool>>> draw_highlights;
        std::vector<std::uint32_t> order;
        std::vector<std::uint64_t> recorded_frames;
        std::vector<std::uint32_t> recorded_samples;
        std::uint32_t path_batch_samples = 0;
        SceneFrame camera_composition_frame;
        std::vector<VkCommandBuffer> recorded_commands;
        VisibilityCache visibility, ray_visibility;
        std::vector<MeshViewState> pose_states;
        std::uint64_t sorted_visibility_revision = 0;
        std::optional<VisibilityView> fixed_visibility;
        const DrawVisibility *visible = nullptr;
    };
    /**
     * @brief 持有共享场景及独立视图，组织资源准备、原生命令录制和显式捕获。
     */
    class Renderer final : public std::enable_shared_from_this<Renderer> {
    public:
        /** @brief 一次场景 / 视图候选的完整准备配置；previous 与 shared_scene 分别用于视图替换和只读场景复用。 */
        struct OpenRequest {
            std::shared_ptr<vulkan::Context> context;
            std::shared_ptr<const RenderScene> scene;
            RenderViewPlan plan;
            std::uint32_t frame_slots = 1;
            std::shared_ptr<StagingBudget> staging;
            std::shared_ptr<const Renderer> previous, shared_scene;
        };
        /**
         * @brief shader、资源和 pass 准备耗时，单位毫秒。
         */
        struct PreparationStatistics {
            double shaders_ms = 0, resources_ms = 0, passes_ms = 0;
        };
        static bool open(OpenRequest,
            jobs::Executor &,
            std::shared_ptr<Renderer> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {});
        bool ready() const {
            return view.ready;
        }
        /// @brief 最近一次已录制的原生前向视图所选择的探针行数。
        Technique technique() const {
            return view.technique;
        }
        std::uint32_t path_samples() const;
        std::uint32_t frame_slots() const {
            return static_cast<std::uint32_t>(view.frame_executions.size());
        }
        UploadStatistics upload_statistics() const {
            return view.frame_executions.front()->upload_statistics();
        }
        PreparationStatistics preparation_statistics() const {
            return statistics;
        }
        void cancel_upload_preparation() {
            view.frame_executions.front()->cancel_upload_preparation();
        }
        /** @brief 录制当前 slot 的上传；recording_budget 仅限制提交线程 CPU 录制时间。 */
        bool record_uploads(VkCommandBuffer,
            std::uint32_t slot,
            diagnostics::Failure &operation_failure,
            std::chrono::nanoseconds recording_budget = std::chrono::milliseconds(1));
        /** @brief 提交所有者确认指定 slot 的真实 fence 后退休 build 并发布分配；省略 slot 要求全部 slot 已退休。 */
        void publish_shared_resources(std::uint32_t retired_slot = UINT32_MAX) {
            if (retired_slot != UINT32_MAX) {
                view.frame_executions.at(retired_slot)->publish_shared_resources();
                return;
            }
            for (const auto &execution : view.frame_executions) {
                execution->publish_shared_resources();
            }
        }
        bool wait_upload_preparation(diagnostics::Failure &operation_failure);
        bool fits(VkExtent2D, std::uint32_t frame_slots) const;
        /**
         * @brief 借用指定 slot 的输出图像；调用方须保持 Renderer 及该 slot 的资源寿命。
         */
        bool output(
            std::uint32_t slot, const vulkan::Image *&operation_output, diagnostics::Failure &operation_failure) const;
        /**
         * @brief 显式请求 GPU 输出读回；max_bytes 限制读回字节预算，不作为每帧桌面图像集成。
         */
        bool begin_output_capture(std::uint32_t,
            std::span<const OutputResource>,
            std::uint64_t max_bytes,
            std::unique_ptr<OutputReadback> &operation_output,
            diagnostics::Failure &operation_failure);
        /**
         * @brief 在渲染拥有线程录制当前视图；启用 GPU 降噪时同时提交本实例自有的采样 / 外部同步批次。
         * @param[in] commands 调用者拥有的显示命令缓冲，须在返回后按原入口提交。
         * @param[in] slot 已退休前次使用的帧槽；输入及执行实例须保留至实际 GPU fence 退休。
         * @param[in] snapshot 本次来源对应的完整视图、姿态和偏好快照。
         * @param[out] operation_output 成功时有效的录制计数及降噪状态；不是窗口呈现回执。
         * @note 已提交的采样不能因迟到取消撤销；正常显示不逐帧读回，实际失败边界可能等待外部工作收尾。
         * @return 全部当前命令录制成功；不表示 GPU 已完成或画面已发布。
         */
        bool record(VkCommandBuffer commands,
            std::uint32_t slot,
            const FrameSnapshot &snapshot,
            FrameUpdate &update,
            PassStatistics &operation_output,
            diagnostics::Failure &operation_failure);
        /// @brief 仅在队列接受本次命令后推进采样。未提交的执行器不得再次借出。
        void submitted(std::uint32_t slot);
        /** @brief 在实际帧 fence 已退休后结清该输入代次的降噪状态；失败时保留原始采样。 */
        bool finish_denoising(std::uint32_t slot, DenoiseReport &, diagnostics::Failure &);
        DenoiseReport denoise_report(std::uint32_t slot) const;
        bool begin_frame_capture(std::uint32_t slot,
            std::int64_t frame_number,
            double time_seconds,
            std::uint64_t maximum_bytes,
            std::unique_ptr<FrameReadback> &operation_output,
            diagnostics::Failure &operation_failure);
        const SceneFrame &recorded_frame() const {
            return view.frame;
        }
        /** @brief 最近成功录制实际写入的相机合成帧；无该执行切口时为空，不是 GPU 读回。 */
        const SceneFrame *recorded_camera_composition_frame() const {
            return view.camera_composition_frame_uniform.empty() ? nullptr : &view.camera_composition_frame;
        }
        const DrawVisibility *recorded_visibility() const {
            return view.visible;
        }

    private:
        friend class FrameReadback;
        std::shared_ptr<vulkan::Context> context;
        std::shared_ptr<const RenderScene> scene;
        RenderView view;
        // 一个视图的下一次录制必须在前一次已提交后开始；不要求等待所有帧槽退休。
        std::optional<std::uint32_t> pending_slot;
        std::uint32_t pending_samples = 0;
        PreparationStatistics statistics;
        std::vector<InstanceBinding> placements;
        struct DenoiseExecution;
        std::shared_ptr<DenoiseExecution> denoise_execution;
    };
} // namespace qcodex::render
