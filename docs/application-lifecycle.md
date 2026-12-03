# 启动与退出

`QCoDex.exe` 使用 Windows GUI 子系统，`QCoDex-Cmd.exe` 使用 Console 子系统；两次链接复用 `qcodex_app` 的全部对象，并调用同一个 `wWinMain`。Console 命令可以直接获取输出、重定向和退出码。两个入口支持同一套命令，启动脚本对交互式 `ui` 选择 GUI，CLI、`ui --offscreen` 和 `ui --script` 选择 Console。

`app/runtime/launch.cpp` 直接调用 `pre_init()`、`init()`、`run()`，由本次启动的 `LaunchContext` 持有参数、服务和前端，在离开作用域时调用 `shutdown()`。`init()` 依次创建所需服务与桌面前端；没有通用阶段注册或调度器。共享应用流程在 `app/operations/`，语法、命令映射与终端脚本在 `app/cli/`。帮助、版本和无效参数在 `pre_init()` 结束；诊断查询不创建业务数据库或 GPU。CLI 执行命令后退出，不创建 Qt 应用。材质命令和无窗口 GPU 捕获按需准备编译器；完整桌面和 UI 离屏创建 Qt、窗口宿主及原生 Vulkan。

Runtime 的私有构造在 `runtime.cpp` 直接创建格式读取器和组装实现，初始化失败由成员所有权清理；只有完成词库、HTTP 模块和目录初始化的实例才交给启动上下文。成员按依赖声明，服务先排空借用工作，执行器在底层来源资源销毁前停止。启动上下文另行按需持有同进程共享的材质 Compiler / CompilerCache，性能采样输入单独保存，不属于 CLI 服务所有权。

桌面 `Session::create` 接收 Qt argc/argv、固定类型的服务借用视图、SessionOptions 和关闭回调。来源与工作区视图仅在前端装配时展开，控制器继续接收自身实际依赖；Qt 可修改 argc/argv，其字符串和指针存储由启动上下文保持到 Session 销毁。单实例和可拒绝关闭仍由启动端与窗口宿主连接。

普通交互桌面的实例标识由 runtime 定义为 `Local\QCoDex.Desktop`，对应 `.Owner` mutex、自动复位的 `.Activate` 事件和手动复位的 `.Closing` 事件。`Local` 将命名对象限制在同一 Windows 登录会话；不同安装目录和 data-root 仍共用产品级桌面所有权。普通 CLI、离屏及带脚本的桌面绕过此策略。通知仅请求恢复已有窗口，不转发命令、文件、脚本或项目；`notified` 只表示已发送通知，未确认窗口响应，也不保证置前。

`libraries/instance` 只负责标识对应的 Windows 对象、所有权、通知与退出交接，保持 Qt-free。次级进程在每次发送通知前，由 runtime 同步调用 Desktop 的前台授权函数；当前未交换 owner PID，故使用 `ASFW_ANY`（允许所有进程），Windows 可能拒绝授权。Desktop 使用 `QWinEventNotifier` 等待自动复位事件；原生等待已消费通知，activated 回调不再 wait/reset，恢复窗口后尝试置前，失败时提醒。请求可在 Qt 监听建立前保留，多次请求允许合并。notifier 和窗口在 GUI 线程使用；Session 销毁先销毁 notifier，再由 runtime 在取得 mutex 的原线程释放实例句柄。

关闭协商被拒绝时保持监听和所有权；最终退出才标记 closing，后继等待 mutex 释放，正常关闭或异常遗弃均可接管，竞争者仅一个取得所有权，其余通知新 owner。实例仅保护桌面会话的启动与退出交接，不是数据库或配置锁。一次桌面销毁后立即释放所有权，普通 CLI 会话仍可继续命令并重开桌面；最终 runtime 清理与业务数据正确性不能依赖此锁。

CLI 命令映射消费显式结果并选择退出码；UI 操作的脚本、目标、属性、尺寸和等待错误返回正常失败，逐操作错误继续使用 stdout 的 `ok:false` 协议。

