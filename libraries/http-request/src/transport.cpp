#include "internal.hpp"
#include <qcodex/io/path.hpp>
#include <qcodex/diagnostics/cancellation.hpp>
#include <algorithm>
#include <array>
#include <charconv>
#include <format>
#include <optional>
#include <thread>
namespace qcodex::http::detail {
    std::string lower(std::string_view s) {
        std::string r(s);
        for (auto &c : r) {
            if (c >= 'A' && c <= 'Z') {
                c += 'a' - 'A';
            }
        }
        return r;
    }
    bool number(std::string_view s, std::uint64_t &n) {
        auto r = std::from_chars(s.data(), s.data() + s.size(), n);
        return !s.empty() && r.ec == std::errc{} && r.ptr == s.data() + s.size();
    }
    namespace {
        diagnostics::Failure failed(DWORD code, std::stop_token stop, const char *api = "WinHTTP") {
            if (stop.stop_requested()) {
                return diagnostics::cancellation_failure();
            }
            const char *stage = "网络传输失败";
            switch (code) {
            case ERROR_WINHTTP_NAME_NOT_RESOLVED:
                stage = "DNS 名称解析失败（目标服务或代理）";
                break;
            case ERROR_WINHTTP_CANNOT_CONNECT:
                stage = "无法连接目标服务或代理";
                break;
            case ERROR_WINHTTP_CONNECTION_ERROR:
                stage = "连接中断";
                break;
            case ERROR_WINHTTP_TIMEOUT:
                stage = "网络请求超时";
                break;
            case ERROR_WINHTTP_SECURE_FAILURE:
                stage = "TLS 安全连接或证书校验失败";
                break;
            case ERROR_WINHTTP_AUTO_PROXY_SERVICE_ERROR:
            case ERROR_WINHTTP_AUTODETECTION_FAILED:
            case ERROR_WINHTTP_BAD_AUTO_PROXY_SCRIPT:
                stage = "系统代理发现或配置失败";
                break;
            }
            return {"http_transport_failed",
                std::format("{}: {} (native error {})", api, stage, code),
                diagnostics::FailureKind::error,
                std::error_code(static_cast<int>(code), std::system_category())};
        }
        struct Request {
            HINTERNET handle = nullptr;
            std::mutex mutex;
            std::condition_variable condition;
            DWORD event = 0, value = 0, error = 0;
            bool closed = false;
            std::chrono::steady_clock::time_point completed;
            std::uint64_t &received;
            static void CALLBACK callback(HINTERNET, DWORD_PTR context, DWORD event, LPVOID data, DWORD length) {
                if (!context) {
                    return;
                }
                auto &self = *reinterpret_cast<Request *>(context);
                const std::lock_guard lock(self.mutex);
                switch (event) {
                case WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING:
                    self.closed = true;
                    break;
                case WINHTTP_CALLBACK_STATUS_REQUEST_ERROR:
                    self.error = static_cast<WINHTTP_ASYNC_RESULT *>(data)->dwError;
                    self.event = event;
                    break;
                case WINHTTP_CALLBACK_STATUS_DATA_AVAILABLE:
                    self.value = *static_cast<DWORD *>(data);
                    self.event = event;
                    break;
                case WINHTTP_CALLBACK_STATUS_READ_COMPLETE:
                    self.received += length;
                    self.value = length;
                    self.event = event;
                    break;
                case WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE:
                case WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE:
                    self.event = event;
                    break;
                default:
                    return;
                }
                if (event != WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING) {
                    self.completed = std::chrono::steady_clock::now();
                }
                self.condition.notify_all();
            }
            bool armed = false;
            const char *api = "WinHTTP";
            std::chrono::milliseconds timeout{30000};
            explicit Request(std::uint64_t &count) : received(count) {}
            static bool open(HINTERNET connection,
                const std::wstring &path,
                const std::wstring &verb,
                DWORD flags,
                std::uint64_t &count,
                std::unique_ptr<Request> &operation_output,
                diagnostics::Failure &operation_failure) {
                auto result = std::make_unique<Request>(count);
                result->handle = WinHttpOpenRequest(connection,
                    verb.c_str(),
                    path.c_str(),
                    nullptr,
                    WINHTTP_NO_REFERER,
                    WINHTTP_DEFAULT_ACCEPT_TYPES,
                    flags);
                if (!result->handle) {
                    operation_failure = failed(GetLastError(), {});
                    return false;
                }
                if (WinHttpSetStatusCallback(result->handle,
                        callback,
                        WINHTTP_CALLBACK_FLAG_ALL_COMPLETIONS | WINHTTP_CALLBACK_FLAG_HANDLES,
                        0) == WINHTTP_INVALID_STATUS_CALLBACK) {
                    operation_failure = failed(GetLastError(), {});
                    return false;
                }
                DWORD_PTR context = reinterpret_cast<DWORD_PTR>(result.get());
                if (!WinHttpSetOption(result->handle, WINHTTP_OPTION_CONTEXT_VALUE, &context, sizeof(context))) {
                    operation_failure = failed(GetLastError(), {});
                    return false;
                }
                result->armed = true;
                operation_output = std::move(result);
                return true;
            }
            ~Request() {
                if (handle) {
                    if (!armed) {
                        WinHttpSetStatusCallback(handle, nullptr, 0, 0);
                    }
                    WinHttpCloseHandle(handle);
                    if (armed) {
                        std::unique_lock lock(mutex);
                        condition.wait(lock, [&] {
                            return closed;
                        });
                    }
                }
            }
            bool start(const char *name, const std::function<BOOL()> &begin, diagnostics::Failure &failure) {
                api = name;
                {
                    const std::lock_guard lock(mutex);
                    event = value = error = 0;
                }
                if (!begin() && GetLastError() != ERROR_IO_PENDING) {
                    failure = failed(GetLastError(), {}, api);
                    return false;
                }
                return true;
            }
            bool wait(DWORD expected,
                DWORD &operation_output,
                diagnostics::Failure &operation_failure,
                std::stop_token cancel,
                std::chrono::steady_clock::time_point deadline) {
                std::unique_lock lock(mutex);
                while (!event) {
                    lock.unlock();
                    if ((cancel).stop_requested()) {
                        operation_failure = diagnostics::cancellation_failure();
                        return false;
                    }

                    if (std::chrono::steady_clock::now() >= deadline) {
                        operation_failure = diagnostics::Failure{
                            "http_transport_failed", std::format("{} timed out after {} ms", api, timeout.count())};
                        return false;
                    }
                    lock.lock();
                    condition.wait_for(lock, std::chrono::milliseconds(50), [&] {
                        return event != 0;
                    });
                }
                if (completed > deadline) {
                    operation_failure = {"http_transport_failed",
                        std::format("{} completed after its {} ms deadline", api, timeout.count())};
                    return false;
                }
                if (error) {
                    const auto code = error;
                    lock.unlock();
                    operation_failure = failed(code, cancel, api);
                    operation_failure.message += std::format(" (configured timeout {} ms)", timeout.count());
                    return false;
                }
                if (event != expected) {
                    operation_failure =
                        diagnostics::Failure{"http_transport_failed", "Unexpected native HTTP completion"};
                    return false;
                }
                operation_output = value;
                return true;
            }
        };

