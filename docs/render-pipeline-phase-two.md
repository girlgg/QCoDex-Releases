# 第二阶段 · FF 基础渲染管线接入方案

[总体设计](render-pipeline-design.md) · [前向模型逐段拆分与来源识别](render-pipeline-forward-model.md) · [第一阶段基线](render-pipeline-phase-one.md) · [输入与失效](render-pipeline-inputs.md) · [材质复用](ff-material-reuse.md)

**方案 A 已接入。** QCoDex 是默认管线。FF24 和 FF25 单模型可显式选择 FF 参考前向管线。两者复用材质、绘制和参考光照，分别决定视图、阶段顺序和显示输出。产品操作见[桌面](ui-operations.md#脚本与截图)、[捕获](preview-capture.md)、[离线](rendering.md)及[审计](preview-audit.md)。

前向是第一版的参考技术选择。原版已核对的模型路径在表面像素阶段执行光照，并在后续阶段合成多个分量。二者的输入和输出不同。[原版依据与实现边界](render-pipeline-forward-model.md#4-原版-ff-的着色和合成位置)单独说明。

[实施顺序](#7-实施顺序)保留从第一阶段 0118f6cc 出发的迁移依据，[验收方案](#8-验收方案)列出判断标准。FF 材质自动组装、原版预通道及分量附件仍留给后续阶段。

## 1. 最小可用范围

默认继续选 QCoDex。显式选择 FF 时，先支持来自已识别 FF24 或 FF25 的单个模型、固定 LOD、参考姿态、前向原生材质显示、参考光照及现有曝光控制。优先跑通不透明模型，再覆盖裁切、混合和材质实际请求的局部处理。保留现有材质诊断和棋盘格，不提高原有算法支持等级。

当前不接地图、组合、动画播放、材质球、相机子视图、延迟和路径追踪。已有入口仍由工作台提供。显式 FF 请求遇到不支持的用途、必要阶段或资源时，在准备候选时指出原因，不能偷偷切换或漏画一组表面。桌面保留原视图，命令行返回失败。暂不增加文档必填字段、自动按游戏切换或单独的 FF 设置文件。

## 2. 一次选择如何走完全程

1. [启动装配](../app/runtime/launch.cpp) 创建 make_workbench 与 make_ff。[MaterialServices](../app/operations/include/qcodex/application/material_services.hpp) 的 select 返回所选实现的只读共享句柄，两者使用同一编译器和设备缓存。
2. [预览标签](../app/desktop/src/native/preview_tab.cpp) 捕获句柄与快照，替换请求会取消并移除旧任务。[SceneView](../app/desktop/src/native/scene_view.cpp) 持有唯一的已发布输入，上传和来源复核完成才一起替换输入与执行对象。动画绑定仅借用工作台模型。
3. [设置解析](../modules/preview/src/capture/capture_settings.cpp) 把 pipeline 解析为 Kind，省略时选 qcodex。CLI 和 GPU 审计将解析后的设置及实现一起交给 Preview。离线队列按 RenderRequest 持有实现并校验冻结场景。
4. [模型准备](../modules/preview/src/rendering/geometry.cpp) 依次调用 prepare_materials、prepare_images、project。选择必须先于第一步。复用 [SceneInput](../modules/render-pipelines/include/qcodex/pipeline/pipeline.hpp) 的只读来源。不能从已经投影的网格反推原始槽。工作台与 FF 都将实际调用方写入 SceneGeometry::pipeline。
5. [PreparedScene](../modules/preview/src/rendering/prepared_scene.cpp) 通过场景持有的实现走同步 plan_scene 或异步 prepare_scene_async。两者共用同一份编排逻辑。执行器和提交方沿用第一阶段。报告记录请求与实际实现、来源识别依据、参考光照和显示方式，缺少证据时明确标为未知。

## 3. 哪些代码一起用

| 职责 | 第二阶段实现 | 防止越界 |
|---|---|---|
| 来源、准备与发布 | Preview 保留快照、lease、依赖核验、图像请求、取消和代次。PipelineGeometry 直接提供姿态和只读查询 | FF 不依赖 Preview，公共输入不新增 FF 附件或 Techset 字段 |
| 模型材质与投影 | [模型准备](../modules/render-pipelines/forward/src/model.cpp) 复用 Materials 和[几何打包](../modules/render-pipelines/forward/src/scene_geometry.cpp)。FF 和工作台分别传入自身句柄 | 投影时直接绑定真实所有者，FF 不调用工作台 |
| 视图规划 | [工作台](../modules/render-pipelines/qcodex/src/scene_plan.cpp) 和 [FF](../modules/render-pipelines/ff/src/ff.cpp) 各自指定顺序与输出，共用模型绘制和编译收尾 | [工作台专属技术](../modules/render-pipelines/qcodex/src/scene_techniques.cpp) 持有光追与延迟目标。相机子图仍由工作台组织 |
| 帧内数据 | 共用参考相机、灯光、曝光及必要的帧缓冲写入。FF 创建独立 PreparedView，没有历史需求就不分配历史 | [当前实现](../modules/render-pipelines/qcodex/src/prepared_view.cpp) 的水面、云层、地图曝光和路径累计留在工作台。不能把含这些策略的对象当作 FF 基类 |
| 设备执行 | 复用 PassPlan、PassRenderer、Renderer、DeviceCache、反射、上传、捕获、提交和 fence 退休 | Render 不按游戏选择顺序，不增第二套 Render Graph。相同设备和真实程序状态可共享不可变对象，可变绑定及图像独立 |

两条实现私有链接 [ForwardModel](../modules/render-pipelines/forward/CMakeLists.txt)。共用目标内的帧资源和几何打包仍包含工作台所需的地图布局。FF 不选择地图输入，也不调用工作台编排。

[ModelDraws](../modules/render-pipelines/forward/src/model_plan.cpp) 用 ordered 选取和保序，graphics 准备基础绘制，publish 在目标确定后应用深度写掩码并追加。工作台为地图、延迟、射线深度单独配置附件。同步和异步编译都使用所属实现提供的草稿构建函数，统一完成反射、深度读取检查和排序登记。两套视图调用 [write_reference_frame](../modules/render-pipelines/forward/src/reference.cpp) 写入公共帧值。

## 4. 第一张 FF 帧具体画什么

沿用现有前向模型所需的资源合同。下列顺序是第二阶段的参考实现，不能据此声称已经复现游戏帧。

1. 追加材质输入，清除 HDR、深度和可见性。保留 view_clear 用途，按配置处理多采样与解析。不能只清最终输出，否则空视野与后续 LOAD 可能读到旧内容。
2. 按需提交深度绘制，再画不透明和裁切表面。按[现有贡献点](../modules/render-pipelines/qcodex/src/view_plan.cpp)的实际要求生成深度、可见性和局部不透明处理。有后续读者才保存不透明快照，不能让同一次绘制同时采样并覆盖同一颜色目标。
3. 继续局部加法、依赖场景色的合成和透明绘制。保留透明连续排序范围。这里的 ViewContribution::composite 是局部材质贡献，和最终 display_composite、游戏 PostOpaque 是三个不同用途。
4. **FF 自己构造参考显示绘制。** 使用已解析的线性 HDR、采样器和曝光，写入现有 RGBA8 UNORM 输出，标明 display_composite。首版直接用 [composite.hlsl](../libraries/render/resources/composite.hlsl) 的 vs_main / fs_main，保留曝光、色调映射和 sRGB 转换。无需拷贝 HLSL、修改画面色调或多加一次全屏复制。工作台仍用[原有实现](../modules/render-pipelines/forward/src/scene_techniques.cpp)选择局部曝光、颜色分级和 veil 等入口。
5. 在已有报告中从实际选中且完成录制的输出记录 FF 参考显示，结合 GPU 完成和结果文件验收。不能只回显请求参数。两条管线画面相同是可接受结果。

原版三个构建都组织绘制列表，模型着色已消费部分光照，后续合成还需分离表面数据。这决定了将来替换的位置。第二阶段只有一张已着色的参考 HDR，不伪造四张图，不用显示绘制冒充 PostOpaque。到第四阶段，先在 FF 内连同写者、读者、格式和有效范围一起替换不透明至合成区段，再把可用场景色交回后续透明与显示。

## 5. 三个版本的差异放在哪里

把选择分成两次。用户选择工作台或 FF，来源提供方确认能安全解释的数据。版本信息不决定用户偏好。

- [SourceReceipt](../modules/assets/include/qcodex/asset/source.hpp) 的 [FormatIdentity](../modules/sources/include/qcodex/source/provider.hpp) 只有提供方、格式家族和格式版本。[FF24](../modules/asset-readers/layouts/ff24/src/formats/ff24.cpp) 与 [FF25](../modules/asset-readers/layouts/ff25/src/formats/ff25.cpp) 分别声明 native/fastfile/24 和 native/fastfile/25。后者不能单独区分 COD25、COD26。捕获报告的 source_variant 是快照变体索引，也不能作此用途。
- [FF25 地图来源判定](../modules/asset-readers/layouts/ff25/src/native/fastfile/source_visibility.cpp) 在特定地图路径结合目录候选和元数据。它不证明任意模型都能沿用此判定。FF 不读取路径猜版本，不解析 AssetRef 的私有载荷，也不按文件名、实例哈希或程序 SHA 分派。
- 已由读取器完成支持性核验且能提供普通模型的 FF25 来源，即使子版本未确认，仍能跑共用参考路径，报告 FF25 子版本未知。来源本身不受支持、lease 失效或所需布局未验证时仍拒绝。优先由所属提供方结合受信安装归属和有效修订给出识别结果。具体选择和冲突处理见[来源与视口](render-pipeline-forward-model.md#5-来源修订和视口选择)。需要专属输入却无法确认时，明确报告该功能不可用。

下表 COD26 列特指已核对的较晚 MP 样本。早期 MP 和 SP 的体积可见性描述与该样本存在差异，不能将这一列推广到整个 COD26。

| 差异位置 | FF24 | COD25 | COD26 较晚 MP | 设计决定 |
|---|---|---|---|---|
| 列表到材质请求 | 有独立的请求偏移规则 | 与 COD26 部分增量相同 | 触发增量的值集合有变化 | 第三阶段由原生材质体系解释请求和回退。帧只提出绘制用途 |
| 不透明表面输出 | 深度位置与 COD25 一致 | 与 COD26 共享大量资源用途 | 同名前四项后还有额外描述再到深度 | 第四阶段 FF 侧按用途传递实际输出，由各自绑定函数定位。描述下标不等于 MRT 或 shader 槽 |
| 不透明后处理 | 已观察到计算入口 | 已观察到材质图形入口 | 同为图形入口，体积可见性输入有变化 | 计算和图形各自建 pass。两个 FF25 只在输入、格式和算法一致的部分共用，体积读者和生产者成对选用 |

第二阶段只写一条 FF 参考路径。用户选择 FF 后沿用提供方读取结果。[根模型来源](../modules/asset-readers/layouts/ff25/src/catalog/geometry_preview.cpp) 由原始模型读取和完整几何预览共用，保留目录候选和有效修订。归档不新增必填字段。只有多种已实现且兼容的表现需要比较时才提供手动目标，不能覆盖真实来源或强制解码。出现首个真实差异时就在对应职责处选普通函数，选择在本次准备期间固定。常量差异留在本地数据，条件不同拆判断，输入输出改变才一起替换相关阶段。无需三个派生类、跨模块版本枚举、全局功能位表或预设一组空回调。静态样本只证明所观察路径，实际分支仍取决于来源与视图。

## 6. 切换、失败与恢复

[SceneView](../app/desktop/src/native/scene_view.cpp) 的 set_document 用于打开文档。切换管线时 stage_input 接受同快照的新投影，补图则要求场景指针不变。已发布输入和候选各自提供配套场景与图像。视角、固定 LOD、网格显隐及原槽保持不变，无法对应时拒绝发布。

- 以视图请求代次拒绝迟到结果。工作台 → FF → 工作台，即使首尾是同一实现指针，中间的结果也不能发布。准备期间改材质或来源发生变化，同样走失效流程。
- [材质编辑](../modules/preview/src/rendering/material_preparation.cpp) 已拒绝异管线的准备结果。切换时从原来源重建，再按原槽重放可兼容编辑。遇到无法重放的覆盖明确失败，不能丢弃用户编辑。[组合](../modules/preview/src/rendering/composition.cpp) 保持同一实现的检查。
- PreparedScene 的同步和异步入口均会在实现指针不同的时候丢弃 previous。维持这一规则，跨管线先只共用来源和设备不可变缓存。若日后同一 FF 实例支持不同布局，复用还须核验布局与资源兼容性。提交成功后才推进历史，旧纹理等最后一次窗口采样退休。

## 7. 实施顺序

下文记录 2.0–2.6 的迁移顺序。各小节中的“当前”和旧字段名指第一阶段基线。上文及产品操作文档描述完成后的入口。

### 2.0 固定模型和观察依据

- 先从现有产品取得一个可正常显示的 FF 原生单模型文档。核对 [Snapshot 来源](../modules/preview/include/qcodex/preview/session.hpp) 持有 SourceModel，且 [PreparedGeometry](../modules/preview/include/qcodex/preview/rendering.hpp) 有 model_source。文件扩展名和外观不足以识别来源。第一阶段的巴士样本对应 SourceGeometryPreview，适合作为工作台回归和 FF 范围检查，不能作为单模型成功证据。
- 在本次实现基线上保留默认捕获、离线首帧、诊断材质与问题原因。固定来源修订、依赖、LOD、图像就绪级别、相机、光照、曝光、分辨率、采样和设备。优先一个正常着色且画面可辨的模型，再按可用样本补镜像、裁切、透明和快照读取。全棋盘格或全空画面不能证明通路成功。
- **完成条件**为能指出哪份原始来源、设置及画面用于后续比较。若特定版本缺少可用样本，继续其他工作，单列覆盖缺口。

### 2.1 先在工作台内拆出绘制操作

按[逐段拆分表](render-pipeline-forward-model.md#2-逐段处理-scene_plancpp)依次处理，不同时改变材质算法和帧顺序。

1. [模型准备](../modules/render-pipelines/forward/src/model.cpp) 供 FF 及 [workbench.cpp](../modules/render-pipelines/qcodex/src/workbench.cpp) 的模型分支抽出参考姿态下的材质准备和几何投影。调用方绑定自己的实现身份，保持来源所有权。地图、基本体和普通几何分支留在原处。
2. 整理 SceneGeometryRecipe、几何上传和实例分批。随后分开当前视图的材质绑定、用途过滤和距离计算。不要把正在使用的绑定写回只读配方。
3. 拆 append_draws 的候选与保序、基础绘制、工作台专属目标。先跑通工作台原调用顺序。阶段调度、相机子图、延迟和光追仍在工作台。入口不增加 is_ff 条件。
4. 收拢反射核验、按需深度重建及排序下标登记。保持同步直接准备、异步按真实编译依赖挂起。共享编译操作，保留两条控制流程。

**完成条件**为同一工作台模型的颜色、问题分类和必要绘制与基线一致。仅对触及的特殊分支做定向检查，尤其是混合保序和深度读者。此时不引入空 FF 目标。

### 2.2 接入独立 FF 实现和最小来源判断

- 在 [render-pipelines](../modules/render-pipelines/CMakeLists.txt) 增加 FF 工厂和具体实现。出现第二个调用方时再将共用代码放入内部前向模型目标。该目标依赖合同及所需库，工作台与 FF 私有链接它。Preview 继续只依赖合同和共用几何，应用装配两个工厂。不能创建环或通过另一个实现的私有头复用。
- 沿用 [Pipeline](../modules/render-pipelines/include/qcodex/pipeline/pipeline.hpp) 的六个业务入口。模型走共用准备与投影，FF 自己持有身份。supports_primitive 与 primitive 返回一致的范围诊断。plan_scene 与 prepare_scene_async 调用同一 FF 规划逻辑。首次支持的两条实施路径必须能分别完成录制。
- 源类型、格式家族和请求用途在昂贵准备前检查。只有看到真实材质和网格后才能确认的相机累积、贴花接收、必要变形或特殊附件，在建立计划前逐项确认。参考姿态不等于可以省略必要变形。区分既有材质诊断替代与整项请求不可执行。不能跳过某个网格后报告整模成功。
- [FF25 模型读取](../modules/asset-readers/layouts/ff25/src/catalog/source.cpp) 当前从根 zone 复制 SourceReceipt 并保留 ref。沿这次真实读取确定主模型所属来源，在已有来源诊断可承载时复用它。只有报告确实缺少信息才补最小的可选依据。旧归档缺字段仍能打开。不要把可执行文件、安装路径、构建号映射表放进管线合同。识别依据不足只影响报告与专属能力，参考模型不依赖子版本猜测。
- 按第 4 节独立组织帧。FF 自己创建 PreparedView、决定阶段与参考显示，使用现有 shader、帧绑定和设备缓存。共用光照算法时也要核对实际相机、光源数组、环境和曝光输入相同。禁止先生成整个工作台计划再修改标签。

**完成条件**为两个具体工厂在同一次产品装配中可用，既有默认行为不变。检查依赖关系与身份写入，实际 FF 成功证据在下一步从产品入口取得。

### 2.3 一次解析并贯通命令行与审计

| 当前代码中的实际顺序 | 改动 |
|---|---|
| [commands.cpp](../app/cli/src/commands/preview/commands.cpp) 在 [capture.cpp](../app/cli/src/commands/preview/capture.cpp) 读文件前已经解引用唯一管线 | 传入已装配的材料服务。读取设置后在应用边界选取实现，再将明确的实现传入 Preview。选择行为只有一处 |
| [设置读写](../modules/preview/src/capture/capture_settings.cpp) 同时服务捕获、离线及报告 | 结构化的 CaptureSettings 增加可选选择，缺省 qcodex，显式 ff，未知值报参数错误。保持空对象和现有 schema。读、校验和回写一致，避免再写一个 JSON 探测器 |
| [单帧捕获](../modules/preview/src/capture/preview_capture.cpp) 现接收文本并自行解析，离线入口已接收结构化设置 | 将实际捕获调用收敛到一次解析后的设置，保留各入口现有默认值、原始配置文件复核和输出发布。两条路径继续使用 [prepare_capture_geometry](../modules/preview/src/capture/capture_geometry.cpp) |
| [审计](../app/operations/src/preview/audit.cpp) 在应用操作中才读取 capture_settings，GPU 捕获和普通 inspect 是不同分支 | 在审计读取并校验 GPU 设置后选一次，冻结到该批请求，不能给 CLI、审计各做一套分派。无 GPU 的原有检查仍用默认实现，不把检查成功记作 FF 绘制 |
| [离线操作](../app/operations/src/render.cpp) 对快照和自建材质重新准备，对已冻结 RenderInput 直接复制 | 快照按选中实现重新准备。已冻结输入核对场景持有的实现与请求一致，冲突直接失败。禁止通过改写 scene->pipeline 冒充完成重准备 |

**完成条件**为缺省、显式工作台和显式 FF 都能从真实单模型进入预期规划。捕获、离线和 GPU 审计报告分别区分请求、实际实现和输出状态。对不支持输入，在发布前明确失败。

### 2.4 桌面按视图切换，旧视图一直可用

[PreviewTab](../app/desktop/src/native/preview_tab.cpp) 当前把 backend 作为长期引用，start_preview_geometry 通过地址捕获。切换后以该请求捕获的只读实现句柄为准，不能在后台再读当前下拉框。[SceneView](../app/desktop/src/native/scene_view.cpp) 的 shown 是已发布执行对象，candidate 是新执行对象。沿用这一对状态。

1. 当前选择从已发布输入取得，用户新选择只属于待准备请求。用快照、来源修订、选择和现有请求代次判定结果有效性。普通转动相机只更新帧，不重新加载模型。对准备期间的尺寸变化重建必要视图资源。
2. CPU 准备完成不能直接调用 set_document 替换活动模型。该调用会重置 shown、姿态和网格状态。stage_images 又要求同快照且同一 scene 指针，不能直接用于换管线。保留补图的同场景检查，沿用候选上传及验证流程，显式区分整份输入替换与同场景补图。
3. SceneView::prepare 现在取 document 的 scene，可能取 pending_images 的图像。切换时场景、材质、图像必须来自同一候选输入。上传退休后按该候选的来源、依赖、环境、lease 和代次复核。同一发布点更新活动 RenderInput、shown、标签持有的 prepared 和选择。旧纹理仍按最后一次采样退休。
4. 取消、失败或被替代只丢弃候选，恢复已发布选择。候选错误独立显示，避免沿用会阻止旧视图继续准备的失败状态。验证用户还能转动相机、调整大小和再次切换。补图或编辑到达时按来源重放或重启候选，不能让旧结果覆盖新选择。
5. 保留已有相机和可按原来源定位的可见性、覆盖与 LOD。模型引用可被动画标签借用，当前绑定流程会复制 model_tab.prepared。FF 暂不支持动画，必须在借用前限制，或由已有工作台路径从模型来源独立准备。序列、组合与材质检查继续用工作台，不能随最后一次视口选择全局变化。

**完成条件**为成功切换后出现属于新实现的真实呈现，切换失败时原实现还能刷新。准备成功、上传成功、队列提交、最终呈现分别观察。

### 2.5 冻结离线作业与结果

[RenderPane::submit](../app/desktop/src/native/render_pane.cpp) 在首次提交时才创建 OfflineRendering，[该对象](../app/operations/include/qcodex/application/render.hpp) 当前长期借用 backend。若只改构造实参，第二次作业仍可能沿用首次选择。

- 让离线服务继续管理队列与提交。将实现选择移到每份作业，随冻结请求保留实现寿命。CLI 同样按作业注入。避免为每种管线建立一套任务队列。
- 桌面以 freeze_render 当前已发布的文档、相机、照明和视图状态为准，面板选择的技术须与之兼容。候选尚未发布时仍按明确显示的已发布视图提交。不能混用候选选择和旧几何。工作台切到 FF 后，已提交的工作台作业不改身份。
- [捕获报告](../modules/preview/src/capture/capture_report.hpp) 和离线 RenderReport 在已有设置中保留请求值，实际实现取自已准备场景。实际输出用途由最终采用的显示绘制或已有录制观察取得。若只能观察到规划，标记为已规划，不能当成执行证据。复用现有 GPU 完成、文件发布和错误信息，不新建遥测系统。

**完成条件**为同一面板依次提交工作台、FF、工作台，三次的输入身份、执行输出和文件均对应各自提交时的视图。切换期间已提交任务不会被重新解释。

### 2.6 收尾

实际入口见[渲染目录](directory-conventions.md)、[捕获](preview-capture.md)、[离线](rendering.md)、[审计](preview-audit.md)及[桌面操作](ui-operations.md)。检查双 EXE 链接和各实现依赖，运行证据保留在本地任务目录。

## 8. 验收方案

使用同一份可复现设置，分别省略 pipeline、写 qcodex、写 ff。除选择和输出位置外保持其余参数一致。工作台专属功能单独回归。

```json
{"schema":"qcodex.preview-capture/1","pipeline":"ff","technique":"forward","material_display":"native","width":384,"height":288}
```

```text
pwsh -File scripts/build.ps1
QCoDex-Cmd.exe preview-capture --document <单模型.qcpv> --capture-settings <设置.json> --output <新图片.png>
QCoDex-Cmd.exe render --document <单模型.qcpv> --render-settings <设置.json> --output <新目录> --frames 0:1 --fps 24
QCoDex-Cmd.exe preview-audit --resource <安装ID> --asset <模型ID> --lod 0 --gpu --capture-settings <设置.json> --output-dir <新目录>
```

| 检查 | 通过条件 |
|---|---|
| 默认兼容 | 原有空对象、旧归档和显式 qcodex 都仍使用工作台。同配置与重构前相比，无新增缺失材质、裁切变化或透明排序变化。原有地图、材质球、延迟、光追只按实际改动做针对性回归 |
| FF 真正执行 | 至少一个有可见表面的原生模型。实际场景属于 FF，执行 FF 参考显示，GPU 完成且输出文件有效。仅有 ff 请求字符串、不同调试名或相同 PNG 都不足以单独证明 |
| 参考结果一致 | 同设备和确定性配置先比较解码后 RGBA。检查工作台与 FF、捕获与相同配置离线首帧。固定静态场景的第二帧无残留。差异先核对输入、曝光、颜色空间和采样，再定位首个变化阶段，不预设宽松误差。桌面另验呈现，不与含 UI 的截图逐像素比较 |
| 几何与材质 | 可用样本覆盖镜像绕序、深度预绘制、裁切轮廓、场景色快照和透明遮挡。无深度读者时可删重建，存在读者时不能先读后写。覆盖导致分类变化时重做分批。已有不支持材质保留真实原因 |
| 选择和来源 | 分别登记可用 FF24、COD25、COD26 MP、SP 的模型所属来源、有效修订及识别可信度。脱离安装且子版本未知的可解码模型允许参考路径。校验失败或不支持的请求不能降级成成功。不能按游戏名宣称原生算法已验证 |
| 负例 | 未知 pipeline 是参数错误。已知 ff 配合非 FF、地图、普通几何、材质球、动画、延迟或路径追踪等不支持请求，给出可定位的范围诊断。不能发布新成功结果、覆盖已有成果或静默换到工作台 |
| 桌面隔离与恢复 | 两个独立视图选不同管线，移动相机、缩放、浮动及回停靠互不改变。快速往返、取消重试、补图或来源失效时只有有效代次可发布。失败后旧视图还能交互。重复打开同一资产如复用标签，记录为两个不同文档的验证 |
| 入口与所有权 | 同步、异步、GPU 审计和桌面离线任务的选择一致。完成 2.5 的连续提交。审计区分检查完成与视觉通过。校验共享不可变缓存、独立可变资源、提交后推进状态及旧窗口资源退休 |

### 证据和退出条件

- 使用[桌面操作](ui-operations.md#脚本与截图)的 desktop.view 选择管线，desktop.wait 等待指定视图和管线的实际帧。核对 recordedDisplay 和 presented，再用 desktop.render 与 render 等待阶段验证作业身份。
- 记录本次构建、来源和设置、实际选择、关键画面、失败原因及未覆盖分支。留在本地任务目录，生成物放 out。复用有效结果，不增加测试 target、固定资产包或每步重复全套验收。
- 必须证明默认兼容、FF 单模型真实绘制、两套独立编排、桌面切换与失败恢复、离线作业隔离、双 EXE 构建和依赖边界。缺少这些核心证据时不能把整个第二阶段记为通过。其他缺少样本的版本、材质或设备分支单列未验收，不以增加后续原生算法填补缺口。

下一步见[第三阶段的 FF 材质自动组装](render-pipeline-phase-three.md)。原版预通道、多分量表面输出、光源空间筛选及 PostOpaque 继续留在第四阶段。
