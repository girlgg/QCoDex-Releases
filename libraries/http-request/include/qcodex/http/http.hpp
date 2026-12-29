#pragma once
#include <qcodex/delegates/delegate.hpp>
#include <qcodex/diagnostics/failure.hpp>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace qcodex::jobs {
    class Executor;
}

namespace qcodex::http {
    class HttpRequest;
    using RequestPtr = std::shared_ptr<HttpRequest>;

    /**
     * @brief HTTP 响应值；通过 ResponsePtr 发布后只读，失败时也可能携带已收到的响应头。
     */
    struct HttpResponse {
        /**
         * @brief 服务器返回的 HTTP 状态码，尚未收到状态时为 0。
         */
        int status_code = 0;
        /**
         * @brief 保留收到顺序和重复项的响应头，名称查询不区分 ASCII 大小写。
         */
        std::vector<std::pair<std::string, std::string>> headers;
        /**
         * @brief 内存响应体；文件模式不在这里保留完整正文。
         */
        std::vector<std::uint8_t> content;
        /**
         * @brief 文件模式成功发布后的最终路径，未发布时为空。
         */
        std::filesystem::path completed_file;

        /**
         * @brief 返回首个名称匹配的响应头值，找不到时返回空字符串。
         */
        std::string GetHeader(std::string_view name) const;
    };

    using ResponsePtr = std::shared_ptr<const HttpResponse>;
    /**
     * @brief 完成通知，参数依次为请求、可为空的响应和最终成功状态。
     * @note 在请求选定的回调线程执行；同步请求也走相同的完成通知。
     */
    using Completion = delegates::Delegate<void(RequestPtr, ResponsePtr, bool)>;
    /**
     * @brief 传输进度通知，参数依次为请求、已接收正文的字节数和预计总字节数。
     */
    using Progress = delegates::Delegate<void(RequestPtr, std::uint64_t, std::uint64_t)>;

    /**
     * @brief 单次请求从 created 到处理或终态的状态快照。
     */
    enum class RequestState {
        created,
        processing,
        completed,
        failed,
        cancelled
    };

    /**
     * @brief 回调直接在执行线程运行，或由已安装的主线程投递器排队。
     */
    enum class CallbackThread {
        background,
        main
    };

    /**
     * @brief WinHTTP 代理来源：系统、直连或手工地址。
     */
    enum class ProxyMode {
        system,
        direct,
        manual
    };

    /**
     * @brief 模块级网络准入、限速及代理设置；更新时在锁内替换共享配置与会话。
     */
    struct Configuration {
        /**
         * @brief 允许同时占用的物理请求数，合法范围为 1..32。
         */
        std::uint32_t concurrency = 4;
        /**
         * @brief 全模块正文接收速率上限，单位 B/s；0 表示不限速。
         */
        std::uint64_t bytes_per_second = 0;
        ProxyMode proxy = ProxyMode::system;
        std::string proxy_address;
    };

    /**
     * @brief 连接、响应及读取阶段的超时，单位毫秒；各值必须大于 0 且不超过 INT_MAX。
     */
    struct Timeouts {
        std::chrono::milliseconds connect{30000}, response{30000}, read{30000};
    };

    /**
     * @brief 进程内 HTTP 会话、活动请求和下载预算的所有者。
     * @note runtime 在 Executor 存活期间初始化和关闭本模块；Shutdown 会等待传输排空。
     */
    class HttpModule final {
    public:
        /**
         * @brief 接管回调并投递到主线程的函数；排队任务的执行寿命由桌面适配管理。
         */
        using MainThreadPost = std::function<void(std::function<void()>)>;

        static HttpModule &Get();

        /**
         * @brief 建立原生会话并开始接受请求。
         * @param[in] budget_root 累计下载账本和预留锁的所在目录。
         * @param[in] executor 借用的共享执行器，须存活至 Shutdown 完成。
         * @param[in] configuration 本次初始化的网络配置值。
         * @param[out] failure 返回 false 时的原因。
         * @return 初始化成功为 true；重复初始化或配置非法时返回 false 并提供诊断。
         * @note 借用的 Executor 必须存活至 Shutdown 完成，不由模块销毁。
         */
        bool Initialize(std::filesystem::path budget_root,
            jobs::Executor &executor,
            Configuration configuration,
            diagnostics::Failure &failure);

        /**
         * @brief 校验并替换后续网络操作使用的模块配置；失败时提供诊断。
         */
        bool Configure(Configuration, diagnostics::Failure &);

        /**
         * @brief 复制当前共享配置；未初始化时返回默认配置值。
         */
        Configuration GetConfiguration() const;

        /**
         * @brief 安装后续提交请求采用的主线程投递器；提交时捕获该函数。
         */
        void SetMainThreadPost(MainThreadPost);

