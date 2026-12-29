#pragma once
#include <qcodex/http/http.hpp>
#include <qcodex/io/atomic_file.hpp>
#include <Windows.h>
#include <winhttp.h>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <span>

namespace qcodex::http::detail {
    /**
     * @brief 请求参数快照；Begin 复制后供传输只读使用，不借用 setter 的实参。
     */
    struct Parameters {
        std::string url, verb = "GET";
        std::vector<std::pair<std::string, std::string>> headers{{"Accept-Encoding", "identity"}};
        std::vector<std::uint8_t> body;
        Timeouts timeouts;
        std::uint64_t limit = 512ull * 1024 * 1024;
        std::filesystem::path file;
        std::string identity;
        HttpRequest::FileValidator validate;
        bool resume = false, parallel = false;
        CallbackThread callback_thread = CallbackThread::background;
    };

    std::string lower(std::string_view);

    bool number(std::string_view, std::uint64_t &);

    /**
     * @brief 独占关闭一个 WinHTTP 句柄；共享会话通过 shared_ptr 延长其寿命。
     */
    struct Handle {
        HINTERNET value = nullptr;

        explicit Handle(HINTERNET value = nullptr) : value(value) {}

        ~Handle() {
            if (value) {
                WinHttpCloseHandle(value);
            }
        }

        Handle(const Handle &) = delete;
    };

    /**
     * @brief 跨请求共享的会话、并发准入与令牌桶；配置和计数由 mutex 保护。
     */
    struct Shared {
        struct Download;
        std::vector<std::shared_ptr<Download>> downloads;
        std::filesystem::path budget_root;
        std::shared_ptr<Handle> session;
        Configuration configuration;
        std::mutex mutex;
        std::condition_variable changed;
        unsigned active = 0;
        double tokens = 0;
        std::chrono::steady_clock::time_point updated = std::chrono::steady_clock::now();
        std::stop_source shutdown;

        /// @brief 原子取得不超过 wanted 的物理请求名额，不嵌套等待另一批准入。
        unsigned Admit(unsigned wanted, std::stop_token, diagnostics::Failure &);

        void Release(unsigned);

        bool Acquire(std::size_t, std::size_t &, std::stop_token, diagnostics::Failure &);

        void Refund(std::size_t);
    };

    /**
     * @brief 跨进程累计预算的持久预留，所有正常退出路径显式 Settle。
     * @note 析构不撤销未结算预留；异常中断继续计占，不能凭析构假定网络未接收。
     */
    struct Reservation {
        std::filesystem::path root;
        std::string id, url;
        /**
         * @brief 此次尝试实际接收的正文字节数，失败与重试接收量也计入预算。
         */
        std::uint64_t received = 0;
        bool active = false;

        Reservation(const std::filesystem::path &, std::string_view);

        static bool Open(const std::filesystem::path &,
            std::string_view,
            std::uint64_t,
            std::unique_ptr<Reservation> &,
            diagnostics::Failure &,
            std::stop_token);

        /**
         * @brief 把已接收量累计到账本并移除预留；仅保存成功后清除 active。
         */
        bool Settle(bool, diagnostics::Failure &);

        /// @note 未结算预留继续计占，正常路径必须显式 Settle。
        ~Reservation() = default;
    };

    using Sink = std::function<bool(std::size_t, std::span<const std::uint8_t>, diagnostics::Failure &)>;
    using HeadersCheck = std::function<bool(std::size_t, const HttpResponse &, diagnostics::Failure &)>;
    using TransferProgress = std::function<void(std::uint64_t, std::uint64_t)>;
    /**
     * @brief 先启动全部物理请求，再重叠原生异步读取，不创建子 Jobs。
     * @note 回调与响应存储须存活至调用返回；失败时不能将局部响应视为完整传输。
     */
    bool Exchange(Shared &,
        const std::vector<Parameters> &,
        std::vector<std::shared_ptr<HttpResponse>> &,
        const Sink &,
        const HeadersCheck &,
        std::stop_token,
        diagnostics::Failure &);

    bool Transfer(Shared &,
        const Parameters &,
        std::shared_ptr<HttpResponse> &,
        std::stop_token,
        const TransferProgress &,
        diagnostics::Failure &);

    bool FileTransfer(Shared &,
        const Parameters &,
        std::shared_ptr<HttpResponse> &,
        std::stop_token,
        const TransferProgress &,
        diagnostics::Failure &);

    bool CreateSession(const Configuration &, std::shared_ptr<Handle> &, diagnostics::Failure &);
}
