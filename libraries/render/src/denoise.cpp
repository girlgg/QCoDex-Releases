#include "denoiser.hpp"
#include "denoise_cuda.hpp"
#include <OpenImageDenoise/oidn.h>
#include <Windows.h>
#include <cstring>
#include <mutex>

namespace qcodex::render {
    std::string_view denoiser_name(DenoiserKind value) {
        return value == DenoiserKind::optix ? "optix" : "oidn";
    }
    std::string_view denoise_state_name(DenoiseState value) {
        switch (value) {
        case DenoiseState::disabled:
            return "disabled";
        case DenoiseState::unavailable:
            return "unavailable";
        case DenoiseState::ready:
            return "ready";
        case DenoiseState::queued:
            return "queued";
        case DenoiseState::complete:
            return "complete";
        case DenoiseState::failed:
            return "failed";
        }
        return "unknown";
    }
    std::array<DenoiserCapability, 2> denoiser_capabilities(const vulkan::Context &context) {
        std::array<DenoiserCapability, 2> result{{{DenoiserKind::oidn}, {DenoiserKind::optix}}};
        if (!context.info().external_interop) {
            result[0].reason = "The active Vulkan device cannot export device memory and semaphores";
        } else {
            for (int index = 0; index < oidnGetNumPhysicalDevices(); ++index) {
                if (!oidnGetPhysicalDeviceBool(index, "uuidSupported")) {
                    continue;
                }
                std::size_t size = 0;
                const auto uuid = oidnGetPhysicalDeviceData(index, "uuid", &size);
                if (uuid && size == context.info().uuid.size() &&
                    std::memcmp(uuid, context.info().uuid.data(), size) == 0) {
                    result[0].available = true;
                    break;
                }
            }
            if (!result[0].available) {
                result[0].reason = "OIDN has no supported GPU matching the active Vulkan UUID";
            }
        }
        diagnostics::Failure failure;
        result[1].available = optix_available(context, failure);
        if (!result[1].available) {
            result[1].reason = localization::render(failure.message);
        }
        return result;
    }
    struct Denoiser::Impl {
        std::shared_ptr<vulkan::Context> context;
        std::unique_ptr<vulkan::ExternalSemaphore> ready, done;
        std::unique_ptr<CudaDenoiser> cuda;
        OIDNDevice device = nullptr;
        OIDNBuffer buffer = nullptr;
        OIDNFilter filter = nullptr;
        OIDNSemaphore input = nullptr, output = nullptr;
        std::mutex error_mutex;
        std::string asynchronous_error;
        bool queued = false;
        static void error_callback(void *user, OIDNError, const char *message) {
            auto &self = *static_cast<Impl *>(user);
            const std::lock_guard lock(self.error_mutex);
            self.asynchronous_error = message ? message : "Unknown OIDN error";
        }
        bool check(diagnostics::Failure &failure) {
            const char *message = nullptr;
            const auto error = oidnGetDeviceError(device, &message);
            const std::lock_guard lock(error_mutex);
            if (error != OIDN_ERROR_NONE || !asynchronous_error.empty()) {
                failure = {"oidn_failed",
                    asynchronous_error.empty() ? (message ? message : "Unknown OIDN error") : asynchronous_error};
                return false;
            }
            return true;
        }
        ~Impl() {
            if (device && queued) {
                oidnSyncDevice(device);
            }
            if (filter) {
                oidnReleaseFilter(filter);
            }
            if (buffer) {
                oidnReleaseBuffer(buffer);
            }
            if (input) {
                oidnReleaseSemaphore(input);
            }
            if (output) {
                oidnReleaseSemaphore(output);
            }
            if (device) {
                oidnReleaseDevice(device);
            }
        }
    };
    Denoiser::Denoiser() : impl(std::make_unique<Impl>()) {}
    Denoiser::~Denoiser() = default;
    bool Denoiser::open(std::shared_ptr<vulkan::Context> context,
        DenoiserKind kind,
        const vulkan::Buffer &buffer,
        VkExtent2D extent,
        std::unique_ptr<Denoiser> &output,
        diagnostics::Failure &failure) {
        if (!context || !context->info().external_interop || !extent.width || !extent.height ||
            buffer.size() < std::uint64_t(extent.width) * extent.height * 64) {
            failure = {"denoise_interop_unavailable",
                "GPU denoising requires exportable Vulkan memory/semaphores and four complete float4 image planes"};
            return false;
        }
        auto candidate = std::unique_ptr<Denoiser>(new Denoiser);
        auto &self = *candidate->impl;
        self.context = std::move(context);
        self.ready = std::make_unique<vulkan::ExternalSemaphore>(self.context);
        self.done = std::make_unique<vulkan::ExternalSemaphore>(self.context);
        if (self.context->info().vendor == 0x10de) {
            if (!CudaDenoiser::open(self.context, kind, buffer, extent, *self.ready, *self.done, self.cuda, failure)) {
                return false;
            }
            output = std::move(candidate);
            return true;
        }
        int physical = -1;
        for (int index = 0; index < oidnGetNumPhysicalDevices(); ++index) {
            if (!oidnGetPhysicalDeviceBool(index, "uuidSupported")) {
                continue;
            }
            std::size_t size = 0;
            const auto uuid = oidnGetPhysicalDeviceData(index, "uuid", &size);
            if (uuid && size == self.context->info().uuid.size() &&
                std::memcmp(uuid, self.context->info().uuid.data(), size) == 0) {
                physical = index;
                break;
            }
        }
        if (physical < 0) {
            failure = {"oidn_gpu_unavailable",
                "OIDN has no supported GPU matching the active Vulkan device UUID; interactive CPU readback is disabled"};
            return false;
        }
        self.device = oidnNewDeviceByID(physical);
        if (!self.device || !self.check(failure)) {
            return false;
        }
        oidnSetDeviceErrorFunction(self.device, &Impl::error_callback, &self);
        oidnCommitDevice(self.device);
        if (!self.check(failure)) {
            return false;
        }
        const auto memory = buffer.export_memory_handle();
        self.buffer = oidnNewSharedBufferFromWin32Handle(self.device,
            OIDN_EXTERNAL_MEMORY_TYPE_FLAG_OPAQUE_WIN32 | OIDN_EXTERNAL_MEMORY_TYPE_FLAG_DEDICATED,
            memory,
            nullptr,
            static_cast<std::size_t>(buffer.allocation_size()));
        CloseHandle(memory);
        if (!self.buffer || !self.check(failure)) {
            return false;
        }
        const auto ready = self.ready->export_handle();
        self.input = oidnNewSharedSemaphoreFromWin32Handle(
            self.device, OIDN_EXTERNAL_SEMAPHORE_TYPE_FLAG_OPAQUE_WIN32, ready, nullptr);
        CloseHandle(ready);
        const auto done = self.done->export_handle();
        self.output = oidnNewSharedSemaphoreFromWin32Handle(
            self.device, OIDN_EXTERNAL_SEMAPHORE_TYPE_FLAG_OPAQUE_WIN32, done, nullptr);
        CloseHandle(done);
        if (!self.input || !self.output || !self.check(failure)) {
            return false;
        }
        self.filter = oidnNewFilter(self.device, "RT");
        const std::size_t plane = std::size_t(extent.width) * extent.height * 16;
        constexpr const char *names[]{"color", "albedo", "normal", "output"};
        for (std::size_t index = 0; index < 4; ++index) {
            oidnSetFilterImage(self.filter,
                names[index],
                self.buffer,
                OIDN_FORMAT_FLOAT3,
                extent.width,
                extent.height,
                plane * index,
                16,
                std::size_t(extent.width) * 16);
        }
        oidnSetFilterBool(self.filter, "hdr", true);
        // 引导图与相机抖动共同累积，不能将有噪声的辅助输入声明为 cleanAux。
        oidnSetFilterBool(self.filter, "cleanAux", false);
        oidnCommitFilter(self.filter);
        if (!self.check(failure)) {
            return false;
        }
        output = std::move(candidate);
        return true;
    }
    VkSemaphore Denoiser::input_ready() const {
        return impl->ready->handle();
    }
    VkSemaphore Denoiser::output_ready() const {
        return impl->done->handle();
    }
    bool Denoiser::select(DenoiserKind kind, diagnostics::Failure &failure) {
        if (impl->cuda) {
            return impl->cuda->select(kind, failure);
        }
        if (kind == DenoiserKind::oidn) {
            return true;
        }
        failure = {
            "optix_device_unavailable", "OptiX requires a compatible NVIDIA GPU matching the active Vulkan device"};
        return false;
    }
    bool Denoiser::enqueue(diagnostics::Failure &failure) {
        auto &self = *impl;
        if (self.cuda) {
            return self.cuda->enqueue(failure);
        }
        oidnWaitSemaphoresAsync(self.device, &self.input, nullptr, nullptr, 1);
        oidnExecuteFilterAsync(self.filter);
        oidnSignalSemaphoresAsync(self.device, &self.output, nullptr, 1);
        self.queued = true;
        return self.check(failure);
    }
    bool Denoiser::complete(std::optional<std::uint64_t> &filter_ns, diagnostics::Failure &failure) {
        if (impl->cuda) {
            return impl->cuda->complete(filter_ns, failure);
        }
        filter_ns.reset();
        return impl->check(failure);
    }
}
