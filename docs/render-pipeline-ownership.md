# 谁负责一张视图的渲染

[多渲染管线设计](render-pipeline-design.md) · [现行职责与执行约定](rendering-refactor-plan.md) · [FF 材质算法复用](ff-material-reuse.md)

以下保留重构前的分析与设计依据。实际归属和调用链见[基础管线](render-pipeline-phase-one.md)和[双管线接入](render-pipeline-phase-two.md)。这里的渲染管线指从视图输入到输出的整套算法和调度选择。前向、延迟、路径追踪是可选技术。Vulkan pipeline 是单个设备对象。三者独立选择和缓存。

数据拆分与首批实例见[场景与材质输入合同](render-pipeline-inputs.md)。本期专注 FF，BF6 仅作设计对照。

## 当前一次请求怎样到达设备

| 入口 | 现有行为 | 影响 |
|---|---|---|
| [启动装配](../app/runtime/launch.cpp) 和 [MaterialServices](../app/operations/include/qcodex/application/material_services.hpp) | 创建共享 Shader 编译缓存、材质编译器，前端复制句柄覆盖后台准备寿命 | 可以在这里装配具体管线，避免让视口创建游戏实现 |
| [交互准备](../modules/preview/src/rendering/scene_preparation.cpp)、[捕获](../modules/preview/src/capture/preview_capture.cpp)、[离线输出](../modules/preview/src/capture/offline_render.cpp) | 分别经 PreparedScene 的异步或同步入口准备 | 选择结果必须在两个入口分叉前冻结 |
| [场景输入](../modules/render-pipelines/include/qcodex/pipeline/scene_geometry.hpp) 和 [场景计划](../modules/render-pipelines/include/qcodex/pipeline/scene_plan.hpp) | PreparedMeshGeometry 已持有材质实例及原生程序信息，SceneView 扩展 ViewConfiguration，ScenePlan 扩展 RenderViewPlan | 若等到录制才选管线，旧材质和环境已被解释 |
| [scene_plan.cpp](../modules/render-pipelines/qcodex/src/scene_plan.cpp) | plan_scene 和 prepare_scene_async 共用 build_scene_draft、finish_scene_draft。草稿处理几何、技术、背景、材质和相机，完成阶段处理深度依赖、显示和排序 | 这里是现有视图编排的主要入口，已有两条准备方式可以沿用 |
| [pass_planner.cpp](../modules/materials/src/pass_planner.cpp) | MaterialPassPlanner::open 接收整份 PassPlan，append_scene_pass 也收场景 pass，take_plan 交回 | 局部材质与整帧计划的写入权交替移动 |
| [display_passes.cpp](../modules/render-pipelines/forward/src/display_passes.cpp) | 按 clear 与 composite 的名称定位插入点 | 自定义管线改名或拆分合成会影响检查视图 |
| [PreparedScene](../modules/preview/src/rendering/prepared_scene.cpp) | initialize 组合 RenderScene 与 RenderViewPlan，传入旧 renderer 以区分整视图复用和仅场景复用。record 还按技术和显示选项调整云层增益、降噪和模式 | 请求生命周期和具体着色策略混在同一处 |
| [Render 视图计划](../libraries/render/include/qcodex/render/renderer.hpp)、[视图准备](../modules/render-pipelines/qcodex/src/view_plan.cpp)、[录制](../libraries/render/src/renderer.cpp) | RenderViewPlan 既有 PassPlan，也有天光、区域降雨、水面历史等字段。Renderer::record 更新水面日光和累计采样，调用执行器 | 若每款游戏照此扩展，所有后端使用者都会看到这些字段 |
| [PassRenderer](../libraries/render/include/qcodex/render/pass_renderer.hpp) 与 [执行实现](../libraries/render/src/pass_renderer.cpp) | 已表达图形、计算、间接 dispatch、复制、清除、加速结构。另有显示条件、降噪分段和深度用途 | 沿用现有执行器。逐项核对资源能力，无需提前重写帧图 |

[桌面](../app/desktop/src/native/scene_view.cpp) 和离线录制都经 PreparedScene::record。桌面负责窗口合成与呈现，显式捕获才读回。Render::record 录制命令，真实提交与 fence 仍由对应提交所有者负责。

### 当前构建依赖

下表只列与拆分有关的直接依赖。PUBLIC 会传给下游，PRIVATE 仍是编译和链接依赖。

| Target | 直接依赖节选 |
|---|---|
| [Preview](../modules/preview/CMakeLists.txt) | PUBLIC Materials、PreviewLighting、PreviewContracts。PreviewLighting 公开 RenderContracts |
| [Materials](../modules/materials/CMakeLists.txt) | PUBLIC MaterialContracts、MaterialPrograms、ShaderCompiler、Render。MaterialPrograms 自身不依赖 Render |
| [Render](../libraries/render/CMakeLists.txt) | PUBLIC RenderContracts、Vulkan、ShaderCompiler、Jobs 等，PRIVATE MaterialContracts、MaterialSurfaceShaders 等 |
| [MaterialContracts 与 MaterialSurfaceShaders](../modules/material-library/CMakeLists.txt) | 前者是接口，后者提供已嵌入的表面源码。两者都不需要链接 Materials 实现 |
| [AssetReadersFf25](../modules/asset-readers/layouts/ff25/CMakeLists.txt) | PUBLIC MaterialContracts、PreviewContracts，PRIVATE MaterialPrograms、MaterialGeometry 等 |

