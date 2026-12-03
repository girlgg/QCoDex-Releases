#pragma once
#include <qcodex/vulkan/context.hpp>
#define VMA_STATIC_VULKAN_FUNCTIONS 0
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 1
#include "vk_mem_alloc.h"

namespace qcodex::vulkan {
    /** @brief Context 私有的 VMA 所有者；回调按真实 heap 的原生块统计，不持有 Context。 */
    class MemoryAllocator final {
    public:
        MemoryAllocator(VkInstance,
            VkPhysicalDevice,
            VkDevice,
            PFN_vkGetInstanceProcAddr,
            PFN_vkGetDeviceProcAddr,
            bool addressable,
            bool heap_budgets,
            const Options &);
        ~MemoryAllocator();
        MemoryAllocator(const MemoryAllocator &) = delete;
        MemoryAllocator &operator=(const MemoryAllocator &) = delete;
        VmaAllocator handle = nullptr;
        MemoryUsage usage() const;

    private:
        VkPhysicalDeviceMemoryProperties properties{};
        mutable std::mutex mutex;
        MemoryUsage allocated;
        static void VKAPI_PTR allocated_block(VmaAllocator, std::uint32_t, VkDeviceMemory, VkDeviceSize, void *);
        static void VKAPI_PTR freed_block(VmaAllocator, std::uint32_t, VkDeviceMemory, VkDeviceSize, void *);
    };
}
