#pragma once
#include <qcodex/asset/geometry_read_progress.hpp>
#include <chrono>
#include <string_view>

namespace qcodex::asset_readers::ff25::native {
    /// @brief 在读取协调线程节流中间通知，阶段开始和实际完成计数立即交付。
    class ReadStage final {
    public:
        ReadStage(const asset::GeometryReadProgressSink &sink,
            asset::GeometryReadPhase phase,
            std::optional<std::uint64_t> total = {},
            std::string_view current = {})
            : sink(sink), phase(phase), total(total) {
            report(0, current);
        }

        void update(std::uint64_t completed, std::string_view current = {}) {
            if (!sink || completed == last) {
                return;
            }
            const auto now = Clock::now();
            if (completed == total || now >= next) {
                report(completed, current);
            }
        }

        /// @brief 后续工作量判定后更新阶段总量，保留已经报告的完成计数。
        void set_total(std::uint64_t size) {
            total = size;
            report(last, {});
        }

    private:
        using Clock = std::chrono::steady_clock;
        void report(std::uint64_t completed, std::string_view current) {
            if (sink) {
                sink({phase, completed, total, std::string(current)});
                last = completed;
                next = Clock::now() + std::chrono::milliseconds(125);
            }
        }

        const asset::GeometryReadProgressSink &sink;
        asset::GeometryReadPhase phase;
        std::optional<std::uint64_t> total;
        std::uint64_t last = 0;
        Clock::time_point next;
    };
}
