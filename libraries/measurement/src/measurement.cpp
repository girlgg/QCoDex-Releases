#include <qcodex/measurement/scope.hpp>
#include <qcodex/measurement/infrastructure.hpp>
#include <chrono>
#include <utility>

namespace qcodex::measurement {
    namespace {
        thread_local std::shared_ptr<const Correlation> link;
        bool enter_scope() {
            if (!detail::recording.load()) {
                return false;
            }
            detail::open_scopes.fetch_add(1);
            if (!detail::recording.load()) {
                detail::open_scopes.fetch_sub(1);
                return false;
            }
            return true;
        }
        std::string hex(const std::string &value) {
            constexpr char digits[] = "0123456789abcdef";
            std::string result;
            for (unsigned char byte : value) {
                result += digits[byte >> 4];
                result += digits[byte & 15];
            }
            return result;
        }
    }
    std::atomic_bool detail::recording{false};
    std::atomic<std::uint64_t> detail::generation{0};
    std::atomic<std::uint64_t> detail::open_scopes{0};
    Correlation correlation() {
        return detail::recording.load(std::memory_order_relaxed) && link ? *link : Correlation{};
    }
    bool Association::detail_recording() {
        return detail::recording.load(std::memory_order_relaxed);
    }
    void Association::install(Correlation value) {
        previous = std::exchange(link, std::make_shared<Correlation>(std::move(value)));
        installed = true;
    }
    Association::~Association() {
        if (installed) {
            link = std::move(previous);
        }
    }
    std::string detail::correlation_text() {
        if (!link) {
            return {};
        }
        return "task=" + hex(link->task) + ";document=" + hex(link->document) +
            ";generation=" + std::to_string(link->generation) + ";frame=" + std::to_string(link->frame);
    }
    Scope::Scope(const tracy::SourceLocationData *source)
        : active(enter_scope()), zone(std::in_place, source, -1, active) {
        if (active) {
            const auto context = detail::correlation_text();
            if (!context.empty()) {
                zone->Text(context.data(), context.size());
            }
        }
    }
    Scope::~Scope() {
        zone.reset();
        if (active) {
            detail::open_scopes.fetch_sub(1);
        }
    }
    void detail::count(const char *name, Counter &counter, std::uint64_t value) {
        const std::lock_guard lock(counter.mutex);
        const auto epoch = generation.load();
        if (counter.epoch != epoch) {
            counter.epoch = epoch;
            counter.total = 0;
        }
        counter.total += value;
        TracyPlot(name, static_cast<std::int64_t>(counter.total));
    }
    void detail::sample(const char *name, std::uint64_t value) {
        TracyPlot(name, static_cast<std::int64_t>(value));
    }
    void detail::capture(bool begin) {
        const auto message = std::string(begin ? "RenderDoc begin;" : "RenderDoc end;") + correlation_text();
        TracyMessage(message.data(), message.size());
    }
    void detail::swapped(const char *name, PresentationClock &clock) {
        const auto epoch = generation.load();
        if (clock.generation != epoch) {
            clock.generation = epoch;
            clock.previous = 0;
        }
        const auto now = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
                .count());
        if (clock.previous) {
            sample(name, now - clock.previous);
        }
        clock.previous = now;
        FrameMarkNamed(name);
    }
}
