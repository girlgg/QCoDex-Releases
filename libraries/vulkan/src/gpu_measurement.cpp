#include "gpu_measurement.hpp"
#include <cstring>

namespace qcodex::vulkan {
    struct GpuScope::Impl {
        std::unique_ptr<tracy::VkCtxScope> zone;
    };
    GpuScope::GpuScope(
        const Context &device, VkCommandBuffer commands, std::string_view name, std::source_location source) {
        if (!measurement::detail::recording.load(std::memory_order_relaxed)) {
            return;
        }
        auto *profile = device.measurement_gpu();
        if (!profile) {
            return;
        }
        impl = std::make_unique<Impl>();
        auto *context = profile->context;
        const auto phase = std::string(name) + " context=" + std::to_string(context->GetId()) +
            " queue=" + std::to_string(device.queue_family());
        const auto association = "GPU " + phase + ";" + measurement::detail::correlation_text();
        TracyMessage(association.data(), association.size());
        impl->zone = std::make_unique<tracy::VkCtxScope>(context,
            source.line(),
            source.file_name(),
            std::strlen(source.file_name()),
            source.function_name(),
            std::strlen(source.function_name()),
            phase.data(),
            phase.size(),
            commands,
            true);
    }
    GpuScope::~GpuScope() = default;
}
