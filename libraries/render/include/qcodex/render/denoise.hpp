#pragma once
#include <qcodex/diagnostics/failure.hpp>
#include <cstdint>
#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace qcodex::vulkan {
    class Context;
}
namespace qcodex::render {
    /** @brief 路径追踪的图像降噪器身份；OptiX 仅处理图像，不替代 Vulkan 射线执行。 */
    enum class DenoiserKind {
        oidn,
        optix
    };
    /** @brief 由预览参数配置拥有的降噪偏好；不包含采样历史、设备或文档状态。 */
    struct DenoiseOptions {
        bool enabled = true;
        DenoiserKind kind = DenoiserKind::oidn;
        bool operator==(const DenoiseOptions &) const = default;
    };
    /** @brief 单个图像处理代次的实际状态，与原生材质支持等级分开。 */
    enum class DenoiseState {
        disabled,
        unavailable,
        ready,
        queued,
        complete,
        failed
    };
    /** @brief 实际降噪结果；samples 属于输入原始累积，时间均为纳秒；filter_ns 不含曝光 / 叠加，display_ns 单列显示合成。 */
    struct DenoiseReport {
        DenoiserKind requested = DenoiserKind::oidn;
        std::optional<DenoiserKind> actual;
        DenoiseState state = DenoiseState::disabled;
        std::uint32_t samples = 0;
        std::uint64_t enqueue_ns = 0;
        std::optional<std::uint64_t> filter_ns;
        /// @brief 实际 Vulkan timestamp；interop 包含外部 filter 与 GPU semaphore 等待，不能当作纯 filter 时间。
        std::optional<std::uint64_t> sampling_ns, interop_ns, display_ns;
        std::optional<diagnostics::Failure> failure;
    };
    /** @brief 当前 Vulkan 物理设备的真实降噪可用性；reason 仅在 unavailable 时非空。 */
    struct DenoiserCapability {
        DenoiserKind kind;
        bool available = false;
        std::string reason;
    };
    std::array<DenoiserCapability, 2> denoiser_capabilities(const vulkan::Context &);
    std::string_view denoiser_name(DenoiserKind);
    std::string_view denoise_state_name(DenoiseState);
}
