#pragma once
#include <qcodex/measurement/measurement.hpp>
#include <qcodex/renderdoc/capture.hpp>
#include <filesystem>
namespace qcodex::application {
    /**
     * @brief 借用测量会话与可选 RenderDoc 捕获能力的应用操作依赖。
     */
    struct DiagnosticServices {
        measurement::Session &measurement;
        renderdoc::Capture *capture;
        std::string version;
    };
    /**
     * @brief 启动测量时的标签、新输出目录、工具目录与附加元数据。
     */
    struct MeasurementRequest {
        std::string label;
        std::filesystem::path directory, tools;
        measurement::Metadata metadata;
    };
    /// @brief 应用捕获关联；完整来源/视图快照由桌面准备并在发布前复核。
    struct CaptureCorrelation {
        std::string request_id, task_id, target, expected_frame_json = "null";
        bool offscreen = false;
    };
    /// @brief 编码不透明 SDK 标题及前端报告，原始帧 JSON 必须完整有效。
    bool capture_title(const CaptureCorrelation &, std::string &, diagnostics::Failure &);
    bool capture_report(const renderdoc::CaptureResult &,
        const CaptureCorrelation &,
        std::string_view frame_json,
        std::string &,
        diagnostics::Failure &);
    /// @brief 校验待安装的 FastFile 布局包并返回发布用摘要。
    bool check_fastfile_layout_package(const std::filesystem::path &, std::string &, diagnostics::Failure &);
    bool capture_status(const DiagnosticServices &, std::string &, diagnostics::Failure &);
    bool start_measurement(
        const DiagnosticServices &, const MeasurementRequest &, std::string &, diagnostics::Failure &);
    bool stop_measurement(measurement::Session &, std::string &, diagnostics::Failure &);
    bool write_measurement(const measurement::Session &, std::string &, diagnostics::Failure &);
}
