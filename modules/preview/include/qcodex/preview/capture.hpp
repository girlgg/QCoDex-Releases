#pragma once
#include <memory>
#include <functional>
#include <qcodex/render/rendered_frame.hpp>
#include <qcodex/render/denoise.hpp>
#include <qcodex/material/instance.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <filesystem>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
namespace qcodex::catalog {
    class Service;
}
namespace qcodex::preview {
    struct Snapshot;
}
namespace qcodex::materials {
    class Compiler;
}
namespace qcodex::shader {
    class CompilerCache;
}
namespace qcodex::jobs {
    class Executor;
}
namespace qcodex::vulkan {
    class Context;
}
namespace qcodex::render {
    class DeviceCache;
}
namespace qcodex::asset {
    struct SourceAnimation;
}
namespace qcodex::preview {
    bool validate_capture_settings(std::string_view, diagnostics::Failure &operation_failure);
    /**
     * @brief 本次性能采样显式指定的 CPU / backend 工作线程限制。
     */
    struct CompilationOptions {
        std::optional<std::uint32_t> cpu_workers, backend_workers;
    };
    bool performance_compilation_settings(std::string_view, CompilationOptions &, diagnostics::Failure &);
    bool inspect_preview(const preview::Snapshot &,
        const materials::Compiler &,
        std::string &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {});
    /**
     * @brief 实际捕获成功标记及完整序列化诊断。
     */
    struct CaptureResult {
        bool success = false;
        std::string json;
    };
    /**
     * @brief 已发布捕获帧的字节数与编码 / 发布纳秒耗时。
     */
    struct FramePublication {
        std::uint64_t bytes = 0, encode_ns = 0, publish_ns = 0;
    };
    using FramePublisher = std::function<bool(render::RenderedFrame,
        const std::function<bool(diagnostics::Failure &)> &,
        FramePublication &,
        diagnostics::Failure &,
        std::stop_token)>;
    /// @note 显式单文档捕获复用桌面来源转换与原生材质场景，不创建 Quick 窗口或宣称桌面呈现已验收。
    bool capture_material(const material::InstanceDesc &,
        int shape,
        const std::filesystem::path &output,
        FramePublisher,
        std::string_view settings,
        const materials::Compiler &,
        std::shared_ptr<shader::CompilerCache>,
        jobs::Executor &,
        bool validation,
        CaptureResult &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {},
        const render::DenoiseOptions &defaults = {});
    bool capture_preview(const preview::Snapshot &,
        const std::filesystem::path &output,
        FramePublisher,
        std::string_view settings,
        const catalog::Service &,
        const materials::Compiler &,
        std::shared_ptr<shader::CompilerCache>,
        jobs::Executor &,
        bool validation,
        CaptureResult &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token = {},
        std::shared_ptr<vulkan::Context> context = {},
        std::string_view performance = {},
        std::shared_ptr<const asset::SourceAnimation> animation = {},
        std::shared_ptr<render::DeviceCache> device_programs = {},
        const render::DenoiseOptions &defaults = {});
} // namespace qcodex::preview
