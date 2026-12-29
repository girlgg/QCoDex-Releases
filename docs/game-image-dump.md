# 游戏主映像 dump：Scylla 与创建后保持挂起

默认流程是 **Win32 创建挂起进程 → Scylla 从该进程 dump → 独立核验实际内存 → 终止仍挂起的实例**。不恢复执行到游戏入口或菜单，不等待游戏初始化，不用磁盘 EXE 字节补成“完整内存”。目录归属见[本地逆向研究](directory-conventions.md#本地逆向研究)。

旧版自写采集器曾采用 `DEBUG_ONLY_THIS_PROCESS`，在多次 `ContinueDebugEvent` 之间让游戏实际运行，然后于某个事件冻结点捕获；这与创建后始终挂起不同，已经退出默认流程。其历史 raw、磁盘补齐派生文件与收据保留原身份，不追改成 Scylla 或纯内存 dump。

## 创建与 Scylla 的分工

本地 Scylla DLL 的 `ScyllaDumpProcessW` 接收已有 PID；创建进程由任务宿主显式调用 `CreateProcessW(CREATE_SUSPENDED)` 完成，不把 Win32 创建动作说成 Scylla 的导出接口。`CREATE_SUSPENDED` 才保证主线程创建时挂起；`CREATE_NO_WINDOW` 只涉及控制台窗口，不能保证目标不执行。[Windows 创建标志](https://learn.microsoft.com/en-us/windows/win32/procthread/process-creation-flags)

| 部件 | 职责 |
| --- | --- |
| 本次任务宿主 | 固定目标身份、创建挂起实例、持有进程和主线程句柄、保存前后上下文与时间、保证不恢复执行并负责终止清理 |
| Scylla DLL | 通过 `ScyllaDumpProcessW` 从指定实例读取 PE 头及节，生成 Scylla dump |
| 独立内存审计 | 只读查询并读取主映像各页，记录实际字节、缺页与错误，不自动改保护或从磁盘补字节 |
| 独立包核验 | 核对范围、逐页摘要、Scylla 输出的节内容、头部身份、挂起与退出证据，保留实际变化和未知项 |

Scylla 的 `fileToDump` 参数使用 `NULL`，使 PE 头从进程读取；不能传入磁盘 EXE 来替代缺失的内存头。所核对的源码入口见 [FunctionExport.cpp](https://github.com/x64dbg/Scylla/blob/aa89026b9e469b0c4b3d2bedb464dd7ab521cd6e/Scylla/FunctionExport.cpp)。每次仍须记录实际 DLL 版本、SHA-256、导出接口和本次宿主源码，不能用源码版本号代替本地二进制身份。

## 执行步骤

1. **固定输入。** 核对仓库根、分支、HEAD、普通 `git status` 与用户指定的 EXE，记录路径、大小、SHA-256、PE timestamp、映像大小、入口 RVA 和节表；相关 Steam build 只作来源元数据，不代替 EXE 身份。不推断未核验的模式或布局。
2. **建立本次输出和锁。** 临时脚本与操作证据放 `.local/tasks/<任务>/`，初始包放 `out/<任务>/`；原子占用自己的锁，不复用或覆盖旧包，不操作来源不明的已有实例。
3. **创建后保持挂起。** 使用 `CREATE_SUSPENDED` 创建指定 EXE，立即按返回句柄核路径、PID、创建时间、PEB 中的模块基址与内存 PE。全过程不调用 `ResumeThread`、`NtResumeProcess` 或调试事件继续函数，不通过启动器、服务、驱动或正常游戏运行来推进初始化；读取失败不自动放宽这些约束。
4. **保存挂起证据。** 记录主线程初始控制 / 整数上下文及进程、主线程时间，捕获后再次读取。前后关键上下文一致、用户态时间为零与无恢复执行调用共同支撑“创建后未运行”的结论，不以窗口不可见或固定延迟代替。[GetThreadContext](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-getthreadcontext)
5. **独立审计内存。** 查询 `[0, SizeOfImage)`，按页保存 RVA、请求数、实际读取数、提交状态、保护值、错误码、实际字节摘要与明确单位的时间。已提交但不可读、未提交、部分读取分别报告；零占位只维持文件坐标，绝不是成功读取。
6. **调用 Scylla。** 使用该实例 PID、实际基址与已记录的入口 VA，调用 `ScyllaDumpProcessW(..., fileToDump=NULL, ...)`。此处保留的是原入口 RVA，不声明已经找到原 OEP；不为了得到“可运行文件”自动执行目标、修复 IAT 或改写代码。
7. **核对前后状态并清理。** 复核同一来源与实例身份、上下文、时间和内存区域状态，记录实际差异。完成后通过本任务持有的句柄终止仍挂起的自有实例，确认退出再释放句柄与锁；明确这是主动终止，不写成正常游戏退出。

“创建后始终挂起”取得的是目标用户态初始化之前的已映射映像；它不包含只有运行初始化后才产生的数据，不代表完成解包、导入解析、游戏启动或业务验收。

## 缺页、保护与 Scylla 补零

Scylla 返回成功不能证明全部范围来自成功读取。所核对实现的 `readMemoryPartlyFromProcess` 会对未提交范围补零，读取失败时还可能尝试临时修改保护，因此必须保留独立审计，不把工具补零当作内存内容。[ProcessAccessHelp.cpp](https://github.com/x64dbg/Scylla/blob/aa89026b9e469b0c4b3d2bedb464dd7ab521cd6e/Scylla/ProcessAccessHelp.cpp)

- 真实读出的字节与缺失量分别统计，连续范围必须满足：`实际读取 + 已提交未读 + 未提交 = SizeOfImage`。
- 不通过运行目标来补页，不用磁盘字节、旧 dump、其他实例或猜测值补成纯内存结果。任何缺口保留其 RVA、长度、状态和原因，包标为带缺口；可以交付部分结果，但不能标为完整内存 dump。
- 保存工具调用前后的区域 / 保护记录；出现保护变化就列出实际范围，不宣称“未改保护”或“全部恢复”。若只记录了整个采集窗口前后状态，不猜变化由哪个步骤造成。独立审计自身不自动放开保护。
- Scylla 可能裁剪节尾全零内容、重排文件偏移并改写 PE 头；只有独立读到的内存确实为零，才能把未写入文件的虚拟节尾解释为零，未知页不能因此变成已核验页。

## 校验与归档

原始读取文件与 Scylla 输出分别保存，不再默认生成磁盘补齐的派生映像。包至少包含：

- 输入、Scylla 二进制及宿主身份，实际 API 参数、原始收据和挂起 / 退出证据。
- `raw/mapped-image.bin`、逐页范围清单与实际读取 / 缺口摘要。
- 原内存 PE 描述、Scylla 输出、采集前后区域记录。
- 原始文件与工具源码清单、独立验证结果及说明结论边界的包报告。

先核对绝对路径、目录边界和 reparse point，再把包整体归档到 `data/research-sources/<包名>/`，只保留必要的大文件副本。原收据内的捕获路径保持原样，用迁移记录解释；在最终位置生成 manifest 和独立验证记录。

验证除检查摘要与范围外，还要按原 RVA 将 Scylla 各节与实际读到的内存比对，单独记录头部修改、已核验的零节尾、文件对齐与未知范围；不要求 Scylla 文件长度等于 `SizeOfImage`，也不把该差异直接叫作缺页。未进行 IAT 修复、OEP 恢复或运行验证的结果保持相应未知状态。

只有在包验证与实例清理均已结清后，才更新本地当前来源清单和研究入口；允许来源入口明确指向“带缺口的挂起快照”，但必须同时保留缺口状态和数目。历史算法、模式配置、私有布局和 RVA 不因新 dump 自动获得跨版本验证。

具体宿主和只读核验入口由包报告记录，不能批量重跑历史脚本或直接执行归档中的适配器副本。游戏文件、私有安装路径、凭据和研究证据不提交或上传，独立 checkout 的产品构建与运行不依赖本地 dump。

## 历史结果的解释

旧 `external_capture.py` 是允许目标执行的调试事件采集器，不满足本页的默认挂起约束。旧 `verify_and_derive.py` 会把明确未提交的范围按磁盘 PE 映射补入另一个派生文件；它不是纯内存补读器，不用于新流程的缺页修复。历史验证通过只按其原有读取与来源边界解释。

旧工具中若字段名为 `capture_started_filetime`、`capture_ended_filetime`、`read_start_filetime` 或 `read_end_filetime`，应查源码确认 epoch：已有旧采集器实际保存 Unix epoch 的 100 ns 计数，而进程创建时间是 Windows FILETIME。旧记录保留原值并注明单位；新记录使用明确的 UTC / FILETIME 字段，不混算。

收尾清理本任务可重建缓存、重复脚本和空输出目录，保全原始输入、有效证据与失败记录；已核验冗余的删除 / 转移按目录规范执行。
