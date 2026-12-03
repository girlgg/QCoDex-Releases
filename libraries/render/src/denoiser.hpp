#pragma once
#include <qcodex/render/denoise.hpp>
#include <qcodex/vulkan/resources.hpp>

namespace qcodex::render {
    /** @brief 一个视图帧槽的固定 HDR/辅助图像处理器，资源由真实外部 GPU 工作完成边界退休。 */
    class Denoiser final {
    public:
        /** @brief 四个 float4 图像平面依次为线性 color、带噪声 albedo、世界 normal、独立 output。 */
        static bool open(std::shared_ptr<vulkan::Context>,
            DenoiserKind,
            const vulkan::Buffer &,
            VkExtent2D,
            std::unique_ptr<Denoiser> &,
            diagnostics::Failure &);
        ~Denoiser();
        Denoiser(const Denoiser &) = delete;
        Denoiser &operator=(const Denoiser &) = delete;
        VkSemaphore input_ready() const;
        VkSemaphore output_ready() const;
        /// @brief 提交固定输入的外部等待、filter 和完成信号；不等待 CPU，不读取回像素。
        bool select(DenoiserKind, diagnostics::Failure &);
        bool enqueue(diagnostics::Failure &);
        /// @brief 只在持有 output_ready 等待的真实 Vulkan fence 已完成后读取结果状态。
        bool complete(std::optional<std::uint64_t> &filter_ns, diagnostics::Failure &);

    private:
        Denoiser();
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
