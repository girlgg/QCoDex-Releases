#pragma once
#include <qcodex/jobs/task.hpp>
#include <cstdint>
#include <qcodex/preview/prepared_scene.hpp>
#include <array>
#include <functional>

namespace qcodex::preview {
    /**
     * @brief 材质场景的后台准备所有者，由提交端发起并收集结果。
     * @note worker 只生产准备结果，后台任务完成本身不授予发布权限；提交端仍须核对 ticket 和来源。
     */
    class ScenePreparation final {
    public:
        /**
         * @brief 一次准备的 ticket、执行所有权及队列 / 构建毫秒耗时。
         */
        struct Result {
            std::uint64_t ticket = 0;
            std::shared_ptr<PreparedScene> viewport;
            double queue_ms = 0, build_ms = 0;
        };
        ScenePreparation() = default;
        explicit ScenePreparation(jobs::Executor &executor) {
            bind(executor);
        }
        ~ScenePreparation();
        /** @brief 在装配或设备更换时绑定执行范围；更换前取消并结清旧范围。 */
        void bind(jobs::Executor &);
        /**
         * @brief 启动新准备请求并返回 ticket，按值保留来源与 GPU 准备依赖。
         */
        std::uint64_t begin(PreparedScene::OpenRequest, std::function<void()> wake = {});
        /** @brief 上传 fence 完成后后台复核冻结来源；回调不得借用前端可变对象。 */
        void begin_validation(std::function<bool(diagnostics::Failure &)>, std::function<void()> wake = {});
        /** @brief 非阻塞收集来源复核；ready 仅在复核成功时为真，失败输出普通诊断。 */
        bool collect_validation(bool &ready, diagnostics::Failure &);
        void cancel();
        /// @brief 包含已取消但尚未退出的后台准备与复核。
        bool idle() const;
        /**
         * @brief 非阻塞收集已完成结果；返回值为收集状态，空 optional 表示暂无结果。
         */
        bool collect(std::optional<Result> &operation_output, diagnostics::Failure &operation_failure);
        std::uint64_t ticket() const {
            return preparation_ticket;
        }
        bool pending() const {
            return task.valid();
        }

    private:
        std::uint64_t preparation_ticket = 0;
        jobs::Task<Result> task;
        jobs::Task<void> validation;
        std::unique_ptr<jobs::TaskScope> scope;
        std::unique_ptr<jobs::TaskScope> validation_scope;
        jobs::Executor *owner_executor = nullptr;
    };
} // namespace qcodex::preview
