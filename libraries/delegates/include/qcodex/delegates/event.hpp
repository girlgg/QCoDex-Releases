#pragma once

#include <qcodex/delegates/delegate.hpp>
#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <vector>

namespace qcodex::delegates {
    namespace detail {
        struct ConnectionState {
            std::atomic_bool active{true};
        };
    }

    /**
     * @brief 可移动、不可复制的订阅所有者；析构自动断开。
     * @note 不拥有 Event。断开不等待已开始的回调；同一 Connection 的修改由调用方同步。
     */
    class Connection {
        std::weak_ptr<detail::ConnectionState> state;
        std::function<void()> disconnect;

    public:
        Connection() = default;

        Connection(std::weak_ptr<detail::ConnectionState> state, std::function<void()> disconnect)
            : state(std::move(state)), disconnect(std::move(disconnect)) {}

        Connection(const Connection &) = delete;

        Connection &operator=(const Connection &) = delete;

        Connection(Connection &&other) noexcept
            : state(std::move(other.state)), disconnect(std::exchange(other.disconnect, {})) {}

        Connection &operator=(Connection &&other) noexcept {
            if (this != &other) {
                Disconnect();
                state = std::move(other.state);
                disconnect = std::exchange(other.disconnect, {});
            }
            return *this;
        }

        ~Connection() {
            Disconnect();
        }

        /**
         * @brief 标记订阅失效并移除登记；重复调用无效果，不等待正在执行的回调。
         */
        void Disconnect() {
            if (auto current = state.lock()) {
                current->active.store(false);
            }
            state.reset();
            if (auto release = std::exchange(disconnect, {})) {
                release();
            }
        }

        /**
         * @brief 查询订阅当前是否有效；结果不保证后续回调一定执行。
         */
        bool IsConnected() const {
            const auto current = state.lock();
            return current && current->active.load();
        }
    };

    /**
     * @brief 同步多播事件；登记受锁保护，回调始终在登记锁之外执行。
     * @note 按登记顺序遍历本次快照；回调中新增的订阅从下一次广播起可见。
     * 并发广播可能并发调用同一 callable，目标的同步由订阅者负责。
     */
    template<class Signature> class Event;
    /**
     * @brief 只允许订阅的弱引用视图，不延长 Event 的寿命。
     */
    template<class Signature> class SubscriptionView;

    template<class... Args> class SubscriptionView<void(Args...)> {
        static_assert((!std::is_rvalue_reference_v<Args> && ...), "Events cannot broadcast rvalue references");
        static_assert(((std::is_reference_v<Args> || std::is_copy_constructible_v<Args>) && ...),
            "Event value arguments must be copyable for each subscriber");

        struct Entry : detail::ConnectionState {
            Delegate<void(Args...)> callback;
        };

        struct State {
            std::mutex mutex;
            std::uint64_t next_id = 0;
            std::map<std::uint64_t, std::shared_ptr<Entry>> entries;
        };

        std::weak_ptr<State> state;

        explicit SubscriptionView(const std::shared_ptr<State> &state) : state(state) {}

        friend class Event<void(Args...)>;

    public:
        SubscriptionView() = default;

        /**
         * @brief 登记 callable，返回负责自动断开的 Connection。
         * @param[in] callback 按值保存的委托，捕获对象的寿命遵循其绑定方式。
         * @return 空绑定或 Event 已销毁时返回未连接的 Connection；调用方须保存返回值。
         */
        [[nodiscard]] Connection Subscribe(Delegate<void(Args...)> callback) const {
            const auto owner = state.lock();
            if (!owner || !callback.IsBound()) {
                return {};
            }
            auto entry = std::make_shared<Entry>();
            entry->callback = std::move(callback);
            std::uint64_t id;
            {
                std::lock_guard lock(owner->mutex);
                id = ++owner->next_id;
            }
            Connection connection(entry, [weak = state, id] {
                if (auto current = weak.lock()) {
                    // 先释放登记锁，再析构捕获对象，避免析构回调重入时死锁。
                    typename decltype(current->entries)::node_type removed;
                    std::lock_guard guard(current->mutex);
                    removed = current->entries.extract(id);
                }
            });
            {
                std::lock_guard lock(owner->mutex);
                owner->entries.emplace(id, std::move(entry));
            }
            return connection;
        }
    };

    template<class... Args> class Event<void(Args...)> {
        using View = SubscriptionView<void(Args...)>;
        using State = typename View::State;
        std::shared_ptr<State> state = std::make_shared<State>();

    public:
        Event() = default;

        Event(const Event &) = delete;

        Event &operator=(const Event &) = delete;

        Event(Event &&) = delete;

        Event &operator=(Event &&) = delete;

        ~Event() {
            DisconnectAll();
        }
        /**
         * @brief 返回不暴露 Broadcast 权限的订阅视图。
         */
        View Subscriptions() const {
            return View(state);
        }

        /**
         * @brief 在调用线程向快照中的有效订阅同步广播。
         * @note 值参数向每个订阅复制，引用参数仅在此次调用期间借用；不接受右值引用签名。
         * 断开可跳过尚未开始的订阅，但不能撤销已经通过有效性检查的调用。
         */
        void Broadcast(Args... args) const {
            std::vector<std::shared_ptr<typename View::Entry>> snapshot;
            {
                std::lock_guard lock(state->mutex);
                for (const auto &[id, entry] : state->entries) {
                    snapshot.push_back(entry);
                }
            }
            for (const auto &entry : snapshot) {
                if (entry->active.load()) {
                    entry->callback.ExecuteIfBound(args...);
                }
            }
        }

        /**
         * @brief 清空当前登记并在锁外销毁 callable；不等待已开始的广播回调。
         */
        void DisconnectAll() {
            decltype(state->entries) removed;
            std::lock_guard lock(state->mutex);
            removed.swap(state->entries);
            for (const auto &[id, entry] : removed) {
                entry->active.store(false);
            }
        }
    };
}
