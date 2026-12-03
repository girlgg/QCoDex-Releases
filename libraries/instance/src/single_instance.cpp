#include <qcodex/diagnostics/crash.hpp>
#include <qcodex/instance/single_instance.hpp>
#include <qcodex/localization/message.hpp>

#include <Windows.h>
#include <chrono>
#include <string>
#include <system_error>
#include <utility>

namespace qcodex::instance {
    namespace {
        diagnostics::Failure failed(DWORD error, const char *api, const char *message_key) {
            const auto system_error = std::error_code(static_cast<int>(error), std::system_category());
            return {"instance_unavailable",
                localization::message(message_key) + ": " + api + " (" + std::to_string(error) +
                    "): " + system_error.message(),
                diagnostics::FailureKind::error,
                system_error};
        }

        void invalid_handle(DWORD error, const char *api) {
            diagnostics::fatal(std::string(api) + ": instance handle invariant failed (" + std::to_string(error) + ")");
        }

        struct Handle {
            HANDLE value = nullptr;

            ~Handle() {
                if (value && !CloseHandle(value)) {
                    const auto error = GetLastError();
                    invalid_handle(error, "CloseHandle");
                }
            }

            Handle() = default;

            Handle(const Handle &) = delete;

            Handle &operator=(const Handle &) = delete;
        };
    } // namespace

    struct SingleInstance::Impl {
        Handle activate;
        Handle closing;
        Handle mutex;
        bool owns_mutex = false;

        ~Impl() {
            if (owns_mutex) {
                // Also hands off partial startup before the frontend exists.
                if (!SetEvent(closing.value)) {
                    const auto error = GetLastError();
                    invalid_handle(error, "SetEvent");
                }
                if (!ReleaseMutex(mutex.value)) {
                    const auto error = GetLastError();
                    invalid_handle(error, "ReleaseMutex");
                }
            }
        }

        bool notify(diagnostics::Failure &failure, void (*before_notify)() noexcept) const {
            if (before_notify) {
                before_notify();
            }
            if (!SetEvent(activate.value)) {
                const auto error = GetLastError();
                failure = failed(error, "SetEvent", "message.single-instance.notify_existing_instance");
                return false;
            }
            return true;
        }
    };

    SingleInstance::SingleInstance(std::unique_ptr<Impl> impl) : impl(std::move(impl)) {
    }

    SingleInstance::~SingleInstance() = default;

    SingleInstance::Acquisition SingleInstance::acquire(std::wstring_view identity,
        std::unique_ptr<SingleInstance> &instance,
        diagnostics::Failure &failure,
        void (*before_notify)() noexcept) {
        instance.reset();
        if (identity.empty() || identity.find(L'\0') != std::wstring_view::npos) {
            failure = {"instance_identity_invalid", "Instance identity must be nonempty and contain no NUL."};
            return Acquisition::failed;
        }
        auto state = std::make_unique<Impl>();
        const std::wstring prefix(identity);
        // Open the auto-reset event first: launches during owner startup remain pending.
        state->activate.value = CreateEventW(nullptr, FALSE, FALSE, (prefix + L".Activate").c_str());
        if (!state->activate.value) {
            const auto error = GetLastError();
            failure = failed(error, "CreateEventW", "message.single-instance.create_notification_event");
            return Acquisition::failed;
        }
        state->closing.value = CreateEventW(nullptr, TRUE, FALSE, (prefix + L".Closing").c_str());
        if (!state->closing.value) {
            const auto error = GetLastError();
            failure = failed(error, "CreateEventW", "message.single-instance.create_shutdown_event");
            return Acquisition::failed;
        }
        state->mutex.value = CreateMutexW(nullptr, FALSE, (prefix + L".Owner").c_str());
        if (!state->mutex.value) {
            const auto error = GetLastError();
            failure = failed(error, "CreateMutexW", "message.single-instance.create_owner_mutex");
            return Acquisition::failed;
        }

        const auto become_owner = [&]() -> Acquisition {
            state->owns_mutex = true;
            if (!ResetEvent(state->closing.value)) {
                const auto error = GetLastError();
                failure = failed(error, "ResetEvent", "message.single-instance.begin_instance_lifecycle");
                return Acquisition::failed;
            }
            instance.reset(new SingleInstance(std::move(state)));
            return Acquisition::owner;
        };
        auto status = WaitForSingleObject(state->mutex.value, 0);
        if (status == WAIT_OBJECT_0 || status == WAIT_ABANDONED) {
            return become_owner();
        }
        if (status != WAIT_TIMEOUT) {
            const auto error = GetLastError();
            failure = failed(error, "WaitForSingleObject", "message.single-instance.acquire_owner_mutex");
            return Acquisition::failed;
        }

        if (!state->notify(failure, before_notify)) {
            return Acquisition::failed;
        }
        const HANDLE handles[] = {state->mutex.value, state->closing.value};
        status = WaitForMultipleObjects(2, handles, FALSE, 250);
        if (status == WAIT_OBJECT_0 || status == WAIT_ABANDONED_0) {
            return become_owner();
        }
        if (status == WAIT_TIMEOUT) {
            return Acquisition::notified;
        }
        if (status != WAIT_OBJECT_0 + 1) {
            const auto error = GetLastError();
            failure =
                failed(error, "WaitForMultipleObjects", "message.single-instance.observe_instance_lifecycle");
            return Acquisition::failed;
        }

        // Coordinate only the owner lifecycle, not persistent business data.
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        for (;;) {
            status = WaitForSingleObject(state->mutex.value, 20);
            if (status == WAIT_OBJECT_0 || status == WAIT_ABANDONED) {
                return become_owner();
            }
            if (status != WAIT_TIMEOUT) {
                const auto error = GetLastError();
                failure = failed(error, "WaitForSingleObject", "message.single-instance.wait_for_shutdown");
                return Acquisition::failed;
            }
            status = WaitForSingleObject(state->closing.value, 0);
            if (status == WAIT_TIMEOUT) {
                // Another waiting launch became the owner. Notify it instead.
                if (!state->notify(failure, before_notify)) {
                    return Acquisition::failed;
                }
                return Acquisition::notified;
            }
            if (status != WAIT_OBJECT_0) {
                const auto error = GetLastError();
                failure =
                    failed(error, "WaitForSingleObject", "message.single-instance.observe_shutdown_event");
                return Acquisition::failed;
            }
            if (std::chrono::steady_clock::now() >= deadline) {
                failure = {"instance_busy",
                    localization::message("message.single-instance.the_existing_instance_has_not_finished_exiting")};
                return Acquisition::failed;
            }
        }
    }

    void *SingleInstance::notification_handle() const {
        return this->impl->activate.value;
    }

    void SingleInstance::begin_shutdown() const {
        if (!SetEvent(this->impl->closing.value)) {
            const auto error = GetLastError();
            invalid_handle(error, "SetEvent");
        }
    }
} // namespace qcodex::instance