启动上下文直接使用布尔判断和退出码，CLI 参数解析返回 `CommandLine` 的明确无效状态。普通 `diagnostics::Failure` 保留错误码、消息、取消种类和原生系统错误码，不归任务命名空间。实际逐项失败在拥有来源和资产身份的最终业务边界记录；CLI、桌面通知及任务呈现只为尚未记录的最终失败补记，日志不重复输出 stderr。同一次 Failure 的副本共享原子记录凭据；真实重试创建新的失败，已缓存失败再次呈现不代表新的解析尝试。只有接口报告失败时才解释 Failure，成功步骤留下的旧诊断不写日志。材质读取在所属模块内保留结构化错误；取消数据由 Diagnostics 构造。

业务服务、技术库、格式读取器和前端适配的同步步骤使用普通值、具体报告或布尔状态及显式输出 / 诊断，不返回 `tasks::Result<T>`，也不通过别名包装。任务在真正的异步入口立即启动，`Result` 只承担工作交付与完成消费；同步步骤之间不创建 Task、Promise 或 Future。来源引用、依赖、lease 和请求代次仍须在发布前复核，取消不覆盖已提交的业务报告。

异步适配负责将普通业务步骤的返回值及诊断交给 Jobs，需要安全边界暂停的异步编排返回 `jobs::Work<T>`；Jobs 的 launch 统一持有、恢复和销毁执行状态，完成载荷包含状态及可选的完整 `Failure`，预览会话和桌面回调直接消费这些值。线程间不传递异常对象。Qt 的 void 回调在发布结果前检查内部操作的结果；未处理缺陷仍进入进程故障处理。JSON、原生 Vulkan 等异常 API 仅在其实际调用边界转换。

设置与来源登记持久化通过显式 IO、SQLite 和事务结果传递正常失败。来源服务的格式识别、扫描、绑定复核及登记操作同样返回结果；CLI 与对应桌面回调消费结果。成功提交后不再用迟到取消覆盖成功，未提交事务由所有权回滚。

测量使用具名作用域记录初始化、运行、关闭请求和清理耗时；崩溃诊断不维护人工阶段。CLI 命令映射不参与启动顺序。

可见桌面使用 Qt 自有事件循环。窗口关闭、Qt 退出请求及 UI 的 quit 操作通过 `request_exit()` 调用桌面 `prepare_exit()`：未保存确认或保存失败可以拒绝关闭，继续原来的事件循环；获准后放行 Qt 的最终 Close 事件。`run()` 返回的 CLI、脚本或 JSONL 结果是最终结果，不因退出被拒绝而重新分派命令或进入另一个事件循环。脚本需要处理关闭确认时，应在数组或管道结束前继续操作。

`shutdown()` 不再询问是否退出，也不覆盖命令退出码。它先标记实例最终退出并停止任务执行器，取消并等待现有 worker；随后销毁桌面及其事件监听。桌面退休自己的任务和场景图，并在设备对象释放前等待原生 GPU 工作完成，再释放材质和业务服务。普通 CLI 会话在一次桌面结束后仍可继续使用同一个执行器；执行器的最终停止只由 runtime 负责。帮助、版本、初始化失败和正常返回均只清理已创建的资源；桌面初始化中途失败也通过所有权释放已构造部分。

独立的 `libraries/diagnostics` 集中处理未处理 Windows 异常、terminate、abort / 断言、invalid CRT parameter 和显式 fatal，记录后以 `3` 终止进程，不调用正常退出委托。普通日志按整条记录串行写入；崩溃路径不等待普通日志锁。首个故障线程负责记录，其他故障线程等待进程结束；记录线程自身再次故障则立即终止。文本记录原因、进程和故障线程 ID、版本 / 构建配置、编译信息、EXE 加载基址，以及可取得的 x64 寄存器与最多 64 个原始栈地址。Windows 异常直接使用原始 `EXCEPTION_POINTERS`，记录异常码、标志、故障地址和异常参数；其他入口仅捕获当前处理线程的真实 `CONTEXT`，明确原始异常码 / 地址不可得，不合成异常。terminate 只区分有无活动 C++ 异常，不能还原原始 throw 现场或类型。栈展开可能因优化、损坏或不可用的展开信息提前停止。

普通运行日志只记录 WARNING / ERROR，正常启动、扫描、加载、进度及完成保持静默；取消、正常能力探测和最终成功的候选 / 重试不记录。Qt 只转交 Warning / Critical / Fatal，并保留类别与原始 QMessageLogContext 位置，Debug / Info 忽略；Fatal 仍进入独立崩溃入口。CLI 正常结果、GUI 反馈和测量产物保持各自协议。

