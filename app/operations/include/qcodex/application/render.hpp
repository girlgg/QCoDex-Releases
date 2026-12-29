#pragma once
#include <qcodex/pipeline/pipeline.hpp>
#include <qcodex/preview/offline_render.hpp>
#include <qcodex/export/service.hpp>
#include <qcodex/export/results.hpp>
#include <variant>
#include <qcodex/application/notification.hpp>
namespace qcodex::application {
    /**
     * @brief 用户编写材质及显式基本体形状的离线渲染来源。
     */
    struct AuthoredRenderSource {
        material::InstanceDesc material;
        int shape = 1;
    };
    using RenderSource =
        std::variant<preview::RenderInput, std::shared_ptr<const preview::Snapshot>, AuthoredRenderSource>;
    /**
     * @brief 离线渲染的完整来源、播放数据和捕获参数快照。
     */
    struct RenderRequest {
        /// @brief 每次提交冻结所选实现，覆盖异步作业寿命。
        std::shared_ptr<const pipeline::Pipeline> backend;
        RenderSource source;
        std::shared_ptr<const sequence::Playback> playback;
        std::shared_ptr<const asset::SourceAnimation> animation;
        asset::AnimPlaybackMode animation_mode = asset::AnimPlaybackMode::lerp_to_target;
        preview::CaptureSettings settings;
        std::string exporter = "builtin.rendered.png", filename = "frame_{frame}";
        exporting::SettingsValue format_options = exporting::SettingsValue::object_t{};
        std::filesystem::path output;
        exporting::TaskSettings files;
        std::int64_t first_frame = 0, last_frame = 0;
        double time_seconds = 0, frames_per_second = 30;
        std::uint64_t maximum_inflight_bytes = 256ull * 1024 * 1024;
        bool validation = false;
    };
    /**
     * @brief 单帧的秒坐标、实际输出路径、跳过原因相关状态及采样数。
     */
    struct RenderFrameResult {
        std::int64_t frame = 0;
        double time_seconds = 0;
        std::filesystem::path output;
        bool skipped = false;
        std::uint32_t samples = 0;
        render::FrameMeasurements measurements;
        exporting::RenderedImageDetails publication;
        render::DenoiseReport denoising;
    };
    /**
     * @brief 离线渲染的实际已发布 / 跳过帧和最终失败；preparation_ns 为纳秒。
     */
    struct RenderReport {
        std::uint64_t total = 0, published = 0, skipped = 0, preparation_ns = 0;
        bool cancelled = false;
        std::optional<diagnostics::Failure> failure;
        std::vector<RenderFrameResult> frames;
        /// @brief 来源描述和捕获配置的完整 JSON；只在结果呈现时嵌入，不重新解释来源。
        std::string actual_pipeline, actual_renderer, lighting_source, recorded_display, model_format, installation_candidate;
        std::optional<std::uint32_t> effective_changelist;
        std::string scene_json = "null", settings_json = "null";
        std::string exporter;
    };
    bool publish_capture_frame(const exporting::Service &,
        const std::filesystem::path &,
        render::RenderedFrame,
        const std::function<bool(diagnostics::Failure &)> &,
        preview::FramePublication &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    /// @brief 按实际帧号展开渲染文件名中的全部 {frame}，返回不含扩展名的名称。
    std::string render_frame_stem(std::string pattern, std::int64_t frame);
    bool validate_render_request(const RenderRequest &, diagnostics::Failure &);
    /**
     * @brief 拥有实际后台离线渲染工作范围的应用协调器，借用依赖须覆盖工作结清。
     */
    class OfflineRendering final {
    public:
        OfflineRendering(jobs::Executor &,
            const exporting::Service &,
            const catalog::Service &,
            std::shared_ptr<shader::CompilerCache>);
        /// @brief 启动离线渲染；progress 在工作线程直接报告真实阶段和计数，结算前报告最后事实。
        jobs::Task<RenderReport> start_async(
            RenderRequest, std::function<void(const NotificationProgress &)> progress = {});

    private:
        jobs::Executor &executor;
        const exporting::Service &exports;
        const catalog::Service &catalog;
        std::shared_ptr<shader::CompilerCache> compilation;
        vulkan::SubmissionObserver submissions;
        jobs::TaskScope tasks;
    };
    bool render_report_json(const RenderReport &, std::string &, diagnostics::Failure &);
} // namespace qcodex::application
