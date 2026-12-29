#include <qcodex/memory/budget.hpp>
#include <qcodex/measurement/scope.hpp>
#include <algorithm>
#include <cmath>
#include <format>
#include <map>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>
#include <Windows.h>
#include <Psapi.h>

namespace qcodex::memory {
    bool system_headroom(SystemHeadroom &output) noexcept {
        PERFORMANCE_INFORMATION data{};
        data.cb = sizeof(data);
        if (!K32GetPerformanceInfo(&data, sizeof(data))) {
            return false;
        }
        const auto free_commit = data.CommitLimit - (std::min)(data.CommitLimit, data.CommitTotal);
        output = {std::uint64_t(free_commit) * data.PageSize, std::uint64_t(data.PhysicalAvailable) * data.PageSize};
        return true;
    }

    struct Reclaimer::Callback {
        std::mutex mutex;
        std::function<void()> function;
        int order = 0;
    };
    struct State {
        Policy policy;
        std::mutex mutex, pressure_mutex;
        Statistics stats;
        std::uint64_t pending = 0;
        std::vector<std::weak_ptr<Reclaimer::Callback>> reclaimers;
        std::map<std::weak_ptr<const void>, std::weak_ptr<const void>, std::owner_less<>> owners;
        // 每个新所有者通常登记两个别名。按存活规模摊销遍历，避免连续登记时反复检查同一批活对象。
        std::size_t registrations_until_sweep = 256;

