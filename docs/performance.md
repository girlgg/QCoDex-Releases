# 性能观察

## Tracy 无界面采集

定位目录加载尾部耗时时，按 Tracy 时间轴查看 `Catalog::IndexSources`、`Database::FinishIndexes`、`Catalog::PublishDirectory` 和 `Catalog::FinishFileNames`。`Database::BuildCatalogIndexes` 包含四个查询索引的时间，`Database::BuildSearchIndex` 包含搜索文本汇总和全文索引重建。`Composition::NamePipeline` 可能与目录发布和文件内名称读取重叠。单文件的 `Catalog::ReadFileNames` 与 `Ff25::OpenModelNames` 是嵌套区间；不得将各线程累计时间相加当作用户等待时间。

产品使用固定 Tracy **0.14.1** 统一记录 CPU 和原生 Vulkan GPU。GUI 分析器是可选查看器；采集、官方 CSV 导出和 Markdown 阅读不要求打开 GUI。先离线构建独立工具（不属于普通产品运行时），并准备 Python 3.11+：

```powershell
pwsh -File scripts/prepare-tracy.ps1
pwsh -File scripts/build.ps1
```

在仓库根创建 `.local/tasks/<任务>/capture.jsonl`，每行是普通 CLI 参数数组。例如以下流程通过现有提供方查询和运行时初始化产生 CPU 工作，不需要游戏样本：

```jsonl
["measurement-start","--output-directory","out/cpu-capture","--tools","out/tools/tracy/bin","--label","catalog-query"]
["providers"]
["measurement-stop"]
["measurement-report"]
```

```powershell
pwsh -File scripts/run.ps1 session --script .local/tasks/<任务>/capture.jsonl --data-root .local/tasks/<任务>/data
Get-Content out/cpu-capture/report.md
```

`--output-directory` 必须是新目录，父目录须存在。`--tools` 可省略，此时使用 EXE 同级 `diagnostics/tracy/`；部署方式见[依赖部署](dependency-deployment.md)。同一进程的会话不可复制，runtime 在业务服务之前创建、在工作线程和设备之后销毁。开始等待本进程 collector 连接后才开启埋点；停止关闭新埋点，等待已进入 CPU 区间退出、要求 collector 断开并完成文件。未结束作用域、辅助进程失败或文件未完成均返回真实诊断。析构只清理，不生成报告。 应用退出会显式结清仍活动的采集，即使 CLI 脚本因业务失败提前结束，也保留实际 capture 和 metadata；离线报告仍由调用方生成。

桌面复用同一应用操作和会话：

```json
{"id":"m1","op":"measurement.start","params":{"directory":"out/desktop-capture","tools":"out/tools/tracy/bin","label":"open-model","object":{"asset":"<原始ID>"}}}
{"id":"m2","op":"measurement.stop"}
{"id":"m3","op":"measurement.report"}
```

停止保存 `capture.tracy` 和小型 `metadata.json`；report 对该文件调用官方 `tracy-csvexport`，生成 `cpu.csv`（`-u -p`）、`cpu-self.csv`（`-u -e`）、`gpu.csv`（`-g`）、`messages.csv`（`-m`）及 `report.md`。CSV 采用制表符分隔（官方 `-s`），避免源码路径中的逗号被误分列。不会生成旧 `trace.json`、汇总 JSON 或 TXT 副本。所有报告目标按新文件发布；后续输出失败仍列出已发布文件。`capture.log` / `report.log` 保存外部工具诊断。重复 report 不覆盖已有产物。

也可在采集结束后单独运行转换，`--result` 指定一个小型操作结果文件（含已提交文件及失败信息）：

```powershell
python scripts/tracy-report.py --directory out/cpu-capture --tools out/tools/tracy/bin --result .local/tasks/<任务>/report-result.json
```

报告按逐次数据计算 CPU inclusive/self 次数、总量、平均、最大、p50/p95/p99 与慢调用，CPU 区间文字保留 task/document/generation/frame 身份。Scope 是 elapsed，不是 OS CPU 占用；嵌套和多线程累计耗时不能当作墙钟占比。COUNT Plot 保存本会话每个固定埋点的累计值，QUEUE Plot 保存真实产品时长 ns，二者不混同。

GPU 区间由实际 Vulkan Context / 队列拥有官方 query pool，阶段名保留 context 和 queue，正常回收读取可用查询并使用已启用的 hostQueryReset，不新增 GPU 等待。官方初始化包含 queue idle，报告将 `Vulkan::TracyInitializeQueueIdle` 单独列出；新采集代次初始化完成后才能销毁旧池，迟到结果不会转入新采集。未支持 timestamp / hostQueryReset 时只报告实际可采指标。GPU 时间不与 CPU 时钟伪造对齐；多队列累计时间不视作一帧或 GPU 利用率。

