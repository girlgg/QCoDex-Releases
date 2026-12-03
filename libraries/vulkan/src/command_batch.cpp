#include <stdexcept>
#include <qcodex/localization/message.hpp>
#include <qcodex/vulkan/command_batch.hpp>
#include <limits>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <thread>
#include <atomic>
#include <qcodex/measurement/scope.hpp>

namespace qcodex::vulkan {
    struct CommandBatch::Impl {
        std::shared_ptr<Context> context;
        VkCommandPool pool = VK_NULL_HANDLE;
        VkCommandBuffer commands = VK_NULL_HANDLE;
        VkFence fence = VK_NULL_HANDLE;
        std::uint64_t revision = 0;
        bool submitted = false;
        std::atomic<bool> finished = false;
        ~Impl() {
            if (!context) {
                return;
            }
            const auto &vk = context->api();
            const auto device = context->device();
            if (submitted && !finished) {
                vk.vkWaitForFences(device, 1, &fence, VK_TRUE, (std::numeric_limits<std::uint64_t>::max)());
            }
            if (fence) {
                vk.vkDestroyFence(device, fence, nullptr);
            }
            if (pool) {
                vk.vkDestroyCommandPool(device, pool, nullptr);
            }
        }
    };
    struct SubmissionObserver::Impl {
        struct Entry {
            std::function<bool(std::uint64_t)> deliver;
        };
        std::mutex mutex;
        std::condition_variable changed;
        std::deque<Entry> pending;
        bool closing = false;
        std::thread worker{[this] {
            std::deque<Entry> active;
            for (;;) {
                {
                    std::unique_lock lock(mutex);
                    if (active.empty()) {
                        changed.wait(lock, [this] {
                            return closing || !pending.empty();
                        });
                    }
                    while (!pending.empty()) {
                        active.push_back(std::move(pending.front()));
                        pending.pop_front();
                    }
                    if (closing && active.empty()) {
                        return;
                    }
                }
                // 先检查每个代次的真实 fence，再有限等待一个代次并轮转。
                // 跨 Context 未完成提交最多推迟一次 2ms 等待，不阻塞整个 FIFO。
                std::erase_if(active, [](auto &entry) {
                    return entry.deliver(0);
                });
                if (!active.empty()) {
                    auto entry = std::move(active.front());
                    active.pop_front();
                    if (!entry.deliver(2'000'000)) {
                        active.push_back(std::move(entry));
                    }
                }
            }
        }};
        ~Impl() {
            {
                const std::lock_guard lock(mutex);
                closing = true;
            }
            changed.notify_one();
            worker.join();
        }
    };
    SubmissionObserver::SubmissionObserver() : impl(std::make_unique<Impl>()) {}
    SubmissionObserver::~SubmissionObserver() = default;
    void SubmissionObserver::observe(CommandBatch &batch,
        std::shared_ptr<const void> resources,
        std::function<void(std::uint64_t, std::optional<diagnostics::Failure>)> completion) {
        if (!batch.impl->submitted || !resources || !completion) {
            throw std::invalid_argument("Observation requires a submitted generation, resource owner and callback");
        }
        const auto started = std::chrono::steady_clock::now();
        auto deliver =
            [state = batch.impl, resources = std::move(resources), completion = std::move(completion), started](
                std::uint64_t timeout) {
            std::optional<diagnostics::Failure> failure;
            try {
                if (!CommandBatch::wait_state(state, timeout)) {
                    return false;
                }
            } catch (const Error &error) {
                failure = vulkan::failure(error);
            }
            const auto elapsed = std::uint64_t(
                std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - started)
                    .count());
            // 回调的异常属于调用方程序错误，不能被等待错误边界捕获或二次交付。
            completion(elapsed, std::move(failure));
            return true;
        };
        {
            const std::lock_guard lock(impl->mutex);
            if (impl->closing) {
                throw std::logic_error("Submission observer is closing");
            }
            impl->pending.push_back({std::move(deliver)});
        }
        impl->changed.notify_one();
    }
    CommandBatch::CommandBatch(std::shared_ptr<Context> context) : impl(std::make_shared<Impl>()) {
        if (!context) {
            throw std::invalid_argument("A submission needs a native device");
        }
        auto &self = *impl;
        self.context = std::move(context);
        const auto &vk = self.context->api();
        const auto device = self.context->device();
        VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pool.queueFamilyIndex = self.context->queue_family();
        vulkan::check(vk.vkCreateCommandPool(device, &pool, nullptr, &self.pool), "Create offscreen command pool");
        VkCommandBufferAllocateInfo allocate{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        allocate.commandPool = self.pool;
        allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocate.commandBufferCount = 1;
        check(vk.vkAllocateCommandBuffers(device, &allocate, &self.commands), "Allocate offscreen command buffer");
        VkFenceCreateInfo fence{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        check(vk.vkCreateFence(device, &fence, nullptr, &self.fence), "Create offscreen fence");
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        check(vk.vkBeginCommandBuffer(self.commands, &begin), "Begin offscreen command buffer");
    }
    CommandBatch::~CommandBatch() = default;
    VkCommandBuffer CommandBatch::commands() const {
        return impl->commands;
    }
    bool CommandBatch::completed() const {
        return impl->finished.load();
    }
    bool CommandBatch::recording() const {
        return !impl->submitted;
    }
    std::uint64_t CommandBatch::revision() const {
        return impl->revision;
    }
    std::uint64_t CommandBatch::submit(VkSemaphore wait, VkSemaphore signal) {
        QCODEX_MEASURE_SCOPE(Vulkan::Queue_submit);
        auto &self = *impl;
        if (self.submitted) {
            throw std::logic_error("An offscreen batch is submitted once before restart");
        }
        const auto &vk = self.context->api();
        check(vk.vkEndCommandBuffer(self.commands), "End offscreen command buffer");
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        const VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        if (wait) {
            submit.waitSemaphoreCount = 1;
            submit.pWaitSemaphores = &wait;
            submit.pWaitDstStageMask = &wait_stage;
        }
        if (signal) {
            submit.signalSemaphoreCount = 1;
            submit.pSignalSemaphores = &signal;
        }
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &self.commands;
        const auto started = std::chrono::steady_clock::now();
        {
            const std::lock_guard lock(self.context->submission_mutex());
            check(vk.vkQueueSubmit(self.context->queue(), 1, &submit, self.fence), "Submit native offscreen work");
        }
        self.submitted = true;
        return std::uint64_t(
            std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - started).count());
    }
    std::optional<std::uint64_t> CommandBatch::wait_for(std::uint64_t timeout_ns) {
        QCODEX_MEASURE_WAIT(Vulkan::Fence_wait);
        return wait_state(impl, timeout_ns);
    }
    std::optional<std::uint64_t> CommandBatch::wait_state(
        const std::shared_ptr<Impl> &state, std::uint64_t timeout_ns) {
        auto &self = *state;
        if (!self.submitted) {
            throw std::logic_error("Offscreen work was not submitted");
        }
        if (self.finished) {
            return 0;
        }
        const auto started = std::chrono::steady_clock::now();
        const auto result =
            self.context->api().vkWaitForFences(self.context->device(), 1, &self.fence, VK_TRUE, timeout_ns);
        if (result == VK_TIMEOUT) {
            return {};
        }
        check(result, "Wait for native offscreen work");
        self.finished = true;
        return std::uint64_t(
            std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - started).count());
    }
    std::uint64_t CommandBatch::wait() {
        return *wait_for((std::numeric_limits<std::uint64_t>::max)());
    }

    void CommandBatch::restart() {
        auto &self = *impl;
        if (!self.finished) {
            throw std::logic_error("Offscreen work must retire before restart");
        }
        CommandBatch next(self.context);
        next.impl->revision = self.revision + 1;
        impl.swap(next.impl);
    }
    SubmissionTiming CommandBatch::submit_and_wait() {
        const auto submitted = submit();
        return {submitted, wait()};
    }
}
