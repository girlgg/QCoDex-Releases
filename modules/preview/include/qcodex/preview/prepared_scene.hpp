#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/pipeline/scene_plan.hpp>

namespace qcodex::preview {
    /**
     * @brief 持有已准备渲染场景与独立执行资源的所有者，发布权限仍由提交端核验。
     * @note 在 backend 通道准备；提交和 fence 退休后复用归视口节点，输出保留在 Qt / 原生共享的实际 Vulkan 设备。
     */
    class PreparedScene final {
    public:
        /** @brief CPU 规划、共享编译等待及 GPU 准备的分段墙钟；不表示 CPU 使用量。 */
        struct PreparationStatistics {
            /// @brief 分阶段墙钟毫秒；shader_wait_ms 含共享编译等待，shaders_ms 为后续入口确认 / 重建入口准备。
            double plan_ms = 0, shader_wait_ms = 0, shaders_ms = 0, resources_ms = 0, passes_ms = 0;
        };
        /** @brief 一次预览准备的完整所有权输入；previous 仅用于实际可共享的不可变资源。 */
        struct OpenRequest {
            std::shared_ptr<vulkan::Context> context;
            std::shared_ptr<const pipeline::SceneGeometry> geometry;
            std::shared_ptr<const materials::PreparedImageUploads> images;
            pipeline::SceneView frame;
            std::uint32_t frame_slots = 1;
            std::shared_ptr<render::StagingBudget> staging;
            std::shared_ptr<const PreparedScene> previous;
            /// @brief 可选的本次视图创建进度，不与前一请求复用。
            std::shared_ptr<render::PassPlan::Progress> progress;
        };
        /** @brief 同步准备同一核心场景；成功后输出完整所有者，来源及发布代次仍由调用端核验。 */
        static bool open(
            OpenRequest, jobs::Executor &, std::shared_ptr<PreparedScene> &, diagnostics::Failure &, std::stop_token);
        ~PreparedScene();
        /** @brief 异步 CPU 规划和共享 shader 编译完成后创建本请求独立的 GPU 资源。 */
        static jobs::Work<std::shared_ptr<PreparedScene>> prepare_async(OpenRequest, jobs::Executor &, std::stop_token);
        static std::uint64_t live_instances();
        /** @brief 借用本预览所有者持有的 GPU 执行器；帧槽和 fence 约定由 Render 管理。 */
        render::Renderer &execution() const {
            return *renderer;
        }
        /// @brief 确认显示批次已提交，不替代设备 fence 退休。
        void submitted(std::uint32_t slot) {
            renderer->submitted(slot);
            updates->submitted();
        }
        /// @brief 序列切帧重置本视图的历史身份。
        void reset_history(std::uint32_t seed) {
            updates->reset_history(seed);
        }
        /// @brief 最近一次录制得到的场景观测。
        const auto &observations() const {
            return updates->observations;
        }
        /// @brief 当前已准备的实际渲染器，区别于视口正在等待的请求。
        std::string_view renderer_id() const {
            return selected_renderer;
        }
        const auto &geometry() const {
            return scene_geometry;
        }
        /** @brief 当前计划的静态天气资源是否适用于指定行。
         * @note 切换前向视口天气行后，在新资源发布前保留旧计划的帧值。
         */
        [[nodiscard]] bool matches_weather_resources(std::optional<std::uint32_t> row) const;
        /** @brief 本次技术的实际诊断占位槽；不替代原生材质支持报告。 */
        const auto &material_execution_issues() const {
            return material_issues;
        }
        /** @brief 当前执行计划实际选择了显式几何检查材质。 */
        pipeline::MaterialDisplay material_display() const {
            return display;
        }
        PreparationStatistics preparation_statistics() const {
            return preparation_stats;
        }
        const auto &output_capture_plan() const {
            return raw_outputs;
        }
        /** @brief 借用实际准备图的 mesh buffer 上传字节和绑定观察，不推定本帧可见或执行成功。 */
        const auto &source_buffer_observations() const {
            return source_buffers;
        }
        bool begin_output_capture(std::uint32_t slot,
            std::unique_ptr<render::OutputReadback> &operation_output,
            diagnostics::Failure &operation_failure);
        /** @brief 同步录制快照并保存真实可见捕获元数据；输入借用至返回，GPU 完成由提交端 fence 确认。 */
        bool record(VkCommandBuffer,
            std::uint32_t slot,
            const render::FrameSnapshot &,
            render::PassStatistics &,
            diagnostics::Failure &);

    private:
        PreparedScene();
        bool initialize(OpenRequest,
            jobs::Executor &,
            diagnostics::Failure &,
            std::stop_token,
            std::optional<pipeline::ScenePlan> prepared = {});
        PreparationStatistics preparation_stats;
        std::vector<pipeline::MaterialExecutionIssue> material_issues;
        pipeline::MaterialDisplay display = pipeline::MaterialDisplay::native;
        std::string selected_renderer;
        std::shared_ptr<const pipeline::SceneGeometry> scene_geometry;
        std::optional<std::uint32_t> prepared_weather_row;
        std::shared_ptr<const pipeline::SceneGeometryRecipe> recipe;
        std::optional<pipeline::SceneOutputPlan> raw_outputs;
        std::vector<pipeline::MeshSourceBufferObservation> source_buffers;
        std::unique_ptr<pipeline::PreparedView> updates;
        std::shared_ptr<render::Renderer> renderer;
    };
} // namespace qcodex::preview