Render 的 GPU timestamp 按整帧与 pass 录制整体采样，不逐计划 pass 分配 query；大场景中的不可见计划和大量短 pass 不应耗尽官方有限查询池。`Render::RecordPasses`、`UpdateVisibility`、`SortDraws` 与 `PublishSharedResources` 分开观察 CPU elapsed。`RenderingScopes`、`GraphicsBinds`（pipeline 状态）、`DescriptorBinds` / `DescriptorSets`、`VertexBinds` / `IndexBinds`、`ImageBarriers` / `BufferBarriers` 在每次成功录制后汇总实际命令数。`DrawItems` 计至少发出一次 draw 的条目，`DrawCalls` 计实际实例范围调用；两者之差反映范围碎片的额外调用，不能用准备条目数代替。`DrawInstances` / `DrawTriangles` 统计各 pass 实际提交量，包含深度或材质重复阶段，不等同于去重场景规模。`HostWriteBytes` 仅计 `write_buffer` 内容比较后真正执行的宿主写入，不计被跳过的相同数据。`VisibleBindingInstances` 与 `VisibleBindingLodSum` 分别累计可见绑定实例及其层级加权和，用于核对 LOD 切换；共享实例被多个网格绑定时会分别计数，不当作去重对象数。这些计数不为正常运行写日志。

官方 GPU CSV 缺少完整的逐次文档 / 帧身份；报告按导出的真实 context/queue/阶段统计，关联标记保存在原始 `.tracy` 和消息 CSV 中，不推测配对。实际 frameSwapped 间隔来自独立窗口 Plot；离屏吞吐、CPU 录制与 GPU 执行不能冒充桌面 FPS。RenderDoc 捕获区间在实际开始到结束 / 成功丢弃之间成对标记；SDK 仍活动时保留状态及失败，不伪造完成。显式帧末 fence 等待及 SDK 捕获会扰动性能，测量本身不触发捕获。缺失 / 未完成的指标不补零。

桌面通过[界面操作](ui-operations.md)观察：

| 入口 | 观察内容 |
| --- | --- |
| `tasks` 模型的 `taskTiming`、`taskElapsed` | 同一真实 TaskId 的排队 / 依赖 / 配额 / 执行 / 暂停时间及总墙钟耗时；稳定阶段 ID 为 `taskStageId` |
| 视口 `loadMetrics` | 后端准备、上传、首帧录制及窗口换帧 |
| `loadMetrics.imageUpdate`、`uploads` | 贴图更新代次与上传统计 |
| `host.graphicsMetrics` | 视口拥有者及设备缓存 |
| `host.graphicsMetrics.compilation` | CPU 编译、磁盘命中及并行峰值 |
| 视口 `framesPerSecond` | 实际窗口换帧采样；空闲 / 未采样为 −1 |

视口 `loadMetrics.backendStages.planMs` 是共享编译前后两段 CPU 规划的墙钟之和，包含来源几何配方、绑定计划及反射核验，不包含编译依赖暂停。`shaderWaitMs` 是共享编译依赖结清的墙钟，包含缓存查询、调度、实际编译和等待；它不是 DXC CPU 执行时间。`shaderEntriesMs` 是 Render 在创建 GPU 资源之前的入口确认墙钟；异步路径所需的重建入口已先通过共享编译完成，同步捕获路径还可在此准备这些入口。`resourcesMs` / `passesMs` 来自实际 GPU 资源 / pass 准备统计。并发编译的执行量继续查 CompilerCache / Tracy，不把累计执行量当作本次端到端墙钟。

可见桌面以实际 SDL 宿主和 Vulkan 呈现为观察边界，上传 fence、来源复核和窗口合成各自提供完成事实。比较拖动或跨屏呈现时，应采集真实 Windows 系统拖动期间的窗口提交。

资产列表的 `queryMilliseconds` 计服务页查询，`firstAssetsMilliseconds` / `firstPageMilliseconds` 计桌面浏览器首次非空页和首次查询回调；分别报告新库创建、名称、定义和已有目录浏览，不把建库耗时算成每页查询。查询比较应保持页大小、过滤、词库及来源规模相同，并区分首次访问与重复访问；OS 文件缓存未经控制时不称作冷盘结果。定义处理同时报告 requested / processed / reused / unavailable / failed，部分覆盖的复用仍须保留限制原因。`Composition::ReadDefinition` 与 `Database::PublishReferenceGraph` 分开观察投影与持久化；原生逐记录计数按解析 pass 汇总，采样开关不改变业务分支。

资产查询的 `Database::AssetQuery` 包围数据库查询；`SearchCandidates` / `CandidateScan` / `CandidateCacheRestore` 区分文本候选准备，`SourceOrderedPage` / `IndexedPage` / `StreamingPage` 记录实际分页路径，`ExactCount` 记录执行的精确计数。`ReadAssetDetails` 包含本页基础详情及随后名称准备，`ReadAssetNames` 包含按键词库解析和名称证据 / 位置，`ResolveAssetDictionaryNames` 单列去重复合键读取；这些是嵌套 elapsed 区间，不能相加当总墙钟。`AssetDictionaryKeys` 计本批实际请求的去重键数，不是命中数或跨会话缓存大小。单资产详情也使用同一名称准备路径。

`Database::BuildSearchIndex` 单列去重文本和 trigram 索引建设；首次旧库搜索格式准备另含名称反查索引创建，不能并入稳态 query_ms 或省略启动准备成本。`SearchTextMatches` 记录搜索文本匹配与资产反查准备，`SearchTextScan` 记录投影未就绪时的基础扫描，`SearchDictionaryKeys` 包含命中键读取、有效名称核验与资产关联，`SearchDictionaryKeyCount` 计本批实际解析键数，按批汇总而非逐键事件。比较首次新文本、重复文本、无命中、短文本及实际下一页，同时记录数据库增加大小和增量维护；不以 OS 热缓存结果声称冷盘耗时。

