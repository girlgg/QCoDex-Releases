#pragma once
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <stop_token>
#include <string>
#include <typeindex>
#include <thread>
#include <tuple>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <qcodex/io/path.hpp>

namespace qcodex::asset_readers::iw_fastfile {
    /** @brief 纯物理准备不随目录依赖视图失效；命中仍逐项核验实际输入及可选成员。 */
    inline std::string input_scope(const std::filesystem::path &root) {
        return io::path_scope(root) + ":fastfile-input";
    }
    /**
     * @brief 读取器内部的同步构建协调；键须包含完整来源、选项及共享缓存失效代次。
     * @note 只保护 pending 状态，不持锁执行 IO、解码、核验、回调或析构。
     * 等待使用自己的 stop_token；构建者失败或取消时不共享失败，等待者可接任重试。
     * 同线程递归返回失败；跨线程依赖环不等待该构建，避免死锁；不保存调用方引用或回调。
     */
    class ReadBuilds final {
        using Key = std::tuple<std::type_index, std::string, std::uint64_t>;
        struct Pending {
            std::condition_variable_any changed;
            std::thread::id producer = std::this_thread::get_id();
            bool done = false;
            std::shared_ptr<const void> value;
        };
        inline static std::mutex mutex;
        inline static std::map<std::thread::id, std::thread::id> waiting_for;
        std::map<Key, std::shared_ptr<Pending>> pending;
        // 非模板计数点让所有结果类型共用一条累计曲线。
        static void count_builder() {
            QCODEX_MEASURE_COUNT(FastFile::ReadBuilds::Builders, 1);
        }
        static void count_waiter() {
            QCODEX_MEASURE_COUNT(FastFile::ReadBuilds::Waiters, 1);
        }
        static void count_shared() {
            QCODEX_MEASURE_COUNT(FastFile::ReadBuilds::Shared, 1);
        }

    public:
        /** @brief 一次同步读取的借用协调票据；须短于 ReadBuilds 所有者寿命且不跨线程移动。 */
        template<class T> class Read final {
        public:
            Read(ReadBuilds &owner, std::string key, std::uint64_t epoch, std::stop_token stop, bool enabled = true)
                : owner(owner), key(typeid(T), std::move(key), epoch) {
                if (stop.stop_requested()) {
                    cancelled = true;
                    return;
                }
                if (!enabled) {
                    builder = true;
                    return;
                }
                std::unique_lock lock(owner.mutex);
                for (;;) {
                    if (stop.stop_requested()) {
                        cancelled = true;
                        return;
                    }
                    const auto at = owner.pending.find(this->key);
                    if (at == owner.pending.end()) {
                        work = std::make_shared<Pending>();
                        owner.pending.emplace(this->key, work);
                        builder = true;
                        count_builder();
                        return;
                    }
                    auto waiting = at->second;
                    const auto current = std::this_thread::get_id();
                    auto dependency = waiting->producer;
                    while (dependency != current && waiting_for.contains(dependency)) {
                        dependency = waiting_for.at(dependency);
                    }
                    if (waiting->producer == current) {
                        recursive = true;
                        return;
                    }
                    if (dependency == current) {
                        builder = true;
                        return;
                    }
                    count_waiter();
                    waiting_for.emplace(current, waiting->producer);
                    const bool ready = waiting->changed.wait(lock, stop, [&] {
                        return waiting->done;
                    });
                    waiting_for.erase(current);
                    if (!ready || stop.stop_requested()) {
                        cancelled = true;
                        return;
                    }
                    if (waiting->value) {
                        count_shared();
                        value = std::static_pointer_cast<const T>(waiting->value);
                        return;
                    }
                }
            }
            Read(const Read &) = delete;
            Read &operator=(const Read &) = delete;
            ~Read() {
                if (!builder) {
                    return;
                }
                if (!work) {
                    return;
                }
                {
                    const std::lock_guard lock(owner.mutex);
                    work->value = std::move(value);
                    work->done = true;
                    owner.pending.erase(key);
                }
                work->changed.notify_all();
            }
            /** @brief 成功完成全部领域核验后设置共享结果；失败路径留空并由析构结清。 */
            void publish(std::shared_ptr<const T> result) {
                value = std::move(result);
            }
            /** @brief 检查本次等待是否可继续；同线程递归返回领域失败，避免解码无限重入。 */
            bool can_read(diagnostics::Failure &failure) const {
                if (cancelled) {
                    failure = diagnostics::cancellation_failure();
                    return false;
                }
                if (recursive) {
                    failure = {"recursive_read", "A synchronous reader recursively requested its own pending identity"};
                    return false;
                }
                return true;
            }
            /// @brief 本请求在准入或等待期间观察到自己的取消。
            bool cancelled = false;
            /// @brief 本线程请求了自身尚未结清的同身份构建。
            bool recursive = false;
            /// @brief 已完成领域核验的共享结果；失败不保存值或借用回调。
            std::shared_ptr<const T> value;

        private:
            ReadBuilds &owner;
            Key key;
            bool builder = false;
            std::shared_ptr<Pending> work;
        };
    };
}
