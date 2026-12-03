#include "denoise_cuda.hpp"
#include <cuda.h>
#include <OpenImageDenoise/oidn.h>
#include <optix.h>
#include <optix_function_table_definition.h>
#include <optix_stubs.h>
#include <Windows.h>
#include <algorithm>
#include <cstring>
#include <format>

namespace qcodex::render {
    namespace {
        struct OptixLibrary {
            void *handle = nullptr;
            OptixResult status = optixInitWithHandle(&handle);
            ~OptixLibrary() {
                if (handle) {
                    optixUninitWithHandle(handle);
                }
            }
        };
        OptixLibrary &optix_library() {
            static OptixLibrary value;
            return value;
        }
        bool optix_check(OptixResult result, const char *operation, diagnostics::Failure &failure) {
            if (result == OPTIX_SUCCESS) {
                return true;
            }
            failure = {"optix_failed",
                std::format("{}: {} ({})", operation, optixGetErrorName(result), optixGetErrorString(result))};
            return false;
        }
        bool cuda_check(CUresult result, const char *operation, diagnostics::Failure &failure) {
            if (result == CUDA_SUCCESS) {
                return true;
            }
            failure = {"cuda_failed", std::format("{}: CUDA driver error {}", operation, static_cast<int>(result))};
            return false;
        }
        struct CudaApi {
            HMODULE library = nullptr;
            decltype(&cuInit) cuInit = nullptr;
            decltype(&cuDeviceGetCount) cuDeviceGetCount = nullptr;
            decltype(&cuDeviceGet) cuDeviceGet = nullptr;
            decltype(&cuDeviceGetUuid) cuDeviceGetUuid = nullptr;
            decltype(&cuDevicePrimaryCtxRetain) cuDevicePrimaryCtxRetain = nullptr;
            decltype(&cuDevicePrimaryCtxRelease) cuDevicePrimaryCtxRelease = nullptr;
            decltype(&cuCtxPushCurrent) cuCtxPushCurrent = nullptr;
            decltype(&cuCtxPopCurrent) cuCtxPopCurrent = nullptr;
            decltype(&cuStreamCreate) cuStreamCreate = nullptr;
            decltype(&cuStreamDestroy) cuStreamDestroy = nullptr;
            decltype(&cuStreamSynchronize) cuStreamSynchronize = nullptr;
            decltype(&cuMemAlloc) cuMemAlloc = nullptr;
            decltype(&cuMemFree) cuMemFree = nullptr;
            decltype(&cuImportExternalMemory) cuImportExternalMemory = nullptr;
            decltype(&cuExternalMemoryGetMappedBuffer) cuExternalMemoryGetMappedBuffer = nullptr;
            decltype(&cuDestroyExternalMemory) cuDestroyExternalMemory = nullptr;
            decltype(&cuImportExternalSemaphore) cuImportExternalSemaphore = nullptr;
            decltype(&cuSignalExternalSemaphoresAsync) cuSignalExternalSemaphoresAsync = nullptr;
            decltype(&cuWaitExternalSemaphoresAsync) cuWaitExternalSemaphoresAsync = nullptr;
            decltype(&cuDestroyExternalSemaphore) cuDestroyExternalSemaphore = nullptr;
            decltype(&cuEventCreate) cuEventCreate = nullptr;
            decltype(&cuEventRecord) cuEventRecord = nullptr;
            decltype(&cuEventElapsedTime) cuEventElapsedTime = nullptr;
            decltype(&cuEventDestroy) cuEventDestroy = nullptr;
            template<class Function> bool load(Function &function, const char *name, diagnostics::Failure &failure) {
                function = reinterpret_cast<Function>(GetProcAddress(library, name));
                if (!function) {
                    failure = {"cuda_driver_unavailable", std::string("CUDA driver does not export ") + name};
                    return false;
                }
                return true;
            }
            bool open(diagnostics::Failure &failure) {
                library = LoadLibraryExW(L"nvcuda.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
                if (!library) {
                    failure = {
                        "cuda_driver_unavailable", "The installed NVIDIA driver has no loadable CUDA driver API"};
                    return false;
                }
                if (!load(cuInit, "cuInit", failure)) {
                    return false;
                }
                if (!load(cuDeviceGetCount, "cuDeviceGetCount", failure)) {
                    return false;
                }
                if (!load(cuDeviceGet, "cuDeviceGet", failure)) {
                    return false;
                }
                if (!load(cuDeviceGetUuid, "cuDeviceGetUuid_v2", failure)) {
                    return false;
                }
                if (!load(cuDevicePrimaryCtxRetain, "cuDevicePrimaryCtxRetain", failure)) {
                    return false;
                }
                if (!load(cuDevicePrimaryCtxRelease, "cuDevicePrimaryCtxRelease_v2", failure)) {
                    return false;
                }
                if (!load(cuCtxPushCurrent, "cuCtxPushCurrent_v2", failure)) {
                    return false;
                }
                if (!load(cuCtxPopCurrent, "cuCtxPopCurrent_v2", failure)) {
                    return false;
                }
                if (!load(cuStreamCreate, "cuStreamCreate", failure)) {
                    return false;
                }
                if (!load(cuStreamDestroy, "cuStreamDestroy_v2", failure)) {
                    return false;
                }
                if (!load(cuStreamSynchronize, "cuStreamSynchronize", failure)) {
                    return false;
                }
                if (!load(cuMemAlloc, "cuMemAlloc_v2", failure)) {
                    return false;
                }
                if (!load(cuMemFree, "cuMemFree_v2", failure)) {
                    return false;
                }
                if (!load(cuImportExternalMemory, "cuImportExternalMemory", failure)) {
                    return false;
                }
                if (!load(cuExternalMemoryGetMappedBuffer, "cuExternalMemoryGetMappedBuffer", failure)) {
                    return false;
                }
                if (!load(cuDestroyExternalMemory, "cuDestroyExternalMemory", failure)) {
                    return false;
                }
                if (!load(cuImportExternalSemaphore, "cuImportExternalSemaphore", failure)) {
                    return false;
                }
                if (!load(cuSignalExternalSemaphoresAsync, "cuSignalExternalSemaphoresAsync", failure)) {
                    return false;
                }
                if (!load(cuWaitExternalSemaphoresAsync, "cuWaitExternalSemaphoresAsync", failure)) {
                    return false;
                }
                if (!load(cuDestroyExternalSemaphore, "cuDestroyExternalSemaphore", failure)) {
                    return false;
                }
                if (!load(cuEventCreate, "cuEventCreate", failure)) {
                    return false;
                }
                if (!load(cuEventRecord, "cuEventRecord", failure)) {
                    return false;
                }
                if (!load(cuEventElapsedTime, "cuEventElapsedTime", failure)) {
                    return false;
                }
                if (!load(cuEventDestroy, "cuEventDestroy_v2", failure)) {
                    return false;
                }
                return cuda_check(cuInit(0), "cuInit", failure);
            }
            ~CudaApi() {
                if (library) {
                    FreeLibrary(library);
                }
            }
        };
        struct CurrentContext {
            CudaApi &api;
            CUresult status;
            explicit CurrentContext(CudaApi &api, CUcontext context)
                : api(api), status(api.cuCtxPushCurrent(context)) {}
            ~CurrentContext() {
                if (status == CUDA_SUCCESS) {
                    CUcontext popped = nullptr;
                    api.cuCtxPopCurrent(&popped);
                }
            }
        };
    }
    bool optix_available(const vulkan::Context &context, diagnostics::Failure &failure) {
        if (context.info().vendor != 0x10de || !context.info().external_interop) {
            failure = {"optix_device_unavailable",
                "OptiX requires a compatible NVIDIA GPU with enabled Vulkan external memory/semaphore export"};
            return false;
        }
        CudaApi api;
        if (!api.open(failure)) {
            return false;
        }
        auto &library = optix_library();
        if (!optix_check(library.status, "OptiX 9.1 driver API", failure)) {
            return false;
        }
        int count = 0;
        if (!cuda_check(api.cuDeviceGetCount(&count), "cuDeviceGetCount", failure)) {
            return false;
        }
        for (int index = 0; index < count; ++index) {
            CUdevice device = 0;
            CUuuid uuid{};
            if (!cuda_check(api.cuDeviceGet(&device, index), "cuDeviceGet", failure) ||
                !cuda_check(api.cuDeviceGetUuid(&uuid, device), "cuDeviceGetUuid", failure)) {
                return false;
            }
            if (std::memcmp(uuid.bytes, context.info().uuid.data(), sizeof(uuid.bytes)) == 0) {
                return true;
            }
        }
        failure = {"optix_device_unavailable", "No CUDA device matches the active Vulkan UUID"};
        return false;
    }
    struct CudaDenoiser::Impl {
        CudaApi api;
        CUdevice device = 0;
        CUcontext context = nullptr;
        CUstream stream = nullptr;
        CUexternalMemory memory = nullptr;
        CUdeviceptr mapped = 0, state = 0, scratch = 0, intensity = 0;
        CUexternalSemaphore ready = nullptr, done = nullptr;
        CUevent begin = nullptr, end = nullptr;
        OptixDeviceContext optix_context = nullptr;
        ::OptixDenoiser denoiser = nullptr;
        OptixDenoiserSizes sizes{};
        OptixDenoiserLayer layer{};
        OptixDenoiserGuideLayer guides{};
        std::size_t scratch_bytes = 0;
        bool queued = false;
        DenoiserKind kind = DenoiserKind::oidn;
        OIDNDevice oidn = nullptr;
        OIDNBuffer oidn_buffer = nullptr;
        OIDNFilter oidn_filter = nullptr;
        VkExtent2D extent{};
        std::size_t buffer_bytes = 0;
        /// @brief 调用者持有当前 CUDA context，并已结清该流；用于析构或实际初始化失败回收。
        void reset_oidn() {
            if (oidn_filter) {
                oidnReleaseFilter(oidn_filter);
                oidn_filter = nullptr;
            }
            if (oidn_buffer) {
                oidnReleaseBuffer(oidn_buffer);
                oidn_buffer = nullptr;
            }
            if (oidn) {
                oidnReleaseDevice(oidn);
                oidn = nullptr;
            }
        }
        void reset_optix() {
            if (denoiser) {
                optixDenoiserDestroy(denoiser);
                denoiser = nullptr;
            }
            if (optix_context) {
                optixDeviceContextDestroy(optix_context);
                optix_context = nullptr;
            }
            if (state) {
                api.cuMemFree(state);
                state = 0;
            }
            if (scratch) {
                api.cuMemFree(scratch);
                scratch = 0;
            }
            if (intensity) {
                api.cuMemFree(intensity);
                intensity = 0;
            }
        }
        ~Impl() {
            if (!context) {
                return;
            }
            {
                CurrentContext current(api, context);
                if (current.status == CUDA_SUCCESS) {
                    if (stream) {
                        api.cuStreamSynchronize(stream);
                    }
                    reset_oidn();
                    reset_optix();
                    if (begin) {
                        api.cuEventDestroy(begin);
                    }
                    if (end) {
                        api.cuEventDestroy(end);
                    }
                    if (mapped) {
                        api.cuMemFree(mapped);
                    }
                    if (memory) {
                        api.cuDestroyExternalMemory(memory);
                    }
                    if (ready) {
                        api.cuDestroyExternalSemaphore(ready);
                    }
                    if (done) {
                        api.cuDestroyExternalSemaphore(done);
                    }
                    if (stream) {
                        api.cuStreamDestroy(stream);
                    }
                }
            }
            api.cuDevicePrimaryCtxRelease(device);
        }
    };
    CudaDenoiser::CudaDenoiser() : impl(std::make_unique<Impl>()) {}
    CudaDenoiser::~CudaDenoiser() = default;
    bool CudaDenoiser::open(std::shared_ptr<vulkan::Context> context,
        DenoiserKind kind,
        const vulkan::Buffer &buffer,
        VkExtent2D extent,
        const vulkan::ExternalSemaphore &ready,
        const vulkan::ExternalSemaphore &done,
        std::unique_ptr<CudaDenoiser> &output,
        diagnostics::Failure &failure) {
        if (!context || context->info().vendor != 0x10de) {
            failure = {"optix_device_unavailable",
                "OptiX Denoiser requires a compatible NVIDIA GPU matching the Vulkan device"};
            return false;
        }
        auto candidate = std::unique_ptr<CudaDenoiser>(new CudaDenoiser);
        auto &self = *candidate->impl;
        if (!self.api.open(failure)) {
            return false;
        }
        int count = 0;
        if (!cuda_check(self.api.cuDeviceGetCount(&count), "cuDeviceGetCount", failure)) {
            return false;
        }
        bool matched = false;
        for (int index = 0; index < count; ++index) {
            CUdevice device = 0;
            CUuuid uuid{};
            if (!cuda_check(self.api.cuDeviceGet(&device, index), "cuDeviceGet", failure) ||
                !cuda_check(self.api.cuDeviceGetUuid(&uuid, device), "cuDeviceGetUuid", failure)) {
                return false;
            }
            if (std::memcmp(uuid.bytes, context->info().uuid.data(), sizeof(uuid.bytes)) == 0) {
                self.device = device;
                matched = true;
                break;
            }
        }
        if (!matched) {
            failure = {"optix_device_unavailable", "No CUDA device matches the active Vulkan device UUID"};
            return false;
        }
        if (!cuda_check(
                self.api.cuDevicePrimaryCtxRetain(&self.context, self.device), "cuDevicePrimaryCtxRetain", failure)) {
            return false;
        }
        CurrentContext current(self.api, self.context);
        if (!cuda_check(current.status, "cuCtxPushCurrent", failure) ||
            !cuda_check(self.api.cuStreamCreate(&self.stream, CU_STREAM_NON_BLOCKING), "cuStreamCreate", failure)) {
            return false;
        }
        CUDA_EXTERNAL_MEMORY_HANDLE_DESC memory{};
        memory.type = CU_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32;
        memory.handle.win32.handle = buffer.export_memory_handle();
        memory.size = buffer.allocation_size();
        memory.flags = CUDA_EXTERNAL_MEMORY_DEDICATED;
        auto status = self.api.cuImportExternalMemory(&self.memory, &memory);
        const auto windows_error = GetLastError();
        CloseHandle(memory.handle.win32.handle);
        if (!cuda_check(status, "cuImportExternalMemory", failure)) {
            failure.message = std::format(
                "cuImportExternalMemory: CUDA error {}, Win32 error {}, allocation_bytes={}, buffer_bytes={}, width={}, height={}",
                static_cast<int>(status),
                windows_error,
                memory.size,
                buffer.size(),
                extent.width,
                extent.height);
            return false;
        }
        CUDA_EXTERNAL_MEMORY_BUFFER_DESC mapping{};
        mapping.size = buffer.size();
        if (!cuda_check(self.api.cuExternalMemoryGetMappedBuffer(&self.mapped, self.memory, &mapping),
                "cuExternalMemoryGetMappedBuffer",
                failure)) {
            return false;
        }
        CUDA_EXTERNAL_SEMAPHORE_HANDLE_DESC semaphore{};
        semaphore.type = CU_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32;
        semaphore.handle.win32.handle = ready.export_handle();
        status = self.api.cuImportExternalSemaphore(&self.ready, &semaphore);
        CloseHandle(semaphore.handle.win32.handle);
        if (!cuda_check(status, "Import Vulkan input semaphore", failure)) {
            return false;
        }
        semaphore.handle.win32.handle = done.export_handle();
        status = self.api.cuImportExternalSemaphore(&self.done, &semaphore);
        CloseHandle(semaphore.handle.win32.handle);
        if (!cuda_check(status, "Import Vulkan output semaphore", failure)) {
            return false;
        }
        self.extent = extent;
        self.buffer_bytes = static_cast<std::size_t>(buffer.size());
        const auto image = [&](std::uint32_t index) {
            OptixImage2D value{};
            value.data = self.mapped + std::uint64_t(extent.width) * extent.height * 16 * index;
            value.width = extent.width;
            value.height = extent.height;
            value.rowStrideInBytes = extent.width * 16;
            value.pixelStrideInBytes = 16;
            value.format = OPTIX_PIXEL_FORMAT_FLOAT3;
            return value;
        };
        self.layer.input = image(0);
        self.guides.albedo = image(1);
        self.guides.normal = image(2);
        self.layer.output = image(3);
        if (!cuda_check(self.api.cuEventCreate(&self.begin, CU_EVENT_DEFAULT), "Create OptiX timing begin", failure) ||
            !cuda_check(self.api.cuEventCreate(&self.end, CU_EVENT_DEFAULT), "Create OptiX timing end", failure)) {
            return false;
        }
        if (!candidate->select(kind, failure)) {
            return false;
        }
        output = std::move(candidate);
        return true;
    }
    bool CudaDenoiser::select(DenoiserKind kind, diagnostics::Failure &failure) {
        auto &self = *impl;
        CurrentContext current(self.api, self.context);
        if (!cuda_check(current.status, "cuCtxPushCurrent", failure)) {
            return false;
        }
        const bool prepared = [&]() -> bool {
            const auto extent = self.extent;
            if (kind == DenoiserKind::oidn) {
                if (!self.oidn) {
                    self.oidn = oidnNewCUDADevice(&self.device, &self.stream, 1);
                    if (!self.oidn) {
                        const char *message = nullptr;
                        oidnGetDeviceError(nullptr, &message);
                        failure = {"oidn_failed", message ? message : "OIDN could not create the selected CUDA device"};
                        return false;
                    }

                    oidnCommitDevice(self.oidn);
                    self.oidn_buffer =
                        oidnNewSharedBuffer(self.oidn, reinterpret_cast<void *>(self.mapped), self.buffer_bytes);
                    self.oidn_filter = oidnNewFilter(self.oidn, "RT");
                    const std::size_t plane = std::size_t(extent.width) * extent.height * 16;
                    constexpr const char *names[]{"color", "albedo", "normal", "output"};
                    for (std::size_t index = 0; index < 4; ++index) {
                        oidnSetFilterImage(self.oidn_filter,
                            names[index],
                            self.oidn_buffer,
                            OIDN_FORMAT_FLOAT3,
                            extent.width,
                            extent.height,
                            plane * index,
                            16,
                            std::size_t(extent.width) * 16);
                    }
                    oidnSetFilterBool(self.oidn_filter, "hdr", true);
                    oidnSetFilterBool(self.oidn_filter, "cleanAux", false);
                    oidnCommitFilter(self.oidn_filter);
                }
                const char *message = nullptr;
                if (oidnGetDeviceError(self.oidn, &message) != OIDN_ERROR_NONE) {
                    failure = {"oidn_failed", message ? message : "OIDN CUDA filter initialization failed"};
                    return false;
                }
            } else if (!self.denoiser) {
                auto &library = optix_library();
                if (!optix_check(library.status, "optixInitWithHandle", failure)) {
                    return false;
                }
                OptixDeviceContextOptions options{};
                if (!optix_check(optixDeviceContextCreate(self.context, &options, &self.optix_context),
                        "optixDeviceContextCreate",
                        failure)) {
                    return false;
                }
                OptixDenoiserOptions denoise_options{};
                denoise_options.guideAlbedo = 1;
                denoise_options.guideNormal = 1;
                if (!optix_check(
                        optixDenoiserCreate(
                            self.optix_context, OPTIX_DENOISER_MODEL_KIND_HDR, &denoise_options, &self.denoiser),
                        "optixDenoiserCreate",
                        failure) ||
                    !optix_check(
                        optixDenoiserComputeMemoryResources(self.denoiser, extent.width, extent.height, &self.sizes),
                        "optixDenoiserComputeMemoryResources",
                        failure)) {
                    return false;
                }
                self.scratch_bytes =
                    std::max(self.sizes.withoutOverlapScratchSizeInBytes, self.sizes.computeIntensitySizeInBytes);
                if (!cuda_check(self.api.cuMemAlloc(&self.state, self.sizes.stateSizeInBytes),
                        "Allocate OptiX state",
                        failure) ||
                    !cuda_check(
                        self.api.cuMemAlloc(&self.scratch, self.scratch_bytes), "Allocate OptiX scratch", failure) ||
                    !cuda_check(
                        self.api.cuMemAlloc(&self.intensity, sizeof(float)), "Allocate OptiX intensity", failure)) {
                    return false;
                }
                if (!optix_check(optixDenoiserSetup(self.denoiser,
                                     self.stream,
                                     extent.width,
                                     extent.height,
                                     self.state,
                                     self.sizes.stateSizeInBytes,
                                     self.scratch,
                                     self.scratch_bytes),
                        "optixDenoiserSetup",
                        failure)) {
                    return false;
                }
            }
            self.kind = kind;
            return true;
        }();
        if (!prepared) {
            // 仅失败边界同步并释放部分创建的 filter，切回另一降噪器不会保留半初始化对象。
            self.api.cuStreamSynchronize(self.stream);
            if (kind == DenoiserKind::oidn) {
                self.reset_oidn();
            } else {
                self.reset_optix();
            }
        }
        return prepared;
    }
    bool CudaDenoiser::enqueue(diagnostics::Failure &failure) {
        auto &self = *impl;
        CurrentContext current(self.api, self.context);
        if (!cuda_check(current.status, "cuCtxPushCurrent", failure)) {
            return false;
        }
        CUDA_EXTERNAL_SEMAPHORE_WAIT_PARAMS wait{};
        if (!cuda_check(self.api.cuWaitExternalSemaphoresAsync(&self.ready, &wait, 1, self.stream),
                "Wait for Vulkan sampling",
                failure)) {
            return false;
        }
        self.api.cuEventRecord(self.begin, self.stream);
        bool success = true;
        if (self.kind == DenoiserKind::oidn) {
            oidnExecuteFilterAsync(self.oidn_filter);
            const char *message = nullptr;
            if (oidnGetDeviceError(self.oidn, &message) != OIDN_ERROR_NONE) {
                failure = {"oidn_failed", message ? message : "OIDN CUDA filter execution failed"};
                success = false;
            }
        } else {
            OptixDenoiserParams parameters{};
            parameters.hdrIntensity = self.intensity;
            success = optix_check(
                optixDenoiserComputeIntensity(
                    self.denoiser, self.stream, &self.layer.input, self.intensity, self.scratch, self.scratch_bytes),
                "optixDenoiserComputeIntensity",
                failure);
            if (success) {
                success = optix_check(optixDenoiserInvoke(self.denoiser,
                                          self.stream,
                                          &parameters,
                                          self.state,
                                          self.sizes.stateSizeInBytes,
                                          &self.guides,
                                          &self.layer,
                                          1,
                                          0,
                                          0,
                                          self.scratch,
                                          self.scratch_bytes),
                    "optixDenoiserInvoke",
                    failure);
            }
        }
        self.api.cuEventRecord(self.end, self.stream);
        CUDA_EXTERNAL_SEMAPHORE_SIGNAL_PARAMS signal{};
        const bool signaled = cuda_check(self.api.cuSignalExternalSemaphoresAsync(&self.done, &signal, 1, self.stream),
            "Signal OptiX completion",
            failure);
        self.queued = true;
        return success && signaled;
    }
    bool CudaDenoiser::complete(std::optional<std::uint64_t> &filter_ns, diagnostics::Failure &failure) {
        auto &self = *impl;
        CurrentContext current(self.api, self.context);
        if (!cuda_check(current.status, "cuCtxPushCurrent", failure)) {
            return false;
        }
        if (self.kind == DenoiserKind::oidn) {
            const char *message = nullptr;
            if (oidnGetDeviceError(self.oidn, &message) != OIDN_ERROR_NONE) {
                failure = {"oidn_failed", message ? message : "OIDN CUDA filter completion failed"};
                return false;
            }
        }
        float milliseconds = 0;
        if (!cuda_check(self.api.cuEventElapsedTime(&milliseconds, self.begin, self.end),
                "Read OptiX filter timing",
                failure)) {
            return false;
        }
        filter_ns = static_cast<std::uint64_t>(double(milliseconds) * 1000000.0);
        return true;
    }
}