桌面 `catalog.lastRefresh.queryIndexesMs` 单列首建末尾的查询 / 搜索索引建设；它包含在 `publishMs` 中，逐来源批量发布耗时为两者之差。首批立即发布，后续完成项按字节窗口和经过时间合批；短暂没有已完成项时继续准备来源，不立即退化为逐来源事务。发布连接复用固定结构的临时表和视图，每个来源清空自己的行映射，更新比较和事务核验继续执行。FF24 索引仍按真实流规则推进，在临时头复用前保留来源映射和已读字段，其余头字节只在实际引用时读取；键、定位和名称在同一遍采集，暂不可读的别名名称保留末尾重试。不把目录中的编码指针解释为资产键或物理位置。

缺失观察不作零耗时。`frameSwapped` 是窗口换帧，GPU 时间、离屏吞吐和窗口呈现分别报告。

地图上传的 `loadMetrics.uploads.stagingBuffers` 计实际创建的 staging Vulkan 缓冲区；`chunks` 仍计原始复制块，`bytes` 仍为实际传输量。同批小块按设备复制偏移对齐共用缓冲，预算包含对齐间隙，最后一个使用块的提交 fence 退休后才释放。批次元数据目标随 staging 窗口和 Upload 结构大小推导，不按每个小缓冲假定 64 KiB 来切批。当前批次录制期间可提前准备下一批，准备窗口沿用原始初始字节窗口，避免将更少批次变成过大的队列突发；后台准入成功后才推进准备进度，队列暂满时由后续帧重试同一批。空视口初次加载的 CPU 录制预算为每次 3 ms，保留旧画面时为 1 ms；后台准备、GPU 时间和等待另行观察，不把扩大录制预算解释为资源大小上限变化。

组装展开使用 `Desktop::ExpandCharacter` / `ExpandWeapon` 观察 GUI 入口，`CharacterWork` / `WeaponWork` 观察本次展开的后台工作，`PublishCharacter` / `PublishWeapon` 观察 GUI 发布。`Ff25::ReadCharacterRelations` / `ReadWeaponRelations` 包围实际关系读取；`Ff25::OpenPackageGraph` 和 `Ff25::Native::ParsePass` 继续区分来源准备与原生解析。缓存重开仍在后台查询当前引用和核验 lease，但不重新发布同一名单；应按本次通知身份读取活动耗时，不沿用旧通知。脚本调用往返包含排队和呈现，不当作 GUI 函数时间；嵌套原生解析时间不能与来源准备相加。

组装预览的 `Ff25::PrepareCdnCatalogSession` / `BuildCdnCatalogIndex` / `FindCdnCatalogObject` 区分目录观察、实际建索引和固定会话内查找；`ReadImageStream` 包围取流，`AcquireMaterialImage` 包围单图像准备，`ReadCharacterBody` / `ReadCharacterHead` / `ReadWeaponPart` 包围独立部件。`ParallelReadWorker` 继承父读取的 task 关联；统计当前任务的所有读取线程，不能继续只按父线程过滤。并发区间分别报告累计工作量、时间区间并集及实际重叠峰值，不能把线程累计耗时当作端到端墙钟。终点仍以同一通知身份的新文档窗口换帧为准，后续高清补载单列。

FF25 精确依赖查询在冻结目录中只取得完整资产引用。常规分页跳过浏览器详情及预先精确计数，来源选择、原生发生项与租约核验仍归 `Ff25::ResolvePackageDependency`。

同次 FF25 读取按目录路径、原生类型及完整键复用有序精确查询结果，包含完整查询得到的空结果，命中计入 `Ff25::DependencyCatalogQueryHits`。每次引用仍使用当前来路选择来源并核验实际发生项和租约。目录读取会话复用已计算的目录 ID；单页内部引用查询在无需匹配数缓存或分页游标时跳过查询签名。

FF25 可用 mip 读取按当前请求复用有序缓存包目录和打开的索引。来源发布前复核使用过的缓存目录和索引文件，实际命中的数据与回执仍随来源租约核验。基础回退贴图在材质程序输入核验后按图像发生项去重，最多四路读取，`Ff25::AcquireBasicMaterialImage` 记录各项经过时间。并发读取的区间累计值与贴图阶段的墙钟时间分别统计。

FF25 请求声明缓存位于数据根的 `cache/native/ff25/source-requests-v1`。缓存记录经单个有效 FF/FP 来源核验的 gamemodeinit 和 streaminginfo 字段，命中复核本次来源修订、观察和原生目录发生项。有序来源回退仍实时读取。`Ff25::SourceRequestArtifactHit` 统计已核验命中，`Ff25::SourceRequestArtifactRevisionMismatch` 统计修订拒收，`Ff25::SourceRequestArtifactWritten` 统计原子发布。依赖目录完成并核验租约后，Tracy 的 `Ff25::VisibilitySources` 消息记录候选数及其有序身份摘要，可用来比较新进程冷暖两次的实际候选来源。

FF25 地图预览的独立图像依赖优先按包读取图像记录。解析器保留目录序号，在第一条图像前将共享池标为未知，核验内联根、物理边界、原始键和绑定。读取只到最后一条图像，其他类型的记录没有可供复用的头。若任一图像依赖未解析的池状态、默认克隆或发生可隔离的内容错误，丢弃本次结果并按原范围有序解析。取消、来源变化及不可隔离的失败直接返回。地图环境与材质可以共享同修订、同范围的只读准备结果，请求仍独立核验来源与发生项。原生捕获、字段观察、前置包链和多类型请求保留原路径。

