#pragma once
#include <qcodex/renderdoc/capture.hpp>

namespace qcodex::desktop {
    /** @brief 捕获一个实际窗口提交；预留到结清均由原生桌面线程持有。 */
    class GpuCapture final {
    public:
        GpuCapture(renderdoc::Capture &, std::uint64_t token);
        ~GpuCapture();
        void begin(VkInstance, void *window);
        void finish(bool completed, diagnostics::Failure completion_failure);
        bool finished() const {
            return result.has_value() || !failure.code.empty();
        }
        bool active() const {
            return started;
        }
        std::optional<renderdoc::CaptureResult> result;
        diagnostics::Failure failure;
        std::uint32_t viewport = 0;
        bool presented = false;

    private:
        renderdoc::Capture &service;
        std::uint64_t token;
        bool started = false;
    };
}
