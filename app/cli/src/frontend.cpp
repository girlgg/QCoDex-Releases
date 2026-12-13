#include <qcodex/cli/frontend.hpp>
#include <qcodex/diagnostics/log.hpp>
#include <qcodex/io/path.hpp>
#include "console/cancellation.hpp"
#include <fstream>
#include <iostream>
#include <Windows.h>
#include <thread>
#include <chrono>
#include <cerrno>
#include <qcodex/serialization/json.hpp>
#include <qcodex/cli/commands.hpp>

namespace qcodex::cli::presentation {
    /// @brief CLI 错误协议的最终英文呈现；原始错误码与 schema 不参与翻译。
    struct Error {
        std::string code, message;
        std::string schema = "qcodex.error/1", status = "error";
    };
    struct CommittedError : Error {
        bool committed = true;
    };
}
template<> struct glz::meta<qcodex::cli::presentation::CommittedError> {
    using T = qcodex::cli::presentation::CommittedError;
    static constexpr auto value = glz::object("code",
        &T::code,
        "committed",
        &T::committed,
        "message",
        &T::message,
        "schema",
        &T::schema,
        "status",
        &T::status);
};
namespace qcodex::cli {

    namespace {
        int report_command_failure(const diagnostics::Failure &failure) {
            write_error(std::cerr, failure);
            return failure.kind == diagnostics::FailureKind::cancelled ? 130 : 1;
        }
        enum class ScriptLine {
            available,
            end,
            failed
        };
    } // namespace

