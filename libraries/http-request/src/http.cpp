#include "internal.hpp"
#include <qcodex/jobs/executor.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <climits>
#include <map>
#include <stdexcept>

namespace qcodex::http {
    std::string HttpResponse::GetHeader(std::string_view name) const {
        const auto key = detail::lower(name);
        for (const auto &[n, value] : headers) {
            if (detail::lower(n) == key) {
                return value;
            }
        }
        return {};
    }

    struct HttpModule::Impl {
        mutable std::mutex mutex;
        std::condition_variable drained;
        std::shared_ptr<detail::Shared> shared;
        jobs::Executor *executor = nullptr;
        MainThreadPost main_post;
        bool accepting = false;
        std::map<HttpRequest *, RequestPtr> active;
    };

    struct HttpRequest::Impl {
        mutable std::mutex mutex;
        detail::Parameters parameters, frozen;
        Completion completion, submitted_completion;
        Progress progress, submitted_progress;
        HttpModule::MainThreadPost post;
        std::shared_ptr<detail::Shared> shared;
        RequestState state = RequestState::created;
        diagnostics::Failure failure;
        std::stop_source cancel;
        bool notified = false, registered = false;
        jobs::TaskHandle task;
    };

    HttpModule::HttpModule() : impl(std::make_unique<Impl>()) {}

    HttpModule::~HttpModule() {
        Shutdown();
    }

    HttpModule &HttpModule::Get() {
        static HttpModule module;
        return module;
    }

    bool HttpModule::Initialize(std::filesystem::path root,
        jobs::Executor &executor,
        Configuration configuration,
        diagnostics::Failure &failure) {
        auto shared = std::make_shared<detail::Shared>();
        if (!configuration.concurrency || configuration.concurrency > 32) {
            failure = {"invalid_http_configuration", "HTTP concurrency must be 1..32"};
            return false;
        }
        if (!detail::CreateSession(configuration, shared->session, failure)) {
            return false;
        }
        shared->configuration = std::move(configuration);
        shared->budget_root = std::move(root);
        std::lock_guard lock(impl->mutex);
        if (impl->shared) {
            failure = {"http_already_initialized", "HTTP module already initialized"};
            return false;
        }
        impl->shared = std::move(shared);
        impl->executor = &executor;
        impl->accepting = true;
        return true;
    }

    bool HttpModule::Configure(Configuration c, diagnostics::Failure &failure) {
        if (!c.concurrency || c.concurrency > 32) {
            failure = {"invalid_http_configuration", "HTTP concurrency must be 1..32"};
            return false;
        }
        std::shared_ptr<detail::Handle> session;
        if (!detail::CreateSession(c, session, failure)) {
            return false;
        }
        std::lock_guard lock(impl->mutex);
        if (!impl->accepting || !impl->shared) {
            failure = {"http_unavailable", "HTTP module is not accepting requests"};
            return false;
        }
        std::lock_guard shared_lock(impl->shared->mutex);
        impl->shared->configuration = std::move(c);
        impl->shared->session = std::move(session);
        impl->shared->tokens = 0;
        impl->shared->updated = std::chrono::steady_clock::now();
        impl->shared->changed.notify_all();
        return true;
    }

    Configuration HttpModule::GetConfiguration() const {
        std::lock_guard lock(impl->mutex);
        if (!impl->shared) {
            return {};
        }
        std::lock_guard shared_lock(impl->shared->mutex);
        return impl->shared->configuration;
    }

    void HttpModule::SetMainThreadPost(MainThreadPost post) {
        std::lock_guard lock(impl->mutex);
        impl->main_post = std::move(post);
    }

    RequestPtr HttpModule::CreateRequest() {
        return RequestPtr(new HttpRequest);
    }

    void HttpModule::StopAccepting() {
        std::lock_guard lock(impl->mutex);
        impl->accepting = false;
    }

    void HttpModule::Shutdown() {
        std::vector<RequestPtr> active;
        {
            std::lock_guard lock(impl->mutex);
            impl->accepting = false;
            if (impl->shared) {
                impl->shared->shutdown.request_stop();
            }
            for (const auto &[_, r] : impl->active) {
                active.push_back(r);
            }
        }
        for (auto &r : active) {
            r->CancelRequest();
        }
        std::unique_lock lock(impl->mutex);
        impl->drained.wait(lock, [&] {
            return impl->active.empty();
        });
        impl->shared.reset();
        impl->executor = nullptr;
        impl->main_post = {};
    }

    HttpRequest::HttpRequest() : impl(std::make_unique<Impl>()) {}

    HttpRequest::~HttpRequest() = default;

    void HttpRequest::SetURL(std::string value) {
        std::lock_guard lock(impl->mutex);
        if (impl->state != RequestState::created) {
            throw std::logic_error("HTTP request is frozen");
        }
        impl->parameters.url = std::move(value);
    }

