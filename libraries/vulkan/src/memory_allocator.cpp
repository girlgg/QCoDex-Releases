#include "memory_allocator.hpp"
#include <algorithm>

namespace qcodex::vulkan {
    MemoryAllocator::MemoryAllocator(VkInstance instance,
        VkPhysicalDevice physical,
        VkDevice device,
        PFN_vkGetInstanceProcAddr get_instance,
        PFN_vkGetDeviceProcAddr get_device,
        bool addressable,
        bool heap_budgets,
        const Options &options) {
        const auto get_memory = reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(
            get_instance(instance, "vkGetPhysicalDeviceMemoryProperties"));
        get_memory(physical, &properties);
        allocated.driver_budget_available = heap_budgets;
        const auto configured_gpu = options.device_memory_bytes
            ? options.device_memory_bytes
            : (options.cpu_memory ? options.cpu_memory->policy().gpu : 0);
        const auto host_target = options.cpu_memory ? options.cpu_memory->policy().staging : 0;
        VkPhysicalDeviceMemoryBudgetPropertiesEXT heap_budget{
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT};
        if (heap_budgets) {
            VkPhysicalDeviceMemoryProperties2 memory{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2};
            memory.pNext = &heap_budget;
            const auto query = reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties2>(
                get_instance(instance, "vkGetPhysicalDeviceMemoryProperties2"));
            query(physical, &memory);
        }
        std::array<VkDeviceSize, VK_MAX_MEMORY_HEAPS> limits{};
        std::uint32_t local_count = 0, host_count = 0;
        for (std::uint32_t index = 0; index < properties.memoryHeapCount; ++index) {
            if (properties.memoryHeaps[index].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) {
                ++local_count;
            } else {
                ++host_count;
            }
        }
        // 每类上限均分给真实 heap；VMA 在 vkAllocateMemory 前原子核对块预算。
        for (std::uint32_t index = 0; index < properties.memoryHeapCount; ++index) {
            const bool local = properties.memoryHeaps[index].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT;
            const auto hardware = heap_budgets && heap_budget.heapBudget[index]
                ? std::min(properties.memoryHeaps[index].size, heap_budget.heapBudget[index])
                : properties.memoryHeaps[index].size;
            const auto target = local ? (configured_gpu ? configured_gpu / local_count : hardware - hardware / 4)
                                      : (host_count ? host_target / host_count : 0);
            limits[index] = std::min(hardware, target);
            (local ? allocated.maximum_device : allocated.maximum_host) += limits[index];
        }
        VmaVulkanFunctions functions{};
        functions.vkGetInstanceProcAddr = get_instance;
        functions.vkGetDeviceProcAddr = get_device;
        VmaDeviceMemoryCallbacks callbacks{allocated_block, freed_block, this};
        VmaAllocatorCreateInfo create{};
        create.instance = instance;
        create.physicalDevice = physical;
        create.device = device;
        create.vulkanApiVersion = VK_API_VERSION_1_3;
        create.flags = addressable ? VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT : 0;
        if (heap_budgets) {
            create.flags |= VMA_ALLOCATOR_CREATE_EXT_MEMORY_BUDGET_BIT;
        }
        create.pVulkanFunctions = &functions;
        create.pHeapSizeLimit = limits.data();
        create.pDeviceMemoryCallbacks = &callbacks;
        create.preferredLargeHeapBlockSize = 32ull * 1024 * 1024;
        check(vmaCreateAllocator(&create, &handle), "Create Context VMA allocator");
    }
    MemoryAllocator::~MemoryAllocator() {
        if (handle) {
            vmaDestroyAllocator(handle);
        }
    }
    void VKAPI_PTR MemoryAllocator::allocated_block(
        VmaAllocator, std::uint32_t type, VkDeviceMemory, VkDeviceSize bytes, void *user) {
        auto &self = *static_cast<MemoryAllocator *>(user);
        const bool local = self.properties.memoryHeaps[self.properties.memoryTypes[type].heapIndex].flags &
            VK_MEMORY_HEAP_DEVICE_LOCAL_BIT;
        const std::lock_guard lock(self.mutex);
        auto &current = local ? self.allocated.device : self.allocated.host;
        auto &peak = local ? self.allocated.peak_device : self.allocated.peak_host;
        current += bytes;
        peak = std::max(peak, current);
    }
    void VKAPI_PTR MemoryAllocator::freed_block(
        VmaAllocator, std::uint32_t type, VkDeviceMemory, VkDeviceSize bytes, void *user) {
        auto &self = *static_cast<MemoryAllocator *>(user);
        const bool local = self.properties.memoryHeaps[self.properties.memoryTypes[type].heapIndex].flags &
            VK_MEMORY_HEAP_DEVICE_LOCAL_BIT;
        const std::lock_guard lock(self.mutex);
        (local ? self.allocated.device : self.allocated.host) -= bytes;
    }
    MemoryUsage MemoryAllocator::usage() const {
        std::array<VmaBudget, VK_MAX_MEMORY_HEAPS> budgets{};
        vmaGetHeapBudgets(handle, budgets.data());
        const std::lock_guard lock(mutex);
        auto result = allocated;
        for (std::uint32_t i = 0; i < properties.memoryHeapCount; ++i) {
            const bool local = properties.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT;
            (local ? result.requested_device : result.requested_host) += budgets[i].statistics.allocationBytes;
            (local ? result.driver_device : result.driver_host) += budgets[i].usage;
            (local ? result.heap_budget_device : result.heap_budget_host) += budgets[i].budget;
        }
        return result;
    }
}
