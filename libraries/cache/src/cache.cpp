#include <qcodex/cache/cache.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include <algorithm>
#include <qcodex/measurement/scope.hpp>

namespace qcodex::cache {
    Cache::Cache(std::shared_ptr<memory::Budget> cpu, Configuration configuration)
        : cpu(std::move(cpu)), configuration(configuration), pressure(this->cpu->reclaimer([this] {
              trim_idle();
          })) {
        if (!this->configuration.budget_bytes) {
            this->configuration.budget_bytes = this->cpu->policy().cache;
            this->configuration.max_entries = this->cpu->policy().cache_entries;
        }
    }
    std::shared_ptr<const void> Cache::find(std::string_view scope, std::string_view key, std::type_index type) {
        const std::lock_guard lock(mutex);
        const auto it = entries.find({std::string(scope), type, std::string(key)});
        if (it == entries.end()) {
            ++counters.misses;
            QCODEX_MEASURE_COUNT(Cache::Misses, 1);
            return {};
        }
        ++counters.hits;
        QCODEX_MEASURE_COUNT(Cache::Hits, 1);
        it->second.touched = ++clock;
        return it->second.value;
    }
    void Cache::rejected() {
        ++counters.rejected;
        QCODEX_MEASURE_COUNT(Cache::Rejected, 1);
    }
    void Cache::evicted() {
        ++counters.evictions;
        QCODEX_MEASURE_COUNT(Cache::Evictions, 1);
    }
    void Cache::retire(std::map<Key, Entry>::iterator it, std::vector<Entry> &retired) {
        counters.retained_bytes -= it->second.bytes;
        retired.push_back(std::move(it->second));
        entries.erase(it);
    }
    Retention Cache::put(std::string_view scope,
        std::string key,
        std::type_index type,
        std::shared_ptr<const void> value,
        std::uint64_t bytes,
        std::uint64_t generation) {
        if (!value || !bytes) {
            diagnostics::fatal("Cache requires a non-null resource and positive cost");
        }
        std::vector<Entry> retired;
        const std::lock_guard lock(mutex);
        if (generation != scope_epoch(scope)) {
            rejected();
            return Retention::stale;
        }
        const Key identity{std::string(scope), type, std::move(key)};
        if (const auto old = entries.find(identity); old != entries.end()) {
            retire(old, retired);
        }
        if (!configuration.max_entries || bytes > configuration.budget_bytes) {
            rejected();
            return Retention::over_budget;
        }
        while (!entries.empty() &&
            (entries.size() >= configuration.max_entries ||
                counters.retained_bytes > configuration.budget_bytes - bytes)) {
            const auto victim = std::ranges::min_element(entries, {}, [](const auto &item) {
                return item.second.touched;
            });
            retire(victim, retired);
            evicted();
        }
        entries.emplace(identity, Entry{std::move(value), ++clock, bytes});
        counters.retained_bytes += bytes;
        return Retention::retained;
    }
    bool Cache::remove(std::string_view scope, std::string_view key, std::type_index type) {
        std::vector<Entry> retired;
        const std::lock_guard lock(mutex);
        scope_epochs[std::string(scope)] = ++next_epoch;
        const auto it = entries.find({std::string(scope), type, std::string(key)});
        if (it == entries.end()) {
            return false;
        }
        retire(it, retired);
        return true;
    }
    void Cache::clear(std::string_view scope) {
        std::map<Key, Entry> all_retired;
        std::vector<Entry> retired;
        const std::lock_guard lock(mutex);
        if (scope.empty()) {
            epoch = ++next_epoch;
            scope_epochs.clear();
            all_retired.swap(entries);
            counters.retained_bytes = 0;
            return;
        }
        scope_epochs[std::string(scope)] = ++next_epoch;
        for (auto it = entries.begin(); it != entries.end();) {
            auto candidate = it++;
            if (std::get<0>(candidate->first) == scope) {
                retire(candidate, retired);
            }
        }
    }
    void Cache::trim_idle() {
        std::unique_lock lock(mutex, std::try_to_lock);
        if (!lock.owns_lock()) {
            return;
        }
        const auto cutoff = clock;
        auto passes = entries.size();
        while (passes--) {
            std::vector<Entry> retired;
            for (auto it = entries.begin(); it != entries.end();) {
                auto candidate = it++;
                if (candidate->second.touched <= cutoff && candidate->second.value.use_count() == 1) {
                    retire(candidate, retired);
                    evicted();
                }
            }
            if (retired.empty()) {
                break;
            }
            // 父对象必须先在锁外析构，下一轮才能观察刚变为空闲的子对象。
            lock.unlock();
            retired.clear();
            if (!lock.try_lock()) {
                return;
            }
        }
    }

    std::uint64_t Cache::scope_epoch(std::string_view scope) const {
        const auto found = scope_epochs.find(scope);
        return found == scope_epochs.end() ? epoch : found->second;
    }
    std::uint64_t Cache::generation(std::string_view scope) const {
        const std::lock_guard lock(mutex);
        return scope_epoch(scope);
    }
    Statistics Cache::statistics() const {
        const std::lock_guard lock(mutex);
        auto result = counters;
        result.entries = entries.size();
        return result;
    }
}