        /**
         * @brief 创建独立的单次请求，调用方与活动请求登记共享所有权。
         */
        RequestPtr CreateRequest();

        /**
         * @brief 停止新请求提交，不单独取消已接受的请求。
         */
        void StopAccepting();

        /**
         * @brief 停止接受、取消活动请求并等待传输排空，再释放共享会话。
         * @warning 由所有者线程在 Executor 销毁前调用；不得在完成回调中等待本次请求排空。
         */
        void Shutdown();
        ~HttpModule();

    private:
        HttpModule();

        friend class HttpRequest;
        struct Impl;
        std::unique_ptr<Impl> impl;
    };

    /**
     * @brief 单次 HTTP 请求，提交时冻结参数、委托副本和回调投递方式。
     * @note 在同一所有者线程上先配置并绑定，再调用任一 Process 入口；提交后不可复用。
     * 返回的委托引用不得与提交并发修改。setter 在冻结后抛出 std::logic_error。
     */
    class HttpRequest final : public std::enable_shared_from_this<HttpRequest> {
    public:
        ~HttpRequest();

        /**
         * @brief 设置请求 URL，提交前保存参数副本。
         */
        void SetURL(std::string);

        /**
         * @brief 设置 HTTP 方法并转成 ASCII 大写，提交时检查 token 合法性。
         */
        void SetVerb(std::string);

        /**
         * @brief 按不区分大小写的名称替换或追加请求头；提交时检查非法换行。
         */
        void SetHeader(std::string name, std::string value);

        /**
         * @brief 接管请求正文的字节存储。
         */
        void SetContent(std::vector<std::uint8_t>);

        /**
         * @brief 设置各阶段超时，提交时校验合法范围。
         */
        void SetTimeouts(Timeouts);

        /**
         * @brief 设置最大响应正文字节数，必须非零且小于累计预算上限。
         */
        void SetResponseSizeLimit(std::uint64_t);

        /**
         * @brief 设置文件下载最终路径；传输使用旁路临时文件，成功后发布。
         */
        void SetResponseFile(std::filesystem::path);
        /// @brief 完整接收后、发布前核验文件。相同目标及内容身份可共享同一下载。
        using FileValidator =
            std::function<bool(const std::filesystem::path &, diagnostics::Failure &, std::stop_token)>;
        void SetFileValidation(std::string identity, FileValidator validator);

        /**
         * @brief 开关文件模式的状态校验与断点续传。
         */
        void SetResumeEnabled(bool);

        /**
         * @brief 开关可满足范围与验证条件时的分段文件传输。
         */
        void SetParallelTransferEnabled(bool);

        /**
         * @brief 选择回调线程；main 模式要求提交前安装投递器。
         */
        void SetCallbackThread(CallbackThread);

        /**
         * @brief 借用可绑定的完成委托，仅在提交前修改。
         */
        Completion &OnProcessRequestComplete();

        /**
         * @brief 借用可绑定的进度委托，仅在提交前修改。
         */
        Progress &OnRequestProgress();

        /**
         * @brief 尝试接受后台执行；返回值表示提交是否成功，不表示 HTTP 已成功。
         * @retval false 提交或校验失败，首次处理仍结算一次；重复提交不再次通知。
         * @note 完成回调在传输、模块和请求锁之外执行。
         */
        bool ProcessRequest();
        /**
         * @brief 在调用线程执行传输并结算，完成回调仍遵循指定投递方式。
         * @param[out] output 可为空的响应，失败时也可能保留已接收响应信息。
         * @param[out] failure 失败或取消诊断，入口先清空。
         * @param[in] cancel 外部取消令牌，与模块关闭和请求取消共同作用。
         * @return 请求完成状态；false 时诊断描述失败或取消。
         * @note 入口清空响应和诊断，失败时响应可能含已接收的信息，不能当作完整正文使用。
         * 取消可在读取中发生，已经发布的文件不会伪装成回滚。
         */
        bool ProcessRequestSync(ResponsePtr &output, diagnostics::Failure &failure, std::stop_token cancel = {});

        /**
         * @brief 请求协作式取消并取消已登记的后台任务；不阻塞等待完成。
         */
        void CancelRequest();

        /**
         * @brief 在锁内复制当前请求状态。
         */
        RequestState GetState() const;

        /**
         * @brief 在锁内复制当前保存的诊断；终态后用于解释失败。
         */
        diagnostics::Failure GetFailure() const;

    private:
        friend class HttpModule;

        HttpRequest();

        bool Begin(diagnostics::Failure &);

        bool Run(ResponsePtr &, diagnostics::Failure &, std::stop_token);

        void Finish(ResponsePtr, diagnostics::Failure, bool);

        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
