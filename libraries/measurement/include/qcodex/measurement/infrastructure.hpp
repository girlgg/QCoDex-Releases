#pragma once
#include <qcodex/measurement/scope.hpp>

namespace qcodex::measurement::detail {
    /** @brief 单个实际窗口的换帧基准；每次会话首帧只建立基准。 */
    struct PresentationClock {
        std::uint64_t generation = 0, previous = 0;
    };
    void swapped(const char *, PresentationClock &);
}
#define QCODEX_MEASURE_FRAME_SWAPPED(name, clock) \
    do { \
        if (::qcodex::measurement::detail::recording.load(std::memory_order_relaxed)) { \
            ::qcodex::measurement::detail::swapped(#name, clock); \
        } \
    } while (false)