因此 Render 反向引用 Materials 实现会形成环。若新管线直接接收 Preview 私有场景类型，而 Preview 又链接游戏管线，也会形成环。仅将现有头文件挪到接口 target，仍会保留类型上的相互依赖。

## 决策归属

**每张视图选定一个管线实现，只有它决定整张视图的阶段和顺序。** Preview 持有请求和已准备视图，游戏管线持有算法和视图私有状态，Render 持有可执行计划及设备资源。三者的寿命可以不同。

| 所有者 | 负责的决定 | 对外只交付 |
|---|---|---|
| app/runtime | 显式装配工作台和 FF 提供方，注入必要服务 | 可用的具体实现及能力 |
| app/operations、Desktop、CLI | 用户意图、输出目的、交互或批处理 | 同一种视图请求，禁止各自推导游戏版本 |
| Preview | 选择请求与来源匹配、文档代次、lease、动画求值、冻结输入、取消及发布 | 视图输入、稳定来源引用和结果诊断 |
| asset-readers 及对应来源提供方 | 读取原生结构，解释原始键、槽、引用及原生选择规则 | 已核验来源、准备能力和缺项。私有载荷由原提供方解释 |
| 具体管线 | 决定视图用途、绘制列表、所需程序用途、环境、阶段依赖、编码、合成、历史失效 | 一份计划、逐帧更新所需的私有状态、公开输出及来源依据 |
| 材质提供方与 Materials | 按绘制用途解析真实程序、实例、输入及局部 pass，负责局部混合、深度、模板、覆盖要求 | 局部资源需求、写入、支持范围与诊断 |
| material-library | 维护已证实可共用的数学、着色算法及 HLSL | 可单独使用的实现，无帧顺序和视图开关 |
| Render | 校验资源和设备能力、编译反射、物理分配、屏障、录制、读回以及按 Context 共享不可变设备缓存 | 可执行视图、输出和执行统计 |
| Vulkan 与提交所有者 | 设备、队列、提交、窗口交换链或离屏批次、fence 退休 | 真实完成边界 |

### 一份计划如何构造

1. 在材质准备前选定管线、版本组合和技术。先核对来源、目标用途和设备能力。跨游戏组合可显式选择工作台管线。显式指定却不支持时给出缺项，避免无提示改变结果。
2. Preview 冻结通用几何、实例、姿态、相机和来源。已有材质实例只有在用途、配置、来源与绑定仍兼容时才能复用。游戏数据保留在对应提供方，不把整个 Preview 会话或数据库传给管线。
3. 管线先确定所需视图和阶段，为每个绘制用途向材质提供方请求局部结果。提供方声明目标需求和输入，管线核对编码和有效范围后再编入同一份 PassPlan。局部函数可以借用受限的追加能力，不接管全局计划，不按名字寻找任意插入点。
4. 由计划构造者显式返回可用输出及插入位置，例如场景线性颜色、可用深度和最终显示。检查视图按所需输出选择合成时机。缺深度时只拒绝依赖它的检查请求。内部图、资源名和任务名不成为公共约定。
5. Render 核对每次读取的合法来源、子资源、读写冲突、格式和实际编译反射。传入已完成的计划后只按声明执行。若运行时需要不同拓扑，回到准备过程。不要让设备执行器推断一种游戏的后处理顺序。
6. 逐帧由具体管线将时间、环境、历史和可见性变成受约束的参数更新与活动选择。Preview 负责核验请求仍有效。历史有效性由管线定义，实际存储与退休由 Render 管理。录制失败、取消或丢弃的帧不能提前推进可见历史。

## 模块依赖

第一阶段在 modules/render-pipelines 下为实际使用的输入和默认管线建立合同与实现 target。图中的 FFPipeline 到第二阶段才加入。下面名称仅用于讨论。箭头表示编译依赖，不表示回调方向。

```text
app/runtime
  ├─ Preview ──────────────── PipelineContracts
  ├─ QCoDexPipeline ───────── PipelineContracts + Materials + Render
  └─ FFPipeline ───────────── PipelineContracts + Materials + Render

PipelineContracts ── 所需的来源、材质、渲染值与诊断合同
Materials ────────── MaterialContracts + MaterialPrograms + Render
Render ───────────── RenderContracts + Vulkan + ShaderCompiler + 现有基础依赖
```