    bool Frontend::prepare(std::span<const std::string_view> arguments,
        std::filesystem::path default_root,
        diagnostics::Failure &failure) {
        root_path = std::move(default_root);
        std::vector<std::string_view> input;
        for (std::size_t n = 0; n < arguments.size(); ++n) {
            if (arguments[n] == "--renderdoc") {
                if (++n == arguments.size()) {
                    failure = {"invalid_parameters", "--renderdoc requires an installation directory"};
                    return false;
                }
                std::filesystem::path path;
                if (!io::decode_path(arguments[n], path, failure)) {
                    return false;
                }
                this->renderdoc = std::move(path);
            } else {
                input.push_back(arguments[n]);
            }
        }
        if (!input.empty() && input.front() == "session") {
            for (std::size_t n = 1; n < input.size(); ++n) {
                const auto key = input[n];
                if (++n == input.size()) {
                    failure = {"invalid_parameters", "Session option requires a value"};
                    return false;
                }
                std::filesystem::path path;
                if (!io::decode_path(input[n], path, failure)) {
                    return false;
                }
                if (key == "--script" && this->script.empty()) {
                    this->script = std::move(path);
                } else if (key == "--data-root") {
                    root_path = std::move(path);
                } else {
                    failure = {"invalid_parameters", "Use session --script FILE|- [--data-root PATH]"};
                    return false;
                }
            }
            if (this->script.empty()) {
                failure = {"invalid_parameters", "session requires --script FILE|-"};
                return false;
            }
            return true;
        }
        parsed_command = parse_arguments(input);
        if (parsed_command->input_failure) {
            failure = *parsed_command->input_failure;
            return false;
        }
        if (!parsed_command->data_root.empty()) {
            root_path = parsed_command->data_root;
        }
        return true;
    }
    std::optional<int> Frontend::early_exit(std::ostream &output, std::ostream &errors) const {
        if (!parsed_command) {
            return {};
        }
        if (parsed_command->command == Command::invalid) {
            const auto message = localization::render(parsed_command->error);
            QCODEX_LOG_ERROR("CLI", (diagnostics::Failure{"invalid_parameters", parsed_command->error}));
            errors << message << '\n';
            return 2;
        }
        if (parsed_command->command == Command::help) {
            write_help(output);
            output
                << "\n  session --script FILE|- [--data-root PATH]\n    One JSON array of ordinary CLI arguments per "
                   "line; services are reused.\n  mcp --attach\n    Serve MCP over stdio for the current editor.\n"
                   "  ui --automation\n    Enable the editor's local automation connection at startup.\n"
                   "  measurement-start --output-directory PATH [--label LABEL] [--tools PATH]\n  measurement-stop\n "
                   " "
                   "measurement-report\n  memory-status [--reclaim]\n"
                   "  layout-package-check --directory <path>   Validate an unpacked FastFile layout release\n"
                   "  renderdoc-status\n  "
                   "renderdoc-replay "
                   "--installation PATH --capture PATH --output-directory PATH\n";
            return 0;
        }
        if (parsed_command->command == Command::version) {
            write_version(output, QCODEX_VERSION);
            return 0;
        }
        return {};
    }
    int Frontend::run(const Execute &execute) {
        diagnostics::Failure failure;
        ConsoleCancellation cancellation;
        if (!cancellation.initialize(failure)) {
            return report_command_failure(failure);
        }
        if (parsed_command) {
            return execute(*parsed_command, std::cout, std::cerr, cancellation.token());
        }
        std::ifstream file;
        std::istream *input = &std::cin;
        if (this->script != std::filesystem::path("-")) {
            errno = 0;
            file.open(this->script);
            if (!file) {
                const auto open_error = errno;
                const diagnostics::Failure failure{"io_error",
                    "Could not open command script",
                    diagnostics::FailureKind::error,
                    {open_error, std::generic_category()}};
                QCODEX_LOG_ERROR("CLI.Session", failure, "script={}", diagnostics::path_text(this->script));
                return report_command_failure(failure);
            }
            input = &file;
        }
        const bool live = this->script == std::filesystem::path("-");
        const auto handle = GetStdHandle(STD_INPUT_HANDLE);
        if (live && GetFileType(handle) != FILE_TYPE_PIPE) {
            return report_command_failure(
                diagnostics::Failure{"invalid_transport", "A stdin pipe is required for session --script -"});
        }
        std::string line, pending;
        bool ended = false;
        int code = 0;
        const auto next_line = [&](diagnostics::Failure &failure) -> ScriptLine {
            if (!live) {
                return std::getline(*input, line) ? ScriptLine::available : ScriptLine::end;
            }
            std::cout.flush();
            for (;;) {
                if (cancellation.token().stop_requested()) {
                    failure = {"cancelled", "Command script cancelled", diagnostics::FailureKind::cancelled};
                    return ScriptLine::failed;
                }
                const auto newline = pending.find('\n');
                if (newline != std::string::npos) {
                    line = pending.substr(0, newline);
                    pending.erase(0, newline + 1);
                    return ScriptLine::available;
                }
                if (ended) {
                    if (pending.empty()) {
                        return ScriptLine::end;
                    }
                    line = std::move(pending);
                    pending.clear();
                    return ScriptLine::available;
                }
                DWORD available = 0;
                if (!PeekNamedPipe(handle, nullptr, 0, nullptr, &available, nullptr)) {
                    const auto pipe_error = GetLastError();
                    if (pipe_error != ERROR_BROKEN_PIPE) {
                        failure = {"transport_error",
                            "Could not read command script pipe",
                            diagnostics::FailureKind::error,
                            {static_cast<int>(pipe_error), std::system_category()}};
                        return ScriptLine::failed;
                    }
                    ended = true;
                    continue;
                }
                if (!available) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(20));
                    continue;
                }
                char buffer[4096];
                DWORD count = 0;
                if (!ReadFile(handle, buffer, (std::min)(available, DWORD(sizeof(buffer))), &count, nullptr)) {
                    const auto pipe_error = GetLastError();
                    failure = {"transport_error",
                        "Could not read command script pipe",
                        diagnostics::FailureKind::error,
                        {static_cast<int>(pipe_error), std::system_category()}};
                    return ScriptLine::failed;
                }
                pending.append(buffer, count);
            }
        };
        for (;;) {
            const auto available = next_line(failure);
            if (available == ScriptLine::failed) {
                return report_command_failure(failure);
            }
            if (available == ScriptLine::end) {
                break;
            }
            if (cancellation.token().stop_requested()) {
                return 130;
            }
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            if (line.empty()) {
                continue;
            }
            std::vector<std::string> owned;
            if (const auto error = glz::read<serialization::JsonReadOptions{}>(owned, line)) {
                return report_command_failure(diagnostics::Failure{"invalid_arguments",
                    "Each script line must be a JSON array of string CLI arguments: " +
                        glz::format_error(error, line)});
            }
            std::vector<std::string_view> args;
            for (const auto &word : owned) {
                args.push_back(word);
            }
            auto request = parse_arguments(args);
            if (request.input_failure) {
                return report_command_failure(*request.input_failure);
            }
            if (request.command == Command::invalid) {
                const auto message = localization::render(request.error);
                QCODEX_LOG_ERROR("CLI", (diagnostics::Failure{"invalid_parameters", request.error}));
                std::cerr << message << '\n';
                return 2;
            }
            if (!request.data_root.empty() && request.data_root != root_path) {
                return report_command_failure(
                    diagnostics::Failure{"session_data_root", "A script cannot change the session data root"});
            }
            if (request.command == Command::help) {
                write_help(std::cout);
                continue;
            }
            if (request.command == Command::version) {
                write_version(std::cout, QCODEX_VERSION);
                continue;
            }
            if (request.command == Command::mcp_attach) {
                return report_command_failure(
                    diagnostics::Failure{"invalid_arguments", "Start mcp --attach as a separate process"});
            }
            request.data_root = root_path;
            code = execute(request, std::cout, std::cerr, cancellation.token());
            if (code) {
                break;
            }
        }
        if (input->bad()) {
            return report_command_failure(diagnostics::Failure{"io_error", "Could not read command script"});
        }
        return code;
    }
} // namespace qcodex::cli

