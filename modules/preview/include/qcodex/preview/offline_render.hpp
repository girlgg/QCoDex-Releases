#pragma once
#include <qcodex/pipeline/pipeline.hpp>
#include <qcodex/memory/budget.hpp>
#include <qcodex/preview/capture_settings.hpp>
#include <qcodex/preview/rendering.hpp>
#include <qcodex/preview/capture.hpp>
#include <qcodex/preview/session.hpp>
#include <qcodex/render/rendered_frame.hpp>
#include <qcodex/jobs/executor.hpp>
#include <qcodex/render/environment_input.hpp>
#include <qcodex/vulkan/command_batch.hpp>
#include <functional>
#include <map>
namespace qcodex::preview {
    /**
     * @brief 离线帧的投影及逆矩阵和观察点。
     */
    struct RenderCamera {
        render::Matrix view_projection, inverse;
        render::Point3 eye;
    };
    /**
     * @brief 离线渲染的明确视图、环境及几何 / 材质准备输入。
     */
    struct RenderInput {
        std::optional<RenderCamera> camera;
        std::optional<render::SceneLighting> lighting;
        render::EnvironmentInput environment;
        std::optional<std::uint32_t> manual_lod;
        render::SurfaceMode surface_mode = render::SurfaceMode::lit;
        PreparedGeometry geometry;
        std::shared_ptr<const Snapshot> snapshot;
        std::vector<render::MeshViewState> mesh_states;
        std::function<bool(double, std::shared_ptr<const render::ScenePose> &, diagnostics::Failure &)> evaluate;
        std::function<bool(diagnostics::Failure &)> verify;
        /// @brief 当前替换图像的来源租约，按原始图像槽替换，退回基础图时释放。
        std::map<std::uint32_t, std::shared_ptr<const asset::ISourceLease>> image_leases;
        /// @brief 桌面冻结时已选择的原环境状态。
        std::optional<std::uint32_t> map_environment_state;
        /// @brief 冻结离屏渲染时的原雾状态选择，0 使用地图默认设置。
        std::uint32_t map_atmospheric_fog_state = 0;
        bool verify_sources(diagnostics::Failure &operation_failure) const;
    };
    bool prepare_render_input(std::shared_ptr<const Snapshot>,
        const CaptureSettings &settings,
        const catalog::Service &,
        const pipeline::Pipeline &,
        RenderInput &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
    bool prepare_render_input(const material::InstanceDesc &,
        int shape,
        const CaptureSettings &settings,
        const pipeline::Pipeline &,
        RenderInput &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
    /**
     * @brief 显式离线帧渲染与捕获所有者，不代表桌面 present 验收。
     * @note 一个独立视图、一次带 fence 的 GPU 提交和有界读回；step() 返回待继续时仍保留在途提交所有权。
     */
    class OfflineRenderer final {
    public:
        static bool open(RenderInput,
            const CaptureSettings &settings,
            std::uint64_t maximum_bytes,
            std::shared_ptr<shader::CompilerCache>,
            jobs::Executor &,
            bool validation,
            std::unique_ptr<OfflineRenderer> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {});
        ~OfflineRenderer();
        /** @brief 冻结来源准备后等待并行 shader 依赖，再创建独立离线 GPU 场景。 */
        static jobs::Work<std::unique_ptr<OfflineRenderer>> prepare_async(RenderInput,
            CaptureSettings,
            std::uint64_t maximum_bytes,
            std::shared_ptr<shader::CompilerCache>,
            jobs::Executor &,
            bool validation,
            const catalog::Service &,
            std::stop_token);
        bool begin_frame(std::int64_t, double, diagnostics::Failure &operation_failure, std::stop_token = {});
        bool step(std::optional<render::RenderedFrame> &operation_output,
            diagnostics::Failure &operation_failure,
            std::stop_token = {});
        /// @brief 任务收尾显式保存可重建驱动缓存；失败只记录诊断，不改变已发布结果。
        void save_pipeline_cache() const;
        bool verify(diagnostics::Failure &operation_failure) const;
        /** @brief 在真实提交完成后恢复；取消只停止后续工作，不提前释放已提交资源。 */
        jobs::Task<void> await_submission(vulkan::SubmissionObserver &);
        /// @brief 当前帧实际录制的显示绘制，交付帧时读取。
        std::string_view recorded_display() const;
        std::uint32_t samples() const;
        std::uint32_t target_samples() const;

    private:
        OfflineRenderer();
        static bool prepare_input(RenderInput,
            std::shared_ptr<memory::Budget>,
            const CaptureSettings &,
            std::uint64_t,
            std::shared_ptr<shader::CompilerCache>,
            bool,
            std::unique_ptr<OfflineRenderer> &,
            diagnostics::Failure &,
            std::stop_token,
            const catalog::Service * = nullptr);
        struct Impl;
        std::shared_ptr<Impl> impl;
    };
} // namespace qcodex::preview
