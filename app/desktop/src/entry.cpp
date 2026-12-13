#include <qcodex/desktop/entry.hpp>
#include "native/session.hpp"
#include "shell/legacy_dock.hpp"
#include <qcodex/vulkan/context.hpp>
#include <Windows.h>

namespace qcodex::desktop {
    struct Session::Impl {
        std::unique_ptr<NativeSession> native;
    };

    void allow_instance_foreground() noexcept {
        AllowSetForegroundWindow(ASFW_ANY);
    }

    Session::Session() : impl(std::make_unique<Impl>()) {}

    Session::~Session() = default;

    std::unique_ptr<Session> Session::create(const Services &services,
        const SessionOptions &options,
        std::function<bool()> request_exit,
        diagnostics::Failure &failure) {
        if (!services.settings.load_desktop(failure) ||
            (services.settings.initial().dock && !legacy_dock::validate(*services.settings.initial().dock, failure))) {
            return {};
        }
        auto session = std::unique_ptr<Session>(new Session());
        try {
            session->impl->native = NativeSession::open(services, options, std::move(request_exit), failure);
        } catch (const vulkan::Error &error) {
            failure = vulkan::failure(error);
            return {};
        }
        return session->impl->native ? std::move(session) : nullptr;
    }

    int Session::run(diagnostics::Failure &failure) {
        return impl->native->run(failure);
    }

    bool Session::prepare_exit() {
        return impl->native->prepare_exit();
    }
}
