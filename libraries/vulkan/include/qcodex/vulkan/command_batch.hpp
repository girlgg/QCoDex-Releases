#pragma once
#include <qcodex/vulkan/context.hpp>
#include <functional>

namespace qcodex::vulkan {
    class CommandBatch;
    /**
     * @brief 应用共享的提交完成观察器；单个专用等待线程结清真实 fence，不占 Jobs worker。
     * @note 观察器保留提交代次与资源所有者；有限 fence 等待轮转各 Context。析构结清全部登记，不因取消提前退休。
     */
    class SubmissionObserver final {
    public:
        SubmissionObserver();
        ~SubmissionObserver();
        SubmissionObserver(const SubmissionObserver &) = delete;
        SubmissionObserver &operator=(const SubmissionObserver &) = delete;
        /// @brief 登记一次已提交批次的等待和完成通知；回调在观察线程执行，不能阻塞或调用 Qt。
        void observe(CommandBatch &,
            std::shared_ptr<const void> resources,
            std::function<void(std::uint64_t, std::optional<diagnostics::Failure>)> completion);

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
    /**
     * @brief 显式 Vulkan 提交及等待耗时，单位为纳秒。
     */
    struct SubmissionTiming {
        std::uint64_t submit_ns = 0, wait_ns = 0;
    };
    /**
     * @brief 拥有独立命令录制与 fence 的显式提交批次；录制 / submit / restart 由单一所有者串行调用。
     */
    class CommandBatch final {
    public:
        explicit CommandBatch(std::shared_ptr<Context> context);
        ~CommandBatch();
        CommandBatch(const CommandBatch &) = delete;
        CommandBatch &operator=(const CommandBatch &) = delete;
        VkCommandBuffer commands() const;
        /// @brief 完成状态由真实 fence 等待发布；每个代次保持不可重置的 fence，观察者可重复等待。
        bool completed() const;
        bool recording() const;
        std::uint64_t revision() const;
        /** @brief 提交可选的 GPU semaphore 等待和信号；均为二进制，所有者保持句柄直到工作实际结束。 */
        std::uint64_t submit(VkSemaphore wait = VK_NULL_HANDLE, VkSemaphore signal = VK_NULL_HANDLE);
        std::uint64_t wait();
        /**
         * @brief 最多等待 timeout_ns 纳秒；超时返回空值，完成时返回等待耗时。
         */
        std::optional<std::uint64_t> wait_for(std::uint64_t timeout_ns);
        /// @brief 仅在真实 fence 完成后创建新录制代次；旧代次由观察者独立保活。
        void restart();
        SubmissionTiming submit_and_wait();

    private:
        friend class SubmissionObserver;
        struct Impl;
        static std::optional<std::uint64_t> wait_state(const std::shared_ptr<Impl> &, std::uint64_t timeout_ns);
        std::shared_ptr<Impl> impl;
    };
}
