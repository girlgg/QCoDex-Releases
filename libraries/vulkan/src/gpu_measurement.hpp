#pragma once
#define TRACY_VK_USE_SYMBOL_TABLE
#include <qcodex/vulkan/measurement.hpp>
#include <qcodex/measurement/scope.hpp>
#include <tracy/TracyVulkan.hpp>

namespace qcodex::vulkan {
    /** @brief 单个 Context / 队列 / 采集代次的官方查询池，调用方先退休 GPU 再销毁。 */
    struct GpuMeasurement {
        tracy::VkCtx *context = nullptr;
        std::uint64_t generation = 0;
        GpuMeasurement(
            const Context &device, PFN_vkGetInstanceProcAddr get_instance, PFN_vkGetDeviceProcAddr get_device) {
            QCODEX_MEASURE_SCOPE(Vulkan::TracyInitializeQueueIdle);
            generation = measurement::detail::generation.load();
            const auto &vk = device.api();
            VkCommandPool pool = VK_NULL_HANDLE;
            VkCommandPoolCreateInfo info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
            info.queueFamilyIndex = device.queue_family();
            info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
            check(vk.vkCreateCommandPool(device.device(), &info, nullptr, &pool), "Tracy initialization pool");
            struct PoolOwner {
                const Context &device;
                VkCommandPool pool;
                ~PoolOwner() {
                    device.api().vkDestroyCommandPool(device.device(), pool, nullptr);
                }
            } owner{device, pool};
            VkCommandBuffer commands = VK_NULL_HANDLE;
            VkCommandBufferAllocateInfo allocate{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
            allocate.commandPool = pool;
            allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            allocate.commandBufferCount = 1;
            check(vk.vkAllocateCommandBuffers(device.device(), &allocate, &commands), "Tracy initialization commands");
            context = TracyVkContext(device.instance(),
                device.physical_device(),
                device.device(),
                device.queue(),
                commands,
                get_instance,
                get_device);
            const auto name = "QCoDex context=" + std::to_string(context->GetId()) +
                " queue=" + std::to_string(device.queue_family()) + " device=" + device.info().name;
            TracyVkContextName(context, name.data(), static_cast<std::uint16_t>(name.size()));
            TracyMessage(name.data(), name.size());
        }
        ~GpuMeasurement() {
            TracyVkDestroy(context);
        }
    };
}