    void HttpRequest::SetVerb(std::string value) {
        for (auto &c : value) {
            if (c >= 'a' && c <= 'z') {
                c -= 'a' - 'A';
            }
        }
        std::lock_guard lock(impl->mutex);
        if (impl->state != RequestState::created) {
            throw std::logic_error("HTTP request is frozen");
        }
        impl->parameters.verb = std::move(value);
    }

    void HttpRequest::SetContent(std::vector<std::uint8_t> value) {
        std::lock_guard lock(impl->mutex);
        if (impl->state != RequestState::created) {
            throw std::logic_error("HTTP request is frozen");
        }
        impl->parameters.body = std::move(value);
    }
    void HttpRequest::SetTimeouts(Timeouts value) {
        std::lock_guard lock(impl->mutex);
        if (impl->state != RequestState::created) {
            throw std::logic_error("HTTP request is frozen");
        }
        impl->parameters.timeouts = value;
    }
    void HttpRequest::SetResponseSizeLimit(std::uint64_t value) {
        std::lock_guard lock(impl->mutex);
        if (impl->state != RequestState::created) {
            throw std::logic_error("HTTP request is frozen");
        }
        impl->parameters.limit = value;
    }
    void HttpRequest::SetResponseFile(std::filesystem::path value) {
        std::lock_guard lock(impl->mutex);
        if (impl->state != RequestState::created) {
            throw std::logic_error("HTTP request is frozen");
        }
        impl->parameters.file = std::move(value);
    }
    void HttpRequest::SetFileValidation(std::string identity, FileValidator validator) {
        std::lock_guard lock(impl->mutex);
        if (impl->state != RequestState::created) {
            throw std::logic_error("HTTP request is frozen");
        }
        impl->parameters.identity = std::move(identity);
        impl->parameters.validate = std::move(validator);
    }
    void HttpRequest::SetResumeEnabled(bool value) {
        std::lock_guard lock(impl->mutex);
        if (impl->state != RequestState::created) {
            throw std::logic_error("HTTP request is frozen");
        }
        impl->parameters.resume = value;
    }
    void HttpRequest::SetParallelTransferEnabled(bool value) {
        std::lock_guard lock(impl->mutex);
        if (impl->state != RequestState::created) {
            throw std::logic_error("HTTP request is frozen");
        }
        impl->parameters.parallel = value;
    }
    void HttpRequest::SetCallbackThread(CallbackThread value) {
        std::lock_guard lock(impl->mutex);
        if (impl->state != RequestState::created) {
            throw std::logic_error("HTTP request is frozen");
        }
        impl->parameters.callback_thread = value;
    }
    void HttpRequest::SetHeader(std::string name, std::string value) {
        std::lock_guard lock(impl->mutex);
        if (impl->state != RequestState::created) {
            throw std::logic_error("HTTP request is frozen");
        }
        for (auto &[n, v] : impl->parameters.headers) {
            if (detail::lower(n) == detail::lower(name)) {
                v = std::move(value);
                return;
            }
        }
        impl->parameters.headers.emplace_back(std::move(name), std::move(value));
    }

    Completion &HttpRequest::OnProcessRequestComplete() {
        return impl->completion;
    }
    Progress &HttpRequest::OnRequestProgress() {
        return impl->progress;
    }

    RequestState HttpRequest::GetState() const {
        std::lock_guard lock(impl->mutex);
        return impl->state;
    }

    diagnostics::Failure HttpRequest::GetFailure() const {
        std::lock_guard lock(impl->mutex);
        return impl->failure;
    }

    void HttpRequest::CancelRequest() {
        impl->cancel.request_stop();
        jobs::TaskHandle task;
        {
            std::lock_guard lock(impl->mutex);
            task = impl->task;
        }
        task.cancel();
    }

    bool HttpRequest::Begin(diagnostics::Failure &failure) {
        std::lock_guard lock(impl->mutex);
        if (impl->state != RequestState::created) {
            failure = {"http_already_processed", "HTTP request is single use"};
            return false;
        }
        impl->state = RequestState::processing;
        impl->frozen = impl->parameters;
        impl->submitted_completion = impl->completion;
        impl->submitted_progress = impl->progress;
        const auto &p = impl->frozen;
        auto valid_timeout = [](auto v) {
            return v.count() > 0 && v.count() <= INT_MAX;
        };
        if (p.url.empty() || p.verb.empty() || !p.limit || p.limit >= (20ull << 30) || p.body.size() > DWORD(-1) ||
            !valid_timeout(p.timeouts.connect) || !valid_timeout(p.timeouts.response) ||
            !valid_timeout(p.timeouts.read)) {
            failure = {"invalid_http_request", "Invalid URL, body, response limit or HTTP timeout"};
            return false;
        }
        auto token = [](std::string_view s) {
            return !s.empty() &&
                s.find_first_not_of("!#$%&'*+-.^_`|~0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ") ==
                std::string_view::npos;
        };
        if (!token(p.verb)) {
            failure = {"invalid_http_request", "Invalid HTTP method"};
            return false;
        }
        for (const auto &[name, value] : p.headers) {
            if (!token(name) || value.find_first_of("\r\n\0", 0, 3) != std::string::npos) {
                failure = {"invalid_http_request", "Invalid HTTP header"};
                return false;
            }
        }
        auto &m = *HttpModule::Get().impl;
        std::lock_guard module_lock(m.mutex);
        impl->post = m.main_post;
        if (!m.accepting || !m.shared) {
            failure = {"http_unavailable", "HTTP module is not accepting requests"};
            return false;
        }
        if (p.callback_thread == CallbackThread::main && !impl->post) {
            failure = {"http_main_dispatch_unavailable", "Main thread HTTP callback dispatcher is not installed"};
            return false;
        }
        impl->shared = m.shared;
        impl->registered = true;
        m.active.emplace(this, shared_from_this());
        return true;
    }