        bool response_headers(HINTERNET h, HttpResponse &out, diagnostics::Failure &failure) {
            DWORD status = 0, size = sizeof(status);
            if (!WinHttpQueryHeaders(
                    h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &size, nullptr)) {
                failure = failed(GetLastError(), {}, "WinHttpQueryHeaders(status)");
                return false;
            }
            out.status_code = static_cast<int>(status);
            size = 0;
            WinHttpQueryHeaders(h, WINHTTP_QUERY_RAW_HEADERS_CRLF, nullptr, nullptr, &size, nullptr);
            if (GetLastError() != ERROR_INSUFFICIENT_BUFFER) {
                failure = failed(GetLastError(), {}, "WinHttpQueryHeaders(size)");
                return false;
            }
            std::wstring raw(size / sizeof(wchar_t), L'\0');
            if (!WinHttpQueryHeaders(h, WINHTTP_QUERY_RAW_HEADERS_CRLF, nullptr, raw.data(), &size, nullptr)) {
                failure = failed(GetLastError(), {}, "WinHttpQueryHeaders(headers)");
                return false;
            }
            raw.resize(size / sizeof(wchar_t));
            std::string text;
            if (!io::encode_utf16(raw, text, failure)) {
                return false;
            }
            auto pos = text.find("\r\n");
            while (pos != std::string::npos) {
                auto next = text.find("\r\n", pos + 2);
                if (next == std::string::npos || next == pos + 2) {
                    break;
                }
                auto line = std::string_view(text).substr(pos + 2, next - pos - 2);
                auto colon = line.find(':');
                if (colon != std::string_view::npos) {
                    auto value = line.substr(colon + 1);
                    while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) {
                        value.remove_prefix(1);
                    }
                    out.headers.emplace_back(lower(line.substr(0, colon)), value);
                }
                pos = next;
            }
            return true;
        }
        struct Wire {
            // The callback counter and read buffer outlive Request's HANDLE_CLOSING wait.
            std::unique_ptr<Reservation> budget;
            std::array<std::uint8_t, 65536> buffer{};
            std::unique_ptr<Handle> connection;
            std::unique_ptr<Request> request;
            std::shared_ptr<Handle> session;
            std::uint64_t count = 0, expected = 0;
            bool length_known = false, done = false;
            std::size_t granted = 0;
            std::chrono::steady_clock::time_point deadline;
        };
        bool open_wire(
            Shared &shared, const Parameters &p, Wire &w, diagnostics::Failure &failure, std::stop_token stop) {
            if (!Reservation::Open(
                    shared.budget_root, p.url, p.verb == "HEAD" ? 0 : p.limit, w.budget, failure, stop)) {
                return false;
            }
            std::wstring wide, verb;
            if (!io::decode_utf8(p.url, wide, failure) || !io::decode_utf8(p.verb, verb, failure)) {
                return false;
            }
            URL_COMPONENTS parts{};
            parts.dwStructSize = sizeof(parts);
            parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = parts.dwUserNameLength =
                parts.dwPasswordLength = DWORD(-1);
            if (!WinHttpCrackUrl(wide.c_str(), static_cast<DWORD>(wide.size()), 0, &parts) || parts.dwUserNameLength ||
                parts.dwPasswordLength ||
                (parts.nScheme != INTERNET_SCHEME_HTTP && parts.nScheme != INTERNET_SCHEME_HTTPS)) {
                failure = {"invalid_http_request", "Expected an HTTP/HTTPS URL without embedded credentials"};
                return false;
            }
            std::wstring host(parts.lpszHostName, parts.dwHostNameLength),
                path(parts.lpszUrlPath, parts.dwUrlPathLength);
            if (parts.dwExtraInfoLength) {
                path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
            }
            {
                std::lock_guard lock(shared.mutex);
                w.session = shared.session;
            }
            w.connection = std::make_unique<Handle>(WinHttpConnect(w.session->value, host.c_str(), parts.nPort, 0));
            if (!w.connection->value) {
                failure = failed(GetLastError(), stop, "WinHttpConnect");
                return false;
            }
            if (!Request::open(w.connection->value,
                    path,
                    verb,
                    parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0,
                    w.budget->received,
                    w.request,
                    failure)) {
                return false;
            }
            auto h = w.request->handle;
            if (!WinHttpSetTimeouts(h,
                    static_cast<int>(p.timeouts.connect.count()),
                    static_cast<int>(p.timeouts.connect.count()),
                    static_cast<int>(p.timeouts.response.count()),
                    static_cast<int>(p.timeouts.read.count()))) {
                failure = failed(GetLastError(), stop, "WinHttpSetTimeouts");
                return false;
            }
            DWORD disable = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
            if (!WinHttpSetOption(h, WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof(disable))) {
                failure = failed(GetLastError(), stop, "WinHttpSetOption(disable)");
                return false;
            }
            std::string headers;
            for (const auto &[name, value] : p.headers) {
                headers += name + ": " + value + "\r\n";
            }
            std::wstring wh;
            if (!io::decode_utf8(headers, wh, failure)) {
                return false;
            }
            // WinHTTP can delay SENDREQUEST_COMPLETE until response bytes arrive.
            // Bound send + headers as one response phase; native connect timeout is
            // configured separately and must not reset this response deadline.
            w.request->timeout = p.timeouts.response;
            w.deadline = std::chrono::steady_clock::now() + p.timeouts.response;
            return w.request->start("WinHttpSendRequest", [&] {
                return WinHttpSendRequest(h,
                    wh.c_str(),
                    static_cast<DWORD>(wh.size()),
                    p.body.empty() ? nullptr : const_cast<std::uint8_t *>(p.body.data()),
                    static_cast<DWORD>(p.body.size()),
                    static_cast<DWORD>(p.body.size()),
                    reinterpret_cast<DWORD_PTR>(w.request.get()));
            }, failure);
        }
    }
    bool CreateSession(const Configuration &c, std::shared_ptr<Handle> &out, diagnostics::Failure &failure) {
        if (c.proxy == ProxyMode::manual) {
            const auto &address = c.proxy_address;
            const auto colon = address.rfind(':');
            std::uint64_t port = 0;
            const auto host =
                colon == std::string::npos ? std::string_view{} : std::string_view(address).substr(0, colon);
            const auto endpoint =
                colon == std::string::npos ? std::string_view{} : std::string_view(address).substr(colon + 1);
            const bool bracketed = host.size() > 2 && host.front() == '[' && host.back() == ']';
            if (host.empty() || host.find_first_of(" /\\\t\r\n;=@?#") != std::string_view::npos ||
                (!bracketed && host.find(':') != std::string_view::npos) || !number(endpoint, port) || port == 0 ||
                port > 65535 || c.proxy_bypass.find_first_of("\r\n") != std::string::npos) {
                failure = {"invalid_http_proxy",
                    "手动 HTTP 代理须为主机:端口（IPv6 使用 [地址]:端口），不支持 SOCKS 或地址内凭据"};
                return false;
            }
        }
        std::wstring proxy, bypass;
        if (!io::decode_utf8(c.proxy_address, proxy, failure) || !io::decode_utf8(c.proxy_bypass, bypass, failure)) {
            return false;
        }
        if (c.proxy == ProxyMode::manual && proxy.empty()) {
            failure = {"invalid_http_proxy", "Manual proxy requires an address"};
            return false;
        }
        auto handle = WinHttpOpen(L"QCoDex/0.1",
            c.proxy == ProxyMode::system       ? WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
                : c.proxy == ProxyMode::direct ? WINHTTP_ACCESS_TYPE_NO_PROXY
                                               : WINHTTP_ACCESS_TYPE_NAMED_PROXY,
            c.proxy != ProxyMode::manual ? WINHTTP_NO_PROXY_NAME : proxy.c_str(),
            c.proxy != ProxyMode::manual || bypass.empty() ? WINHTTP_NO_PROXY_BYPASS : bypass.c_str(),
            WINHTTP_FLAG_ASYNC);
        if (!handle) {
            failure = failed(GetLastError(), {}, "WinHttpOpen");
            return false;
        }
        out = std::make_shared<Handle>(handle);
        return true;
    }
    unsigned Shared::Admit(unsigned wanted, std::stop_token stop, diagnostics::Failure &failure) {
        std::unique_lock lock(mutex);
        for (;;) {
            if (stop.stop_requested() || shutdown.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return 0;
            }
            if (active < configuration.concurrency) {
                unsigned count = (std::min)(wanted, configuration.concurrency - active);
                active += count;
                return count;
            }
            changed.wait_for(lock, std::chrono::milliseconds(25));
        }
    }
    void Shared::Release(unsigned count) {
        std::lock_guard lock(mutex);
        active -= count;
        changed.notify_all();
    }
    bool Shared::Acquire(
        std::size_t requested, std::size_t &granted, std::stop_token stop, diagnostics::Failure &failure) {
        std::unique_lock lock(mutex);
        for (;;) {
            if (stop.stop_requested() || shutdown.stop_requested()) {
                failure = diagnostics::cancellation_failure();
                return false;
            }
            auto rate = configuration.bytes_per_second;
            if (!rate) {
                granted = requested;
                return true;
            }
            auto now = std::chrono::steady_clock::now();
            auto capacity = (std::max)(double(rate) / 20., 1.);
            tokens = (std::min)(tokens + std::chrono::duration<double>(now - updated).count() * double(rate), capacity);
            updated = now;
            granted = (std::max)(std::size_t(1), (std::min)(requested, static_cast<std::size_t>(capacity)));
            if (tokens >= double(granted)) {
                tokens -= double(granted);
                return true;
            }
            changed.wait_for(lock, std::chrono::milliseconds(10));
        }
    }
    void Shared::Refund(std::size_t unused) {
        std::lock_guard lock(mutex);
        tokens = (std::min)(tokens + double(unused), (std::max)(double(configuration.bytes_per_second) / 20., 1.));
        changed.notify_all();
    }
    // Caller owns physical admission for the entire batch.
    bool Exchange(Shared &shared,
        const std::vector<Parameters> &params,
        std::vector<std::shared_ptr<HttpResponse>> &responses,
        const Sink &sink,
        const HeadersCheck &check,
        std::stop_token stop,
        diagnostics::Failure &failure) {
        std::vector<std::unique_ptr<Wire>> wires;
        responses.clear();
        bool ok = [&] {
            for (const auto &p : params) {
                wires.push_back(std::make_unique<Wire>());
                responses.push_back(std::make_shared<HttpResponse>());
                if (!open_wire(shared, p, *wires.back(), failure, stop)) {
                    return false;
                }
            }
            DWORD ignored;
            for (std::size_t i = 0; i < wires.size(); ++i) {
                auto &w = *wires[i];
                auto &r = *w.request;
                if (!r.wait(WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE, ignored, failure, stop, w.deadline)) {
                    return false;
                }
                r.timeout = params[i].timeouts.response;
                if (!r.start("WinHttpReceiveResponse", [&] {
                    return WinHttpReceiveResponse(r.handle, nullptr);
                }, failure)) {
                    return false;
                }
            }
            for (std::size_t i = 0; i < wires.size(); ++i) {
                auto &w = *wires[i];
                auto &r = *w.request;
                const auto &p = params[i];
                auto &response = *responses[i];
                if (!r.wait(WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE, ignored, failure, stop, w.deadline) ||
                    !response_headers(r.handle, response, failure)) {
                    return false;
                }
                if (check && !check(i, response, failure)) {
                    return false;
                }
                auto length = response.GetHeader("Content-Length");
                w.done = p.verb == "HEAD" || response.status_code == 204 || response.status_code == 304;
                w.length_known = !length.empty();
                if (!w.done && w.length_known && (!number(length, w.expected) || w.expected > p.limit)) {
                    failure = {"http_response_limit",
                        std::format("HTTP {} Content-Length exceeds response limit {}", response.status_code, p.limit)};
                    return false;
                }
            }
            for (;;) {
                bool pending = false;
                // Issue all reads before waiting: segments share one Jobs worker.
                for (std::size_t i = 0; i < wires.size(); ++i) {
                    auto &w = *wires[i];
                    if (w.done) {
                        continue;
                    }
                    pending = true;
                    auto wanted = static_cast<std::size_t>(
                        (std::min)(std::uint64_t(w.buffer.size()), params[i].limit + 1 - w.count));
                    if (!shared.Acquire(wanted, w.granted, stop, failure)) {
                        return false;
                    }
                    auto &r = *w.request;
                    r.timeout = params[i].timeouts.read;
                    w.deadline = std::chrono::steady_clock::now() + r.timeout;
                    if (!r.start("WinHttpReadData", [&] {
                        return WinHttpReadData(r.handle, w.buffer.data(), static_cast<DWORD>(w.granted), nullptr);
                    }, failure)) {
                        return false;
                    }
                }
                if (!pending) {
                    break;
                }
                for (std::size_t i = 0; i < wires.size(); ++i) {
                    auto &w = *wires[i];
                    if (w.done) {
                        continue;
                    }
                    if (stop.stop_requested()) {
                        failure = diagnostics::cancellation_failure();
                        return false;
                    }
                    DWORD got;
                    if (!w.request->wait(WINHTTP_CALLBACK_STATUS_READ_COMPLETE, got, failure, stop, w.deadline)) {
                        return false;
                    }
                    shared.Refund(w.granted - got);
                    w.count += got;
                    if (w.count > params[i].limit) {
                        failure = {"http_response_limit", "Received HTTP body exceeds configured limit"};
                        return false;
                    }
                    if (got && !sink(i, std::span(w.buffer.data(), got), failure)) {
                        return false;
                    }
                    if (!got) {
                        w.done = true;
                        if (w.length_known && w.count != w.expected) {
                            failure = {"http_length_mismatch", "HTTP body differs from Content-Length"};
                            return false;
                        }
                    }
                }
            }
            return true;
        }();
        // Close and drain native callbacks before reading their byte counters or
        // destroying buffers. Account bytes from failed and cancelled reads too.
        for (auto &w : wires) {
            w->request.reset();
        }
        for (auto &w : wires) {
            if (w->budget) {
                if (diagnostics::Failure settlement; !w->budget->Settle(ok, settlement)) {
                    if (!failure.code.empty()) {
                        settlement.message += "; original failure: " + failure.message;
                    }
                    failure = std::move(settlement);
                    ok = false;
                }
            }
        }
        if (!ok && !params.empty()) {
            const auto &t = params.front().timeouts;
            const int status = responses.empty() ? 0 : responses.front()->status_code;
            failure.message += std::format(" [HTTP status {}; timeouts connect={} ms, response={} ms, read={} ms]",
                status,
                t.connect.count(),
                t.response.count(),
                t.read.count());
        }
        return ok;
    }
    bool Transfer(Shared &shared,
        const Parameters &p,
        std::shared_ptr<HttpResponse> &output,
        std::stop_token stop,
        const TransferProgress &progress,
        diagnostics::Failure &failure) {
        if (!p.file.empty()) {
            return FileTransfer(shared, p, output, stop, progress, failure);
        }
        auto count = shared.Admit(1, stop, failure);
        if (!count) {
            return false;
        }
        struct Release {
            Shared &s;
            ~Release() {
                s.Release(1);
            }
        } release{shared};
        const bool retryable =
            p.verb == "GET" || p.verb == "HEAD" || p.verb == "OPTIONS" || p.verb == "PUT" || p.verb == "DELETE";
        for (unsigned attempt = 0;; ++attempt) {
            std::vector<std::shared_ptr<HttpResponse>> responses;
            std::vector<std::uint8_t> content;
            std::uint64_t total = 0;
            auto ok = Exchange(shared, {p}, responses, [&](std::size_t, auto bytes, diagnostics::Failure &) {
                content.insert(content.end(), bytes.begin(), bytes.end());
                if (progress) {
                    progress(content.size(), total);
                }
                return true;
            }, [&](std::size_t, const HttpResponse &response, diagnostics::Failure &) {
                number(response.GetHeader("Content-Length"), total);
                return true;
            }, stop, failure);
            if (!responses.empty()) {
                output = responses.front();
                if (ok) {
                    output->content = std::move(content);
                }
            }
            if (ok) {
                failure = {};
                return true;
            }
            if (!retryable || attempt == 2 || stop.stop_requested() || failure.code != "http_transport_failed") {
                return false;
            }
            for (unsigned pause = 0; pause < (attempt + 1) * 10 && !stop.stop_requested(); ++pause) {
                std::this_thread::sleep_for(std::chrono::milliseconds(25));
            }
        }
    }
}