日志位于所选数据目录的 `logs/`，按 UTC 时间（含毫秒）和进程 ID 命名；参数解析前只配置 EXE 旁 `data/logs/`。首次实际警告、错误或故障才创建目录和文件，正常运行没有空日志。文件打开后，重复设置目录不切换文件。首条记录前写入版本、Git 修订 / 工作区修改标志、UTC 配置构建标识、实际 Diagnostics 编译时间、编译器及进程信息；普通记录含 ISO 8601 UTC 时间（Z）、严重级别、类别、线程 ID、源码文件 / 行 / 函数、稳定错误码、系统 category / code、原始文本或消息 ID / 有类型实参。源码位置与解析诊断中的 RVA / field / cursor 各自保留，不混为一种位置。来源路径及 AssetRef 的格式、读取器、目录、来源修订、类型、ordinal、原生键和容器身份由持有这些信息的业务边界提供，私有载荷不由日志层解释。

`libraries/diagnostics/log.hpp` 的薄宏捕获 `std::source_location`，格式采用标准 `std::format`，实参只求值一次：

```cpp
QCODEX_LOG_WARNING("Catalog", "source={} unavailable={}", diagnostics::path_text(path), count);
QCODEX_LOG_ERROR("FastFile", failure, "kind={} ordinal={} field=0x{:x}", kind, ordinal, field);
```

无 Failure 的文本也可直接使用宏。宏不改变控制流；后端同步格式化并整条串行写入，换行和控制字符转义，不逐条抓栈，不依赖 Qt、Localization 实现、Jobs 或通知显示。日志写入失败不会替换原始业务错误，也不递归报告自身。逐项报告即使整体调用返回 true，实际新失败仍在落入报告时记录；缓存复用及泛化汇总不重复记录这些失败。使用同一个原始 Failure 转发可以保留系统错误和记录凭据；从已记录的逐项报告生成摘要时显式声明已记录。

`log.cpp` 与 `crash.cpp` 共用最小私有文件输出能力；崩溃可在没有普通记录时首次打开同一运行文件，绕过普通锁和格式化。日志目录不可写时仍向可用的标准错误输出故障。崩溃时在同目录尝试写同名 `.dmp`，记录创建 / 写入失败的 Win32 错误码。dump 使用 `MiniDumpNormal | MiniDumpWithThreadInfo`，包含线程栈和模块信息；真实 Windows 异常以故障线程 ID 和原始异常指针交给写入器。额外用户流 `LastReservedStream + 1`（65536）保存捕获的原始 x64 `CONTEXT`，显式 fatal 不生成异常流。使用匹配的 EXE / DLL / PDB 在离线调试器中分析；Windows 异常可选择异常上下文，主动终止应结合此用户流和文本寄存器 / 栈地址分析，dump 的常规线程上下文可能位于写入器内。文本地址受 ASLR 影响，应结合 dump 模块加载地址解析。进程内 dump 与栈展开均为尽力记录，栈耗尽或进程严重损坏时不能保证成功；不依赖在线符号服务、业务恢复或测量状态。

退出码：成功为 `0`，业务失败为 `1`，参数错误为 `2`，进程故障为 `3`，取消为 `130`；部分命令保留其文档约定的专用失败码。app 阶段边界呈现失败值并选择退出码，不恢复未处理异常。

HTTP 模块由 runtime 显式提供原下载账本目录、共享 Jobs 执行器和网络配置。业务使用 `http::HttpModule::Get()` 创建一次性请求；HTTP 单例不扩展为通用服务定位器。退出时先停止 HTTP 接收，再停止并排空 Jobs，随后关闭 HTTP 并等待所有同步/异步在途传输，最后销毁业务依赖。Desktop 会装配 Qt 主线程投递；默认回调在后台调用，主线程回调不参与同步请求的等待条件。

实例平台依据：[QWinEventNotifier](https://doc.qt.io/qt-6/qwineventnotifier.html) 及其 [Qt 6.12 实现](https://github.com/qt/qtbase/blob/6.12/src/corelib/kernel/qwineventnotifier.cpp)、[前台授权](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-allowsetforegroundwindow)、[立即读取系统错误](https://learn.microsoft.com/en-us/windows/win32/api/errhandlingapi/nf-errhandlingapi-getlasterror)、[等待与遗弃 mutex](https://learn.microsoft.com/en-us/windows/win32/api/synchapi/nf-synchapi-waitforsingleobject)。