`Ff25::ProjectMapImages` 记录包级尝试，包含内部的 `Ff25::Native::ParsePass`。两者耗时有重叠。`Ff25::Native::SkippedNonImageRecords` 只计本次访问范围内跳过的非图像条目，最后一条图像之后的尾部不计。`Ff25::Native::ParsedRecords` 仅计实际进入读取器的条目。`Ff25::MapImageOrderedFallback` 统计触发有序回退的包数。命中图像专用路径时无需读取下述布局缓存。

FF25 的有序图像读取在数据根 `cache/native/ff25/layout-replay-v1` 按物理来源保存最后一轮重放的起始布局和逐记录核验位图。稀疏页和完整正文共用这一机制。仅在无前序来源、无额外类型或截断、未查询外部结构头且实际发生重放时写入。同一进程已有的布局优先。缓存不包含解压正文、指针或资产绑定。来源修订、物理观察、读取器、适配器、布局版本、默认注册信息或请求范围变化时重新推导。改变布局位含义或解析规则时须同步更新缓存版本。

`Ff25::LayoutArtifactWritten` 统计原子写入，`Ff25::LayoutArtifactHit` 统计按缓存布局完成解析且逐记录核验结果一致的次数。文件校验或修订不符按未命中处理。`Ff25::LayoutArtifactRejected` 统计采用提示后因布局或内容校验失败而回退的次数。取消和不可隔离的失败直接上报。比较首次加载和重启命中时，结合 `Ff25::Native::LayoutReplays`、`Ff25::Native::ParsePass` 和打开到首帧时间，区分解析重放与解压。

`Ff25::MaterialVertexCandidatesSkipped` 累计普通模型与场景预览省略的网格／材质候选组合。普通预览只为选中程序生成顶点与实例输入，显式材质检查保留完整候选准备。同一计数不代表跳过的字节或实际峰值收益。

模型和场景外观快照共享不可变的已准备顶点输入与实例输入。FF25 在分别核验网格实际 LOD 和原生模型键后，共用同一模型的已准备放置记录；`Ff25::MaterialInstancePreparationRowsStored` 和 `Ff25::MaterialInstancePreparationRowsReused` 分别统计新建和重复引用的记录数。

## 离屏采样

```powershell
QCoDex-Cmd.exe preview-audit --resource <安装ID> --asset <资产ID> --lod 0 --gpu --performance-config <配置.json> --output-dir <输出目录>
```

```json
{"schema":"qcodex.performance/1","width":1920,"height":1080,"msaa_samples":4,"warmup_frames":120,"sample_frames":600,"repeats":3,"workload":"steady"}
```

| 参数 | 范围或要求 |
| --- | --- |
| width / height、msaa_samples | 1–8192；1 或 4 |
| warmup_frames / sample_frames / repeats | 0–60000 / 1–60000 / 1–10 |
| workload | steady、orbit、playback、shared_device、transitions |
| cpu_workers / backend_workers | 可选 1–32 / 1–2；分别约束共享 CPU 池与阻塞 IO 池容量；backend 同时限制后台通道并发，不另建线程池 |
| playback | 另需 animation_asset、animation_mode 和已核对骨架 |
| transitions | 可选 resize_extents；material_change 只消费完整身份下的 material_overrides |

每个视图的 `continuous_frames` 统计有上次提交的有效变换可比较的采样帧，`changed_transforms` 统计其中裁剪变换或骨骼姿态发生变化的帧。当前由 FF 提供，其他管线为零。暖机帧可以成为首个采样帧的历史。

transitions 测量重准备、取消和最新请求发布。有上传块时记录 `cancel_after_first_upload`，无新块即已就绪时记录 `cancel_before_publish`。后者只验证发布前取消。两种情况均检查旧视图保持可用和最新请求接管。此负载不使用稳态帧数。其他负载在暖机后采样。报告分开保存 CPU、GPU、完成吞吐与分位数，最后 PNG 不计入采样。输入和配置固定在 audit manifest。

缓存说明见[设备程序缓存](device-program-cache.md)。

`Shader::Compile` 是后端总时间；`Shader::Dxc` 仅包围 DXC Compile，`Robustness` 仅包围边界转换，`Reflect`、`StripReflection` 及两次 `Validate` 分别测量实际执行段。`DiskRead` / `DiskWrite` 独立测量，不混入后端编译；进度 Phase 表示即将执行的工作，不是独立计时结果。测量作用域不跨协程暂停点。异步准入使用 Promise 依赖等待，不占共享 CPU worker；准入等待纳秒与合并等待纳秒独立累计，不能把这些 elapsed 相加解释为 CPU 使用量。

CPU 的 active / peak_active 是准入占用（包含恢复调度预留），不是 OS 中此刻正在运行的线程数。CPU 统计分别报告 memory hit、磁盘 hit/miss/invalid、写入失败、真实编译、合并等待、准入等待和保留引用估计字节。正常文件缺失是 miss，不计 invalid；文件无法读取或完整性/兼容性不符才计 invalid。订阅者取消与真实编译所有者取消分别发生，cold_* 为所有者统计；`retained_bytes` 仅覆盖完成结果的缓存引用预算。桌面对应 `host.graphicsMetrics.compilation.retainedBytes`，离屏报告保存 `compilation.before/after` 的同一 CPU 累计字段。

