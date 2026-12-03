#pragma once
#include <qcodex/vulkan/resources.hpp>
#include <qcodex/render/denoise.hpp>
namespace qcodex::render {
    bool optix_available(const vulkan::Context &, diagnostics::Failure &);
    /** @brief 私有 CUDA 图像互操作及 OIDN/OptiX filter；共享一次导入和同一流，不含光追管线。 */
    class CudaDenoiser final {
    public:
        static bool open(std::shared_ptr<vulkan::Context>,
            DenoiserKind,
            const vulkan::Buffer &,
            VkExtent2D,
            const vulkan::ExternalSemaphore &,
            const vulkan::ExternalSemaphore &,
            std::unique_ptr<CudaDenoiser> &,
            diagnostics::Failure &);
        ~CudaDenoiser();
        bool select(DenoiserKind, diagnostics::Failure &);
        bool enqueue(diagnostics::Failure &);
        bool complete(std::optional<std::uint64_t> &, diagnostics::Failure &);

    private:
        CudaDenoiser();
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
