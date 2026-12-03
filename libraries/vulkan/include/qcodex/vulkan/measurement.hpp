#pragma once
#include <qcodex/vulkan/context.hpp>
#include <source_location>
#include <string_view>

namespace qcodex::vulkan {
    /**
     * @brief 原生录制线程上的 Tracy Vulkan 区间；查询由实际 Context 持有。
     * @note 不跨命令缓冲区或协程暂停点；析构只录制结束 timestamp，不等待 GPU。
     */
    class GpuScope final {
    public:
        GpuScope(
            const Context &, VkCommandBuffer, std::string_view, std::source_location = std::source_location::current());
        ~GpuScope();
        GpuScope(const GpuScope &) = delete;
        GpuScope &operator=(const GpuScope &) = delete;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
#define QCODEX_VULKAN_JOIN_I(a, b) a##b
#define QCODEX_VULKAN_JOIN(a, b) QCODEX_VULKAN_JOIN_I(a, b)
#define QCODEX_MEASURE_GPU_SCOPE(name, context, commands) \
    ::qcodex::vulkan::GpuScope QCODEX_VULKAN_JOIN(qcodex_gpu_, __COUNTER__)(context, commands, #name)
