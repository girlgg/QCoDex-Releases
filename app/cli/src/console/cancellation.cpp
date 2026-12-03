#include "console/cancellation.hpp"
#include <qcodex/io/error.hpp>
#include <utility>
#include <ostream>
#include <mutex>
#include <qcodex/localization/message.hpp>
#include <Windows.h>

namespace qcodex::cli {
    namespace {
        std::stop_source interrupted;
        BOOL WINAPI console_handler(DWORD event) {
            if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT) {
                return FALSE;
            }
            interrupted.request_stop();
            return TRUE;
        }
    } // namespace
    bool ConsoleCancellation::initialize(diagnostics::Failure &failure, std::stop_token parent) {
        if (!SetConsoleCtrlHandler(console_handler, TRUE)) {
            const std::error_code error(static_cast<int>(GetLastError()), std::system_category());
            failure = {"io_error", io::error_message(error), diagnostics::FailureKind::error, error};
            return false;
        }
        registered = true;
        auto source = this->source;
        this->parent = std::make_unique<std::stop_callback<std::function<void()>>>(parent, [source]() mutable {
            source.request_stop();
        });
        this->console =
            std::make_unique<std::stop_callback<std::function<void()>>>(interrupted.get_token(), [source]() mutable {
            source.request_stop();
        });
        return true;
    }
    ConsoleCancellation::~ConsoleCancellation() {
        if (registered) {
            SetConsoleCtrlHandler(console_handler, FALSE);
        }
    }
    std::stop_token ConsoleCancellation::token() const {
        return this->source.get_token();
    }
    catalog::CatalogProgressSink catalog_progress(std::ostream &output) {
        struct Writer {
            std::mutex mutex;
            std::string phase;
            std::chrono::steady_clock::time_point reported;
        };
        auto writer = std::make_shared<Writer>();
        return [writer, &output](const catalog::CatalogProgress &value) {
            const auto now = std::chrono::steady_clock::now();
            const std::lock_guard lock(writer->mutex);
            if (writer->phase == value.phase && now - writer->reported < std::chrono::milliseconds(100) &&
                (!value.total || value.completed != value.total)) {
                return;
            }
            writer->phase = value.phase;
            writer->reported = now;
            output << "catalog " << value.phase << ' ' << value.completed << '/'
                   << (value.total ? std::to_string(*value.total) : "?") << " items " << value.current << '\n';
        };
    }
    void wait_for_task(jobs::TaskView task, std::stop_token stop, std::ostream &progress) {
        const std::stop_callback cancelled(stop, [task] {
            task.cancel();
        });
        std::string phase;
        std::uint64_t completed = UINT64_MAX;
        std::optional<std::uint64_t> total;
        const auto report = [&] {
            const auto snapshot = task.snapshot();
            const auto &value = snapshot.progress;
            if (value.stage_id.empty()) {
                return;
            }
            if (phase == value.stage_id && completed == value.completed && total == value.total) {
                return;
            }
            phase = value.stage_id;
            completed = value.completed;
            total = value.total;
            progress << "task " << snapshot.id << ' ' << phase << ' ' << completed << '/'
                     << (total ? std::to_string(*total) : "?") << ' ' << value.unit << ' '
                     << localization::render(value.detail) << '\n';
        };
        while (!task.wait_for(std::chrono::milliseconds(100))) {
            report();
        }
        report();
    }
} // namespace qcodex::cli
