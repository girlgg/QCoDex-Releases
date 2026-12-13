#include <qcodex/automation/pipe.hpp>
#include <Windows.h>
#include <sddl.h>
#include <thread>
#include <vector>

namespace qcodex::automation {
    namespace {
        constexpr DWORD frame_limit = 4 * 1024 * 1024;

        struct Handle {
            HANDLE value = nullptr;
            ~Handle() {
                if (valid()) {
                    CloseHandle(value);
                }
            }
            bool valid() const {
                return value && value != INVALID_HANDLE_VALUE;
            }
        };

        std::wstring logon_sid() {
            Handle token;
            if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token.value)) {
                return {};
            }
            DWORD size = 0;
            GetTokenInformation(token.value, TokenLogonSid, nullptr, 0, &size);
            if (!size) {
                return {};
            }
            std::vector<std::byte> bytes(size);
            if (!GetTokenInformation(token.value, TokenLogonSid, bytes.data(), size, &size)) {
                return {};
            }
            const auto *groups = reinterpret_cast<const TOKEN_GROUPS *>(bytes.data());
            LPWSTR raw = nullptr;
            if (!groups->GroupCount || !ConvertSidToStringSidW(groups->Groups[0].Sid, &raw)) {
                return {};
            }
            std::wstring sid(raw);
            LocalFree(raw);
            return sid;
        }

        std::wstring pipe_name(std::wstring_view sid) {
            return L"\\\\.\\pipe\\QCoDex.Automation.v1." + std::wstring(sid);
        }

        class Io final {
        public:
            Io(HANDLE pipe, std::stop_token stop) : pipe(pipe), stop(stop) {}

            bool connect() {
                DWORD transferred = 0;
                auto operation = begin();
                if (!operation.hEvent) {
                    return false;
                }
                if (ConnectNamedPipe(pipe, &operation) || GetLastError() == ERROR_PIPE_CONNECTED) {
                    return true;
                }
                return wait(operation, transferred, INFINITE);
            }

            bool read(Value &message, DWORD timeout) {
                DWORD size = 0;
                if (!transfer(&size, sizeof(size), false, timeout) || !size || size > frame_limit) {
                    return false;
                }
                std::string json(size, '\0');
                return transfer(json.data(), size, false, timeout) &&
                    !glz::read<serialization::JsonReadOptions{}>(message, json);
            }

            bool write(const Value &message, DWORD timeout) {
                std::string json;
                if (glz::write<serialization::JsonWriteOptions{}>(message, json) || json.empty() ||
                    json.size() > frame_limit) {
                    return false;
                }
                auto size = static_cast<DWORD>(json.size());
                return transfer(&size, sizeof(size), true, timeout) && transfer(json.data(), size, true, timeout);
            }

            bool acknowledge(bool sending) {
                char ack = '1';
                return transfer(&ack, 1, sending, 3000) && ack == '1';
            }

        private:
            OVERLAPPED begin() {
                OVERLAPPED operation{};
                if (event.valid() && ResetEvent(event.value)) {
                    operation.hEvent = event.value;
                }
                return operation;
            }

            bool wait(OVERLAPPED &operation, DWORD &transferred, DWORD timeout) {
                if (GetLastError() != ERROR_IO_PENDING) {
                    return false;
                }
                const auto start = GetTickCount64();
                while (!stop.stop_requested() && (timeout == INFINITE || GetTickCount64() - start < timeout)) {
                    const auto status = WaitForSingleObject(event.value, 20);
                    if (status == WAIT_OBJECT_0) {
                        return GetOverlappedResult(pipe, &operation, &transferred, FALSE);
                    }
                    if (status == WAIT_FAILED) {
                        break;
                    }
                }
                CancelIoEx(pipe, &operation);
                GetOverlappedResult(pipe, &operation, &transferred, TRUE);
                return false;
            }

            bool transfer(void *data, DWORD size, bool writing, DWORD timeout) {
                auto *next = static_cast<char *>(data);
                while (size && !stop.stop_requested()) {
                    DWORD transferred = 0;
                    auto operation = begin();
                    if (!operation.hEvent) {
                        return false;
                    }
                    const auto ok = writing ? WriteFile(pipe, next, size, &transferred, &operation)
                                            : ReadFile(pipe, next, size, &transferred, &operation);
                    if ((!ok && !wait(operation, transferred, timeout)) || !transferred) {
                        return false;
                    }
                    next += transferred;
                    size -= transferred;
                }
                return size == 0;
            }

            HANDLE pipe;
            std::stop_token stop;
            Handle event{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
        };

        Reply dispatch(Channel &channel, HANDLE pipe, const Value &message, std::stop_token stop) {
            if (message.is_object()) {
                const auto &object = message.get<Value::object_t>();
                const auto action = action_named(string_field(object, "action"));
                const auto *parameters = field(object, "parameters");
                if (action && parameters && parameters->is_object()) {
                    std::stop_source cancelled;
                    std::stop_callback stop_requested(stop, [&] {
                        cancelled.request_stop();
                    });
                    auto result = channel.submit({*action, parameters->get<Value::object_t>()}, cancelled.get_token());
                    while (result.wait_for(std::chrono::milliseconds(20)) != std::future_status::ready) {
                        if (stop.stop_requested() || !PeekNamedPipe(pipe, nullptr, 0, nullptr, nullptr, nullptr)) {
                            cancelled.request_stop();
                            return failed("cancelled", "The automation client disconnected");
                        }
                    }
                    return result.get();
                }
            }
            return failed("invalid_parameters", "Invalid editor request");
        }
    }

    struct Pipe::State {
        explicit State(Channel &channel) : channel(channel) {}

        void run(std::stop_token stop) {
            Io io(handle.value, stop);
            while (!stop.stop_requested()) {
                if (!io.connect()) {
                    break;
                }
                Value message;
                if (io.read(message, 3000)) {
                    auto reply = dispatch(channel, handle.value, message, stop);
                    Value::object_t response{{"result", std::move(reply.result)}};
                    if (!reply.failure.code.empty()) {
                        response["code"] = reply.failure.code;
                        response["message"] = localization::render(reply.failure.message);
                    }
                    if (io.write(response, 3000)) {
                        io.acknowledge(false);
                    }
                }
                DisconnectNamedPipe(handle.value);
            }
        }

        Channel &channel;
        Handle handle;
        std::jthread worker;
    };

    Pipe::Pipe(std::unique_ptr<State> state) : state(std::move(state)) {}
    Pipe::~Pipe() = default;

    std::unique_ptr<Pipe> Pipe::listen(Channel &channel, diagnostics::Failure &failure) {
        const auto sid = logon_sid();
        PSECURITY_DESCRIPTOR descriptor = nullptr;
        const auto dacl = L"D:P(A;;GA;;;" + sid + L")";
        if (sid.empty() ||
            !ConvertStringSecurityDescriptorToSecurityDescriptorW(
                dacl.c_str(), SDDL_REVISION_1, &descriptor, nullptr)) {
            failure = {"automation_identity", "Could not secure automation for the current Windows logon"};
            return {};
        }
        SECURITY_ATTRIBUTES attributes{sizeof(attributes), descriptor, FALSE};
        auto state = std::make_unique<State>(channel);
        state->handle.value = CreateNamedPipeW(pipe_name(sid).c_str(),
            PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
            1,
            8192,
            8192,
            3000,
            &attributes);
        LocalFree(descriptor);
        if (!state->handle.valid()) {
            failure = {"automation_unavailable", "Could not listen for local automation. Check for another editor."};
            return {};
        }
        state->worker = std::jthread([worker = state.get()](std::stop_token stop) {
            worker->run(stop);
        });
        return std::unique_ptr<Pipe>(new Pipe(std::move(state)));
    }

    Reply send(const Request &request, std::stop_token stop) {
        const auto sid = logon_sid();
        if (sid.empty()) {
            return failed("automation_identity", "Could not identify the current Windows logon");
        }
        const auto endpoint = pipe_name(sid);
        Handle handle;
        const auto start = GetTickCount64();
        do {
            handle.value = CreateFileW(endpoint.c_str(),
                FILE_READ_DATA | FILE_WRITE_DATA | SYNCHRONIZE,
                0,
                nullptr,
                OPEN_EXISTING,
                FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION,
                nullptr);
            if (handle.valid()) {
                break;
            }
            if (GetLastError() != ERROR_PIPE_BUSY) {
                return failed("editor_unavailable", "Open QCoDex and enable local automation in the View menu");
            }
            WaitNamedPipeW(endpoint.c_str(), 40);
        } while (!stop.stop_requested() && GetTickCount64() - start < 3000);
        if (!handle.valid()) {
            return failed("editor_busy", "The editor automation connection is busy");
        }
        Io io(handle.value, stop);
        Value result;
        const Value::object_t message{
            {"action", std::string(name(request.action))}, {"parameters", request.parameters}};
        if (!io.write(message, 3000) || !io.read(result, 60000) || !result.is_object()) {
            return failed("editor_disconnected", "The reply was interrupted. Read the editor state before retrying.");
        }
        io.acknowledge(true);
        const auto &object = result.get<Value::object_t>();
        Reply reply;
        if (const auto *value = field(object, "result")) {
            reply.result = *value;
        }
        if (const auto code = string_field(object, "code"); !code.empty()) {
            reply.failure = {std::string(code), std::string(string_field(object, "message"))};
        }
        return reply;
    }
}