    void HttpRequest::Finish(ResponsePtr response, diagnostics::Failure failure, bool success) {
        Completion callback;
        HttpModule::MainThreadPost post;
        bool registered;
        {
            std::lock_guard lock(impl->mutex);
            if (impl->notified) {
                return;
            }
            impl->notified = true;
            impl->failure = std::move(failure);
            impl->shared.reset();
            impl->state = success                                           ? RequestState::completed
                : impl->failure.kind == diagnostics::FailureKind::cancelled ? RequestState::cancelled
                                                                            : RequestState::failed;
            callback = impl->submitted_completion;
            registered = impl->registered;
            if (impl->frozen.callback_thread == CallbackThread::main) {
                post = impl->post;
            }
        }
        auto notify = [callback, self = shared_from_this(), response = std::move(response), success] {
            callback.ExecuteIfBound(self, response, success);
        };
        // 用户回调在传输、模块和请求锁之外执行，允许回调重入。
        if (callback.IsBound()) {
            if (post) {
                post(std::move(notify));
            } else {
                notify();
            }
        }
        if (registered) {
            auto &m = *HttpModule::Get().impl;
            std::lock_guard lock(m.mutex);
            m.active.erase(this);
            m.drained.notify_all();
        }
    }

    bool HttpRequest::Run(ResponsePtr &out, diagnostics::Failure &failure, std::stop_token stop) {
        std::stop_callback external(stop, [this] {
            CancelRequest();
        });
        std::stop_callback shutdown(impl->shared->shutdown.get_token(), [this] {
            CancelRequest();
        });
        std::shared_ptr<HttpResponse> response;
        auto progress = [this](std::uint64_t n, std::uint64_t total) {
            auto callback = impl->submitted_progress;
            if (!callback.IsBound()) {
                return;
            }
            auto self = shared_from_this();
            auto notify = [callback, self, n, total] {
                callback.ExecuteIfBound(self, n, total);
            };
            if (impl->frozen.callback_thread == CallbackThread::main && impl->post) {
                impl->post(std::move(notify));
            } else {
                notify();
            }
        };
        auto ok = detail::Transfer(*impl->shared, impl->frozen, response, impl->cancel.get_token(), progress, failure);
        out = std::move(response);
        return ok;
    }

    bool HttpRequest::ProcessRequestSync(ResponsePtr &out, diagnostics::Failure &failure, std::stop_token stop) {
        out.reset();
        failure = {};
        if (!Begin(failure)) {
            if (failure.code != "http_already_processed") {
                Finish({}, failure, false);
            }
            return false;
        }
        bool success = Run(out, failure, stop);
        Finish(out, failure, success);
        return success;
    }

    bool HttpRequest::ProcessRequest() {
        diagnostics::Failure failure;
        if (!Begin(failure)) {
            if (failure.code != "http_already_processed") {
                Finish({}, failure, false);
            }
            return false;
        }
        auto self = shared_from_this();
        auto &m = *HttpModule::Get().impl;
        jobs::Executor *executor;
        {
            std::lock_guard lock(m.mutex);
            executor = m.executor;
        }
        jobs::TaskHandle task;
        auto accepted = executor->launch(jobs::Lane::io, [self](std::stop_token stop) -> tasks::Result<void> {
            ResponsePtr response;
            diagnostics::Failure failure;
            auto success = self->Run(response, failure, stop);
            self->Finish(response, failure, success);
            return success ? tasks::Result<void>{} : tasks::Result<void>{failure};
        }, task, failure, [self](const jobs::Outcome &outcome) {
            if (outcome.failure) {
                self->Finish({}, *outcome.failure, false);
            }
        });
        if (!accepted) {
            Finish({}, failure, false);
        } else {
            {
                std::lock_guard lock(impl->mutex);
                impl->task = task;
            }
            if (impl->cancel.stop_requested()) {
                task.cancel();
            }
        }
        return accepted;
    }
}