DXC 的实际 CPU 编译统计归 `CompilerCache`，原生 graphics / compute 创建耗时归 DeviceCache；驱动 pipeline cache 不提供可验证的命中计数。shader 依赖与 GPU fence 完成等待不计作持续占用 Jobs worker。离线 sample 进度在真实提交完成后推进；桌面合成区分实际 fence 退休和 WSI 接受呈现。

自有 Vulkan 分配按 VMA 实际块统计，设备本地与非设备本地分别计量，包含未退休资源。路径状态的 tile 上限单独计量，分辨率相关历史、帧图像、驱动内存与进程 RSS 各有不同口径。比较性能时保持输入、分辨率、sample / depth、缓存冷热和捕获状态一致。

## 添加埋点

普通业务链接 `QCoDex::Measurement`，只包含 `<qcodex/measurement/scope.hpp>`，在实际函数或代码块声明固定名称：

```cpp
void refresh() {
    QCODEX_MEASURE_SCOPE(Catalog::Refresh);
    {
        QCODEX_MEASURE_SCOPE(Catalog::DiscoverFiles);
        discover_files();
    }
    {
        QCODEX_MEASURE_WAIT(Catalog::DirectoryLock);
        wait_for_directory();
    }
    QCODEX_MEASURE_COUNT(Catalog::DiscoveredFiles, files.size());
}
```

名称直接字符串化，不要求 C++ 符号或预登记；宏记录源码位置并创建独立 RAII 局部变量，支持嵌套、提前返回和异常退出。关闭时计数参数不求值，作用域不读时钟、不注册或分配采集记录。不要在业务中检查启用状态、维护测量时钟、构造测量 JSON，或用路径 / 资产 ID 拼事件名。

普通作用域和计数只链接 `QCoDex::Measurement`。Tracy 按需采集，关闭时宏不求值计数参数、不读时钟、不拼接上下文。关联参数通过稳定执行边界的惰性回调准备；Jobs 只在实际执行 / 恢复段建立真实 TaskId，作用域不得跨协程暂停点。产品进度、任务耗时、preview-audit 性能指标及 IO 完成字节继续保留。

`measurement.hpp` 的 `MeasurementSession` 单独消费 Io、JSON 与普通诊断，轻量库独立于桌面控件、Jobs、Io 与 TracyServer。Vulkan 适配位于 `libraries/vulkan`，使用官方 `TracyVulkan.hpp`；离线工具的 TracyServer 与依赖仅在 `tools/tracy` 独立构建。桌面窗口呈现位于 `app/desktop/src/native/window_presentation.cpp`。

IO 的 `io_range_transfer` 记录同步范围调用的经过时间（包含 OS 完成等待），`io_read_bytes` / `io_written_bytes` 记录实际完成字节，`io_flush` 记录显式刷新调用。它们不能分离物理磁盘服务、页缓存和内核等待，也没有 IO 调度队列等待指标。整文件读取在分配前检查调用方字节上限，UTF-8 读取只剥离起始 UTF-8 BOM；大文件流式处理可复用 `read_blocks` 的调用方缓冲区。普通 `save_file` / `save_text_utf8` 可留下部分文件且不隐式 flush，配置等原子替换继续使用 `publish_atomically`。

## 共享 CPU 缓存

`libraries/cache` 的 `Cache::Hits`、`Misses`、`Evictions`、`Rejected` 为 Tracy 累计 Plot；`ICache::statistics()` 同时提供累计计数、当前条目和保留成本。`Ff25::ReadBuilds::Builders`、`Waiters`、`Shared` 记录读取器同键构建及等待复用。命中仍须完成所属读取器的输入 / lease / 词库核验，不等同于最终发布成功。

runtime 注入统一 CPU `memory::Budget` 成本账本，共享缓存按独立 LRU 软目标保留对象。索引保留成本按可达资源估计，共享子对象可在多个索引根的成本中出现；实际 CPU 租约沿真实所有权计费，不因缓存、文档或任务转交 shared_ptr 重复预留。正在构建及外部持有的已接入资源分别登记成本；索引淘汰不能提前归还仍被外部持有的对象成本。覆盖范围和 OS 统计口径见[内存预算](memory-budget.md)。

`clear()` 清空全部类型索引并推进失效代次；`erase<T>(key)` 删除指定键并保守推进全局代次。查询 / 构建前捕获旧代次的插入被拒绝，已有 `shared_ptr` 继续有效；`trim_idle()` 只清理空闲项。替换和 LRU 淘汰可释放在用对象的缓存引用，实际析构在锁外。读取器按类型、完整来源和请求选项协调同键构建，不持协调锁执行解码、IO、来源核验或回调。等待者响应自己的取消；构建失败或取消会移除 pending 并唤醒等待者，由未取消请求接任重试。同线程递归返回 `recursive_read`；跨线程依赖形成环时不等待该构建，以避免死锁。`native_fields` 导出读取继续绕过预览内容缓存。

Vulkan 原生内存指标按 VMA 实际块计费，含空闲子分配与 fence 未退休资源；设备本地 / 其他内存按真实 heap 区分，不能用 host-visible 推算系统内存。桌面自有纹理与显式捕获也进入该预算，桌面控件及驱动内部对象不在范围内。Tracy 官方初始化保留 `Vulkan::TracyInitializeQueueIdle` CPU 区间，实际会等待队列；仅在采集代次改变时初始化，不把开销记为零或每帧重建。TimestampIntervals 继续提供离线数值统计，完成后非阻塞读查询。

