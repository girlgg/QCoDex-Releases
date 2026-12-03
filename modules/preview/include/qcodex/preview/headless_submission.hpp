#pragma once
#include <qcodex/preview/prepared_scene.hpp>
#include <qcodex/vulkan/command_batch.hpp>

namespace qcodex::preview {
    /**
     * @brief 单图与序列共用的无窗口提交所有者，保留场景、读回与真实 fence。
     * @note 录制、提交、退休由单一调用方串行执行；析构批次先等 fence，再释放读回与场景。
     * 异步调用方使用 poll/SubmissionObserver；同步捕获可显式等待，不用于桌面每帧呈现。
     */
    class HeadlessSubmission final {
    public:
        HeadlessSubmission(std::shared_ptr<vulkan::Context>, std::shared_ptr<PreparedScene>, std::uint32_t slot = 0);
        VkCommandBuffer commands() const {
            return batch.commands();
        }
        vulkan::CommandBatch &submission() {
            return batch;
        }
        /** @brief 上传仅录入本提交；wait_cpu 仅供同步捕获等待 CPU 上传准备。 */
        bool record_uploads(bool wait_cpu, diagnostics::Failure &);
        bool begin_capture(std::int64_t number, double time, std::uint64_t maximum_bytes, diagnostics::Failure &);
        bool record_capture(diagnostics::Failure &);
        /** @brief 只在真实 fence 完成后读取完整帧；失败与取消均不发布部分像素。 */
        bool read_capture(render::RenderedFrame &, diagnostics::Failure &, std::stop_token);
        std::uint64_t submit();
        /** @brief 零等待退休；未完成时返回空值，完成后发布本槽共享资源。 */
        std::optional<std::uint64_t> poll();
        /** @brief 显式同步退休；超时不退休资源，实际在用资源继续由批次保留。 */
        std::optional<std::uint64_t> wait(std::optional<std::uint64_t> timeout_ns = {});
        vulkan::SubmissionTiming submit_and_wait();

    private:
        std::shared_ptr<PreparedScene> scene;
        std::uint32_t slot;
        std::unique_ptr<render::FrameReadback> readback;
        // 最后声明，确保先等待批次再释放其余成员。
        vulkan::CommandBatch batch;
    };
}
