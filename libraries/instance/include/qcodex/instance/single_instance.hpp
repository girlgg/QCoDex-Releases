#pragma once

#include <memory>
#include <qcodex/diagnostics/failure.hpp>
#include <string_view>

namespace qcodex::instance {

    /**
     * @brief 按调用方标识持有 Windows 实例所有权、通知事件和退出交接句柄。
     * @note 所有接口及销毁均在取得 mutex 的线程使用；不负责窗口或业务数据互斥。
     */
    class SingleInstance final {
    public:
        /// @brief 本次协调结果；通知成功不代表窗口响应或置前成功。
        enum class Acquisition {
            /// @brief 已取得所有权，输出对象有效。
            owner,
            /// @brief 已发出通知但未取得所有权，输出对象为空。
            notified,
            /// @brief 协调失败，输出对象为空，Failure 有效。
            failed
        };
        /**
         * @brief 同步尝试取得所有权，或通知已有所有者；关闭交接最多等待约十秒。
         * @param[in] identity 非空 Windows 命名对象前缀，由应用决定命名空间和产品范围。
         * @param[out] instance 先释放旧值；仅 owner 时发布新对象。
         * @param[out] failure 仅 failed 时有效，系统失败保留 API 名和原始错误码。
         * @param[in] before_notify 可选的同步回调，每次 SetEvent 前执行，不能抛异常；不确认接收。
         * @note 启动前通知可合并保留；正常释放及 WAIT_ABANDONED 均允许后继接管。
         */
        [[nodiscard]] static Acquisition acquire(std::wstring_view identity,
            std::unique_ptr<SingleInstance> &instance,
            diagnostics::Failure &failure,
            void (*before_notify)() noexcept = nullptr);
        ~SingleInstance();
        SingleInstance(const SingleInstance &) = delete;
        SingleInstance &operator=(const SingleInstance &) = delete;
        SingleInstance(SingleInstance &&) = delete;
        SingleInstance &operator=(SingleInstance &&) = delete;

        /**
         * @brief 借用自动复位通知事件的 Windows HANDLE（以 void* 表达，保持公共头 Qt-free）。
         * @return 仅在本对象存活期间有效；调用方不得关闭或手动复位。
         * @note 仅接入一个等待者；等待成功即消费请求，Qt activated 回调不得再次 wait。
         *       停止并销毁等待适配后才能销毁本对象，启动前的 pending 请求由等待者接收。
         */
        [[nodiscard]] void *notification_handle() const;
        /// @brief 标记不可撤销的最终退出，通知等待者进入交接；仍持锁至对象销毁。
        void begin_shutdown() const;

    private:
        struct Impl;
        explicit SingleInstance(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> impl;
    };

} // namespace qcodex::instance
