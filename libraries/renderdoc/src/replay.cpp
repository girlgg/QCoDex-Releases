#include <qcodex/io/error.hpp>
#include <qcodex/io/read_only_file.hpp>
#include <qcodex/renderdoc/replay.hpp>
#include <qcodex/serialization/json.hpp>
#include <qcodex/io/path.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <Windows.h>
#include <algorithm>
#include <map>
#include <vector>
#include <chrono>
#include <span>
#include <cwchar>

namespace qcodex::renderdoc {
    /// @brief 内嵌 Python 回放脚本的请求；event 缺省时由脚本选择已有绘制事件。
    struct ReplayParameters {
        std::string capture;
        std::optional<std::uint32_t> event;
        std::uint32_t limit = 512;
        std::string output;
    };
    /// @brief 独立回放沙箱的 RenderDoc UI 配置，沿用外部应用的字段名。
    struct ReplayUiConfiguration {
        bool Analytics_TotalOptOut = true;
        bool CheckUpdate_AllowChecks = false;
        bool Tips_HasSeenFirst = true;
        int rdocConfigData = 1;
    };
    struct ReplayRuntime {
        std::string python, architecture, module, renderdoc, host;
    };
    struct ReplayPipeline {
        std::uint32_t eventId = 0;
        std::vector<glz::raw_json> shaders;
    };
    /// @brief 外部脚本发布信封的核验投影；完整报告保留在发布文件中。
    struct ReplaySummary {
        std::string schema, status, capture, code, message;
        ReplayRuntime runtime;
        std::uint64_t actionCount = 0, textureCount = 0;
        std::vector<glz::raw_json> actions, textures;
        bool actionsTruncated = false, texturesTruncated = false;
        ReplayPipeline pipeline;
    };
    struct PublishedReplay {
        std::uint64_t actionCount = 0;
        std::string path;
        ReplayRuntime runtime;
        std::string stopAfterPublication;
        std::uint64_t textureCount = 0;
        std::uint32_t exitCode = 0;
    };
    struct ReplayWriteOptions : serialization::JsonWriteOptions {
        constexpr ReplayWriteOptions() {
            skip_null_members = true;
            prettify = true;
        }
    };
    struct ReplayReadOptions : serialization::JsonReadOptions {
        constexpr ReplayReadOptions() {
            error_on_missing_keys = false;
        }
    };
    namespace {
        diagnostics::Failure failure(std::string code, localization::Text message) {
            return {std::move(code), std::move(message)};
        }
        bool system_failure(std::string code,
            std::string operation,
            diagnostics::Failure &output,
            DWORD native_error = GetLastError()) {
            const std::error_code error(static_cast<int>(native_error), std::system_category());
            output = {std::move(code), operation + ": " + error.message(), diagnostics::FailureKind::error, error};
            return false;
        }
        bool deployed_script(std::filesystem::path &output, diagnostics::Failure &issue) {
            std::vector<wchar_t> path(32768);
            const auto length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
            if (!length || length >= path.size()) {
                return system_failure("replay_unavailable", "Locate deployed replay module", issue);
            }
            output = std::filesystem::path(std::wstring(path.data(), length)).parent_path() / L"diagnostics" /
                L"renderdoc-replay.py";
            return true;
        }
        struct Handle {
            HANDLE value = nullptr;
            ~Handle() {
                if (value && value != INVALID_HANDLE_VALUE) {
                    CloseHandle(value);
                }
            }
        };
        std::wstring quote(const std::filesystem::path &path) {
            std::wstring result = L"\"";
            std::size_t slashes = 0;
            for (const auto value : path.wstring()) {
                if (value == L'\\') {
                    ++slashes;
                    continue;
                }
                result.append(slashes * (value == L'"' ? 2 : 1), L'\\');
                slashes = 0;
                if (value == L'"') {
                    result += L'\\';
                }
                result += value;
            }
            result.append(slashes * 2, L'\\');
            return result + L'"';
        }
        template<class T>
        bool write(const std::filesystem::path &path, const T &value, diagnostics::Failure &operation_failure) {
            std::string bytes;
            if (const auto error = glz::write<ReplayWriteOptions{}>(value, bytes)) {
                operation_failure = failure("invalid_replay_request", glz::format_error(error, bytes));
                return false;
            }
            return io::publish_new_atomically(
                path, [&](const io::StreamWriter &output, diagnostics::Failure &stream_failure) -> bool {
                return output(std::as_bytes(std::span(bytes)), stream_failure);
            }, operation_failure);
        }
    } // namespace
    bool replay(const ReplayRequest &request,
        ReplayReport &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token stop) {
        std::error_code executable_error;
        std::filesystem::path executable =
            std::filesystem::absolute(request.installation / L"qrenderdoc.exe", executable_error);
        if (executable_error) {
            operation_failure = diagnostics::Failure{
                "io_error", io::error_message(executable_error), diagnostics::FailureKind::error, executable_error};
            return false;
        }
        operation_output = {};
        if (stop.stop_requested()) {
            operation_failure = {"cancelled", "Replay cancelled before launch", diagnostics::FailureKind::cancelled};
            return false;
        }
        std::filesystem::path script;
        if (!deployed_script(script, operation_failure)) {
            return false;
        }
        std::error_code file_error;
        for (const auto &path : {executable, script, request.capture}) {
            if (!std::filesystem::is_regular_file(path, file_error)) {
                operation_failure = {"replay_unavailable", "Replay input or deployed tool is absent: " + path.string()};
                return false;
            }
            if (file_error) {
                operation_failure = {
                    "io_error", io::error_message(file_error), diagnostics::FailureKind::error, file_error};
                return false;
            }
        }
        std::error_code output_error;
        std::filesystem::path output = std::filesystem::absolute(request.output_directory, output_error);
        if (output_error) {
            operation_failure = diagnostics::Failure{
                "io_error", io::error_message(output_error), diagnostics::FailureKind::error, output_error};
            return false;
        }
        std::error_code create_output_error;
        bool created_output = std::filesystem::create_directory(output, create_output_error);
        if (create_output_error) {
            operation_failure = diagnostics::Failure{"io_error",
                io::error_message(create_output_error),
                diagnostics::FailureKind::error,
                create_output_error};
            return false;
        }
        if (!created_output) {
            operation_failure = failure("output_exists", "Replay requires a new output directory");
            return false;
        }
        std::error_code directory_created;
        std::filesystem::create_directories(output / L"appdata" / L"qrenderdoc", directory_created);
        if (directory_created) {
            operation_failure = diagnostics::Failure{
                "io_error", io::error_message(directory_created), diagnostics::FailureKind::error, directory_created};
            return false;
        }

        std::error_code local_appdata_error;
        std::filesystem::create_directory(output / L"localappdata", local_appdata_error);
        if (local_appdata_error) {
            operation_failure = diagnostics::Failure{"io_error",
                io::error_message(local_appdata_error),
                diagnostics::FailureKind::error,
                local_appdata_error};
            return false;
        }

        std::error_code temporary_directory_error;
        std::filesystem::create_directory(output / L"temp", temporary_directory_error);
        if (temporary_directory_error) {
            operation_failure = diagnostics::Failure{"io_error",
                io::error_message(temporary_directory_error),
                diagnostics::FailureKind::error,
                temporary_directory_error};
            return false;
        }

        if (!write(output / L"appdata" / L"qrenderdoc" / L"UI.config", ReplayUiConfiguration{}, operation_failure)) {
            return false;
        }

        std::error_code capture_path_error;
        std::filesystem::path capture_path = std::filesystem::absolute(request.capture, capture_path_error);
        if (capture_path_error) {
            operation_failure = diagnostics::Failure{
                "io_error", io::error_message(capture_path_error), diagnostics::FailureKind::error, capture_path_error};
            return false;
        }
        std::string capture_utf8;
        if (!io::encode_path(capture_path, capture_utf8, operation_failure)) {
            return false;
        }
        std::string summary_utf8;
        if (!io::encode_path(output / L"summary.json", summary_utf8, operation_failure)) {
            return false;
        }
        const ReplayParameters parameters{
            std::move(capture_utf8), request.event, request.limit, std::move(summary_utf8)};
        if (!write(output / L"request.json", parameters, operation_failure)) {
            return false;
        }

        struct Less {
            bool operator()(const std::wstring &a, const std::wstring &b) const {
                return _wcsicmp(a.c_str(), b.c_str()) < 0;
            }
        };
        std::map<std::wstring, std::wstring, Less> environment;
        auto *inherited = GetEnvironmentStringsW();
        if (!inherited) {
            operation_failure = failure("replay_launch_failed", "Could not read the process environment");
            return false;
        }
        for (auto *entry = inherited; *entry; entry += std::wcslen(entry) + 1) {
            const std::wstring value = entry;
            const auto split = value.find(L'=', value.starts_with(L'=') ? 1 : 0);
            if (split != std::wstring::npos) {
                environment[value.substr(0, split)] = value.substr(split + 1);
            }
        }
        FreeEnvironmentStringsW(inherited);
        environment[L"APPDATA"] = (output / L"appdata").wstring();
        environment[L"LOCALAPPDATA"] = (output / L"localappdata").wstring();
        environment[L"TEMP"] = (output / L"temp").wstring();
        environment[L"TMP"] = (output / L"temp").wstring();
        environment[L"QCODEX_RENDERDOC_REPLAY_REQUEST"] = (output / L"request.json").wstring();
        for (const auto *key : {L"PYTHONHOME",
                 L"PYTHONPATH",
                 L"QT_PLUGIN_PATH",
                 L"ENABLE_VULKAN_RENDERDOC_CAPTURE",
                 L"VK_ADD_IMPLICIT_LAYER_PATH"}) {
            environment.erase(key);
        }
        std::vector<wchar_t> block;
        for (const auto &[key, value] : environment) {
            const auto line = key + L"=" + value;
            block.insert(block.end(), line.begin(), line.end());
            block.push_back(0);
        }
        block.push_back(0);
        auto command = quote(executable) + L" --python " + quote(script);
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        startup.dwFlags = STARTF_USESHOWWINDOW;
        startup.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION process{};
        if (!CreateProcessW(executable.c_str(),
                command.data(),
                nullptr,
                nullptr,
                FALSE,
                CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW,
                block.data(),
                output.c_str(),
                &startup,
                &process)) {
            return system_failure(
                "replay_launch_failed", "Start selected RenderDoc embedded Python host", operation_failure);
        }
        Handle process_handle{process.hProcess}, thread_handle{process.hThread};
        const auto started = std::chrono::steady_clock::now();
        std::string stopped;
        for (;;) {
            const auto wait = WaitForSingleObject(process_handle.value, 20);
            if (wait == WAIT_OBJECT_0) {
                break;
            }
            if (wait == WAIT_FAILED) {
                const auto error = GetLastError();
                TerminateProcess(process_handle.value, 1);
                WaitForSingleObject(process_handle.value, INFINITE);
                return system_failure("replay_wait_failed", "Wait for replay process", operation_failure, error);
            }
            if (wait != WAIT_TIMEOUT) {
                TerminateProcess(process_handle.value, 1);
                WaitForSingleObject(process_handle.value, INFINITE);
                operation_failure =
                    failure("replay_wait_failed", "Unexpected process wait status: " + std::to_string(wait));
                return false;
            }
            const bool timed_out =
                std::chrono::steady_clock::now() - started > std::chrono::milliseconds(request.timeout_ms);
            const bool cancelled = stop.stop_requested();
            if (cancelled || timed_out) {
                // A process may exit between the timeout and termination. Always obtain
                // its real exit code and inspect any already atomically published report.
                if (!TerminateProcess(process_handle.value, cancelled ? 130 : 124) &&
                    WaitForSingleObject(process_handle.value, 0) != WAIT_OBJECT_0) {
                    return system_failure(
                        "replay_stop_failed", "Stop replay process; retain output directory", operation_failure);
                }
                if (WaitForSingleObject(process_handle.value, 10000) != WAIT_OBJECT_0) {
                    return system_failure("replay_stop_failed", "Wait for stopped replay process", operation_failure);
                }
                stopped = cancelled ? "cancelled" : "timeout";
                break;
            }
        }
        DWORD exit_code = 0;
        if (!GetExitCodeProcess(process_handle.value, &exit_code)) {
            return system_failure("replay_exit_failed", "Read replay process exit status", operation_failure);
        }
        io::ReadOnlyFile opened_value;
        if (diagnostics::Failure opened_failure;
            !io::ReadOnlyFile::open(output / L"summary.json", opened_value, opened_failure)) {
            auto issue = opened_failure;
            issue.code = stopped.empty() ? "replay_report_missing" : stopped;
            issue.message =
                "Replay produced no readable report (exit " + std::to_string(exit_code) + "): " + output.string();
            issue.kind = stopped == "cancelled" ? diagnostics::FailureKind::cancelled : diagnostics::FailureKind::error;
            operation_failure = issue;
            return false;
        }
        auto stream = std::move(opened_value);
        const auto size = stream.opened_observation().size;
        if (size > SIZE_MAX) {
            operation_failure = failure("resource_limit", "Replay summary exceeds addressable memory");
            return false;
        }
        std::vector<std::byte> bytes;
        if (!stream.read_bytes(0, std::size_t(size), bytes, operation_failure)) {
            return false;
        }
        if (!stream.verify(operation_failure)) {
            return false;
        }

        const auto text = std::string_view(reinterpret_cast<const char *>(bytes.data()), bytes.size());
        const auto invalid_report = [&](std::string detail) {
            operation_failure = failure(
                "invalid_replay_report", detail + " (exit " + std::to_string(exit_code) + "): " + output.string());
            return false;
        };
        if (const auto error = glz::validate_json(text)) {
            return invalid_report(glz::format_error(error, text));
        }
        ReplaySummary summary;
        if (const auto error = glz::read<ReplayReadOptions{}>(summary, text)) {
            return invalid_report(glz::format_error(error, text));
        }
        if (summary.schema != "qcodex.renderdoc-replay/1" || (summary.status != "ok" && summary.status != "error")) {
            return invalid_report("Unsupported replay report protocol");
        }
        if (summary.status == "error") {
            if (summary.code.empty() || summary.message.empty()) {
                return invalid_report("Replay error report has no diagnostic");
            }
            operation_output = ReplayReport{false, std::string(text)};
            return true;
        }
        if (summary.capture != parameters.capture || summary.runtime.python.empty() || summary.runtime.module.empty() ||
            summary.runtime.renderdoc.empty() || summary.runtime.host != "qrenderdoc-embedded" ||
            !summary.actionCount || !summary.pipeline.eventId || summary.pipeline.shaders.size() != 3 ||
            (request.event && *request.event != summary.pipeline.eventId) ||
            summary.actions.size() != std::min<std::uint64_t>(summary.actionCount, request.limit) ||
            summary.textures.size() != std::min<std::uint64_t>(summary.textureCount, request.limit) ||
            summary.actionsTruncated != (summary.actionCount > request.limit) ||
            summary.texturesTruncated != (summary.textureCount > request.limit)) {
            return invalid_report("Replay success report is incomplete or does not match this request");
        }
        if (exit_code && stopped.empty()) {
            operation_failure = failure("replay_tool_failed",
                "Replay host exited with " + std::to_string(exit_code) +
                    " after publishing a report: " + output.string());
            return false;
        }
        std::string summary_path;
        if (!io::encode_path(output / L"summary.json", summary_path, operation_failure)) {
            return false;
        }
        std::string presented;
        const PublishedReplay published{summary.actionCount,
            std::move(summary_path),
            std::move(summary.runtime),
            stopped,
            summary.textureCount,
            exit_code};
        if (const auto error = glz::write<serialization::JsonWriteOptions{}>(published, presented)) {
            operation_failure = failure("invalid_replay_report", glz::format_error(error, presented));
            return false;
        }
        operation_output = ReplayReport{true, std::move(presented)};
        return true;
    }
} // namespace qcodex::renderdoc
