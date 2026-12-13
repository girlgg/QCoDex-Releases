#include <qcodex/cli/commands.hpp>
#include "../output.hpp"
#include <qcodex/renderdoc/capture.hpp>
#include <qcodex/renderdoc/replay.hpp>
#include <qcodex/measurement/measurement.hpp>
#include <qcodex/io/path.hpp>
#include <charconv>
#include <ostream>
#include <set>

namespace qcodex::cli {
    /** @brief CPU 成本、实际进程占用与独立缓存索引观察，不把缓存估计重复加到账本。 */
    struct MemoryStatus {
        memory::Statistics memory;
        cache::Statistics cache;
    };
    CommandLine parse_diagnostics(std::span<const std::string_view> args) {
        CommandLine command{Command::diagnostics, {}};
        auto &out = command.diagnostics();
        out.operation = args.front() == "memory-status" ? DiagnosticOperation::memory_status
            : args.front() == "renderdoc-replay"        ? DiagnosticOperation::replay
            : args.front() == "measurement-start"       ? DiagnosticOperation::measurement_start
            : args.front() == "measurement-stop"        ? DiagnosticOperation::measurement_stop
            : args.front() == "measurement-report"      ? DiagnosticOperation::measurement_report
            : args.front() == "layout-package-check"    ? DiagnosticOperation::layout_package_check
                                                        : DiagnosticOperation::renderdoc_status;
        const auto invalid = []() {
            return CommandLine{Command::invalid, "Invalid diagnostic option or missing value"};
        };
        std::set<std::string_view> seen;
        for (std::size_t n = 1; n < args.size(); ++n) {
            const auto key = args[n];
            if (!seen.insert(key).second) {
                return invalid();
            }
            if (key == "--reclaim" && out.operation == DiagnosticOperation::memory_status) {
                out.reclaim = true;
                continue;
            }
            if (++n == args.size() || args[n].empty()) {
                return invalid();
            }
            const auto value = args[n];
            if (key == "--label" && out.operation == DiagnosticOperation::measurement_start) {
                out.label = value;
                continue;
            }
            std::filesystem::path *path = nullptr;
            if (out.operation == DiagnosticOperation::layout_package_check && key == "--directory") {
                path = &out.layout_package;
            }
            if (out.operation == DiagnosticOperation::replay) {
                if (key == "--installation") {
                    path = &out.installation;
                } else if (key == "--capture") {
                    path = &out.capture;
                } else if (key == "--output-directory") {
                    path = &out.output;
                }
            }
            if (out.operation == DiagnosticOperation::measurement_start) {
                if (key == "--output-directory") {
                    path = &out.output;
                } else if (key == "--tools") {
                    path = &out.tools;
                }
            }
            if (path) {
                std::filesystem::path decoded;
                if (diagnostics::Failure decoded_input_failure;
                    !io::decode_path(value, decoded, decoded_input_failure)) {
                    return invalid_arguments(decoded_input_failure);
                }
                *path = std::move(decoded);
                continue;
            }
            if (out.operation == DiagnosticOperation::replay &&
                (key == "--event" || key == "--limit" || key == "--timeout-ms")) {
                std::uint32_t number = 0;
                const auto parsed = std::from_chars(value.data(), value.data() + value.size(), number);
                if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size() || !number) {
                    return invalid();
                }
                if (key == "--event") {
                    out.event = number;
                } else if (key == "--limit" && number <= 10000) {
                    out.limit = number;
                } else if (key == "--timeout-ms" && number >= 1000 && number <= 600000) {
                    out.timeout_ms = number;
                } else {
                    return invalid();
                }
                continue;
            }
            return invalid();
        }
        if (out.operation == DiagnosticOperation::replay &&
            (out.installation.empty() || out.capture.empty() || out.output.empty())) {
            return invalid();
        }
        if (out.operation == DiagnosticOperation::measurement_start && out.output.empty()) {
            return invalid();
        }
        if (out.operation == DiagnosticOperation::layout_package_check && out.layout_package.empty()) {
            return invalid();
        }
        return command;
    }
    int run_diagnostics(
        const DiagnosticServices &services, const DiagnosticArguments &request, TerminalIO io, std::stop_token stop) {
        auto &output = io.output;
        auto &errors = io.errors;
        auto &measurement = services.sessions.measurement;
        std::string result = "null";
        bool success = true;
        const auto write_result = [&](std::string_view text, bool succeeded) {
            diagnostics::Failure failure;
            if (!write_json(output, glz::raw_json_view{text}, failure)) {
                return report_failure(errors, failure);
            }
            return succeeded ? 0 : 1;
        };
        switch (request.operation) {
        case DiagnosticOperation::layout_package_check: {
            diagnostics::Failure failure;
            if (!application::check_fastfile_layout_package(request.layout_package, result, failure)) {
                return report_failure(errors, failure);
            }
            break;
        }
        case DiagnosticOperation::memory_status: {
            diagnostics::Failure failure;
            if (!services.memory) {
                return report_failure(errors, {"memory_budget_unavailable", "Runtime memory account is unavailable"});
            }
            if (request.reclaim) {
                services.memory->reclaim();
            }
            return write_json(output,
                       MemoryStatus{services.memory->statistics(),
                           services.cache ? services.cache->statistics() : cache::Statistics{}},
                       failure)
                ? 0
                : report_failure(errors, failure);
        }
        case DiagnosticOperation::renderdoc_status: {
            diagnostics::Failure failure;
            if (!application::capture_status(services.sessions, result, failure)) {
                return report_failure(errors, failure);
            }
            break;
        }
        case DiagnosticOperation::replay: {
            renderdoc::ReplayRequest replay{request.installation,
                request.capture,
                request.output,
                request.event,
                request.limit,
                request.timeout_ms};
            qcodex::renderdoc::ReplayReport value_input_value;
            if (diagnostics::Failure value_input_failure;
                !renderdoc::replay(replay, value_input_value, value_input_failure, stop)) {
                return report_failure(errors, value_input_failure);
            }
            auto value = std::move(value_input_value);
            return write_result(value.result_json, value.success);
        }
        case DiagnosticOperation::measurement_start: {
            if (diagnostics::Failure failure; !application::start_measurement(
                    services.sessions, {request.label, request.output, request.tools}, result, failure)) {
                return report_failure(errors, failure);
            }
            break;
        }
        case DiagnosticOperation::measurement_stop: {
            diagnostics::Failure failure;
            success = application::stop_measurement(measurement, result, failure);
            break;
        }
        case DiagnosticOperation::measurement_report: {
            diagnostics::Failure failure;
            success = application::write_measurement(measurement, result, failure);
            break;
        }
        }
        return write_result(result, success);
    }
} // namespace qcodex::cli
