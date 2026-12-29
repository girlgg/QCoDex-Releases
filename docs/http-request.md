# HTTP 请求

链接 `QCoDex::HttpRequest`，包含 `<qcodex/http/http.hpp>`。`qcodex::http` 提供进程内 `HttpModule`、一次性 `HttpRequest` 和完成响应 `HttpResponse`。runtime 显式初始化模块、共享 Jobs 执行能力和配置；业务不传递 Executor、WinHTTP 句柄或网络 Service。

```cpp
auto request = http::HttpModule::Get().CreateRequest();
request->SetURL(url);
request->SetVerb("GET");
request->SetHeader("Accept-Encoding", "identity");
request->OnProcessRequestComplete().BindLambda(
    [](http::RequestPtr request, http::ResponsePtr response, bool transport_success) {
        // 传输成功后仍需检查 status_code、业务身份和内容。
    });
bool accepted = request->ProcessRequest();
```

`ProcessRequest()` 明确启动后台请求，返回是否被 Jobs 接受；`false` 的首次提交也结算并通知一次。已提交请求再次调用 Process 返回 false，不改变原请求或再次通知。管理器持有排队和执行中的请求。同步使用 `ProcessRequestSync(response, failure, cancel)`，直接共享传输实现，不排队 Job、不等待主线程回调；返回值仅表示传输是否完整。HTTP 403 / 404 / 416 等响应保留状态码、响应头和正文，不作为传输失败。重定向保持原状态，由业务明确选择后续请求。

请求提交前在同一拥有线程设置 URL、方法、头、body、超时、响应上限、文件与回调。提交冻结参数及委托副本；之后 Set 方法拒绝修改。委托引用不得与提交并发修改，捕获对象的线程和寿命遵循[Delegates 契约](delegates.md)。异步完成和进度默认在后台工作执行；同步入口默认在调用线程通知，无法接受的首次提交也在提交线程通知。`CancelRequest()` 可跨线程请求取消；已完成的文件发布不被迟到取消伪装为回滚。

`SetCallbackThread(CallbackThread::main)` 明确选择主线程投递，Desktop 装配 SDL 主线程排队投递。没有装配时首次提交失败。同步传输不等待投递后的通知，调用者必须为排队回调选择合适的弱绑定/捕获寿命。关闭 HTTP 必须由拥有线程执行，不能从 HTTP 工作或其内联回调里等待自身退出。原生 WinHTTP 锁中不调用业务回调；关闭请求后等待 HANDLE_CLOSING，才释放读缓冲和回调状态。

默认内存响应上限 512 MiB，`SetResponseSizeLimit` 设置当前业务的接收上限，超限失败且不交付部分内容。`Timeouts` 分别设置连接、发送与响应头阶段、每次读取超时，单位毫秒；默认各 30 秒。限速等待不消耗读取超时。诊断包含失败 API、原生错误和实际配置超时。内存请求的 GET / HEAD / OPTIONS / PUT / DELETE 瞬时传输失败最多重试两次，文件请求自动重试 GET / HEAD；POST 等非幂等方法不自动重试，HTTP 错误状态不自动重试。所有实际接收的重试/失败字节均计费。

`SetResponseFile(path)` 使用分块文件接收，不在 HTTP 库构造完整内存副本；`completed_file` 只在完整接收后提供。`SetResumeEnabled(true)` 与 `SetParallelTransferEnabled(true)` 启用自动续传和最多四段重叠传输；手工 Range 保留原语义，不叠加自动分段。自动处理先 HEAD 核对长度、identity 编码、Accept-Ranges 与强 ETag，发送 Range / If-Range，并严格核对 206、Content-Range、Content-Length 和 ETag。协议依据 [RFC 9110](https://www.rfc-editor.org/rfc/rfc9110.html#section-13.1.5)。弱 ETag 或不满足条件时完整传输；服务器忽略 Range、返回 200 / 416、表示改变或范围响应不一致时从头接收，绝不把新响应追加到旧区间。

文件接收在目标旁创建独立的任务临时文件（显式续传时使用独立目录），接收正文后调用 `SetFileValidation` 注册的内容核验，通过后同卷原子改名。相同目标、URL、请求头、大小限制和内容身份的 GET 在进程内共享进度，最后一个订阅取消才中断传输。多实例各自接收，发布冲突时验证已有副本。名称 CSV 校验 Git blob，发布包校验长度和 SHA-256。常规失败和取消清理本任务文件。下次下载相同目标时仅回收能确认原进程已退出的专用临时文件或目录。显式开启续传的大包在可恢复网络中断时才保留 `.resume` 目录，下次通过改名独占接管并核对 URL、长度和强 ETag。分段共用网络并发准入及带宽令牌。CDN 原生布局与解码仍由 asset-readers 管理。

配置沿用 EXE 同级 `config/downloads.json` 的既有格式和 `automatic_images` / `concurrency` / `speed_limit_mib`。其中 automatic_images 仍为业务策略。可选 `proxy_mode` 为 `system`（默认）、`direct` 或 `manual`。手动地址使用 `proxy_address`，手动模式的请求统一走此代理。系统模式采用 Windows 的代理设置。读取旧配置时忽略 `proxy_bypass`，保存时省略该字段。网络并发 1..32，与 Jobs 的整个资源准备通道限额分开。配置变更由 HTTP 模块处理，新会话替换不销毁在途请求仍使用的会话。

累计 20 GiB 预算继续使用原数据目录 `downloads/budget.json`、`budget.lock` 及 `qcodex.download-budget/1` schema，不清零、不使业务缓存失效。每个物理请求先并发预留接收上限，再结算实际接收量；失败、取消及重复区间照实计费。结算失败作为请求失败报告，并保留完整预留；崩溃遗留而无法核实的预留继续占用预算，不自动清空。固定依赖准备脚本沿用相同账本协议。

桌面“设置 → 下载”编辑代理草稿，点击“应用代理”统一校验并生效，再原子保存。保存失败不会撤销已生效配置，可点击“重试保存”。手动代理格式为 `主机:端口`，IPv6 为 `[地址]:端口`。`127.0.0.1:7890` 仅为示例，实际端口由代理软件决定。使用 WinHTTP HTTP 代理承载 HTTP/HTTPS，不支持 SOCKS5 或地址内凭据。CLI 和业务请求共用同一配置。

“测试连接”仅在用户点击时向 GitHub API 和实际词库下载域名 raw.githubusercontent.com 发出 HEAD 请求，显示耗时、HTTP 状态和失败原因；使用当前生效配置，未应用草稿时禁用。403/407/429 等状态不表示可以下载，HEAD 成功也不保证后续资源内容或权限始终有效。测试不获取词库或大文件，仍使用原累计下载预算。

原生传输诊断区分名称解析、连接、系统代理、TLS 与超时阶段，保留 WinHTTP 错误码；传输完成与 HTTP 状态仍分开。代理来源与承载限制依据 [WinHttpOpen](https://learn.microsoft.com/en-us/windows/win32/api/winhttp/nf-winhttp-winhttpopen)。