        /// @brief 持有 mutex 时清理失效的弱键。资源退账仍由最后一份租约负责。
        void sweep_owners() {
            QCODEX_MEASURE_SCOPE(Memory::SweepOwners);
            QCODEX_MEASURE_COUNT(Memory::OwnerKeysVisited, owners.size());
            const auto removed = std::erase_if(owners, [](const auto &item) {
                return item.first.expired() && item.second.expired();
            });
            QCODEX_MEASURE_COUNT(Memory::OwnerKeysRemoved, removed);
            registrations_until_sweep = (std::max)(std::size_t{256}, owners.size() / 2);
        }
    };
    Commitment::Commitment(std::shared_ptr<State> owner) : state(std::move(owner)) {}
    Commitment::~Commitment() {
        adjust(0);
    }
    bool Commitment::adjust(std::uint64_t bytes, std::uint64_t margin) {
        const std::lock_guard lock(state->mutex);
        const auto others = state->pending - pending;
        if (bytes) {
            SystemHeadroom room;
            if (!system_headroom(room)) {
                QCODEX_MEASURE_COUNT(Memory::CommitmentSampleFailure, 1);
                return false;
            }
            const auto available = (std::min)(room.physical, room.commit);
            if (margin > available || bytes > available - margin) {
                QCODEX_MEASURE_QUEUE(Memory::InsufficientHeadroom, available);
                return false;
            }
            if (others > available - margin - bytes) {
                QCODEX_MEASURE_QUEUE(Memory::CompetingCommitments, others);
                return false;
            }
        }
        pending = bytes;
        state->pending = others + bytes;
        QCODEX_MEASURE_QUEUE(Memory::PendingBytes, state->pending);
        return true;
    }
    std::shared_ptr<Commitment> Budget::commitment() const {
        return std::shared_ptr<Commitment>(new Commitment(state));
    }
    struct Lease::Account {
        std::shared_ptr<State> state;
        std::uint64_t bytes = 0, observed = 0;
        bool estimated = false, resource = false;
        ~Account() {
            const std::lock_guard lock(state->mutex);
            state->stats.reserved -= bytes;
            if (resource) {
                state->stats.resource_bytes -= bytes;
            }
            (estimated ? state->stats.estimated : state->stats.used) -= observed;
            QCODEX_MEASURE_QUEUE(Memory::ReservedBytes, state->stats.reserved);
            QCODEX_MEASURE_QUEUE(Memory::UsedBytes, state->stats.used);
            QCODEX_MEASURE_QUEUE(Memory::EstimatedBytes, state->stats.estimated);
        }
    };
    Lease::Lease() = default;
    Lease::Lease(std::unique_ptr<Account> value) : account(std::move(value)) {}
    Lease::~Lease() = default;
    Lease::Lease(Lease &&) noexcept = default;
    Lease &Lease::operator=(Lease &&) noexcept = default;
    Lease::operator bool() const {
        return bool(account);
    }
    std::uint64_t Lease::bytes() const {
        return account ? account->bytes : 0;
    }
    void Lease::retain() {
        if (account && !account->resource) {
            const std::lock_guard lock(account->state->mutex);
            account->resource = true;
            account->state->stats.resource_bytes += account->bytes;
        }
    }
    void Lease::observe(std::uint64_t bytes, bool estimated) {
        if (!account) {
            return;
        }
        const std::lock_guard lock(account->state->mutex);
        auto &stats = account->state->stats;
        (account->estimated ? stats.estimated : stats.used) -= account->observed;
        account->observed = bytes;
        account->estimated = estimated;
        (estimated ? stats.estimated : stats.used) += bytes;
        stats.peak = std::max(stats.peak, std::max(stats.reserved, stats.used + stats.estimated));
        QCODEX_MEASURE_QUEUE(Memory::UsedBytes, stats.used);
        QCODEX_MEASURE_QUEUE(Memory::EstimatedBytes, stats.estimated);
    }
    void Lease::shrink(std::uint64_t bytes) {
        if (!account || bytes >= account->bytes) {
            return;
        }
        const std::lock_guard lock(account->state->mutex);
        account->state->stats.reserved -= account->bytes - bytes;
        if (account->resource) {
            account->state->stats.resource_bytes -= account->bytes - bytes;
        }
        account->bytes = bytes;
        QCODEX_MEASURE_QUEUE(Memory::ReservedBytes, account->state->stats.reserved);
    }
    Reclaimer::Reclaimer(std::shared_ptr<Callback> value) : callback(std::move(value)) {}
    Reclaimer::~Reclaimer() {
        if (callback) {
            const std::lock_guard lock(callback->mutex);
            callback->function = {};
        }
    }
    Reclaimer::Reclaimer(Reclaimer &&) noexcept = default;
    Reclaimer &Reclaimer::operator=(Reclaimer &&other) noexcept {
        if (this != &other) {
            Reclaimer old(std::move(*this));
            callback = std::move(other.callback);
        }
        return *this;
    }
    Budget::Budget(Configuration configuration) : state(std::make_shared<State>()) {
        constexpr auto gib = std::uint64_t{1} << 30;
        if (!std::isfinite(configuration.gpu_budget_gib) || configuration.gpu_budget_gib < 0 ||
            configuration.gpu_budget_gib > 16384) {
            throw std::invalid_argument("Invalid GPU memory configuration");
        }
        auto &p = state->policy;
        p.gpu = static_cast<std::uint64_t>(configuration.gpu_budget_gib * gib);
        MEMORYSTATUSEX physical{};
        physical.dwLength = sizeof(physical);
        const auto installed = GlobalMemoryStatusEx(&physical) ? physical.ullTotalPhys : 8 * gib;
        // 缓存保留和在途工作分别取软目标，不能据此拒绝单个合法大来源。
        p.cache = std::clamp<std::uint64_t>(installed / 16, 64 * 1024 * 1024, gib);
        p.in_flight = std::clamp<std::uint64_t>(installed / 8, 256 * 1024 * 1024, 2 * gib);
        p.cache_entries = std::max<std::size_t>(1, p.cache / (32 * 1024));
        p.idle_connections = std::max<std::size_t>(1, std::thread::hardware_concurrency());
    }
    const Policy &Budget::policy() const {
        return state->policy;
    }
    Statistics Budget::statistics() const {
        const std::lock_guard lock(state->mutex);
        auto result = state->stats;
        result.workspace_bytes = result.reserved - result.resource_bytes;
        PROCESS_MEMORY_COUNTERS_EX counters{};
        counters.cb = sizeof(counters);
        if (K32GetProcessMemoryInfo(
                GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&counters), sizeof(counters))) {
            result.process_working_set = counters.WorkingSetSize;
            result.process_private = counters.PrivateUsage;
            result.process_peak_working_set = counters.PeakWorkingSetSize;
        }
        return result;
    }
    bool Budget::reserve(std::uint64_t bytes, Lease &output, diagnostics::Failure &) {
        auto account = std::make_unique<Lease::Account>();
        account->state = state;
        {
            const std::lock_guard lock(state->mutex);
            account->bytes = bytes;
            state->stats.reserved += bytes;
            state->stats.peak = std::max(state->stats.peak, state->stats.reserved);
            QCODEX_MEASURE_QUEUE(Memory::ReservedBytes, state->stats.reserved);
            QCODEX_MEASURE_QUEUE(Memory::PeakBytes, state->stats.peak);
        }
        output = Lease(std::move(account));
        return true;
    }

    bool Budget::grow(Lease &lease, std::uint64_t bytes, diagnostics::Failure &failure) {
        if (!lease.account) {
            return reserve(bytes, lease, failure);
        }
        if (lease.account->state != state) {
            failure = {"memory_budget_mismatch", "Resource lease belongs to another CPU budget"};
            return false;
        }
        if (bytes <= lease.bytes()) {
            return true;
        }
        Lease extra;
        if (!reserve(bytes - lease.bytes(), extra, failure)) {
            return false;
        }
        const std::lock_guard lock(state->mutex);
        if (lease.account->resource) {
            state->stats.resource_bytes += extra.account->bytes;
        }
        lease.account->bytes += extra.account->bytes;
        extra.account->bytes = 0;
        return true;
    }
    Reclaimer Budget::reclaimer(std::function<void()> function, int order) {
        auto callback = std::make_shared<Reclaimer::Callback>();
        callback->function = std::move(function);
        callback->order = order;
        const std::lock_guard lock(state->mutex);
        state->reclaimers.push_back(callback);
        return Reclaimer(std::move(callback));
    }
    void Budget::reclaim() {
        const std::unique_lock pressure_lock(state->pressure_mutex, std::try_to_lock);
        if (!pressure_lock.owns_lock()) {
            return;
        }
        QCODEX_MEASURE_SCOPE(Memory::Reclaim);
        std::vector<std::shared_ptr<Reclaimer::Callback>> callbacks;
        std::uint64_t before;
        {
            const std::lock_guard lock(state->mutex);
            ++state->stats.pressure;
            before = state->stats.reserved;
            std::erase_if(state->reclaimers, [](const auto &value) {
                return value.expired();
            });
            for (const auto &value : state->reclaimers) {
                if (auto callback = value.lock()) {
                    callbacks.push_back(std::move(callback));
                }
            }
        }
        std::ranges::stable_sort(callbacks, {}, [](const auto &value) {
            return value->order;
        });
        for (const auto &callback : callbacks) {
            const std::lock_guard lock(callback->mutex);
            if (callback->function) {
                callback->function();
            }
        }
        const std::lock_guard lock(state->mutex);
        state->sweep_owners();
        const auto reclaimed = before > state->stats.reserved ? before - state->stats.reserved : 0;
        state->stats.reclaimed += reclaimed;
        QCODEX_MEASURE_COUNT(Memory::ReclaimedBytes, reclaimed);
    }
    std::shared_ptr<const void> Budget::own(
        std::shared_ptr<const void> value, std::uint64_t bytes, diagnostics::Failure &failure, Lease *preparation) {
        {
            const std::lock_guard lock(state->mutex);
            if (const auto found = state->owners.find(value); found != state->owners.end()) {
                if (auto owner = found->second.lock()) {
                    QCODEX_MEASURE_COUNT(Memory::OwnersReused, 1);
                    return std::shared_ptr<const void>(std::move(owner), value.get());
                }
            }
        }
        struct Owned {
            Lease charge;
            std::shared_ptr<const void> value;
        };
        Lease charge;
        if (preparation) {
            if (!preparation->account || preparation->account->state != state) {
                failure = {"invalid_memory_reservation", "Preparation belongs to a different CPU budget"};
                return {};
            }
            if (!grow(*preparation, bytes, failure)) {
                return {};
            }
            charge = std::move(*preparation);
            charge.shrink(bytes);
        } else if (!reserve(bytes, charge, failure)) {
            return {};
        }
        charge.observe(bytes, true);
        {
            const std::lock_guard lock(state->mutex);
            if (!charge.account->resource) {
                charge.account->resource = true;
                state->stats.resource_bytes += charge.account->bytes;
            }
        }
        auto owner = std::make_shared<Owned>(std::move(charge), value);
        const std::lock_guard lock(state->mutex);
        // 两个首次登记竞争时只发布一个拥有者；多余租约在锁外随局部对象释放。
        auto &registered = state->owners[value];
        if (auto existing = registered.lock()) {
            return std::shared_ptr<const void>(std::move(existing), value.get());
        }
        registered = owner;
        state->owners[owner] = owner;
        QCODEX_MEASURE_COUNT(Memory::OwnersRegistered, 1);
        if (--state->registrations_until_sweep == 0) {
            state->sweep_owners();
        }
        return std::shared_ptr<const void>(std::move(owner), value.get());
    }
}
