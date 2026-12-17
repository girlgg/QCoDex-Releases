# 第一阶段 · 默认 QCoDex 渲染管线

[四阶段总览](render-pipeline-design.md#分步实施与完成条件) · [第二阶段实施方案](render-pipeline-phase-two.md) · [所有权](render-pipeline-ownership.md) · [输入和失效](render-pipeline-inputs.md) · [设备缓存](device-program-cache.md)

本文记录第一阶段基线。当前产品另有[FF 单模型管线](render-pipeline-phase-two.md)。第一阶段为新请求和旧文档装配同一套工作台实现。前向、延迟和路径追踪沿用现有程序与支持范围。此处没有新增文档必填字段、游戏分派表、FF 专用实现或材质生成规则。

## 1.0 对照与入口

[应用装配](../app/runtime/launch.cpp) 创建编译器和 `make_workbench`，经 `MaterialServices` 向桌面、预览审计、捕获及离线调用方传递。所有入口在首次材质准备前取得选定实现。捕获和离线使用相同的来源及投影接口。文档来源、请求失效、补图和发布由 Preview 管理。原始资源导出独立读取 `native_fields`。

## 1.1 计划只有一个写入所有者

[工作台规划](../modules/render-pipelines/qcodex/src/scene_plan.cpp) 的 `build_scene_draft` 和 `finish_scene_draft` 服务同步与异步入口。每个构建作用域持有自己的计划，相机合成片段在最终显示前并入主计划。两份深度需求分别核验。`MaterialPassPlanner` 只在构建期间借用目标，追加绑定、处理组和局部 resolve，路径样本直接产出局部片段。借用在移动计划或异步挂起之前结束。

[显示绘制](../modules/render-pipelines/forward/src/display_passes.cpp) 按明确的清除与显示用途组装检查、面向和叠加绘制。最终顺序确定后按绘制序号定位透明排序项。固定视锥裁剪后重映射索引，设备端只接受同一连续范围的排列。调试名不决定插入位置。

## 1.2 帧图与有效读取

[PassRenderer](../libraries/render/src/pass_renderer.cpp) 合并同一分配的访问，核对输入和生产者，再按本次实际活动路径复核读取。LOAD 需要有效内容，附件丢弃后不能沿用，resolve 目标独立跟踪。读写存储默认依赖先前内容。只有核对过的入口可在绑定上声明 `initializes`，表示本次有效范围内先写后用。验证粒度是资源，不能据此证明 shader 覆盖了每个像素。

宿主空缓冲必须先有写入。首次使用的空历史图像和可清零的历史缓冲由 GPU 清零。采样与显示分段沿用同一份有效性记录。计划仍按顺序执行，没有第二套图、调度器或资源别名系统。

## 1.3 来源与准备结果

[SceneInput](../modules/render-pipelines/include/qcodex/pipeline/pipeline.hpp) 直接复用 `asset::GeometryPreviewSource` 中的只读模型、地图或几何预览句柄。原始网格、LOD、放置、骨架、材质槽和外观按需借用。组合用部件来源、`source_part`、`source_mesh` 和槽号定位，拒绝跨管线拼接。材质球走同一管线的基本体入口。

工作台的 `prepare_materials` 和 `project` 分别完成材质准备和依赖材质的投影。编辑经过提供方重新准备并复用投影入口。Preview 管理图像上传请求和来源寿命。`SceneGeometry` 保存投影及选定实现，`ScenePlan` 组合设备计划、已准备视图、诊断与可选捕获。已解释的材质和天气数据不进入来源输入。

## 1.4 依赖边界

```text
app/runtime ──► QCoDexPipeline ──► PipelineContracts
     └────────► Preview ─────────► PipelineContracts
                    两者共用 ────► PipelineGeometry
PipelineContracts ──► AssetContracts、Materials、Render
```

[模块入口](../modules/render-pipelines/CMakeLists.txt) 和 [工作台目标](../modules/render-pipelines/qcodex/CMakeLists.txt) 按实际调用链接。`ViewRequest` 保存技术、尺寸、环境和缓存，`SceneView` 提供视图选项。工作台私有 `ViewConfiguration` 才持有具体选中的地图资源、采样与绑定策略。`Render` 保留反射和共享着色源码入口。准备结果仍公开现有 Materials 和 Render 类型以供材质编辑与捕获使用，不能把这些类型当作所有游戏的原生输入标准。

捕获、离线与工作台共同使用 `PipelineGeometry` 的姿态和[只读环境查询](../modules/render-pipelines/src/scene_environment.cpp)。天空区域定位随 Render 的场景数据维护。工作台保留云层增益计算、绘制和帧资源写入。

## 1.5 录制、提交与退休

[PreparedScene](../modules/preview/src/rendering/prepared_scene.cpp) 独占 [工作台视图](../modules/render-pipelines/qcodex/src/prepared_view.cpp) 和执行器。显示选择、天空、反射、降雨、曝光、水面和累计身份由视图处理。[Renderer](../libraries/render/src/renderer.cpp) 更新帧槽、姿态、可见性、排序、设备缓冲与降噪同步。

- 录制后的预计样本数可供当前读回使用。队列接受命令后，提交方调用 `submitted` 推进视图序号、累计样本和水面历史。窗口 present 和最终 fence 退休是独立事件。
- 可能已经写入设备状态却没有提交的执行器不能开始下一次录制。失败候选由持有方丢弃，重新准备获得独立状态。已提交的采样和外部同步按真实完成情况收尾。
- 候选发布仍要求上传、来源、lease 和请求代次有效。旧视图只提供可兼容的不可变资源。`view_history` 只在同一个新视图的帧槽之间共享。窗口保留采样纹理直到最后一次合成退休。

## 1.6 使用现有产品入口验收

下列命令是实施时的调用模板，替换成已有来源、文档和配置，每次使用新输出位置。无需增加测试 target、固定资产包或专用入口。只对本次重构涉及的行为留存结果。

```text
pwsh -File scripts/build.ps1
QCoDex-Cmd.exe preview-capture --document <文档.qcpv> --capture-settings <设置.json> --output <新文件.png>
QCoDex-Cmd.exe render --document <文档.qcpv> --render-settings <设置.json> --output <新目录> --frames 0:23 --fps 24
QCoDex-Cmd.exe preview-audit --resource <安装ID> --asset <资产ID> --lod 0 --gpu --output-dir <新目录>
```

构建从仓库根执行，CLI 使用本次构建的 Console 程序。参照[捕获](preview-capture.md)、[渲染输出](rendering.md)和[审计](preview-audit.md)。比较时固定版本、来源修订、LOD、相机、尺寸、环境、曝光、时间、采样、设备及预热。preview-capture 取零秒，与序列首帧对照。输出编码不同先统一比较空间。原始中间目标只在现有显式捕获支持时取，不修改日常桌面读回行为。

| 场景与动作 | 观察点和通过条件 |
|---|---|
| 静态模型、材质球、含裁切和透明的模型 | 桌面和捕获核对构图、遮挡、轮廓、透明顺序、线框和检查视图。原有已支持槽无新增诊断棋盘格，原有未支持项如实报告 |
| 地图、相机合成、空视野及已有天气 | 移动相机、切换环境、调整尺寸。检查清除、深度、叠加、天空和水面历史，主视图与相机输出无上一帧残留 |
| 动画、组合、材质覆盖和高清补齐 | 播放和跳帧，修改一个部件的同号槽。应只影响目标来源，姿态及绑定一致。旋转相机不应反复编译相同程序，换普通贴图不重建无关网格 |
| 交互与离线不同技术 | 现有光栅路径、受支持的光追与外部降噪分别验证。检查采样分段、累计重置、帧数和首尾帧。设备不具备能力的路径标记未验收 |
| 双视图、连续切换请求、关闭、取消及重试 | 同一模型两个独立相机和历史。旧任务不会覆盖新结果，候选失败旧视图仍有效。显示旧图时无提前释放或槽重用错误，取消后再次捕获可完成 |
| 默认选择、诊断和交付 | 旧文档无新增必填设置。GUI 实际显示，CLI 实际写出结果。核对材质报告、原始导出及现有缓存统计。检查构建依赖无环、无私有头穿透、无独立旧渲染入口 |

确定性场景优先逐像素比较同一输出。差异须定位到具体阶段，未经解释的画面或支持范围退化不通过。采样场景在相同预热和样本条件下，以基线重复结果判断波动，单独记录误差与观察范围。构建通过、桌面显示、GPU 捕获、离线完成和未验收能力分别记录。验收摘要和必要证据留在 .local/tasks/ 下，生成物留在 out/。不将旧路径长期保留为运行时回退。
