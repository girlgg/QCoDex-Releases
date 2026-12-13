#include "gpu_capture.hpp"

namespace qcodex::desktop {
    GpuCapture::GpuCapture(renderdoc::Capture &service, std::uint64_t token) : service(service), token(token) {}

    GpuCapture::~GpuCapture() {
        if (token) {
            diagnostics::Failure ignored;
            service.cancel(token, ignored);
        }
    }

    void GpuCapture::begin(VkInstance instance, void *window) {
        if (token && !started) {
            started = service.begin(token, instance, window, failure);
        }
    }

    void GpuCapture::finish(bool completed, diagnostics::Failure error) {
        if (!started) {
            return;
        }
        if (completed) {
            renderdoc::CaptureResult saved;
            if (service.end(token, saved, failure)) {
                result = std::move(saved);
            }
        } else {
            diagnostics::Failure ignored;
            service.cancel(token, ignored);
            failure = std::move(error);
        }
        token = 0;
        started = false;
    }
}