图中省略 Preview 已有的执行和材料依赖。Preview 通过注入的选择结果调用具体实现，不链接某款游戏。实现不引用 Preview 的私有头。游戏提供方依赖各自的原生能力合同，由 app 注入来源实现。不能让 asset-readers 反向链接管线。FF24、cod25、cod26 是 FF 内部的适配与策略组合，无需三个顶层 target。

当前 PassPlan 在 Render 实现头中，包含 Vulkan 类型和编译缓存。第一步可先在既有准备调用处借用 Render 的具体计划类型，由实现私有地依赖 Render，公共选择合同只表达请求、能力和输出。若公共签名必须出现完整 PassPlan，就显式承担 Render 依赖或将真正稳定的计划声明拆到更小的接口 target。不要把 RenderContracts 当作已经包含这些定义。

第一阶段早期保留 Render 中现有工作台策略，阶段结束前把算法和场景专属字段迁到工作台实现。只有设备能力或资源表达确实不足时才扩大 Render 合同。无需新增插件 ABI、通用阶段注册表或并行维护第二份帧图。

### 第一次拆分只需要三个调用边界

- **选择**。应用注入已装配的提供方。Preview 用冻结的来源身份、请求用途、显式选择和设备能力得到一次确定的选择结果，保留不支持的原因。该结果随准备请求传递，后台任务不再查当前 UI。
- **准备**。具体实现借用冻结场景输入，先确定绘制用途，再调用材质准备。返回本视图的计划、可用输出和私有状态。私有状态由创建它的实现继续持有，Preview 不拆包。现有同步入口直接返回计划，异步入口等待真实的编译和资源工作，两者调用同一规划逻辑。
- **逐帧更新**。已准备视图消费当前帧快照，生成参数更新和绘制选择。几何拓扑、绑定布局或阶段依赖改变时明确返回需要重新准备。Render 不回调来源读取，也不在命令录制期间做版本选择。

第一轮可将现有工作台规划收拢为 Preview 内部的具体函数，先消除名称插入和全局计划转交。第一阶段内继续拆出共享输入和调用合同，让工作台实际使用。若把 PreparedMeshGeometry 原样放进合同，就仍然要求所有游戏先构造现有 materials::Instance。建议只提取确实可共享的几何、变换和稳定引用，已解释的材质留在对应准备结果中。

## 用变化检验划分

| 变化 | 应修改 | 应保持稳定 |
|---|---|---|
| FF 某个版本更换合成方式 | FF 的生产者、消费者、格式和阶段排列 | Preview、其他游戏、设备缓存机制 |
| 新材质仅替换纹理或常量 | 来源重准备、绑定和必要上传，检查变体是否变更 | 兼容的程序及未受影响几何 |
| 其他管线需要环境子视图（仅对照） | 相应实现选择更新条件、面方向与消费依赖，Render 核对视图和子资源 | FF 与工作台阶段列表 |
| 增加设备通用操作 | Render 合同、验证、Vulkan 执行及真实调用方 | 游戏原生结构解析 |
| 相机切换、分辨率改变 | 管线判定历史有效性、重建影响范围，Render 延后退休 | 文档身份、编辑记录与原始来源 |

## 提交、退休与迁移

[第一阶段实施清单](render-pipeline-phase-one.md)列出当前文件去向、类型拆分、构建依赖和验收入口。

[实施顺序与验收条件](render-pipeline-design.md#分步实施与完成条件)统一安排工作台拆分、图校验、视图状态和 FF 接入。以下为与生命周期有关的现有调用点。

- [PreparedScene::initialize](../modules/preview/src/rendering/prepared_scene.cpp) 根据 share_scene_resources_only 向 Renderer::open 传 previous 或 shared_scene。[Renderer](../libraries/render/src/renderer.cpp) 检查 Context、场景和就绪状态，按槽创建执行器。新方案还要核对管线、构建组合、用途和实际绑定兼容性。首槽借用其他视图的只读输入与后续槽借用本视图历史是两条不同的路径。
- [PassRenderer](../libraries/render/src/pass_renderer.cpp) 的 previous、programs、same_view 承担不同复用职责。view_history 只从 same_view 取，不能因两个文档的资源名相同而共享历史。graph_inputs 把历史列为可用输入，只是静态检查前提。管线还需保证首帧和失效后有定义良好的内容。
- [Desktop 的 scene_view.cpp](../app/desktop/src/native/scene_view.cpp) 等上传退休再发布共享资源，分别追踪 rendering 与 composition。渲染槽可用不等于旧纹理已无人采样。只合成旧画面的窗口提交也要保活对应纹理。
- [捕获](../modules/preview/src/capture/preview_capture.cpp) 使用预热、显式输出捕获及批次提交。[离线输出](../modules/preview/src/capture/offline_render.cpp) 录制后提交批次并通过 await_submission 等待实际完成。两者与桌面复用视图选择与录制，保留各自的提交和读回方式。外部降噪还须满足其独立完成条件。

程序、布局和设备管线沿用[设备缓存](device-program-cache.md)。具体层级和变化处理见[管线生命周期与资源所有权](render-pipeline-design.md#管线生命周期与资源所有权)。
