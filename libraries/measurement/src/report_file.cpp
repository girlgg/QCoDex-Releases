#include <qcodex/measurement/measurement.hpp>
#include <qcodex/measurement/scope.hpp>
#include <qcodex/serialization/json.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <qcodex/io/file.hpp>
#include <qcodex/io/path.hpp>
#include <Windows.h>
#include <chrono>
#include <cstdlib>
#include <format>
#include <mutex>
#include <thread>

namespace qcodex::measurement {
    /// @brief metadata.json 的既有字段；附加内容保存原文，不将整数转成浮点值。
    struct MetadataRecord {
        std::string build_configuration = QCODEX_BUILD_CONFIGURATION;
        bool capture_layer_enabled = false;
        std::optional<glz::raw_json> configuration;
        std::string label, new_scopes_closed_utc;
        std::optional<glz::raw_json> object;
        std::string revision = QCODEX_REVISION;
        std::string session_id, started_utc, stopped_utc;
        std::string tracy_version = "0.14.1";
        std::string version = QCODEX_VERSION;
        double wall_ms = 0;
    };
    struct ToolVersion {
        std::string version, control;
    };
    struct ConversionFailure {
        std::string code, message;
    };
    struct ConversionReport {
        std::vector<Artifact> artifacts;
        std::optional<ConversionFailure> failure;
    };
    struct MetadataWriteOptions : serialization::JsonWriteOptions {
        constexpr MetadataWriteOptions() {
            skip_null_members = true;
            prettify = true;
        }
    };
    namespace {
        using Clock = std::chrono::steady_clock;
        std::mutex owner_mutex;
        bool owned = false;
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
        std::string utc() {
            return std::format(
                "{:%FT%TZ}", std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now()));
        }
        diagnostics::Failure system_failure(const char *operation) {
            const std::error_code error(static_cast<int>(GetLastError()), std::system_category());
            return {"measurement_process_failed",
                std::string(operation) + ": " + error.message(),
                diagnostics::FailureKind::error,
                error};
        }
        bool publish(const std::filesystem::path &path, const std::string &bytes, diagnostics::Failure &failure) {
            return io::publish_new_atomically(path, [&](const io::StreamWriter &writer, diagnostics::Failure &failure) {
                return writer(std::as_bytes(std::span(bytes)), failure);
            }, failure);
        }
        /** @brief 隐藏辅助进程及其子进程；句柄关闭前完成退出，超时只终止本所有者的 Job。 */
        struct Process {
            HANDLE handle = nullptr, job = nullptr;
            ~Process() {
                if (job) {
                    CloseHandle(job);
                }
                if (handle) {
                    WaitForSingleObject(handle, 5000);
                    CloseHandle(handle);
                }
            }
            bool launch(const std::filesystem::path &executable,
                const std::wstring &arguments,
                const std::filesystem::path &log,
                diagnostics::Failure &failure,
                const std::filesystem::path &working_directory = {}) {
                SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
                const auto output = CreateFileW(
                    log.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &security, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
                if (output == INVALID_HANDLE_VALUE) {
                    failure = system_failure("Create collector log");
                    return false;
                }
                job = CreateJobObjectW(nullptr, nullptr);
                JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
                limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
                if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits))) {
                    failure = system_failure("Create measurement process job");
                    CloseHandle(output);
                    return false;
                }
                STARTUPINFOEXW startup{};
                startup.StartupInfo.cb = sizeof(startup);
                startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
                startup.StartupInfo.hStdOutput = startup.StartupInfo.hStdError = output;
                const auto input = CreateFileW(L"NUL",
                    GENERIC_READ,
                    FILE_SHARE_READ | FILE_SHARE_WRITE,
                    &security,
                    OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL,
                    nullptr);
                startup.StartupInfo.hStdInput = input;
                SIZE_T bytes = 0;
                InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
                std::vector<std::byte> attributes(bytes);
                startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributes.data());
                HANDLE inherited[] = {output, input};
                const bool initialized = InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &bytes);
                if (!initialized ||
                    !UpdateProcThreadAttribute(startup.lpAttributeList,
                        0,
                        PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                        inherited,
                        sizeof(inherited),
                        nullptr,
                        nullptr)) {
                    failure = system_failure("Prepare measurement process handles");
                    if (initialized) {
                        DeleteProcThreadAttributeList(startup.lpAttributeList);
                    }
                    CloseHandle(output);
                    CloseHandle(input);
                    return false;
                }
                auto command = quote(executable) + L" " + arguments;
                PROCESS_INFORMATION process{};
                const auto created = CreateProcessW(executable.c_str(),
                    command.data(),
                    nullptr,
                    nullptr,
                    TRUE,
                    CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT,
                    nullptr,
                    working_directory.empty() ? nullptr : working_directory.c_str(),
                    &startup.StartupInfo,
                    &process);
                const auto creation_error =
                    created ? diagnostics::Failure{} : system_failure("Launch measurement tool");
                DeleteProcThreadAttributeList(startup.lpAttributeList);
                CloseHandle(output);
                CloseHandle(input);
                if (!created) {
                    failure = creation_error;
                    return false;
                }
                handle = process.hProcess;
                if (!AssignProcessToJobObject(job, handle)) {
                    failure = system_failure("Own measurement process");
                    TerminateProcess(handle, 1);
                    CloseHandle(process.hThread);
                    return false;
                }
                ResumeThread(process.hThread);
                CloseHandle(process.hThread);
                return true;
            }
            bool wait(DWORD timeout, diagnostics::Failure &failure) const {
                if (WaitForSingleObject(handle, timeout) != WAIT_OBJECT_0) {
                    failure = {"measurement_timeout", "Measurement tool did not finish; see its log"};
                    TerminateJobObject(job, 1);
                    WaitForSingleObject(handle, 5000);
                    return false;
                }
                DWORD exit_code = 1;
                if (!GetExitCodeProcess(handle, &exit_code) || exit_code != 0) {
                    failure = {"measurement_tool_failed",
                        "Measurement tool failed; see its log (exit " + std::to_string(exit_code) + ")"};
                    return false;
                }
                return true;
            }
        };
        void artifact(WriteReport &report, const std::filesystem::path &path, const char *type) {
            std::string encoded;
            diagnostics::Failure failure;
            if (io::encode_path(path, encoded, failure)) {
                report.artifacts.push_back({type, std::move(encoded)});
            } else {
                report.failure = std::move(failure);
            }
        }
    }
    struct Session::Impl {
        bool owner = false, recording = false, completed = false;
        unsigned port = 0;
        HANDLE stop_event = nullptr;
        std::unique_ptr<Process> collector;
        std::filesystem::path directory, tools;
        MetadataRecord metadata;
        Clock::time_point started;
        WriteReport stopped;
        ~Impl() {
            if (stop_event) {
                SetEvent(stop_event);
            }
            collector.reset();
            if (stop_event) {
                CloseHandle(stop_event);
            }
        }
    };
    Session::Session() : impl(std::make_unique<Impl>()) {
        const std::lock_guard lock(owner_mutex);
        if (owned) {
            return;
        }
        owned = impl->owner = true;
        impl->port = 20000 + GetCurrentProcessId() % 40000;
        // Manual startup fixes the port before any client thread reads it.
        const auto port = std::to_string(impl->port);
        _putenv_s("TRACY_PORT", port.c_str());
        tracy::StartupProfiler();
    }
    bool Session::active() const {
        return impl->recording;
    }
    bool Session::start(Metadata metadata,
        const std::filesystem::path &directory,
        const std::filesystem::path &tools,
        diagnostics::Failure &failure) {
        MetadataRecord record;
        record.label = std::move(metadata.label);
        record.capture_layer_enabled = metadata.capture_layer_enabled;
        for (const auto *text : {&metadata.object_json, &metadata.configuration_json}) {
            if (*text && glz::validate_json(**text)) {
                failure = {"invalid_measurement_metadata", "Measurement context must contain complete valid JSON"};
                return false;
            }
        }
        if (metadata.object_json) {
            record.object = glz::raw_json{std::move(*metadata.object_json)};
        }
        if (metadata.configuration_json) {
            record.configuration = glz::raw_json{std::move(*metadata.configuration_json)};
        }
        auto &self = *impl;
        if (!self.owner || self.recording || detail::open_scopes.load()) {
            failure = {"measurement_active", "The process measurement owner is busy"};
            return false;
        }
        if (tracy::GetProfiler().IsConnected()) {
            failure = {"measurement_collector_in_use", "Another collector is already connected to this process"};
            return false;
        }
        if (directory.empty()) {
            failure = {"invalid_output", "Measurement requires a new output directory"};
            return false;
        }
        std::error_code error;
        self.directory = std::filesystem::absolute(directory, error);
        if (error) {
            failure = {"invalid_output", error.message(), diagnostics::FailureKind::error, error};
            return false;
        }
        self.tools = tools;
        if (self.tools.empty()) {
            wchar_t executable[32768];
            const auto length = GetModuleFileNameW(nullptr, executable, 32768);
            self.tools =
                std::filesystem::path(std::wstring(executable, length)).parent_path() / L"diagnostics" / L"tracy";
        }
        self.tools = std::filesystem::absolute(self.tools, error);
        if (error || !std::filesystem::is_regular_file(self.tools / L"tracy-capture.exe", error) ||
            !std::filesystem::is_regular_file(self.tools / L"tracy-csvexport.exe", error) ||
            !std::filesystem::is_regular_file(self.tools / L"tracy-report.py", error)) {
            failure = {"measurement_tools_unavailable",
                "Build/deploy the fixed Tracy 0.14.1 headless tools or specify --tools"};
            return false;
        }
        std::string tool_metadata;
        if (!io::load_text_utf8(self.tools / L"qcodex-tracy-tools.json", tool_metadata, failure, 4096)) {
            return false;
        }
        ToolVersion tool_version;
        if (glz::read<serialization::JsonReadOptions{}>(tool_version, tool_metadata) ||
            tool_version.version != "0.14.1" || tool_version.control != "windows-stop-event-v1") {
            failure = {
                "measurement_tools_incompatible", "Selected tools do not match Tracy 0.14.1 / Windows stop-event v1"};
            return false;
        }
        if (!std::filesystem::create_directory(self.directory, error)) {
            failure = {
                "output_exists", "Measurement requires a new directory with an existing parent: " + error.message()};
            return false;
        }
        self.collector.reset();
        if (self.stop_event) {
            CloseHandle(self.stop_event);
        }
        const auto epoch = detail::generation.fetch_add(1) + 1;
        const auto id = std::to_string(GetCurrentProcessId()) + "-" + std::to_string(epoch);
        const auto event_name = "Local\\QCoDex-Tracy-" + id;
        self.stop_event = CreateEventA(nullptr, TRUE, FALSE, event_name.c_str());
        if (!self.stop_event) {
            failure = system_failure("Create collector stop event");
            return false;
        }
        self.collector = std::make_unique<Process>();
        self.completed = false;
        self.stopped = {};
        auto command = L"-a 127.0.0.1 -p " + std::to_wstring(self.port) + L" -o " + quote(L".capture.tracy") + L" -q " +
            quote(event_name);
        if (!self.collector->launch(
                self.tools / L"tracy-capture.exe", command, self.directory / L"capture.log", failure, self.directory)) {
            return false;
        }
        const auto deadline = Clock::now() + std::chrono::seconds(15);
        while (!tracy::GetProfiler().IsConnected()) {
            if (WaitForSingleObject(self.collector->handle, 0) == WAIT_OBJECT_0 || Clock::now() >= deadline) {
                failure = {
                    "measurement_connection_failed", "Collector could not connect to this process; see capture.log"};
                self.collector.reset();
                return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        record.session_id = id;
        record.started_utc = utc();
        self.metadata = std::move(record);
        self.started = Clock::now();
        self.recording = true;
        detail::recording.store(true);
        TracyMessage("QCoDex measurement begin", sizeof("QCoDex measurement begin") - 1);
        return true;
    }
    WriteReport Session::stop() {
        auto &self = *impl;
        if (!self.recording) {
            if (!self.directory.empty()) {
                return self.stopped;
            }
            WriteReport result;
            result.failure = diagnostics::Failure{"measurement_empty", "No measurement has started"};
            return result;
        }
        detail::recording.store(false);
        self.recording = false;
        self.metadata.new_scopes_closed_utc = utc();
        const auto deadline = Clock::now() + std::chrono::seconds(15);
        while (detail::open_scopes.load() && Clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        if (detail::open_scopes.load()) {
            self.stopped.failure = diagnostics::Failure{"measurement_open_scopes",
                "CPU scopes did not finish before collector stop; raw trace may contain unfinished zones"};
        }
        self.metadata.stopped_utc = utc();
        self.metadata.wall_ms = std::chrono::duration<double, std::milli>(Clock::now() - self.started).count();
        TracyMessage("QCoDex measurement end", sizeof("QCoDex measurement end") - 1);
        SetEvent(self.stop_event);
        diagnostics::Failure failure;
        if (!self.collector->wait(120000, failure)) {
            self.stopped.failure = std::move(failure);
            return self.stopped;
        }
        self.collector.reset();
        const auto raw = self.directory / L".capture.tracy";
        std::error_code error;
        if (std::filesystem::file_size(raw, error) <= 16 || error) {
            self.stopped.failure = diagnostics::Failure{
                "measurement_capture_incomplete", "Collector did not produce a complete trace; see capture.log"};
            return self.stopped;
        }
        const auto capture = self.directory / L"capture.tracy";
        if (!MoveFileExW(raw.c_str(), capture.c_str(), MOVEFILE_WRITE_THROUGH)) {
            self.stopped.failure = system_failure("Publish capture.tracy");
            return self.stopped;
        }
        artifact(self.stopped, capture, "tracy_capture");
        const auto metadata = self.directory / L"metadata.json";
        std::string metadata_text;
        if (const auto error = glz::write<MetadataWriteOptions{}>(self.metadata, metadata_text)) {
            self.stopped.failure =
                diagnostics::Failure{"invalid_measurement_metadata", glz::format_error(error, metadata_text)};
            return self.stopped;
        }
        if (!publish(metadata, metadata_text, failure)) {
            self.stopped.failure = std::move(failure);
            return self.stopped;
        }
        artifact(self.stopped, metadata, "measurement_metadata");
        self.completed = !self.stopped.failure;
        return self.stopped;
    }
    WriteReport Session::write() const {
        const auto &self = *impl;
        auto result = self.stopped;
        if (self.recording || !self.completed) {
            if (!result.failure) {
                result.failure =
                    diagnostics::Failure{"measurement_not_stopped", "Stop and complete the capture before exporting"};
            }
            return result;
        }
        wchar_t python[32768];
        if (!SearchPathW(nullptr, L"python.exe", nullptr, 32768, python, nullptr)) {
            result.failure =
                diagnostics::Failure{"python_unavailable", "Python 3.11+ is required for offline report conversion"};
            return result;
        }
        const auto result_path = self.directory / L".report-result.json";
        Process converter;
        diagnostics::Failure failure;
        const auto command = quote(self.tools / L"tracy-report.py") + L" --directory " + quote(self.directory) +
            L" --tools " + quote(self.tools) + L" --result " + quote(result_path);
        if (!converter.launch(python, command, self.directory / L"report.log", failure)) {
            result.failure = std::move(failure);
            return result;
        }
        const bool succeeded = converter.wait(600000, failure);
        std::string bytes;
        diagnostics::Failure read_failure;
        if (io::load_text_utf8(result_path, bytes, read_failure, 1024 * 1024)) {
            ConversionReport converted;
            if (glz::read<serialization::JsonReadOptions{}>(converted, bytes)) {
                result.failure =
                    diagnostics::Failure{"invalid_measurement_report", "Report converter returned invalid output"};
            } else {
                result.artifacts.insert(result.artifacts.end(),
                    std::make_move_iterator(converted.artifacts.begin()),
                    std::make_move_iterator(converted.artifacts.end()));
                if (converted.failure) {
                    result.failure =
                        diagnostics::Failure{std::move(converted.failure->code), std::move(converted.failure->message)};
                }
            }
            std::error_code ignored;
            std::filesystem::remove(result_path, ignored);
        } else {
            result.failure = std::move(read_failure);
        }
        if (!succeeded && !result.failure) {
            result.failure = std::move(failure);
        }
        return result;
    }
    Status Session::status() const {
        return {impl->recording ? "recording" : impl->completed ? "stopped" : "empty", impl->metadata.session_id};
    }
    Session::~Session() {
        if (!impl->owner) {
            return;
        }
        detail::recording.store(false);
        if (impl->stop_event) {
            SetEvent(impl->stop_event);
        }
        if (impl->collector) {
            diagnostics::Failure ignored;
            impl->collector->wait(5000, ignored);
        }
        // No report construction or serialization in destruction.
        impl.reset();
        tracy::ShutdownProfiler();
        const std::lock_guard lock(owner_mutex);
        owned = false;
    }
}