namespace qcodex::cli {
    namespace {
        template<class T> void write_failure_record(std::ostream &output, const T &value) {
            std::string text;
            if (const auto error = glz::write<serialization::JsonWriteOptions{}>(value, text)) {
                const auto message = glz::format_error(error, text);
                QCODEX_LOG_ERROR("CLI", (diagnostics::Failure{"invalid_output", message}));
                output
                    << R"({"schema":"qcodex.error/1","status":"error","code":"invalid_output","message":"Could not encode command error"})"
                    << '\n';
                return;
            }
            output << text << '\n';
        }
    }

    void write_help(std::ostream &output) {
        output << localization::translate("cli.help", "en");
        output << localization::translate("cli.help_data_root", "en");
        output << localization::translate("cli.help_render", "en");
        output << "  parse-audit (--source PATH | --resource ID) (--list | --file PATH) [--structure-only] [--type ID] "
                  "[--asset-limit N]\n";
        output << localization::translate("cli.help_desktop", "en");
    }
    int report_failure(std::ostream &output, const diagnostics::Failure &failure, bool committed) {
        if (committed) {
            QCODEX_LOG_ERROR("CLI", failure);
            const presentation::CommittedError value{{failure.code, localization::render(failure.message, "en")}, true};
            write_failure_record(output, value);
        } else {
            write_error(output, failure);
        }
        return failure.kind == diagnostics::FailureKind::cancelled ? 130 : 1;
    }
    void write_error(std::ostream &output, std::string_view code, localization::Text message) {
        write_error(output, diagnostics::Failure{std::string(code), std::move(message)});
    }
    void write_error(std::ostream &output, const diagnostics::Failure &failure) {
        QCODEX_LOG_ERROR("CLI", failure);
        const presentation::Error value{failure.code, localization::render(failure.message, "en")};
        write_failure_record(output, value);
    }

    void write_version(std::ostream &output, std::string_view version) {
        output << "QCoDex " << version << '\n';
    }

} // namespace qcodex::cli
