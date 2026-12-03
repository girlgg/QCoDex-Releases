#pragma once
#include <tracy/Tracy.hpp>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

namespace qcodex::measurement {
    /** @brief 真实执行段关联的任务、文档、请求代次和帧号。 */
    struct Correlation {
        std::string task, document;
        std::uint64_t generation = 0, frame = 0;
    };
    Correlation correlation();
    /** @brief 当前线程同步执行段的关联；不得跨协程暂停点持有。 */
    class Association final {
    public:
        template<class Prepare> explicit Association(Prepare &&prepare) {
            if (detail_recording()) {
                install(prepare());
            }
        }
        ~Association();
        Association(const Association &) = delete;
        Association &operator=(const Association &) = delete;

    private:
        static bool detail_recording();
        void install(Correlation);
        std::shared_ptr<const Correlation> previous;
        bool installed = false;
    };
    namespace detail {
        extern std::atomic_bool recording;
        extern std::atomic<std::uint64_t> generation;
        extern std::atomic<std::uint64_t> open_scopes;
        /** @brief 每个固定计数埋点的累加 Plot 状态；新采集代次清零。 */
        struct Counter {
            std::mutex mutex;
            std::uint64_t epoch = 0, total = 0;
        };
        void count(const char *, Counter &, std::uint64_t);
        void sample(const char *, std::uint64_t);
        void capture(bool);
        std::string correlation_text();
    }
    /** @brief Tracy RAII CPU elapsed 区间，嵌套与提前返回由官方客户端维护。 */
    class Scope final {
    public:
        explicit Scope(const tracy::SourceLocationData *);
        ~Scope();
        Scope(const Scope &) = delete;
        Scope &operator=(const Scope &) = delete;

    private:
        bool active;
        std::optional<tracy::ScopedZone> zone;
    };
}
#define QCODEX_MEASURE_JOIN_I(a, b) a##b
#define QCODEX_MEASURE_JOIN(a, b) QCODEX_MEASURE_JOIN_I(a, b)
#define QCODEX_MEASURE_SCOPE_I(name, color, n) \
    static constexpr tracy::SourceLocationData QCODEX_MEASURE_JOIN(qcodex_event_, n){ \
        #name, __FUNCTION__, __FILE__, __LINE__, color}; \
    ::qcodex::measurement::Scope QCODEX_MEASURE_JOIN(qcodex_measure_, n)(&QCODEX_MEASURE_JOIN(qcodex_event_, n))
#define QCODEX_MEASURE_SCOPE(name) QCODEX_MEASURE_SCOPE_I(name, 0, __COUNTER__)
#define QCODEX_MEASURE_WAIT(name) QCODEX_MEASURE_SCOPE_I(name, 0xe6aa30, __COUNTER__)
#define QCODEX_MEASURE_COUNT(name, value) \
    do { \
        if (::qcodex::measurement::detail::recording.load(std::memory_order_relaxed)) { \
            static ::qcodex::measurement::detail::Counter counter; \
            ::qcodex::measurement::detail::count(#name, counter, static_cast<std::uint64_t>(value)); \
        } \
    } while (false)
#define QCODEX_MEASURE_QUEUE(name, value) \
    do { \
        if (::qcodex::measurement::detail::recording.load(std::memory_order_relaxed)) { \
            ::qcodex::measurement::detail::sample(#name, static_cast<std::uint64_t>(value)); \
        } \
    } while (false)
#define QCODEX_MEASURE_CAPTURE(begin) \
    do { \
        if (::qcodex::measurement::detail::recording.load(std::memory_order_relaxed)) { \
            ::qcodex::measurement::detail::capture(begin); \
        } \
    } while (false)
