# 目录与依赖

代码一级目录收敛为 `app/`、`modules/`、`libraries/`，简短导航见[主 README](../README.md#代码导航)。本页记录当前目录、公共接口和主要依赖；业务模块内部的进一步审查按各自职责推进。

桌面材质和贴图由 `PreviewTab` 持有独立预览会话，`model_materials.*` 统一维护普通模型与组装的材质行、分组和显示状态。按 `GeometrySlot` 的部件及局部网格索引定位原始材质槽，按当前来源及绑定打开材质标签。`material_details.*` 管理材质右栏、原生贴图槽与临时覆盖草稿。覆盖由 Preview 交给原生提供方重新准备，桌面只发布通过核验的结果。`catalog_pane.*` 提供原始资产入口，`PreviewTab` 以独立只读会话打开原始资产。`original_asset_view.*` 管理原始资产标签的字段展开、连续正文浏览和双向定位，字段坐标及正文分页读取由提供方核验。`record_inspection.*` 管理普通数据预览的记录检查。`inspection.*` 管理资产引用导航、程序目录与母着色器视图。`texture_pane.*` 管理贴图画布、RGBA 显示和同会话 Mip 切换，`media_pane.*` 管理音频。材质缩略图和贴图页共用 `display_texture.*`，Vulkan 资源保留到使用它的窗口 fence 退休。

## 模块结构

```text
modules/example/
  CMakeLists.txt
  include/qcodex/example/   公共接口
  src/                     私有实现与头文件
  resources/               第一方资源，按需建立
  native/                  原生桥接，按需建立
  thirdparty/              第三方依赖、来源与许可，按需建立
```

- 有实际职责和调用方才建立 target；公共别名为 `QCoDex::<Domain>`，实现 target 为 `qcodex_<domain>`。
- 领域值与能力接口放在所属模块的 `include/qcodex/<domain>/`。接口使用独立 INTERFACE target；链接接口不要求链接所属模块的实现。现有 include 路径、命名空间和 target 别名保持稳定，因此目录名与 include 域名不必完全相同。
- 仅公开本模块 `include/`，显式声明 PUBLIC / PRIVATE / INTERFACE 依赖。禁止全仓 include、跨模块私有头和循环依赖。
- 同责、共享状态、经常一起修改的函数集中维护；按独立职责拆分，不按行数或会话分工拆文件。
- 目录用小写连字符，C++ 文件用 `snake_case`，类用 `PascalCase`，命名空间为 `qcodex::<domain>`。不建立 `misc`、`utils` 等杂项目录。

## 应用边界

| 位置 | 当前职责与入口 |
| --- | --- |
| `app/entry/` | `main.cpp` 提供 GUI `qcodex_gui` 和 Console `qcodex_cmd` 的共用入口；`portable_launcher.cpp` 提供便携包根的两个固定入口，启动同一个已提交版本 |
| `app/update/` | `QCoDex::PortableUpdate` 拥有便携布局、ZIP 和文件清单核验、Windows 进程交接与试启动；独立 Win32 更新器持有安装锁和恢复记录，原子切换版本 |
| `app/runtime/` | `launch.cpp` 直接组织 `pre_init`、`init`、`run`、关闭请求和作用域退出清理，启动上下文持有所需资源；`runtime.cpp` 完成私有构造与初始化后才发布 Runtime，按依赖顺序持有服务；启动上下文按需持有共享材质编译器与缓存，定义桌面实例标识、启用范围及所有权持有周期 |
| `app/operations/` | `QCoDex::ApplicationOperations`；公共 `qcodex/application/`，来源、目录、名称、组装、预览、工程、导出、材质扫描与测量诊断的普通 C++ 请求、结果和跨模块应用流程；`notification.hpp` 拥有进程通知中心、独立通知身份、业务进度 / 终态和操作委托，独立于 Jobs；Desktop 使用通知身份呈现实际进度和可用动作，在实际异步边界订阅已有工作的调度事实，业务进度由普通回调直接交付；`catalog_loading.hpp` 汇集 Catalog 提交事件并显式等待目录、名称及 Composition 定义处理结清并提供本地化进度，面板订阅名称提交后只重查已显示页面，执行进度与数据提交通道分别交付；名称交换按具体动作提供入口 |
| `app/cli/` | `QCoDex::Cli`；`frontend.hpp` / `application.hpp` 提供前端与借用依赖；私有 `src/frontend.cpp` 处理全局输入和脚本，`parser.cpp` 路由语法，`dispatch.cpp` 普通分发，`console/` 适配取消，`commands/` 按功能集中参数解析、请求映射和结果呈现 |
| `app/automation/`、`app/mcp/`、`app/python/` | Automation 持有具名请求、跨线程队列及 Windows 本地管道。MCP 负责 stdio 和工具合同。Python 宿主拥有内嵌解释器及 `qcodex` 模块。当前工程与编辑动作由桌面会话持有，控制台面板位于 Desktop |
| `app/desktop/` | `QCoDex::Desktop`。公共 `qcodex/desktop/entry.hpp` 借用来源、工作区、材质及诊断服务；`src/native` 持有面板装配、具名工作区、SDL3 输入与对话框、逐窗 Vulkan 呈现、显式捕获及 JSONL 脚本。`theme.*` 定义浅色与深色外观，`widgets.*` 复用桌面控件，输入和选择状态由面板持有。`session.cpp` 管理关闭中标签和后台场景释放，`scene_view.*` 跟踪窗口执行器退休。`preview_tab.*` 持有资源会话、骨骼树、物理详情选择及右侧、底部子标签布局，`scene_view.*` 持有独立相机、灯光、HDR、画面拾取及 Vulkan 输出。工作区登记父标签，关闭后释放对应预览会话。`notification_popup.*` 负责主窗通知弹层的交互与呈现，任务状态和动作来自应用通知中心。`tool_window.*` 管理独立工具窗的窗口呈现和标题栏，`update_pane.*` 管理检查更新的交互和后台请求，`about_pane.*` 呈现产品信息和随程序部署的许可证。`settings_pane.*` 管理分类呈现、下载和渲染偏好，来源和词库的设置区借用现有面板会话。旧布局转换在 `src/shell/legacy_dock.*` |
| `app/resources/` | EXE 图标、版本、Windows manifest 及 `i18n/` 产品语言资源 |

`app/CMakeLists.txt` 的 `qcodex_app` OBJECT target 仅编译 `entry` 和 `runtime`，两个 EXE 链接同一组对象及完整产品实现。CLI、Desktop 分别链接共享操作；依赖方向为 `CLI / Desktop → ApplicationOperations → Modules → Libraries`，runtime 位于装配端，创建具体实现并传入实际依赖。共享操作不接收 Runtime、CLI 命令行、桌面对象、输出流或退出码。

CLI 命令组包括 `sources`、`catalog`、`dictionary`、`names`、`export`、`preview`、`composition`、`animation` 和 `audio`；较小诊断命令集中在 `commands/diagnostics.cpp`。组内按真实职责集中文件，解析和执行保持两步，借用服务由启动端持有；完整应用流程继续归 `app/operations`。预览状态由 Preview 模块提供，CLI 只呈现。

产品发布列表、官方 ZIP 选择与下载归 `ApplicationOperations` 的 `releases.hpp`。Desktop 的 `UpdatePane` 使用 Jobs 调用普通同步操作并在正常关闭确认时交接。便携入口和独立更新器共用便携布局；产品运行时持有安装与数据根的使用权，并在更新试启动完成工作区初始化后确认。发布包由 `scripts/package-portable.ps1` 从构建部署文件生成。

桌面的模型配置草稿及准备发布归 `native/model_configuration.*`，组装与原生选择沿用 Composition。`native/session.cpp` 装配编辑器和两个动画视角，`modules/sequences` 管理工程值、编辑历史及播放求值。


CLI 的固定报告由各命令组使用普通记录 / 只读视图呈现；提供方 inspection 与名称模块编码的完整信封在校验后直接嵌入。输出最终移除结构空白，保持一行 JSON；来源输出仍在完整编码后复核 lease。Desktop 脚本把 UTF-8 JSON 请求直接映射到显式操作、面板实例和业务状态。

动画播放的采样摘要与完整姿态文件由 `app/operations` 使用普通记录组织，CLI 编码摘要。动画原始数据的轨道、曲线和事件使用 CLI 所属的有限结构映射；私有载荷只呈现提供方、格式、版本及字节计数。


材质扫描的日志行、几何用量、统计、比较和输入清单由 `app/operations/src/materials/` 拥有普通记录；CLI 消费 `MaterialScanSummary`。提供方检查正文及共享证据完整保留，续扫不按私有字段推断其内部形状；统计只读取原本使用的检查投影。输入清单保持完整 JSON 身份比较，程序修订、来源、成员或字段声明变化不能静默复用旧日志。模型原生普查的 `model_scan.cpp` 按物理来源组织 Jobs 批次，通过 Assets 的 `IModelMaterialsReader` 顺序消费逻辑来源 `ModelMaterialBatch`，增量保存关系和计数；FF24 / FF25 的格式内实现复用各自的 `MaterialReader` 与原生来源上下文，不经完整预览；FF24 普通读取与普查共用模型声明和原始槽绑定，普查不读取骨骼或几何。依赖查询在短 ReadSession 中核验固定目录修订，慢来源读取和独立程序编译不持有数据库事务。普查只投影公共支持判断，不解释私有 packet，也不宣称顶点、图像或 GPU 已验证。

批量预览审计的完整引用、固定清单、日志恢复和汇总也使用普通记录。检查报告由 Preview 生成，审计读取明确的就绪 / 类别投影并保留完整正文；GPU 注记在最终编码时组合。两类 JSONL 日志均在验证完整 JSON 后移除结构空白，保持一次提交一行，恢复只消费已提交的完整行。

同步操作使用普通返回值、明确诊断与必要的取消和进度回调；真正异步的入口使用 Jobs，不建立通用字符串操作登记、schema 发现或服务定位器。简单模块调用可以直接消费模块接口。同一进程使用对应的 Preview 文档、Sequences 编辑会话和业务服务；桌面保存选择、窗口及表单状态，CLI 保存语法和终端状态。来源转换、共享动画 / 序列姿态、骨架显示、完整动画包围盒与无窗口帧准备在 Preview，离线任务由 ApplicationOperations 协调；通用几何值、场景、视图、帧执行和光追技术在 Render，窗口与纹理合成留在 Desktop。

## 业务模块

FF24 与 FF25 的 `catalog/data_record.cpp` 分别解释 ScriptBundle 的标签、指针和列表，以及 StringTable 字典类型。`asset-readers/fastfile` 的 `script_tree.hpp` 复用有序属性遍历，`configuration_data.hpp` 复用表格索引及字典读取。`SourceRecord::configuration_field` 标明结构化正文，`DataTable` 持有可选的字符串表存储信息。`app/desktop/src/native/record_inspection.cpp` 管理树与表格交互，`modules/export/src/formats/configuration.cpp` 从冻结引用独立读取并编码，原生提取仍由 `original.cpp` 负责。

FF24／FF25 各自的 `catalog/data_record.cpp` 与 FF25 的 `catalog/record.cpp` 按来源布局核验 RawFile、LuaFile、GscObj 和 GscGdb 的存储范围。`modules/asset-readers/fastfile/src/script_file.cpp` 负责逻辑文件恢复和结构投影，`asset::DecodedFile` 与预览字段共用记录租约。`modules/export/src/formats/configuration.cpp` 使用冻结引用发布文件、JSON 与清单，原始导出保留容器存储层。

FF24／FF25 的 `catalog/animation_data.hpp` 分别拥有 XAnim 原始字段和嵌套布局投影；格式的 DataAccess 解释本地绑定，`iw_fastfile/structured_data.hpp` 只复用源字节编码和数组表格组织。原始页沿来源图展开元数据，与 `native/xanim*` 的外部流解码、曲线求值分别管理，不把运行时查询视图当成盘面字段定义。

下表公共路径均相对模块的 `include/`；接口 target 仅传播头文件及其依赖，后列 target 提供实现。

| 目录 | 当前职责 | 公共接口入口与 target |
| --- | --- | --- |
| `modules/sources/` | 提供方格式与覆盖声明、明确来源发现、物理/上层绑定及同安装共享候选复核、不可变发现发布值、无扫描登记查询及从已提交索引恢复的浏览范围；Library 通过 VersionRepository 核验期望根并条件迁移/移除，变更保留提交事实及旧根范围；实际 IO 由既有后台入口组织 | `qcodex/source/` → `QCoDex::SourceContracts`；`qcodex/sources/` → `QCoDex::Sources` |
| `modules/assets/` | 统一资产类型、稳定引用与读取能力合同。`asset/reference_description.hpp` 负责完整资产引用的交换投影。`asset/scene_objects.hpp` 定义不依赖管线或时间轴的场景放置集合；提供方读取复用完整身份分派与收据核验，发现报告分别保留候选与失败来源 | `qcodex/asset/` → `QCoDex::AssetContracts`；`qcodex/assets/source_service.hpp` → `QCoDex::Assets` |
| `modules/asset-readers/` | 具体格式识别、原生布局、哈希、名称交换支持声明与核验、私有载荷、组装实现和格式专属材质映射 | `qcodex/asset_readers/` → `QCoDex::AssetReaders`、`QCoDex::AssetMaterialDeclarations`；格式实现为 `AssetReadersFf24`、`AssetReadersFf25`、`AssetReadersFrostbite`；`fastfile/` 内部目标共享 IW 分块读取、同步构建协调、delta 解析、RFC 3284 默认 opcode 表及已证相同的字符串字节运算；`model/` 内部目标共享 LOD 区间、原始材质槽 / surface 装配、发布核验及 binary16 解码，布局与引用仍由格式目录拥有 |
| `modules/database/` | 一个业务文件的 schema、SQL、受控连接、事务、索引、来源 / 单元计数摘要、checkpoint、维护和临时数据库；`FileIndexImport` 有界准备列数据，`FileIndexPublication` 在同一 TEMP 汇集已准备来源，以局部 ID 映射发布并按实际规模借用共享 CPU 额度；Version / Asset / Dictionary / Reference 四组共享 Repository | `qcodex/database/maintenance.hpp` → `QCoDex::DatabaseContracts`；`database.hpp` → `QCoDex::Database` |
| `modules/catalog/` | 普通刷新操作拥有文件事实、依赖准入、来源准备、预算及事务发布，调用者选择普通来源处理函数的执行策略；类型化提交通知、名称批次及冻结读取会话；资产页与来源状态列表分开查询，连续翻页使用稳定位置 | `qcodex/catalog/contracts.hpp` → `QCoDex::CatalogContracts`；`service.hpp`（含 `ReadSession`）→ `QCoDex::Catalog`；应用异步加载会话归 `app/operations` |
| `modules/composition/` | 角色、武器、组装图和离线序列能力合同。通过 `roster_cache.hpp` 与 `src/roster_cache.cpp` 组织单根关系证据、与业务名称共用定义读取器的组装浏览预处理、根内配件选项复用和分页读取。Catalog 批量解析部件标签，Database 的 ReferenceRepository 管理投影读写及反向依赖。`model.hpp` 的 `ModelDocument.parts` 保存每个原始部件的绑定基准、映射与已核验的放置关系，`graph.hpp` 保留来源引用及关系图，`description.hpp` 与 `src/description.cpp` 统一关系文件编码；`configuration.hpp` 与 `src/configuration*.cpp` 拥有用户配置、按原生根骨骼标识挂载及 `.qcmodels` 编码；`definitions.hpp` 声明串行来源读取合同，`IndexService` 准备名称与定义并批量发布通用关系；格式读取器拥有原生准备和输入核验 | `qcodex/composition/` → `QCoDex::CompositionContracts`；配置实现与 `index.hpp` → `QCoDex::Composition` |
| `modules/animation/` | 稳定标识 / 明确范围绑定、轨道采样、原生顺序混合后的有效姿态、层级变换与 CPU 线性 / 双四元数蒙皮 | `qcodex/animation/` → `QCoDex::Animation` |
| `modules/sequences/` | 动画工程值及挂载图校验；`editing.hpp` 拥有对象 / 片段 / 挂载 / 权重编辑，`timeline.hpp` 管理工程时间及可选相机轨道采样；`EditSession` 统一校验提交、ID 高水位、值比较保存基线和有界撤销重做；`scene.hpp` 拥有确定性组装、不可变 Playback 与单实例同步 EvaluationWorkspace；私有 `document_codec` 拥有 Glaze 协议，`library.cpp` 拥有文件锁及原子发布 | `qcodex/sequence/` → `QCoDex::SequenceContracts`；`qcodex/sequences/` → `QCoDex::Sequences` |
| `modules/lui/` | FF24 字节码、受限模块执行和构造入口 | `qcodex/lui/session.hpp` → `QCoDex::LuiContracts`、`QCoDex::Lui`。`src/execution.cpp` 管理 VM、受限 require 与调用链，`src/bindings.cpp` 安装 FF24 模块绑定，`src/startup.cpp` 接入原版 LUIStartup、清单声明、MenuBuilder 与精灵帧表，`src/widget.cpp` 提供菜单生命周期登记和离线预览环境，`src/elements.cpp` 处理工厂选择、静态标签构造与首次聚焦、控件实例、层级和属性来源，`src/initialization.hpp` 在构造 VM 内执行 UI 状态、焦点事件和有限动画，`src/grids.hpp` 管理可见网格、工厂回调及数据源刷新，`qcodex/lui/session.hpp` 声明文档预览输入，`lui_tab.*` 持有选中控件的预览副本并按继承关系生成细节，`src/models.hpp` 管理会话内模型、数据源链接、订阅与属性绑定，`src/animation.cpp` 负责二维动画属性映射与时间采样，`src/layout.cpp` 计算二维锚点、堆叠布局、变换与绘制顺序。FF24 读取器解析来源与路径，`app/operations/src/lui.cpp` 复核依赖、交付会话、提交名称候选并通过 Catalog 准备原生图片 |
| `modules/name-recovery/` | 依据提供方的普通资产键函数建立词段与目标，计算命中；可变 GPU 缓冲仅随当前搜索计划存活 | `qcodex/recovery/search.hpp` → `QCoDex::NameRecovery`。应用在 `app/operations/src/names/recovery.cpp` 组织目录读取、分组调度、进度缓存和核验发布，添加入口归 DictionaryService，候选归属及其索引归 DictionaryRepository |
| `modules/name-dictionary/` | 名称证据与词库合同，CSV、下载、哈希规则和词库业务准备；持久化使用 DictionaryRepository | `qcodex/names/dictionary.hpp`、`evidence.hpp`、`exchange.hpp` → `QCoDex::NameContracts`；`service.hpp` / `DictionaryService` → `QCoDex::NameDictionary`（Database 为私有实现依赖） |
| `modules/render-pipelines/` | 应用在 `runtime/launch.cpp` 装配工作台、FF 和 BF。`app/operations/src/preview.cpp` 在来源就绪后选择实现。各管线分别持有帧顺序和视图，私有链接共用绘制目标，互不引用实现。BF 的 `bf/src/bf.cpp` 拥有来源核验和几何准备入口，`bf/src/programs.cpp` 装配 `bf/resources/` 中的材质声明、软件顶点流和图形入口。BF 与混合工作台从 `BFPrograms` 绑定 BF 全景天空，`bf/src/frame.cpp` 持有视图和帧计划，`bf/src/particles.cpp` 持有独立模型发射器的计数和分组寿命算法。共用的 `forward/src/primitive_geometry.cpp` 生成单位球和面片，工作台才请求线框边表。Preview 只接触合同及共享几何。共用前向层的 `src/irradiance.cpp` 选择场景辐照度与反射探针，`src/view_resources.cpp` 准备天空、水体、场景效果和显示资源。FF 的合成算法、历史有效性及提交顺序由 FF 自己持有。粒子模块的原生阶段、参数和准入由读取方解释，FF 的 `src/particle_runtime.cpp` 持有实例、时钟及按视图采样，`src/particles.cpp` 消费材质需求与帧记录，不持有模拟状态。FF 的 `src/terrain.cpp` 拥有选块、页驻留与相机和灯的可见列表，`src/frame.cpp` 拥有附件、覆盖和组合顺序，`resources/` 持有阶段入口、可见性与光照计算，`src/light_grid.cpp` 持有视图筛灯，`src/sun.cpp` 负责单视图的方向光与锥形灯投影、深度和透射绘制，`tools/energy.cpp` 生成只读积分表。版本特有的来源解释归格式提供方 | `include/qcodex/pipeline/` → `QCoDex::PipelineContracts`，`src/` → `QCoDex::PipelineGeometry`，`forward/` → `QCoDex::ForwardModel`，`qcodex/` → `QCoDex::QCoDexPipeline`，`ff/` → `QCoDex::FFPipeline`，`bf/` → `QCoDex::BFPipeline` 和 `QCoDex::BFPrograms` |
| `modules/preview/` | `lighting.hpp` / `PreviewLighting` 保存普通照明值、九套内置预设、自定义灯组与相机方位跟随、启用容量校验和共享 Render 打包；普通资产与组装的异步会话和进度、预览绑定与来源、文档、媒体与窗口预览协调、只读来源冻结与管线请求、逐帧求值和无窗口捕获 | `lighting.hpp` → `QCoDex::PreviewLighting`；`qcodex/preview/` 的 `binding.hpp`、`factory.hpp`、`origin.hpp`、`session.hpp`、`windows.hpp`、`names.hpp` → `QCoDex::PreviewContracts`；`audio.hpp` 的音频文档准备 / 播放会话、`service.hpp`、`rendering.hpp`、`geometry_description.hpp`、`material_preparation.hpp`、`headless_submission.hpp`、`capture.hpp`、`offline_render.hpp` 等 → `QCoDex::Preview` |
| `modules/export/` | Service 按 ReadSession 冻结资产或完整拼装图和有序文件目标；Execution 按发生项持有 ExportInputs，组织串行准备、编码 Jobs 与逐目标报告；格式通过 PrepareRequest 准备所需只读正文并独立编码；Transaction 统一命名冲突、依赖收据、暂存与发布 | `qcodex/export/contracts.hpp`、`options.hpp`、`exporter.hpp`、`generic_data.hpp` → `QCoDex::ExportContracts`；`service.hpp` → `QCoDex::Export` |
| `modules/settings/` | EXE 相关配置文件的严格编码、按依赖加载的启动快照与单文件原子保存；照明领域值 / 默认行为归 PreviewLighting，布局身份 / 默认布局及共享异步保存编排归 Desktop；显示状态留在运行时，导出器和预览工厂各自保存参数 | `qcodex/settings/` → `QCoDex::Settings` |
| `modules/material-library/` | 材质算法、输入和程序公共值；通用表面 / BRDF 与具体内置声明包分别构建 | `qcodex/material/` → `QCoDex::MaterialContracts`；`surface_shader.hpp` → `QCoDex::MaterialSurfaceShaders`；`qcodex/material_library/` → `QCoDex::MaterialLibrary` |
| `modules/materials/` | 独立程序读取、变体选择、提供方输入核验、MaterialProgram / Instance、参数与 descriptor 布局、材质通道校准及局部 pass 规划 | `qcodex/materials/` → `QCoDex::MaterialPrograms`、`QCoDex::MaterialGeometry`、`QCoDex::Materials` |

导出器在 `modules/export/src/formats/` 自行登记稳定 ID、名称、扩展名、输入合同及创建函数，并持有实际编码。按资产领域复用的来源准备和参数组合留在 `model` / `animation` / `material` 等实现及 `src/options/`，注册表不保存当前导出数据。`Options` 只承载所属导出器的不可变强类型值，不列举全部格式的 variant。`Service` 负责元数据冻结、批量游标、名称和报告；原始来源的 `Exporter::execute` 独立重读并编码 / 事务发布；`FrameData` 的重载消费实际完成的 `RenderedFrame`，经同一 Registry 的 PNG 工厂编码 / 发布，不构造原始资产。`invoke` 经显式 GUI / 工作分发器请求对应 Desktop 参数页，再复用 `execute`。Desktop 的导出交互位于 `native/export_pane.*`，字段和校验由导出器声明。

Desktop 通过 `session.cpp` 装配资产导出和离线渲染两个独立工具窗口。`assembly_pane.cpp` 只从组装树模型行提交单项选择，`app/operations/src/composition.cpp` 调用组装提供方并核验来源，`export_pane.cpp` 与 `model_export_form.cpp` 复用模型参数和导出任务。共用格式按钮、输出目录和文件名编辑栏由 `native/export_form.hpp` 声明，实现在 `export_pane.cpp`。资产导出按绑定和格式保留编辑草稿，按检查返回的组首项序号预览批量命名。`render_pane.cpp` 在确认时冻结视图，帧名使用 ApplicationOperations 的 `render_frame_stem` 展开。

模型导出在 Desktop 的 `native/model_export_form.cpp` 保存按格式的草稿，并通过 Catalog 从冻结来源读取供预览的 LOD。预览复用 Export 的主文件命名，确认后仍由 Export 读取完整原始输入并发布文件。

glTF 的节点、蒙皮、材质、动画和缓冲区记录由其格式实现维护，并直接使用 Glaze 编码；只有属性语义名称使用动态映射。原始材质 JSON 的槽、图像和私有载荷同样按已知记录编码。通用结构化导出输入持有完整 JSON 文本，writer 先验证语法，再用 Glaze 调整空白，不创建兼容 DOM。 事务以普通产物收据复核字节数和摘要，再直接合写格式头部与清单；元数据由编码器生成完整 JSON，事务不解释其字段。`results.hpp` 拥有原始图像和渲染图像的强类型发布明细，`Exported` 用拥有的类型擦除值保存格式结果；前端按已选择格式消费，格式扩展不增加中央结果 union。

导出工厂的动态参数值使用完整 64 位整数的 Glaze 值；工厂 schema 负责键、类型、范围和来源引用核验。配置文件、profile、冻结计划、报告与绑定描述使用各自的普通记录，不经 JSON 文本往返转换。CLI 配置版本严格按整数读取；桌面参数编辑器同时拒绝重复和未知的信封键。

地图由 `modules/export/src/formats/map.cpp` 独立读取场景和写出地图入口、模型库与放置。与模型共享 `project_geometry.hpp` 的通道编码。Blender 的 `map_import.py` 重建分区集合；Unreal Connect 的 `Private/Map.cpp` 重建静态实例及独立地图包，网格通道解码由 `Mesh.cpp` 负责。

拼装由提供方消费原生角色或武器定义，并向应用投影完整部件引用、参考放置和骨架。应用将图和有序目标交给 Export。`modules/export/src/model.cpp` 复用模型读源，统一管理拼装的 LOD 配对、借用实例、组合骨架、放置、关节映射和关系附件。骨架锚点和原生定义保留在关系文件中。CAST、FBX、glTF、Blender、Unreal Connect 各自负责目标编码。FBX、glTF 和两个工程目标共用原生通道附件。Blender 与 Unreal 共用 `model.cpp` 的 prepare_project 局部几何写出。Unreal 文件入口归 `modules/export/src/formats/unreal.cpp`，工程接收、原生资产构建及保存归 `modules/export/unreal/QCoDexConnect/` 的 Unreal Editor 模块，由 UnrealBuildTool 独立构建。QCoDex 产品不链接 UE SDK。Blender 进程调用归 `modules/export/src/formats/blender.cpp`，可选接收插件归 `modules/export/blender/qcodex_receive/`，其中 `writer.py` 也由 CMake 内嵌供后台写入。两个实时目标复用 `formats/unreal.cpp` 的工程包，本机增量块复用、发送与回执校验归 `modules/export/src/live.cpp`，工程对象的识别和更新分别归两个插件。FF24、FF25 的原始材质字段归 `MaterialData::native_fields`，模型与独立材质共用 `AppearanceData` 的槽及图像关系。原始模型、骨架、骨骼和网格分别持有 `source_properties`，网格的 UV 和顶点色统一由 `MeshData` 保存。来源读取器负责原生绑定解释，文件编码器只读已核验的来源，目标变形回退不更改共享蒙皮。

FBX 格式适配拥有坐标 / 单位声明、UV、版本、来源元数据序列化与普通 Failure 映射。JSON、几何及动画通道先在导出层准备，再进入同步 SDK 会话；写入进度以普通回调接入既有导出进度和取消，回调仅通知状态，不重入 SDK。

Preview 的具体 MediaPreviewer / WindowPreviewer 在装配时登记参数核验和原生来源读取处理器；Service 核对绑定、引用、依赖和 lease 后发布不可变快照，不按工厂 ID 分派读取。Session 只维护最新请求、读取代次和有界事件，实际排队、取消与执行借用由 Jobs 托管；锁内发布对应代次状态，锁外取消和结算，回调可以读取会话。相同规范化配置保留快照及代次，现有媒体参数变化影响原生读取；派生组合和序列变化须按原合同重新组装后 adopt，视口显示独立管理。

`material_preparation.hpp` 统一提供方材质重准备、Materials 投影和图像上传规划、局部几何及组合重建；材质球 / 面片的原始来源重准备、组合图像索引、输入限制、实例化、错误材质占位和共享几何也由其普通同步函数拥有；桌面适配保留 UI 信息并核对文档代次，捕获 / 离线消费同一普通同步业务。`headless_submission.hpp` 持有单次无窗口批次、场景与帧读回，单图和序列共用上传、提交、真实 fence 退休和读取规则；专用原始输出、timestamp / 性能和双视图步骤仍由捕获组织。异步序列使用 SubmissionObserver 等待，取消也不提前释放在用资源。

Preview 的几何/材质覆盖描述使用 `GeometryDescription` 普通值，来源准备、捕获、离线渲染与呈现共用这一份描述。捕获配置按已知信封直接读取，参数组件才保留动态数值类型；原始已验证文本独立保留。捕获报告、性能采样/资源切换事件与原始输出清单使用所属普通记录编码，分位数直接用于业务判定，不从报告 JSON 中读回。

音频资产组合 `audio::Pcm16` 和来源、包 / 裁剪信息及诊断；序列化保留原字段次序与名称。Preview 的 `AudioDocument::prepare` 在后台来源加载中准备峰值索引，`AudioSession` 管理播放、暂停、停止、定位和设备输出状态。别名共享指针保留来源及既有内存计账，不复制 PCM。Desktop 适配时间轴 / 选区和实际宽度的列采样；导出选择、参数、进度和报告共用 ExportPane，导出始终独立重读原始来源。

`sources` 定位来源，`assets` 统一分派，`asset-readers` 解释私有格式，`catalog` 组织索引业务和核验；`database` 的 VersionRepository 管根路径、成功文件记录与依赖，AssetRepository 管资产及同库名称关联，DictionaryRepository 管词库来源/候选/人工选择、当前输入清单与连接局部有界暂存，ReferenceRepository 管引用图。业务实现不创建连接、拼 SQL 或管理索引。Preview 的 `image_loading.hpp` 和 `image_loading.cpp` 负责按真实图像来源生成有界补图窗口，保留组装部件的局部槽与合并后的视口槽映射。Catalog 按引用读取原始图像及核验来源。`PreviewTab` 负责整轮补图通知，在 `SceneView` 发布确认后结算窗口，再从已发布的输入开始下一窗。地图按相机和预算独立调档。未指定 mip 的读取选择可用本地数据和缓存，指定 mip 按需回退 CDN，公共请求不携带联网授权。`asset-readers/layouts/ff24/`、`ff25/`、`frostbite/` 保存实际格式实现，不以固定游戏版本另建业务模块。目录内现存读取、组装和导出适配暂时整体保留。Frostbite 的 `directory` 提供 TOC 目录和共用 CAS 块读取，`content` 持有一次请求的冻结发生项、实际物理输入与来源收据，`ebx` 核验 RIFF、EFIX、EBXX 和受支持的原始字段。`rfl2` 读取同一租约下安装的共享描述，`rfl2_record` 按实际类型和对象布局生成已有原始资产字段合同。模型、贴图、场景、NewWave 和编译材质读取各自解释本格式声明，并输出现有 Preview 合同。Catalog 与 AssetRepository 提供安装内的完整原生键查询。

FF25 `fastfile/PackageLoader` 统一打开独立 FF/FP 及明确声明的分片；`PackageRequest` 只在同步读取期间借用冻结 `IReferences`，按真实类型和原始资产键定位外部定义。`IReferences::reference_revision` 提供冻结目录内容及查询范围的进程内身份，不随显示名称改变。`PreparedPackage` 保存只读原生会话、已解析依赖及冻结输入租约，以完整来源修订、region、解析边界、目录修订和缓存代次合并构建，各请求绑定独立 `PackageGraph` 后继续核验完整引用。图拥有实际来源、原生记录、已决完整引用和组合输入租约；独立类型依赖不混入有原始顺序语义的共享池链。`NativePreparations` 保留当前修订，以既有 CPU 缓存目标淘汰空闲准备；请求图与替换的准备在提供方释放线程退休，关闭时结清队列，不把目录借用或取消上下文转交后台。

FF25 `catalog/model_physics` 沿模型物理描述和 ragdoll 的实际槽核验碰撞资产引用，并通过模型参考点核对是否可叠加。`native/physics_asset` 解释已核的相对布局。Preview 将静态碰撞数据准备为单独的叠加绘制，Desktop 拥有每个视口的显示方式和选中项，Render 沿原帧提交链录制绘制。

FF25 地图的 `native/world.cpp` 组织已物化来源的几何与实例装配；`world_transients.*` 负责原生流目录、分区身份和组合租约，`instance_pose.*` 负责文件姿态及其私有来源记录，`world_deformation.*` 负责 spline／静态曲线的实际顶点运算，`world_clutter.*` 负责密度候选及生成姿态，`world_height.*` 读取高度页，`world_terrain.cpp` 解析原生地形覆盖并按 `iw_fastfile/terrain.hpp` 冻结私有输入。几何必需图像与材质图像准备分别归属这些格式内消费者；通用场景层不解析其私有载荷。

FF24 `catalog/names.cpp` 拥有文件名称和本地化文本读取；kind59 使用 `native/serialization::Memory` 的已核验引用及 `native/scriptstrings` 的固定码域，只准备所需有序前缀，返回值和来源 lease，不让文本结果持有原生 Memory。

FF25 `fastfile/SourceInputLoader::range_source` 拥有有效 metadata、原生目录前缀与 FF 压缩块，按已核验 FP 头的 BODY delta 声明决定范围是否可用。`catalog/BoundedAsset` 只拥有目标记录或借用缓存的完整补丁结果；`WireInput` 保留原始逻辑偏移及正文所有者，`SparseBody` 通过公共 `LogicalMemory` 保存按需物化的只读稳定页，以自身租约累计登记成本，和 arena 不重复计费。非捕获的独立与有序解析共用该输入，有序登记、共享池及各类型完成边界保持不变；BODY delta 与原生捕获仍走完整路径。`PackageRequest` 在读取期间强持有其来源图，图只弱引用请求；结束时先转交图的拥有者，再在原线程结束冻结目录借用。名称前缀及脚本文本索引不跨请求缓存。

公共 `fastfile/Blocks` 共用同一块目录、解码及校验，范围 `read` 保留可回收缓存，顺序 `read_into` 直接填充调用者缓冲，未完成的部分块最多保留一个工作窗口。FF24 `Reader` 顺序追加正文时直接填尾部，已准备范围从其拥有的正文复用；正文及块缓存使用提供方显式传入的共享预算，原生导出转交缓冲时同时转交原租约。FF25 先合成有效metadata，完整BODY及delta继续使用顺序入口，BODY重建后立即释放旧base/delta并结算其预算。

FF24 的 `native/types.hpp` 登记原生类型。根大小、键与名称字段取自来源快照中的运行时布局。`native/serialization/SourceState` 集中拥有 BODY 游标、逻辑流、稳定头及来源绑定，目录、内容和 `native_fields` 共用其读取入口。`structured_assets.cpp` 按实际资产类型及已装入的声明分派，已迁移的读取路径与原始页共用字段、计数、条件和子体顺序。`native/tag0` 拥有 FF24 的 TAG0 块、类型声明与源内引用读取，`native/model_cloth` 核验布料关系，`native/physics_library` 从调用者已定位的根与载荷解析 kind 0 四分支。非零 stream11 载荷只分配零初始化逻辑空间，不消费物理 BODY；未知内联布局明确报告不支持。FF24/FF25 字符串混淆统一使用普通 C++：`fastfile/string_algorithm` 拥有 Add/Sub/Mul、SplitMix64 及固定 Chain 系数的字节运算，各格式保留自己的 marker、selector、长度/NUL、缓存规则和静态参数。FF25 的 `native/fastfile/localized_strings.*` 按明确编码选择历史 Beta/A6 与 MP 路由，MP 的五个额外状态族留在格式内解释。Chain 系数保存为固定 C++ 数组，不计算旋转资源哈希；来源与更新定位写在消费入口及参数文件注释中。FF25 继续使用已有 `fastfile/zone` 结构读取和 PackageGraph 引用合同。两者通过 `asset-readers/model/` 共享公共模型装配，不共享格式偏移、引用编码或私有载荷解释。

FF24 与 FF25 的 `catalog/data_record.cpp` 负责按格式登记原始资产读取，同时为预览绑定提供原始资产能力。原生头、流定位、长度分支和引用绑定由格式上下文解释。XModel 原始页消费当前发生项原生读取过程中记录的标量、引用类型和数组范围。FF24 将实读槽映射到稳定逻辑坐标，FF25 将实读槽随成功的 zone 读取单元提交。`native/model_record.hpp` 保留仍由代码定义的字段和编码。`iw_fastfile/model_data.hpp` 使用实际来源绑定展示子结构和未解释字节。桌面以 `DataValue` 生成原生数组视图，外部引用显示原始槽和已核验的目标信息，结构导航限定于当前资产。

FF24、FF25 的 `resources/asset-layouts/` 保存已接入运行时加载的声明，`fastfile/record_layout` 共享结构、字段范围和读取顺序的校验。FF24 按来源绑定根布局，物理准备、紧凑索引和逻辑读取沿同一快照取得固定根范围及目录身份字段。FF25 通过 PackageLoader 向原生会话提供布局，声明按字段名连接数组计数、逻辑子流及子体次序。模型数组先消费整批固定头，随后按原生次序跟进每个子记录。格式 C++ 负责资产 token、共享池、逻辑绑定和载荷解码。原始页读取已核验的布局与实读位置。布局摘要参与读取准备与可重建索引的缓存键。EXE 旁部署默认文件，应用配置目录中的同名声明在下次启动时生效。

`asset-readers/layout_packages` 拥有布局发布清单和激活选择，应用启动时把选定的 FF24、FF25 快照传给各格式。独立包按清单摘要存储在配置目录中，脚本借用与运行时相同的产品校验后提交激活记录。[FastFile 布局更新](fastfile-layouts.md)

`qcodex/asset/data.hpp` 定义原始资产的结构成员、布局范围、辅助视图与读入规则。结构相对偏移和 BODY／逻辑流来源坐标各自保留。FF24 的物理库按原根选择字节解释四个 TAG0 分支。FF25 的 `native/physics_library` 按已定位的载荷、自带 TYPE 声明及 ITEM／PTCH 关联读取拆分库的 DATA 成员。两侧共用已经核对的 TAG0 打包整数编码。

没有专用投影、但已有原生读取器的记录可在选定发生项的正常读取中记录实读字段、元素数量和引用槽。FF24 将目标记录的实读位置映射到稳定头和原逻辑流。FF25 随当前读取单元提交或丢弃观察值。原始资产页读取重定位前的编码，沿已绑定范围展示子结构。缺少字段声明时，来源所证的范围和编码仍可查看，字段语义及读取缺口保持诊断。各类型的专用布局继续由提供方维护。

FF24 `native/xanim.*` 解释本地 / 外部 XAnim 流、原量化尺度、时间端点、脚本字符串原序通知和独立根运动；`catalog/animations.*` 拥有冻结来源、占位定义解析、资源长度及租约核验。`native/animation_references.*` 和 `catalog/configuration.*` 分别投影包内部与配置声明的原字段引用，原始动作、部件和装备声明由本格式 `composition/` 读取；缺少运行时输入时保留具体诊断。`catalog/audit.*` 按来源复用同一 Memory，调用正常模型、动画和配置读取职责，不建立另一套格式解码链。`native/serialization/native_capture.*` 先规划目标实际 record 依赖，再重放并仅捕获该闭包，保留原块、写入及来源边界限制。

FF24 `native/sndasset.*` 解释原生头、包索引和播放帧范围，`catalog/sound.*` 按发生项读取原始 FF/FP 与本地 KAPI 对象并组合租约。FF25 `native/audio.*` 通过 PackageGraph 绑定内联流，负责完整流及预载前缀的读取和校验。两侧共享 Opus 包解码器与普通 PCM 合同，格式私有字段仍由各自读取器解释。

FF25 `fastfile/zone` 保留原生角色定义的 scriptstrings 来源视图及脚本字段完整哈希和伴随字；`PackageRequest` 按已知解码规则建立只含文本值的索引，以字段声明的完整原生哈希核验匹配。Character61 列表只读取根身份。关系预处理时若脚本表无匹配，`PackageGraph::character_model_text` 直接读取 XModel 原生名称并复核完整脚本身份和模型键。格式内 `composition/characters.cpp` 拥有原始模型键与完整引用绑定，并通过已有角色组装边界发布选择和部件。operator / operatorskin 与原生 character 定义共用角色能力合同，各自读取实际字段。operator 预览的同键模型候选由 `PackageRequest` 核对已物化的模型结构、各级 LOD 数据与原生资产引用，等值候选的完整来源随消费图保留。

FF25 `fastfile/source_input.*` 拥有物理来源准备及范围 / 完整读取交接，`transport.*` 只消费已打开的 Region，保留 base BODY 和 FP delta 描述；`patch.*` 分别合成有效 metadata 和完成正文。`asset_directory.*` 读取 metadata 身份目录、核验正文范围闭合并返回 `zone::PreparedDirectory`，名称及 Package 解析沿用该结果；capture 与前序共享链仍建立本次需要的状态。`containers.*` 拥有 XSUB 表行核验及不借用窗口字节的内嵌定位，列表读取沿用同一容器文件。来源 lease、缺席补丁成员关系、取消和发布前核验保留，公共 IO 不解释这些格式状态。

词库浏览、候选和选择后读取共用一次 Database ReadSession；当前来源缺失统一回退该视图中的首项。词库身份包含稳定来源 ID 与该来源自己的代次，人工选择在写事务内核验，避免目录或引用写入造成假冲突。CSV 按物理输入解析后分发各域和各自哈希规则，以 1024 条批次进入 Database 文件支持的 TEMP 表，全部来源与原始 blob 核验后才原子发布。当前输入清单仅保存已发布文件 blob 与域/规则修订；不保存历史。HTTP 继续拥有传输、预算与续传，NameDictionary 对完成文件流式核验 Git blob 后经 Io 重命名发布缓存。


FF 原生输入及启用条件归 `asset-readers/layouts/`，配对照明签名与冻结探针数据布局归 `asset-readers/fastfile/`，区域分配、图集生产、地表纹理数组、投影贴花索引和视图复用归 `render-pipelines/ff/`，基础预览共用准备归 `asset-readers/model/`，功能声明与 HLSL 归 `material-library/resources/`，变体、绑定与执行计划归 `materials/`，GPU 渲染执行归 `libraries/render/`。


`material-library/shaders/` 保存不访问场景资源的通用表面合同与标准 BRDF，由独立 `MaterialSurfaceShaders` 提供静态文本，Materials 和 Render 共同消费；Render 不链接完整 `MaterialLibrary`。`render/resources/scene_lights.hlsl` 拥有共享光源形状与显式 LOD 环境采样，`surface_lighting.hlsl` 组织标准响应的逐光源累积和环境访问；原生 BRDF、透射、SSS、覆盖和专用 pass 留在各着色家族。专用环境积分和有效域存在差异时保留原实现。

`material-library/resources/features/` 保存按算法领域组织的纹理、参数和库引用，完整包和精简声明包都收录它。仅程序入口声明容量、选择项和功能引用。`materials/src/program_assembly.cpp` 展开层号与引用并生成有效声明，原生控制位、层寻址和输入资格仍由对应格式解释。

`material-library/resources/{programs,models,lib}/` 按 `common`、`qcm`、`ps582`、`f586`、`iw24` 的实际依赖组织；`programs` 的 JSON 规范分别声明一个本机入口及其功能引用，source 指向同目录 HLSL，不建立家族继承或隐式默认程序，library 通过唯一文件名符号登记实际路径，模型继续显式登记完整资源路径与依赖。两个模型共用引擎绑定或特性条件代码时，由 `ModelDefinition::hlsl_shared_sources` 在各自入口前显式装配共享模型正文；普通数值库继续受命名空间和引擎预处理约束。应用显式装配内置包和提供方输入，家族目录不是新的插件或配置语言。F586 仅合并逐字节相同的 clear / resolve 正文，program 参数和执行声明仍独立。

`EmbedText` 在 binary tree 生成单份静态文本，Bundle 的 files 只借用文本；装配方须保证文本在所有消费者使用期间有效，内置资源存活至进程结束。程序声明视图只借用独立程序 JSON；提供方 overlay 复制路径视图并保留自己的 provider identity，不复制正文。Materials 的 `ProgramInputsIndex` 持有已解析的完整程序规范，编译定义借用同一批规范；提供方私有输入按明确程序及变体登记，不以 Bundle.revision 代替实际内容身份。编译缓存继续哈希组合后的全部源码和编译器身份。

`materials/texture_inspection` 为已保留原生图像生成离线显示副本，复用 Image 的原生解包和显示转换；程序纹理的 inspection 声明及实际实例系数决定可用派生通道，不按原始槽位或名称推断。`material/cod_nog.hpp` 与库内 `lib/cod/cod_nog.hlsl` 保持同一已证采样边界，CPU 检查不承诺 GPU 指令逐位等价。桌面仅适配模式、PNG 显示及代次 / 来源发布核验，不解释私有 packet。

FF 的原生材质、Techset 和各阶段键用于取回资源及核验、记录来源。FF25 的 `native/material_packet.cpp` 提供原生布局读取及阶段检查，`native/materials.cpp` 解释基础槽。程序选择不依赖原生身份，编辑后从同一原始载荷重新读取。模型与材质导出独立使用原始字段。

PipelineContracts 的 `scene_geometry.hpp` 拥有原始模型 / 地图和材质球 / 平面的共享几何准备值；缺失法线 / 切线、顶点 / 实例打包、包围盒及骨架 / 法线辅助显示由 ForwardModel 准备。材质特有 UV 投影、基底校准和附加通道仍复用 MaterialGeometry，Appearance 到 Instance 的适配仍属 Materials。提供方通过 `VertexMaterialInputs` 发布程序明确要求的已求值局部位置及逐网格只读源字节；公共层仅核验数量／有限值并传输，不解释私有布局。已求值位置同时进入顶点和 BLAS，源字节按实际网格通过普通不可变 PassBuffer 绑定，使用现有上传与 fence 退休。`scene_plan.hpp` 组合材质贡献与 RenderViewPlan，`prepared_scene.hpp` 和 `scene_preparation.hpp` 持有预览准备所有权、来源几何及捕获元数据，并在上传完成后提供后台冻结来源复核；通用上传、输出和历史直接访问其 Render 执行器，不重复转发同形执行 API。

工作台私有的 `scene_techniques.hpp` 以 `ViewPassRequest` 返回普通帧步骤值，固定背景、不透明、深度 / 样本重建、材质局部组、快照及透明阶段；工作台在贡献点调用 Materials 追加局部 pass。Materials 的 MaterialPassPlanner 保留输入准备、SSS / 透射、累积和 resolve 的资源、屏障及局部顺序。PassPurpose 表示不透明完成用途，反射与真实绑定决定是否消费重建结果；pass 名称仅为诊断和实例标识。仍使用单一 PassPlan 和原有 GPU 执行，不建立第二套帧图或 Render 对 Materials 实现的依赖。

Materials 的 manifest `ray_source` 是提供方自有命中恢复及原生响应源码，engine 生成固定 `material_path_*` 接点；默认命中 IO 只接受标准布局，额外顶点流按实际网格绑定隔离，私有通道仍由提供方解释。

`accumulation.path_screen` 显式声明相机首命中的路径屏幕处理：`primary_source` 提供自身原生分量接点，`source` 提供完整样本的附件发布入口；模型的 `ray_components_source` 提供实际 BRDF 分解；拥有自定义 `ray_source` 的程序可用显式程序级 `ray_components_source` 提供自己的分量接点，继续保留原命中恢复和输入合同。没有程序级声明时，自定义命中路径不会继承模型的分量能力。Materials 编译 `ray_screen` / `ray_screen_donor` 并规划发布、深度准备与 resolve；Preview 按真实处理组选择阶段，交付 Render 的普通 `RaySampleProcessing`。Render 保持原路径采样控制，在每个样本的全部 tile 完成后运行该计划，再提交历史，不解析提供方 packet。分量状态、样本、附件和上传均随实际视图保活，不跨文档共享。

Materials 的 `binding_layout.hpp` 是主材质与 resolve descriptor 编号的唯一计算入口，HLSL、ExecutionSchema、Instance 和局部 pass 共用，保持原有 ABI。参数内部布局仍由 `layout()`、显式 `vk::offset`、CPU pack 和 DXC 反射核验。

## 技术库

公共入口为各自 `include/qcodex/<domain>/`。以下名称均是 `QCoDex::` 别名。

| 目录 | 当前职责与 target |
| --- | --- |
| `libraries/delegates/` | `Delegates` 头文件 target；单播绑定、多播事件、订阅视图与 Connection，仅依赖 C++23 标准库；Jobs 消费其机制，结算和线程投递仍归 Jobs；见[委托约定](delegates.md) |
| `libraries/jobs/` | `Jobs` 拥有 Task / Promise、依赖、CPU / 阻塞 IO 池、串行分发、通道准入、取消 / 安全边界暂停、通用进度和耗时；`types.hpp` 为观察合同，`detail/task_state.hpp` 为模板共享的内部状态；`TaskContracts` 提供任务结算合同，普通失败详情不归任务命名空间。`parallel_for.hpp` 只供独立 CPU 条目的同步批处理，返回前收回线程，异步准入仍由 Jobs 负责 |
| `libraries/memory/` | `MemoryContracts` / `Memory` 提供 GPU 配置、CPU 成本租约、独立缓存及在途工作软目标、资源 / 工作区与进程内存观察和显式空闲回收；不执行 CPU 总量硬准入，不解释 SQL、资产或 Vulkan，不修改全局分配器；见[内存管理](memory-budget.md) |
| `libraries/cache/` | 共享不可变 CPU 对象缓存 `Cache`；`qcodex/cache/contracts.hpp` 由独立 INTERFACE `CacheContracts` 提供；按不透明作用域、类型和键隔离、共享成本预算 / LRU；作用域失效不推进其他根或默认作用域的代次。读取器拥有来源范围与 lease 核验，Sources 只报告已提交旧根，ApplicationOperations 显式连接缓存失效；Catalog 处理自身发布涉及根的失效 |
| `libraries/io/` | 通用文件与字节访问 `Io`；`file.hpp` 提供整文件 / 严格 UTF-8 读写与借用缓冲分块，`read_only_file.hpp` 保留强来源 lease、观察及同句柄并发范围读取，`writable_file.hpp` 提供创建、独立偏移写、显式 flush / close；`file_lock.hpp` 管跨进程协调，`temporary_file.hpp` 管退出删除的私有 scratch，`atomic_file.hpp` 管同目录暂存的单文件发布；路径和轻量字段编码保留原布局。仅公开 C++23 与普通诊断合同，平台与轻量埋点依赖私有，诊断仅消费纯消息合同 |
| `libraries/diagnostics/` | `DiagnosticContracts` 依赖纯消息合同，提供普通 `diagnostics::Failure` 错误码、拥有的原文 / 延迟消息、取消种类与系统错误详情；`cancellation.hpp` 只构造取消数据；`Diagnostics` 的 `log.hpp` / `src/log.cpp` 拥有只记录警告和错误的同步惰性日志，`crash.hpp` / `src/crash.cpp` 保留独立进程故障及 dump；两者共用最小私有文件输出能力，不参与正常退出 |
| `libraries/measurement/` | `scope.hpp` 以 Tracy 客户端提供轻量固定名称埋点、累计 Plot 和惰性任务关联，`Measurement`；`infrastructure.hpp` 适配窗口换帧；`measurement.hpp` 的 `MeasurementSession` 独占进程采集控制与产物发布，仅后者依赖 Io、JSON / 诊断；轻量库独立于 Jobs / Io / TracyServer |
| `libraries/renderdoc/` | 官方 RenderDoc SDK 捕获控制、状态与真实产物，以及选定安装的离线进程 / 脚本协议适配，`RenderDoc`；`src/replay.py` 随模块部署到 EXE 的 diagnostics；应用关联 / JSON 呈现归 ApplicationOperations，GUI 来源核验及帧线程交接归 Desktop，启动隐式层环境归 runtime |
| `libraries/localization/` | `LocalizationContracts` 提供仅依赖标准 C++ 的拥有型消息和有类型实参；`Localization` 扫描外置 JSON 包并持有英语及当前桌面语言，提供显式语言呈现和英文回退；产品词条由 app 按模块维护 |
| `libraries/serialization/` | `Glaze` 固定第三方头文件依赖，`Serialization` 提供严格整数 token、完整 JSON 输入 / 转义选项，以及保留普通数值数组与原始 byte string 边界的 CBOR 入口；Settings、HTTP、名称库、CLI 与读取器持有各自的结构映射，ShaderCompiler 直接拥有 CBOR 缓存记录 |
| `libraries/toml/` | `Toml` 用固定 Glaze 的键和值读取器装配原生声明树，支持表、表数组和继承声明的结构核验；业务语义与执行绑定归调用模块 |
| `libraries/crypto/`、`libraries/xxhash/` | 通用密码学和 xxHash，`Crypto`、`XxHash`；Crypto 仅处理字节摘要，不依赖 Io；同目录独立 `FileDigests` target / `qcodex/crypto/file_digest.hpp` 适配文件 lease、分块、进度及读前 / 读后核验。CNG 哈希使用普通同步接口与显式诊断 |
| `libraries/http-request/` | `HttpRequest`；公共 `qcodex/http/http.hpp` 的 `HttpModule` / `HttpRequest` / `HttpResponse`，拥有 HTTP/HTTPS、原生会话、网络准入与限速、代理、临时文件、续传分段和累计预算；复用 Jobs 与 Delegates，见[HTTP 请求](http-request.md) |
| `libraries/luajit/` | `QCoDex::LuaJIT` 从固定源码构建定制 LuaJIT 静态库，包含 FF24 原型读取器、带类型 Hash 和 VM 加载适配，生成工具只用于构建 |
| `libraries/compression/` | `Compression` 提供 raw LZ4、zlib、经典 ZIP stored/deflate 条目及固定 Oodle 8 解码。ZIP 条目由调用方选择并读取到内存，Oodle 持有运行库 lease |
| `libraries/image/`、`libraries/audio/` | 通用 CPU 像素视图、标准 DXGI / mip 布局核验、数值保留解包、显式显示转换；OpenCV 私有接管缩放、通道提取 / 组合 / 重排和 PNG，Radiance 保留严格内存解码，`Image`（仅公开普通诊断依赖，不依赖资产）；音频 PCM16 值 / 只读视图 `AudioContracts`，Opus 与 MPEG Layer III 解码、峰值索引和 WASAPI 输出 `Audio`；Frostbite NewWave 包头、声道子流及原始 PCM 覆盖归格式读取器；WAV / FLAC 编码及 FLAC 依赖在 Export |
| `libraries/sqlite/` | 通用 SQLite RAII / 原生错误码 / 取消等待，`SQLite`；`connection.hpp` 为公共合同，`src/connection.cpp` 保存连接、statement 和事务实现；业务 schema / SQL 仅由 `modules/database` 私有消费 |
| `libraries/fbx/` | 通用场景、骨骼、网格、蒙皮、动画与命名属性写入，`Fbx`；借用描述的 C ABI 隔离 SDK / CRT，库内会话拥有 SDK 串行锁与销毁；不依赖资产、提供方、业务诊断或 Jobs |
| `libraries/instance/` | Qt-free Windows 命名对象、实例所有权、通知及退出交接，`Instance`；标识和启动策略归 runtime，Qt 事件及窗口策略归 Desktop |
| `libraries/vulkan/` | 原生设备、VMA 资源分配 / heap 预算、提交代次与完成观察；私有 MemoryAllocator / DriverCache 分别管理内存与驱动缓存，实际 Context 持有 Tracy GPU query pool / zone / 非阻塞回收，`Vulkan`；`headers/` 提供 `VulkanHeaders` |
| `libraries/shader-compiler/` | `artifact.hpp` 保存 SPIR-V/反射值，`compiler.hpp` 提供同步 HLSL / DXC 编译，`cache.hpp` 协调共享在途编译、Jobs 非阻塞准入及磁盘存储；完成 CPU 产物复用 Memory 资源租约与 Cache 索引软上限，runtime 一次绑定 Jobs CPU 池，`ShaderCompiler` |
| `libraries/render/` | `Renderer::OpenRequest`、共享 `RenderScene`、独立 `RenderView` 和同步 `FrameSnapshot`；着色器入口收集、标准图像 Vulkan 上传适配、pass 依赖与访问编译、帧槽与可见性、加速结构和设备缓存；`denoise.hpp` 提供普通偏好 / 状态值，OIDN / OptiX、CUDA 及 Vulkan 外部互操作私有实现归 Render；普通像素输出合同为 `RenderContracts`，实现为 `Render` |

SQLite 连接对象不可复制或移动，Database 通过 `unique_ptr` 保持地址稳定。Query 与事务共同保留原生连接状态，statement finalize 和未提交事务回滚完成后才关闭连接；活动借用或事务期间拒绝重开。原生 handle 的额外 statement / blob / backup 须由调用方先释放，违反关闭契约会终止进程；FULLMUTEX 不授予 C++ 对象、令牌或完整事务并发操作权限。Database 继续独占租借、选择等待策略并管理 WAL / checkpoint，未清理的活动事务连接不归还池。

`prepare` 只接受一条有效语句，空输入、纯注释及尾部额外语句失败且保留旧 statement；`execute` 保留多语句脚本。空文本和空 blob 分别保留 TEXT / BLOB，缺省 optional 才绑定 NULL；借用绑定存储须活到重绑、清除绑定或 finalize，`reset` 同时清除绑定。事务拒绝活动时再次 begin，成功 commit 后可复用，析构回滚忽略取消。锁等待提供立即、毫秒限时和显式持续等待，限时可取消适配使用真实 deadline，不重试整个事务；原生 SQLite 扩展码保存在 Failure.system_error 的 sqlite category，低八位为主码。

IO 的范围调用使用请求独立的偏移和完成状态，同步返回前结清自身取消；不共享 seek 游标或持有全请求互斥锁。非重叠写可并发，重叠写、追加顺序和 flush 边界由调用方协调。`ReadOnlyFile` 默认拒绝写入、删除、替换，`verify` 比较身份 / 时间 / 大小 / 可用 USN 观察值，不替代内容哈希；缓存复用策略仍归业务。HTTP 保留续传与预算，在范围写并 flush 后才发布完成区间；导出保留多文件业务事务及外部 SDK 临时路径，IO 只收回物理写入。资源依赖加载、去重 / 缓存和 GPU 上传不归 IO；批量调度、IOCP 非阻塞公开接口及内存映射待真实调用方接入，不预设异步服务。

## 主要依赖与下一阶段边界

`app/desktop/src/native/session.cpp` 装配资产浏览器的左侧分类。`catalog_pane.*` 复用已有文件行、分页控件、原始资产查看和导出入口，`catalog_lua.cpp` 只负责 UI 分类的 FF24 LuaFile 目录读取、单列表导航和搜索。`lui_tab.*` 承载单个 UI 查看器文档及视图状态，`lui_animation.cpp` 管理文档内的动画预览、轨道选择与采样时钟，`lui_canvas.cpp` 使用 Render 的 PassRenderer 合成原生图片和文字、绘制线框并处理画布拾取，`lui_text.cpp` 负责语言选择和私有字体栅格化。脚本执行与控件预览的职责见 [LUI 阅读器设计](lui-preview-design.md)。

`app` 显式创建具体实现并注入依赖；HTTP 使用由 runtime 初始化并关闭的进程内 `HttpModule::Get()`，业务只提交请求，不传递网络 Service 或 Executor；CLI 和桌面消费共享操作及业务服务。通用业务消费领域合同，格式读取器解释自己的私有数据；前端不解释原生布局。合同之间保留原有依赖：资产依赖来源、材质和名称，组装依赖资产，序列依赖资产和组装，预览依赖资产和序列。接口 target 不反向链接其实现。CatalogContracts 拥有目录查询、分页、刷新和 IReferences；Assets 的提供方签名仅前置声明该查询能力，不依赖 Catalog 实现。Database 的 `records.hpp` 保存普通记录，`repositories.hpp` 集中四组业务访问合同，`database.hpp` 保存 Database / ReadSession，`temporary_set.hpp` 保存 Export 使用的文件去重集合。`src/schema.cpp` 集中当前结构的创建与核验，`connections.cpp` 拥有独占租借和写入串行化，连接额度及空闲池规模由统一 CPU 策略导出；归还时释放可回收页并缩减预留，峰值连接及压力回收在池锁外关闭。业务、观察、发布、词库和临时连接都带原生寿命租约，SQLite 仅保留通用 keep_alive 能力。ReadSession 通过只读事务和共享不可变名称缓存固定目录与名称视图；名称发布在活跃快照存在时写时复制，分页与单条定位使用相同名称选择，读取器按需链接 CatalogContracts。DatabaseContracts 的 maintenance.hpp 拥有数据库压缩与 WAL/checkpoint 结果，Catalog 的维护入口直接转交这些事实。

现存实现依赖也保留：`catalog → assets`，`preview → catalog`，`export → catalog / animation / composition`，`sequences → animation`（Animation 不依赖 SequenceContracts）；格式读取器的组装适配仍消费 `Catalog`、`Assets`、`Animation` 和材质准备目标。`Materials` 使用 `Render` 与 `ShaderCompiler`。技术库以共享机制为目标，`Image` 不依赖 `AssetContracts`；Assets 核验资产诊断、维度拓扑与原始载荷对应，调用 Image 核验标准布局；`qcodex/assets/log.hpp` 在最终失败边界补充完整公开 AssetRef 身份，通用日志层不依赖资产合同。ImageData 的选中载荷与 mip 后缀互斥拥有，native_payload() 只借用其实际存储；缓存按实际容器容量计费。预览文档在既有序列化边界保留选中载荷字段，读取后收敛为单份内存存储。读取器解释游戏格式与子资源组装，预览请求显式指定显示平面与滤镜，Export 独立重读原始 mip 并准备编码输入，附件与独立 PNG / DDS 共用 Assets 原生布局核验，不要求预览 RGBA，Materials 核验图像来源并准备上传请求，Render 拥有数值保留的 Vulkan 映射、物理对齐与上传布局，标准 mip 完整性及块布局复用 Image。`Render` 仍使用 `MaterialContracts`，环境投影和球谐仍归 Render。

下一阶段可按模块分开检查，跨边界改动先协调：

- `app/runtime` 的显式装配、`app/operations` 的应用流程，以及 CLI / Desktop 的输入和呈现适配。
- `sources`、`assets`、`catalog` 与各格式读取器间的来源、分派、查询及私有载荷边界。
- 组装、动画、序列、名称、预览、导出和设置各自的领域合同与实现依赖。
- 独立程序规范、原生输入解释、材质准备、GPU 执行，以及技术库对领域合同的现存依赖。

普通业务使用普通返回值、`std::stop_token`、领域进度及必要的安全点回调，不接收 Jobs 对象。`CatalogLoading::refresh` 统一目录、文件名称、显示名称和请求的定义索引；CLI 直接调用，Desktop 的应用加载会话在外层启动同一函数。Catalog 的 `SourcePreparations` 仅描述普通来源处理与串行消费，应用将它适配到 Executor 的有界批处理，领域层继续决定依赖、预算持有及发布事实。

真正异步的调用者使用 `jobs::TaskScope` 拥有任务寿命和准入，`Executor::launch` / `TaskScope::launch` 自动推导无参数 callable 的普通返回值或 void；异步适配仍可使用 TaskContext、Result 或 Work。Jobs 统一拥有排队、关联、取消、完成队列与恢复驱动，丢弃 Task 不取消或阻塞。应用集中映射领域报告的任务终态，报告仍保留已提交成果。Preview 的 `SourcePreparation` 在实际异步边界挂起等待来源，以普通 bool / 输出 / Failure 回调准备派生结果，发布前复核来源 / 代次；Desktop 明确排队接收结果。外部回调与 GPU 等实际异步适配继续保留发布端；同步流程不通过协程驱动器执行。

`Configuration::threads` 分别指定阻塞 IO / CPU 两个物理池容量，`lanes[].concurrency` 与 `pending` 分别指定四通道并发和普通新工作排队容量；backend 与 resource 均复用阻塞 IO 池但独立限制并发。`SerialExecutor` 保序，不保证固定线程，不能承担 Qt 或渲染线程亲和分发。文档身份、请求代次与来源发布属于业务，HTTP 传输状态属于 HTTP；Jobs 快照只含 TaskId、父任务、通用进度、控制和耗时。测量在真实执行段建立任务关联，文档 / 代次由预览执行边界补充。

`Executor::run_batch` 私有状态管理有界工作窗口与完成队列，只有普通处理函数并行，生产和完成消费串行；字节额度覆盖执行、待消费与领域保留成果，消费释放后才继续准入。调用线程可以帮助执行本批真实排队节点。批处理等待、已存在任务的显式等待与普通安全点暂停暂让通道和物理池名额，恢复前重新取得名额，不新增工作池或业务侧回收循环。暂停先结清在途项，再停在新工作准入边界；Catalog 不跨暂停持有写事务。

`TaskScope` 在排队、运行和暂停期间保留准入占用，结算自动释放；关闭时取消并等待借用该服务的工作，成员须在所借用的业务状态之前销毁。runtime 显式停止共享 Executor 后再销毁服务；构造失败及独立服务析构也由 Scope 结清。跨进程文件锁仍归实际业务持有。目录刷新与名称索引的领域报告保留已提交成果和可选失败详情；Jobs 在异步发布时将同一诊断与报告一起结算，任务终态不由 GUI 修正。

`then` 显式指定分发器，未完成依赖不占线程；外层异步会话需结清既有请求时，Jobs 的合作等待让出执行名额并帮助推进工作。普通业务不提交同步步骤后立即等待。前台优先，连续三个前台批次后允许等待中的后台批次推进。普通启动统一使用 `launch`；强类型 Task 单次消费结果，TaskView 只观察结算。`launch_into` 连接真正外部异步发布端，内部恢复分发不向业务开放；普通分发与新增工作受排队容量限制，恢复 / 清理节点可继续推进。应用通知发布使用 `NotificationCenter::post` 或 `begin`，操作拥有者通过 `NotificationTask::update` 报告进度，通过 `finish` 结算。创建通知无需 Job，结算后忽略迟到进度。Desktop 的 `NotificationView` 在主线程合并变更，底栏和弹层共用同一帧快照。暂停和取消委托由操作拥有者执行，移除历史只改变显示。Promise 只用于库内部和真正外部异步回调。

普通失败详情定义于 `libraries/diagnostics/include/qcodex/diagnostics/failure.hpp`，不依赖任务对象；呈现与命令退出码由 app 负责。同步调用返回布尔状态、普通值或具体领域报告；可失败的读取显式接收所需输出和诊断，成功后才使用输出。布尔业务值与调用是否成功分别传递，未支持、输入不可用和部分完成继续由所属领域报告表达。同步链不使用 `tasks::Result<T>`、其别名或换名的泛型成功 / 失败模板；提供方的结构化材质诊断在来源边界显式转换。`Result` 仅用于 Jobs 实际排队工作、可恢复工作及完成消费边界，调用端不为同步步骤创建 Task / Promise / Future。原生异常 API 在调用边界转换，编程缺陷交给独立进程故障处理。详见[启动与退出](application-lifecycle.md)。

`tools/tracy/` 独立离线构建固定版本官方 capture / csvexport，TracyServer 与工具依赖不进入产品轻量库；`scripts/tracy-report.py` 只消费官方逐次 CSV 并发布 Markdown。

导出参数交互只在 Service 的外部 GUI 边界使用 Promise，每个绑定组确认一次后写入冻结计划；格式接口不接收 Executor / TaskContext。PreparedExport 独占一项输入并以普通函数编码，源资产与已渲染帧保留独立合同。Execution 的 IO 根工作串行调用提供方准备，与单个 Jobs CPU 编码任务重叠，最多驻留当前与下一项输入；依赖命名和发布串行，预取不授权停止策略后的编码。计划按行读取，内存报告保留前 100 项。输出事务在编码文件关闭后持有拒绝写入 / 删除的只读 lease，只有持续持有且观察仍有效时复用 SHA-256；实际重命名前释放该文件句柄，不把释放后的窗口描述为不可变保证。

## 数据与资源

- 来源身份使用完整 `AssetRef`、修订与 lease；名称仅影响显示。异步结果发布前复核来源和请求代次。
- 词库来源只管理同步输入。`modules/database/src/dictionary_index.*` 拥有永久二进制名称段、映射读取、分页归并和旧库迁移。SQLite 事务固定段清单，保存手选、发现和派生关系等元数据。格式提供方声明派生规则。目录的 FTS5 只索引原生键与文件内证据。名称更新通过桌面装配刷新显示。
- FF25 的 `native/cdn.cpp` 按顺序登记游戏与应用缓存目录并决定写权限，`native/cdn_cache.cpp` 统一处理 KAPI 包读取、快照、追加发布及旧回执迁移。游戏目录和着色器读取路径始终只读。
- 持久文档、编辑会话、视图状态、面板几何分开；文档不保存 Qt、GPU 或线程对象。目录缓存与用户文档独立版本化。
- 默认业务库为 EXE 同级 `data/qcodex.sqlite3`，结构与迁移由 `modules/database` 管理，同目录 `qcodex.sqlite3.init.lock` 协调跨进程创建和升级。资产与词库在同库按来源、域和键关联，资产分页按键聚合词库候选，不使用 ATTACH。多读连接由 Database 借还，写事务只发布准备完成的数据；相关查询使用同一只读事务，不建持久快照或操作账本。读取视图标识由专用观察连接自身的 `PRAGMA data_version` 前后采样确认；只在固定事务的短窗口串行观察，后续查询仍独占各自连接并发执行。标识不解释 SQLite 不透明快照字节，Database 重新打开使旧目录游标过期；词库游标独立核验来源自身 generation。
- 配置在 EXE 同级 `config/` 按所属领域保存，公共启动先读内存、语言与下载，shader 在材质服务前加载，窗口 / 布局 / 照明在桌面前加载；坏配置仅阻断实际依赖功能，不覆盖用户文件。游戏根登记和词库来源不复制到配置；Desktop 只保存成功来源登记 ID 与文件夹对话框浏览位置，Sources 不访问桌面配置。语言默认跟随系统；灯光预设与 lights 数组同属灯光配置，视口显示模式/标志只保留运行时状态。
- 业务库按[数据库启动与升级](catalog-maintenance.md#数据库启动与升级)核验支持的历史版本并迁移。其他持久化格式只接受各自声明的版本，不维护旧标识别名。
- 预览与导出独立读源。模型 / 材质导出消费 `native_fields`，不消费预览规则或显示副本，不猜贴图语义。
- `programs/` 保存程序入口，`features/` 保存可组装的字段声明。变体从实际结构参数生成，来源提供方负责材质覆盖后的重新准备。
- shader 使用 HLSL / DXC → SPIR-V。不可变设备对象通过同一实际 Context 的 `DeviceCache` 共享；可变帧资源由文档 / 执行器持有，按 fence 退休。
- 几何与上传可持有不可变来源，通过 `BufferSource` 分块读取 ABI 字节；上传游标按实际复制推进，不为上传重复展开完整顶点数组。
- 图标和环境图在构建时嵌入，产品语言包部署到 EXE 旁的 `languages/`。图标源为 `app/resources/qcodex.svg`，环境图来源见其 `NOTICE.txt`。生成文件写入 binary tree，第三方归档、清单和许可留在所属模块。

文档总览只维护根 README；`docs/` 保留产品操作、当前行为和必要的开发合同。本页不记录逐函数索引、阶段进度或验收日志。游戏二进制静态逆向归 `research/`，操作记录、产品验收和性能采样归 `.local/tasks/`。变更模块归属时更新本页，操作变化更新对应 docs。

`RenderContracts` 的 `lighting.hpp` 仅保存实际光源 ABI 与容量，`PreviewLighting` 在此之上拥有照明描述、校验和数学转换；Settings 消费该领域值并使用 Glaze 直接编码，不链接 Preview 实现。Desktop 的 ConfigurationSave 只编排真正后台保存，Repository::save 保持普通同步 IO，单文件锁与原子发布仍归 Settings / Io。

FF24 的 `catalog/source_input.*` 负责物理来源、有效正文与目录的可复用准备，目录、文件名称、内容和原生导出通过同一运行时 Cache 注入取得准备值；`catalog/inspection.cpp` 分别把紧凑索引投影到目录 sink、检查及名称结果，名称不再调用完整检查。共享对象不含解析游标、可写逻辑页或请求取消状态。纯物理准备使用独立作用域并逐次核验 lease，目录发布仍失效原有依赖视图。`native/fastfile.*` 只解释 FF24 封装并明确组织 base、delta 和 target；源 COPY 的范围读取、目标回引用及窗口校验继续由共享 `fastfile/delta` 执行。FF25 的 `native/fastfile/source_input.*` 同样统一观察与物理输入拥有者；InputStamp 编码实际直接输入，不拥有旁路目录扫描。真实流包依赖仍由对应流读取服务核验。通用 Io 不解释 IW 块或游戏来源缓存。
## 本地逆向研究

- `research/README.md` 是主题索引。FF24、FF25 和 BF6 的静态逆向成果分别归入 `research/ff24/<主题>/`、`research/ff25/<主题>/`、`research/bf6/<主题>/`。有各版本直接证据的对照归入 `research/cross-version/<主题>/`。主题以原生问题命名，使用小写连字符。MP、SP 和不同构建在主题内区分。
- 每个主题由 `README.md` 记录问题、结论、构建与模式、输入身份、证据定位及未知边界。随附的 `evidence/` 只保存支撑结论所需的指令、反编译片段、字节窗口、字段表或对照。优先记录映像散列、RVA、文件偏移、shader 标识等可回查的依据。
- 长期使用的本地分析映像、dump、完整反编译工程及大型证据放仓库内的 `data/research-sources/`，由研究入口记录其身份和位置。游戏安装保留在原位置并只读访问。可重建中间产物放 `out/`。操作记录、工具草稿、软件截图、构建与 UI 日志、重构和仍有效的软件验收材料按任务放 `.local/tasks/<任务>/`，任务结束后清理冗余。
- 清理混合主题时先保全有效证据、原始输入和引用，再删除已核验的冗余。确认冗余但无法删除的内容移到 `D:/Projects/_delete/QCoDex/<任务>/`，保留原相对路径并登记去向。
