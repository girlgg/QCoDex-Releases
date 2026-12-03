#pragma once
#include <qcodex/cache/contracts.hpp>
#include <map>
#include <mutex>
#include <vector>
#include <tuple>

namespace qcodex::cache {
    /** @brief 采用成本准入和 LRU 淘汰的共享对象索引；资源析构始终在索引锁外。 */
    class Cache final : public ICache {
    public:
        explicit Cache(std::shared_ptr<memory::Budget>, Configuration configuration = {});
        std::shared_ptr<memory::Budget> budget() const override {
            return cpu;
        }
        void clear(std::string_view scope = {}) override;
        void trim_idle() override;
        std::uint64_t generation(std::string_view scope = {}) const override;
        Statistics statistics() const override;

    private:
        using Key = std::tuple<std::string, std::type_index, std::string>;
        struct Entry {
            std::shared_ptr<const void> value;
            std::uint64_t touched, bytes;
        };
        std::shared_ptr<const void> find(std::string_view, std::string_view, std::type_index) override;
        Retention put(std::string_view,
            std::string,
            std::type_index,
            std::shared_ptr<const void>,
            std::uint64_t,
            std::uint64_t) override;
        bool remove(std::string_view, std::string_view, std::type_index) override;
        void rejected();
        void evicted();
        void retire(std::map<Key, Entry>::iterator, std::vector<Entry> &);
        std::shared_ptr<memory::Budget> cpu;
        Configuration configuration;
        mutable std::mutex mutex;
        std::map<Key, Entry> entries;
        /// @brief 单调令牌序列；独立 scope 的失效不改变全局及其他 scope 的可用代次。
        std::uint64_t clock = 0, epoch = 0, next_epoch = 0;
        std::map<std::string, std::uint64_t, std::less<>> scope_epochs;
        std::uint64_t scope_epoch(std::string_view) const;
        Statistics counters;
        memory::Reclaimer pressure;
    };
}