## 目录加载口径

`catalog-refresh` 的 `timing_ms` 区分发现、检测、目录、发布和业务处理；`display_names`、`definitions` 分别为显示名称和明确请求的完整定义工作，`names_tail` 为目录结束后文件名称仍需等待的墙钟。名称子批次可与目录重叠，`names.total_ms` 聚合其任务墙钟，不与目录直接相加。总墙钟包含本次请求工作结清；默认请求不预处理完整关系，`--definitions` 明确要求完整处理。显式完整请求中的名称和定义共享原生准备，`source_prepare` 单列其累计开销，`display_names` / `definitions` 扣除各自触发的准备段；未创建完整读取者时该字段为 null。旧报告没有该拆分，比较使用共同业务时间或总墙钟。FF24 的字段物化可发生在后续消费者中，单看准备段下降不代表所有工作已省去。`first_publish` 是首个可查询来源提交，不是桌面呈现；桌面另观察 `firstAssetsMilliseconds`。并行 parser / transport 等 work 时间之和不能当作总墙钟。`preparation_budget` / `preparation_peak` / `preparations_peak` 是解析准备的工作窗口与准入峰值，超出窗口明确失败，不绕过共享总目标；不等于整个进程内存或共享内容缓存。

Tracy 按实际批次记录 Catalog 暂存行 / 字节、Database 已提交行变更与索引事务、名称提交，以及 FF24 / FF25 目录和按需载荷的 API 完成读取 / 解压字节。Frostbite 独立记录目录 API 字节及必要身份块的存储 / 解码量。通用 `io_read_bytes` 还含探测和预算读取。API 字节不是物理磁盘流量，身份读取也不表示完整内容校验。无变化刷新应没有目录暂存、资产发布或新名称提交。

FF25 单条原始记录和非捕获的原生解析使用有效目录及按需 BODY 输入。没有 BODY delta 时，只解压目录或字段访问覆盖的压缩块，实际最小解压粒度为块；FP 仅修改 metadata 时同样适用。共享池、有序登记及未知区状态证据可能要求读取前序或其他范围，不能以所点资产大小推定全部读取量。存在 BODY delta 时仍完整重建有效 BODY；原生捕获也保留完整来源。`Ff25::PayloadDecodedBytes` 计真实块解压，包括必要目录前缀，不等于目标资产大小或物理磁盘流量。稀疏正文的稳定页、跨页快照和 arena 分别计费，减少整包缓冲不代表所有请求的耗时或 RSS 必然同比下降。

FF24/FF25 完整顺序解压使用 `Blocks::read_into`，完整未缓存块直接写目标，部分边界最多留一个工作块；范围字段读取继续复用预算内缓存。`FastFile::DirectDecodedBlocks` / `DirectDecodedBytes` 计实际直接写入目标的解压，`BufferedDecodedBytes` 计实际解压到缓存或边界窗口的字节，命中已有缓存不重复记作解压。这些是累计工作量，不是存活缓存大小或进程峰值。FF24 正文和块缓存显式计入共享预算，转交原生导出缓冲时不重复预留；准备估计和OS内存仍须按各自口径解释。补丁需要的base/delta/target可同时存在，块缓存减少不保证整个操作的RSS峰值同比降低。

FF25 同次读取复用物理来源、有效 metadata 和目录结果。`Ff25::PhysicalInputsOpened` 计来源加载器实际取得的 FF / FP 或容器拥有者数；`ContainerInputsOpened` 单独计容器目录的文件打开，两者有交集，均不代表进程全部文件打开数。`TransportPreparations` 计头部及 metadata 传输准备，`BodyPreparationReused` 计完整正文沿用范围准备的次数，`Native::DirectoryPreparations` 计可复用原生目录的构造。目录列表仍只读取 metadata；BODY delta 回退不重做 metadata 合成。缓存命中和发布前仍核验来源，capture / 前序链所需状态恢复不能按重复结构准备直接删去。

比较首次建库、已有库重启首批查询、无变化刷新、单来源 `--force`、业务定义和最终规模运行时，固定输入版本、请求范围、数据根及采集范围，并说明进程缓存与 OS 页缓存。不能只比较基础目录而省略自动名称或定义处理；读取器真实 unsupported 与未验收路径必须单列。

FF25 武器定义按每页最多 64 个根顺序读取，本页只显式持有当前来源的一份原生准备；切换来源和结束批次即释放。超出共享缓存预算的来源也可在本批复用，逐根仍核验引用和 lease，不增加跨文档长期保留。

## 内存观察

`memory-status` 返回本进程 CPU 成本和共享缓存快照，`--reclaim` 可先回收当前空闲项，可在 `session` 脚本中夹在实际操作前后采样。桌面 `host.graphicsMetrics.cpuMemory` 使用同一预算；`nativeMemory` 分别报告 VMA 块、子分配请求、驱动 heap 使用与预算。字段与覆盖范围见[内存预算](memory-budget.md)。

Tracy 沿用 `Memory::ReservedBytes`、`UsedBytes`、`EstimatedBytes`、`PeakBytes` 的瞬时 Plot，以及 `ReclaimedBytes` 累计计数和 `Memory::Reclaim` 区间；`Database::ConnectionUsedBytes` / `ConnectionReservedBytes` 是连接边界采样，`Render::StagingRequestedBytes` 是上传主机请求量。CPU 成本登记不执行硬准入，没有预算等待时长；实际 Jobs 排队 / 依赖时间继续由原有任务埋点记录。进程 working set / private bytes 是独立 OS 观察，不能与逻辑记账相加或直接相减宣称得到完整未管理用量。

文件名称的字段投影可通过 `Ff25::Native::ModelNameFieldTargets`、`IndependentModelNameFields` 和 `ModelNamePrefixPreparations` 区分目标数、独立字段成功数及有序准备次数。投影名称不代表完整模型已经核验。`FastFile::LogicalMaterializations` / `LogicalMaterializedBytes` 反映实际控制窗口物化，来源范围不再因字段读取拆分；RSS和逻辑区域总跨度分别解释。FF24 的 `records_bytes` 是保留原生区域的逻辑总跨度，不等于稳定页及堆的实际分配量。

模型 CPU 读取可在 `session` 中对同一 `model-data --lod 0` 连续采集两次，保持来源与选项一致。`Model::ReadShared` 计提供方分派到收据 / lease 核验后发布的同步墙钟，不含 CLI 大数组编码；`Model::Assemble` 及其下列区间按实际工作记录：

| 区间 | 口径 |
| --- | --- |
| `Ff24::ModelSource` / `Ff25::OpenPackageGraph` | 来源准备与必要读取；后者也包括缓存查询和输入核验，不能当作纯解压时间 |
| `Ff25::DecompressBlock` / `Ff25::ApplyPatch` / `Ff25::CompleteBody` | 实际块解压、存在补丁时的 metadata 合成及完整正文准备（含必要 BODY delta）；缓存命中不重复记作解压，metadata 完整性检查包含在 ApplyPatch 中 |
| `Ff24::ReadModelRecord` | 实际展开的模型根及其拥有的结构；来源前缀可能含多个根，累计值不是选中模型墙钟 |
| `Model::Skeleton` / `Model::BindReference` | 原始骨架解码与 FF24 参考蒙皮绑定；缺失区间不补零 |
| `Model::GeometryIO` | FF24 选中 surface 的载荷取得或 FF25 外部几何流读取；驻留来源的 FF25 读取仍可能发生在 PackageGraph 准备中 |
| `Model::VertexDecode` / `Model::IndexDecode` / `Model::SkinDecode` | 数值解码及相应范围核验；均包含在调用者区间中 |
| `Model::MaterialReferences` | 原始材质键 / 槽读取，不含预览材质、贴图、shader 或 GPU |
| `Model::NativeVertexFields` / `Model::NativeIndexFields` | FF25 私有原始字段记录，不应算作再次解码几何 |
| `Composition::ReadCharacter` | 角色来源定义复核、body / head 读取及 CPU 组装；包含当前预览请求的材质来源准备，不含 CLI 输出或 GPU |

重复请求只有实际缓存命中才称复用；FF24 普通模型读取复用同一运行时缓存中的物理来源、块目录、有效补丁正文和目录；结构读取状态仍逐次独立建立。新进程首次读取不表示冷盘，单 XModel 与人物 / 武器组装分开报告。`model-data` 未请求材质、图像或 shader 时，这些阶段以及 GPU / 首帧均不在测量内。

组装部件的 `Catalog::GeometryPreview` 包含来源适配、收据和最终引用核验。FF25 的 `GeometryPreviewCandidate` 记录单次几何/材质准备及其局部对象释放，外层 `GeometryPreview` 另包含请求结束；`ReleasePackageRequest` 记录请求结束时原线程的经过时间，不能把这段差值归入顶点解码。`ResolvePackageDependency` 包含精确引用查询与实际触发的来源准备；`ResolveNameLabels`、`EvaluateMaterialProgram`、`PrepareMaterialGeometry`、`PrepareMaterialVertices` 和 `PublishMaterialAppearance` 分别记录名称、程序求值、预览几何参数、顶点输入和外观发布。上述均为经过时间，包含调度等待；并发工作量相加不等于首帧墙钟或实际 CPU 使用量。目录复制和前置池导入另由 `Native::RestoreDirectory`、`Native::ImportPreviousPools` 记录，不能将原生 `ParsePass` 整段称为解压。

非捕获请求共享不可变原生准备后，`FreezePreparedPackage` 记录冻结及登记，`ReusePreparedPackage` 包含命中后的来源和完整引用核验，`BindPreparedPackage` 记录独立图绑定。`ReleasePackageRequest` 现在覆盖退休拥有者转交和原线程请求收尾，真正析构另由释放线程的 `ReleaseRetiredPackages` 记录，并继承转交时的测量关联；该后台区间可能在来源任务结束后完成，不能只筛选根区间内部来判断它有没有执行。首次准备、重开命中及空闲淘汰后的重新准备应分别报告；索引的软目标不承诺重开永远零解析。

`available` 与启用独立失败隔离的 `through` 沿用同一类型完成边界，准备索引归一到相同解析模式；命中 `available` 请求后仍单独核验目标序号和原生类型。`isolated`、`through_exact`、不同 `last_ordinal`、前置状态及额外类型仍分别编码，不能以目标序号相近替代实际解析边界。

共享块输入保留一个最多 256 KiB 的物理窗口，小字段请求使用 64 KiB 预读，大范围使用 256 KiB，合并真正连续的范围，并在向前推进时保留窗口尾部。远距目录定位只读固定 12 字节描述符；认证间隔仍按 IW 帧处理。物理窗口可在压力下回收，不改变已解码块和活跃字段视图的寿命。目录推进者串行解析可变长帧，已有目录查询与缓存发布不持有 I/O 或解压锁；不同块的实际解压可由已有调用线程并发执行，不另建线程池。同块等待者使用自己的取消令牌，准备失败不缓存，后续请求可重试。

FF24 `Ff24::SourcePreparations` / `SourcePreparationsReused` 计有效来源准备和命中；`PhysicalInputsOpened` 计准备入口实际取得的 FF/FP 拥有者。`PatchSyntheses` / `PatchTargetBytes` 计完整目标重建的次数与字节。源窗口通过已核验 COPY 指令读取 base 块，不再为补丁预先物化整个 base；delta 与 target 仍完整准备，因为窗口校验和目标回引用需要有效输出。未证明任意目标区间可截断。共享正文块的实际 I/O / 解压量使用 `BodyApiBytes` / `BodyDecodedBytes`，不再按最先创建共享输入的目录／载荷请求给后续工作分类。共有 `FastFile::DecodedBlocks` / `DecodedBytes` 仍计实际解压，包括按需源 COPY。

FF25 `PhysicalInputsOpened` 现在覆盖观察、InputStamp 和 transport 共用的直接物理输入，`PhysicalInputsReused` 计已核验拥有者复用；旧版本的计数未覆盖 InputStamp 自己的额外打开，跨版本不能据此推算进程全部打开次数。InputStamp 不再枚举同目录全部流包和 DLL；实际流索引的目录发现、成员关系及所消费文件的 lease 保持原合同。API 范围次数与字节仍以 `io_range_transfer`、`io_read_bytes` 为准，预读会增加当前小请求的 API 字节，并非每种访问模式都会同时减少次数和字节。

`LogicalMemory::read_into` 为短期标量和字段填充提供调用者缓冲，不保留跨页副本；确需稳定 ByteSpan 的 `read` 在当前写入代次按同一 offset/count 复用快照。写入或来源重绑定使快照查询失效，但已返回快照继续保有到存储销毁，避免悬空借用。`FastFile::LogicalSnapshotBytes` 只计新建稳定跨页快照的字节，不计直接填充、复用或当前总保留量。缓存复用会增加有用的常驻资源，是否降低进程峰值须实测；逻辑成本、OS working set 峰值和提交内存峰值分别报告。

FF24 原始记录日志中的块／物理字节及读解压时间为共享输入在该读取窗口内的累计工作；并发请求的窗口可以重叠，不将它们解释为单请求独占 CPU 或简单相加。固定作用域与累计块计数继续作为实际工作量口径。

身份批次先从资产身份索引限定候选，再连接单元和来源，避免连接顺序退化为每批扫描全版本。显示名称链的 `Catalog::PendingDisplayNames` / `Database::DisplayNameStates` 记录批量就绪查询，`Catalog::VerifyDisplayNameLookup` / `VerifyDisplayNameLease` 分别记录候选与真实输入核验，`Database::UpdateAssetNames` / `SummarizeNames` 记录更新和受影响文件汇总。`Sqlite::Prepare` / `Commit` 记录准备和提交区间；`Sqlite::StatementExecutions` 在语句释放时汇总 SQLite 的 `SQLITE_STMTSTATUS_RUN`，不把返回行数当执行数，也不为每行生成采样事件；`ScriptExecutions` 单列允许多语句的 execute 调用。`Database::WriterWait` 是串行写锁等待，均不等同于磁盘服务时间。SQL 更新、汇总和核验区间包含实际执行；采集会产生观察开销，对照须保持采集范围一致。

`Catalog::CoveredDisplayNameTargets` 计面板直接复用的同代计划目标；`DisplayNameCacheCopies` / `DisplayNameCacheCopiedEntries` 记录为仍活动的快照复制缓存的次数和条目量，不是实际分配字节。`Database::ChangedNameAssets` / `ChangedNameFiles` / `NameTransactions` 区分真实数据变化与提交次数；只发布失败报告或重复值时不将目标文件算作名称变化。`Ff25::NameIsolatedRequests` / `NameOrderedRequests` 记录同来源的实际孤立与有序请求，需结合原生解析、来源准备及解压计数判断重用，不用请求数推算物理解压次数。

`Ff25::NativeZoneLoads` 计原生会话装载入口，`Ff25::Native::DirectoryPreparations` / `DirectoryReplays` 分别计已核验目录准备与解析时重放。名称批次沿用 `PackageReuse` 强持有最近一个来源的不可变范围输入及必要完整正文，不延长目标 arena 或冻结目录寿命；`BatchRangeInputReused` / `BatchCompleteInputReused` 计该批次拥有者的真实命中。输入已经由原有成本登记管理，每次命中仍核验 lease，捕获路径保留独立行为。

GPU 降噪把采样和显示放在不同提交中：Tracy 的独立 `Render::Passes` 记录采样批次，`Render::Display` 及其子区域记录显示命令；单命令路径仍使用 `Render::Frame`。这些 GPU 区域按实际提交顺序登记，不用后提交的显示区间包围先提交的采样。CUDA filter 与 Vulkan interop 时间见 `denoising` 分项，视口 `denoiseStatus` 同样提供 `filterNs` / `samplingNs` / `interopNs` / `displayNs`；不能把显示区域当作完整路径时间，或将包含滤波的 interop 再与 filter 相加。
