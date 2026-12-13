# 统一渲染与离线输出

模型、地图、组装、动画和材质球体 / 平面共用 Preview 的几何准备与场景装配，以及 Render 的场景、视图、帧计划和 Vulkan 执行。桌面通过共享 VkDevice 的 GPU 纹理合成；正常显示不读回像素。每槽独立保留原生准备与支持状态，再为本次技术选择可执行程序；材质未准备或当前技术尚未接通时使用明确的不透明、双面、无光照洋红 / 黑棋盘格诊断材质，保留网格及原始原因，不提高原生支持等级。

主观察相机默认近裁面为 1 cm，来源尺度经显示变换后参与换算。主深度统一使用 D32 浮点 Reversed-Z（近 1、远 0），有限远裁面覆盖实际场景边界；线性视深度、独立阴影与次级射线偏移分别保留自身语义。桌面镜头冻结到离线任务时保留同一投影与裁剪范围，详见[捕获参数](preview-capture.md)。

## 渲染技术

| 技术 | 实际路径与条件 |
| --- | --- |
| `forward` | 原有表面及 preparation / accumulation / contribution / resolve 等局部多阶段程序；保留覆盖、深度、透明及实例语义 |
| `deferred` | 声明表面响应的合法不透明内容写入五张 G-buffer 和可见性附件，随后集中光照；条件不满足的像素、透明及专用程序走其原有前向路径；需要至少六个颜色附件，当前使用单采样 |
| `path_tracing` | 逐像素相机抖动、最近命中、声明的表面求值、直接光及射线阴影、漫反射 / GGX / 背面半球采样、明确的局部覆盖透射、多次反弹、环境和发光、俄罗斯轮盘及视图累积；当前使用单采样深度 / 叠加层。原生槽须闭合命中输入、响应及覆盖合同，否则该槽使用诊断材质；设备、几何、编译、绑定、上传或 GPU 故障仍在实际阶段失败 |

只提供上述三种技术。旧 `ray_traced_ao` 捕获配置明确拒绝，须重新选择技术；桌面使用显式技术身份映射，保留数值 1 为已删除身份，不能将其当作路径追踪。

可选技术目前使用单采样深度 / 叠加。`render` 自动选择单采样；preview-audit 的 GPU 性能配置如指定 `msaa_samples`，可选技术须为 1。普通捕获设置不接受该性能配置字段。

G-buffer 的前四个附件保持原有半精度表面合同，第五个使用 RG32F 保存设备深度和有效位，由逆投影重建世界位置。RGBA32_UINT 可见性附件在要求精确片元身份的程序中保留材质、网格、实例和三角形，供局部处理核对实际写入者；其他入口保留材质身份。六个附件像素共 56 字节；不包含单独深度、HDR、对齐和驱动分配开销。

路径追踪使用最多 256×256 条路径的 tile 工作集，128 字节状态合计最多 8 MiB，另有命中链表、活跃索引和材质组控制数据。每次反弹先压缩存活路径，再间接 dispatch 追踪；命中按实际材质绑定组入队，各组仅消费真实命中链表，空组间接工作数为零。不要求 bindless，不逐轮读回命中列表。裁剪几何不标为 opaque，最近命中及阴影射线均在候选三角形处恢复 UV / 实例并求同一材质覆盖；局部透射几何另提供 RGB 阴影透过率。普通 alpha 混合、scene-composite 与局部 accumulation / resolve 不等同裁剪覆盖，缺失的合同按槽报告并选择诊断材质。历史图像仍按输出分辨率分配，工作集上限不等于整个视图显存上限。

明确声明 `path_screen` 的不透明处理程序可在相机首命中接入屏幕 MFP：同一采样路径传输实际 BRDF 的漫反射分量与独立项，完整 throughput 继续控制采样、PDF 和俄罗斯轮盘。每个路径样本的全部 tile 完成后，依次发布真实格式附件、准备正视深度、执行原扩散核，再写入历史均值。该路径另有每 tile 像素 48 字节的分量状态和每视图像素 96 字节的样本载荷，以及声明的图像；只有匹配处理组且提供分量合同的表面可作为邻域 donor。缺失 donor 保留真实覆盖深度并报告错误。次级命中使用局部 BRDF；此合同不提供离屏 BSSRDF 或未声明的局部处理。原始捕获的样本载荷与历史完成数分别记录，见[原始 GPU 输出](preview-capture.md#原始-gpu-输出)。

`builtin.standard` 声明可编辑的标准表面颜色、金属度、粗糙度和发光，可用于延迟及路径追踪。它不自动替换未知原生材质。原生 `material.local513`、`material.surface_local_channels/local` 和 `material.surface_local_layers/local` 的闭合不透明表面沿原有输入解释及 `surface_lit` BRDF 接入射线阶段；保持原生 reflectance / smoothness 拆分、法线算法与共享侧向 / 背光响应，背面响应使用相应半球采样，compute 命中采样明确使用已准备 resident 视图的 LOD 0（原始 mip 对应保留在图像准备报告）。其中 `local_directional` 仅声明射线候选覆盖，不声明路径表面。此声明不包含其他未接入的方向反射、透射、屏幕采样或局部阶段变体，也不提高原生来源原有的支持等级。特殊材质程序缺少相应用途合同、覆盖、变形或资源时报告具体原因；不会静默变为通用 PBR。

`material.surface_local_channels/side` 的已准备局部颜色、法线、side 色形及角度漫反射复用 `surface_lit` 的真实表面与 BRDF 求值参与路径追踪；该声明不提高原生采样来源的四类支持等级。

`material.surface_local_layers/side` 沿同一原生局部层与侧向响应参与路径追踪。`material.map_5f32/pre7755` 通过程序自有 `ray_source` 恢复额外 packed quaternion、原始实例与插值输入，调用原来的顶点入口、层求值和原生直接传输 / split 投影；继续使用该程序声明的 reference 服务边界，不扩大为其他地图或带导数覆盖的变体。没有相应命中恢复、覆盖或变形合同的原生程序继续报告具体原因。

未声明 `path_screen` 的 `surface_lit` 标准颜色、局部层、显式 Ready / MFP 背面响应及源坐标局部变体复用原有输入求值和直接光数学，不运行屏幕服务或恢复未声明的顶点入口。`material.surface_local_layers/transmission` 和 `covered_transmission` 沿同一覆盖率与透过率计算表面权重和独立折射事件，混合概率计入 PDF，阴影保留相同 RGB 透过率；这不代表原游戏屏幕扩散或完整光学消费者已恢复。带屏幕导数覆盖、方向反射映射、专用顶点输入及局部累积的未接通范围继续保留具体原因。

角色文件光学参考使用真实工作台灯、帧与深度，通过现有准备体、前缀积分、背景透射和累积合成执行四采样响应。两个材质程序保留各自原覆盖和输出公式，不把原生帧常量或未观测的采样器状态填成默认值。它们不声明射线 BSDF；相机光学组合需执行层显式支持，不能以不透明响应替代。

光追支持普通骨骼蒙皮的 GPU 位置更新和 BLAS refit。静态 BLAS 可随实际输入分配复用；TLAS 保留逻辑可见性与 LOD，间接射线不会沿用相机视锥剔除。相机、灯光、姿态、可见性、LOD、显示模式或来源改变使相应累积失效。桌面按帧槽累积，默认收敛目标 128 次；切换技术时工具提示显示实际技术或采样进度。材质显示与三种技术独立，关闭原生材质后使用明确的世界法线检查程序，路径追踪仍产生实际样本。技术菜单按设备与可追踪几何检查，不因单槽原生缺项禁用整个模型；执行失败不会发布为另一技术成功。

视口将诊断占位合并为一条状态，并在 `frameState.materialExecutionIssues` 保留逐槽来源、原生键、已知程序、支持状态和原因；捕获报告对应 `diagnostic_materials`。正常槽不产生成功日志。来源、引用、lease 失效或取消不会通过诊断占位发布成功。

法线、线框和朝向检查分别选择内置检查程序；路径追踪均执行真实命中与采样，不自动改用前向。光追线框按实际命中三角形的世界顶点投影求 1.5 像素边宽，候选阶段拒绝面内部，保留后方边线；它是明确的几何检查方式，不是原生透明材质。朝向使用蓝色正面 / 红色背面。检查程序均为无光照输出，继续消费共同显示转换并禁用降噪。

显式引用图像缺少有效上传计划或维度不匹配时，该槽选择诊断材质并保留图像与 binding 原因；只有声明允许且未引用图像的可选输入才使用其默认值。此处“上传计划可用”与实际 GPU 上传完成分开报告。

诊断棋盘格采用相机可见、射线遮挡的占位策略，不将其颜色作为发光传播到其他材质的间接光；这不推断原生透明度、反射或发光语义。检查程序也不声明原生光学行为。

达到采样目标后，界面重绘继续从当前帧槽的线性历史恢复显示 HDR；不增加样本，也不因深度 / 清屏步骤丢失已收敛图像。切换显示方式时，采样进度只接受当前准备实例及视图代次的发布。

## 路径追踪降噪

设置 → 渲染中可启用降噪并选择 OIDN（默认）或 OptiX。偏好保存到 EXE 同级 `config/rendering.json`，schema 为 `qcodex.config.rendering/1`；`denoise_enabled` 是布尔值，`denoiser` 为 `oidn` / `optix`。桌面和离线输出共用偏好，单次捕获设置可显式覆盖。关闭降噪显示原始累积；切换降噪器或曝光保留原始样本，不重读模型或重建静态加速结构。

两种降噪器只处理路径追踪的线性 HDR 着色结果，位于曝光、色调映射和叠加之前；Unlit、法线等材质观察和朝向辅助显示不运行滤波，报告 disabled / actual 空值。原始采样历史保持独立，滤波输出不反馈到下一次采样；相机、姿态、光照和来源变化使旧结果失效。第一命中的世界法线及实际 BRDF / PDF 白环境反射估计随相同相机样本累积，作为带噪 normal / albedo 引导；不把底色贴图当作最终反射率。约 200 ms 更新一次，达到目标样本时完成最后一次处理，更新间隙显示当前历史代次内上次完成的结果。

执行使用实际 Vulkan 设备 UUID 匹配降噪 GPU。Vulkan 导出同设备内存和二进制 semaphore；NVIDIA 下 OIDN 与 OptiX 共享一次 CUDA 导入和流，其他 OIDN 设备使用官方外部内存 / semaphore 接口。正常视口不经 CPU 逐帧读回。OptiX 只做图像降噪，射线仍由 Vulkan 执行；设备、驱动或互操作不支持时设置页显示实际原因，视口保留原始结果和失败状态，显式要求降噪的离线输出拒绝把未降噪结果当作成功发布。

路径追踪另有六个 float4 图像平面，共每输出像素 96 字节，用于 color / albedo / normal / output 及两张原始引导均值；不包含滤波器内部工作区、历史图像、tile、AS、驱动或桌面控件分配。分辨率增大会相应增加显存，单个引导缓冲还须不超过当前设备的 `maxStorageBufferRange`；超出时在分配前报告所需字节和设备上限。OIDN / CUDA / OptiX 内部分配不属于 VMA heap 硬上限，不能把 VMA 预算当作整个进程显存上限。

捕获和逐帧离线报告的 `denoising` 分开记录 requested / actual、state、输入 samples、CPU enqueue_ns、纯 filter_ns 和 Vulkan sampling_ns / interop_ns / display_ns。interop 包含滤波和跨 API 等待，不与 filter 相加；GPU 时间不可用时保持 null。`gpu_render_ns` 包含实际采样、互操作及显示执行；离线序列按全部实际批次累加，单独的降噪分项属于末次提交。状态不改变原生材质支持等级。

## CLI

```powershell
QCoDex-Cmd.exe render --document scene.qcpv --render-settings render.json --output out/frames --frames 0:23 --fps 24
QCoDex-Cmd.exe render --material builtin.standard --primitive sphere --render-settings render.json --output out/sphere
```

`--document` 和 `--material` 二选一；`--primitive sphere|plane` 用于本机算法程序。原生模型动画可另给 `--animation-document animation.qcpv`，模式为 `additive`、`lerp_to_target` 或 `relative_rotation`，必须有匹配的已核验骨骼和实际动画能力。序列编辑器归档按冻结工程恢复播放来源；每帧独立求值，不录制实时播放。

FF25 动画预览支持已核验的 `0x0502` 邻点顶点帧重建、`0x0C02` 额外骨姿态与 weight-blend，以及 `0x1403` 普通双四元数分支。`0x0502` 使用本帧蒙皮后的位置重建法线与切线。`0x1403` 使用次级骨骼的成对系数修正同一顶点的帧。静止预览使用来源原帧。额外骨使用已绑定轨道及父级合成，原游戏的对象控制器和遮罩组合仍需对应实例输入。旧预览归档可继续读取，重新从来源生成预览可取得新增帧通道。

`--frames first:last` 包含首尾，默认 `0:0`；`--fps` 默认 30；时间为 `--time + frame / fps`，`--time` 默认 0 秒。文件名不含扩展名，默认 `frame_{frame}`，帧号至少补齐六位；多帧必须含 `{frame}`。`--existing error|skip|overwrite|rename` 默认 error。PNG 由 `builtin.rendered.png` 输出，当前不输出视频。

渲染设置复用 `qcodex.preview-capture/1`：

```json
{
  "schema": "qcodex.preview-capture/1",
  "width": 1920,
  "height": 1080,
  "technique": "path_tracing",
  "path_samples": 64,
  "path_max_depth": 8,
  "environment": {"strength": 1, "show_background": true}
}
```

宽高必须同时给出，范围 1–16384，与旧 `edge` 二选一；省略尺寸使用 1024 方形。`path_samples` 为 1–1048576，`path_max_depth` 为 1–64。相机方向、源单位中心 / 半径、灯光、环境、曝光与材质观察参数见[捕获说明](preview-capture.md)。本机算法程序来源可用 `parameters` 给出经同一 editable 元信息核验的类型化参数；原生来源的覆盖仍经所属提供方重新准备。

## 桌面与任务

各 3D 视图的“渲染图片 / 图像序列”窗口一次确认尺寸、技术、采样、帧范围 / 帧率、时间、文件名、PNG 及冲突策略。确认时冻结当前场景、相机、灯光、可见性、材质和播放来源，离线任务独立持有可变姿态、描述符、图像和历史；后续交互不会改变在途输出。

后台任务显示准备、当前帧 / 采样、编码和已发布数量。路径追踪在完成一个采样批次的实际 GPU 提交后暂停，序列在安全边界暂停，暂停不占用工作线程。取消会收尾在途 GPU 工作并清理未发布临时结果，保留已发布 PNG；最后一次提交后的迟到取消不改写成功。

交互默认每提交一个 sample；离线从一个 sample 起步，按已完成 GPU timestamp 在 1–4 个 sample 内调整，并裁切最后批次，准确完成指定 sample 数。不能把该反馈阈值当作 GPU 抢占或绝对延迟保证。应用共享的 SubmissionObserver 在专用线程按有限 fence 等待轮转各 Context，保留具体提交代次及资源所有者，回调只交付一次终态；批次复用创建新代次。Jobs Work 通过完成 Promise 的依赖恢复，取消仍须收尾在途 GPU 工作。回调只交付渲染结果，回调程序错误不转成二次等待失败。

一个任务同时持有一帧输出，形成容量为一的背压；下一帧在当前帧编码 / 发布后才继续。`--maximum-bytes` 默认 256 MiB，约束在途 staging、主机像素和编码输出；它不是整个场景的显存上限。准备大图前核对尺寸与预算。

结果 schema 为 `qcodex.render-result/1`，包含冻结设置 / 场景、总数、已发布 / 跳过数量、取消或失败、各帧时间及路径。测量分别记录 CPU 准备、姿态、命令记录、提交、fence 等待、GPU 上传 / 渲染 / 复制、主机读回及 PNG 编码 / 发布；设备不提供 timestamp 时 GPU 时长为空。离屏输出不表示桌面 present 验收。

## 所有权与输出合同

- 内置资源离线嵌入，按着色家族维护；通用表面 / BRDF 与场景光源访问分开，专用原生响应和 pass 保留自己的算法。输入选择与编译借用同一份独立完整本机程序规范，提供方和 input_schema 映射继续隔离。
- Materials 加载并规范化定义 / 继承和参数元信息，选择静态程序，复用不可变 `MaterialProgram`；实例保留普通描述、参数、纹理引用及已准备绑定数据。编译身份包含实际源码 / 入口、Shader ABI 和目标工具链，不包含普通数值、名称或相机。图形 pipeline 另按实际布局、状态、附件和 MSAA 缓存。
- Render 拥有 `GeometryVertices` / `MeshGeometry`、`RenderScene`、独立 `RenderView`、`Renderer`、全局技术计划与 Shader、设备绑定和帧资源；Materials 只向这些合同提供材质入口、局部 Pass 与资源要求。设备描述符、图像状态和上传按文档 / 视图 / 帧槽持有，遵守 fence 退休。
- 普通数值改变参数数据，纹理 / 采样器改变资源绑定，固定状态改变相应 pipeline，静态选择改变程序；GPU 复用按实际依赖身份决定。原生编辑仍先经提供方重新准备相关输入，不因编译缓存命中而跳过来源处理。
- Preview 转换冻结来源并按时间求值；ApplicationOperations 的 `OfflineRendering::start` 复用 Jobs 的 TaskScope / Work / 依赖及控制；Desktop 和 CLI 消费同一请求与结果。没有独立离线调度器或另一套导出 Registry。
- 实际提交完成并核对来源后，读回得到 `RenderedFrame`：尺寸、行字节、RGBA8、display sRGB、display-ready、帧号和秒数。PNG 工厂校验该合同，复用编码与事务发布，只按约定转换一次；不会构造假的 `AssetRef` 或 `SourceImage`。原始资产导出仍读取 `native_fields`。

[离屏捕获](preview-capture.md)、原始 GPU 输出和[测量](performance.md)继续使用共同 Renderer、资源及实际提交关联。[RenderDoc](ui-operations.md)仍在真实桌面帧边界捕获。缓存机制见[设备程序缓存](device-program-cache.md)。

离线渲染的 C++ 请求直接保存 Preview 的 CaptureSettings。CLI 在配置文件边界解析一次，桌面从界面值构造尺寸、技术、采样和显示设置；准备来源与 OfflineRenderer 直接消费该类型，不再在函数间序列化和重解析 JSON。原始配置只作为报告元数据保留；导出器的 format_options 仍由实际输出工厂解释。

## 帧图与桌面寿命

Render 明确安排整帧技术和资源，Preview 在材质贡献点装配 Materials 的局部 pass，保留专用深度 / stencil 和透明顺序。深度、逐样本深度及可见性重建通过用途与实际 shader 绑定核验需求；重命名诊断标签不改变执行。桌面与同步捕获 / 异步离线输出复用同一计划，异步等待共享编译时释放 Jobs worker。

PassPlan 在准备阶段将资源名解析为已核验的图像、缓冲和 AS 句柄，合并同一 pass 的访问；indirect 参数同时声明 shader 与间接读取访问。图记录 producer 依赖、颜色 / 深度附件、顶点 / 索引、清除和复制写入，拒绝缺少输入 / producer 的读取及破坏依赖的执行顺序。当前只有单队列顺序执行，保留透明排序和全部请求 pass，不裁掉显式输出副作用。图像访问覆盖当前完整 view 的 mip / layer，上传使用明确的子资源范围；暂不做瞬态分配别名。

动态 rendering 在附件、resolve、深度 / stencil 格式、尺寸、采样数、用途和路径采样偏移兼容时延续相邻绘制；后续附件必须 LOAD，前序结果必须 STORE。需要清除、复制、计算、不同附件或非附件资源转换时结束作用域，保留原绘制和透明顺序。延迟 resolve 仅在没有中间读取时发生。录制内缓存 pipeline、descriptor set 与顶点 / 索引绑定；缓存每次 record 从空状态开始，每帧重新建立录制状态。已核验的绘制排列只在顺序变化时重新检查 producer 依赖。

普通桌面由 SDL3 和 ImGui 驱动，视口在实际目标窗口调用 Vulkan 录制和合成。每窗持有独立 surface、swapchain 与提交槽。候选上传完成并经来源复核后才公布 GPU 输出，窗口实际 fence 驱动资源退休，纹理以 SHADER_READ_ONLY_OPTIMAL 交给合成。

可见窗口共享 Vulkan Context 和 DeviceCache。尺寸变化、过期或次优时，窗口暂停向旧链提交，合并相邻尺寸变化。帧循环以零超时检查本窗所有在途槽，完成后才通过 `oldSwapchain` 建立下一代交换链。重建不等待共享队列空闲。每代保留自己的图像视图和逐图像呈现信号量，后续帧按呈现资源的释放条件回收。RenderDoc 对实际目标窗口的提交捕获，记录对应的完成和呈现事实。

桌面在可用时启用 `VK_KHR_swapchain_maintenance1` 或 `VK_EXT_swapchain_maintenance1`，每个提交槽分别记录绘制和呈现 fence。呈现 fence 允许回收相关资源，不能证明图像已显示到屏幕。关闭仍有在途工作的浮窗时，先隐藏窗口，在相关 fence 完成后再释放交换链、ImGui 绘制缓冲和 SDL 窗口。最终退出等待本窗口仍在途的工作。

无该扩展时，后续交换链重新取得已呈现过的图像，且等待该图像 acquire 信号量的提交完成后，才释放更早代的呈现资源。关闭该窗口时没有后续 acquire，保留兼容路径的队列等待。参见 [Khronos 交换链回收示例](https://docs.vulkan.org/samples/latest/samples/api/swapchain_recreation/README.html)。

驱动调用持续阻塞、提交或呈现 fence 长时间未完成、持续取不到图像等情况达到两秒后记录 Vulkan 警告。日志包含 SDL 窗口 ID、阶段、耗时、交换链代次、尺寸、重建原因、帧槽、图像索引、获取 / 提交 / 呈现结果及待回收数量。观察线程只读调用现场副本，不访问 GPU 或执行回收。告警阈值不会取消提交或提前销毁资源。

每个实际 Context 拥有独立 VMA 3.3.0 allocator，通过该实例 / 设备的分派加载 Vulkan 1.3 函数。Buffer / Image 使用 VMA 的内存类型选择、子分配、空闲复用及 dedicated allocation，不再保留自有 bump allocator。device address 仅随实际启用能力配置；映射缓冲保持映射，写入 flush、读回 invalidate 由 VMA 处理分配偏移和 nonCoherentAtomSize，不能代替真实 GPU fence。

资源层限制 VMA 实际原生内存块：默认设备本地 heap 2 GiB、其他 heap 512 MiB；同类存在多个 heap 时均分上限，各 heap 再受物理大小限制。分类依据真实 heap，而非 HOST_VISIBLE（可同时为设备本地）。块只计一次，包含池内空闲范围及在途退休资源，VMA 分配前核验硬上限，不驱逐外部活跃引用。桌面自有目标和显式截图 Buffer 也在此预算内；驱动的 shader / pipeline 内部开销和进程的其他内存独立计量。上传 staging 另有共享 256 MiB 预留；离线读回 / CPU 像素 / 编码另受请求字节预算。

AS 分配容量与实际 build 计数分别保存。update 比对有效前序 build 的实际 primitiveCount、几何类型 / flags 及 triangles 等相关布局合同；仅录制的 build 保留为待提交状态，同一命令内通过 barrier 依赖，跨命令须由所有者报告真实 fence 退休。未提交命令放弃时撤销录制事实，不能把 recorded 当作 GPU 完成。输入、AS storage 与 scratch 保留至实际使用结束；静态 scratch 在 build fence 退休后释放，可更新结构按 slot 复用 scratch。桌面只退休当前已完成 slot，不以一个 slot 的 fence 释放其他在途 slot 的 scratch。

设备候选先核验最低 API、features、extensions 和实际 queue 用途，再按设备类型评分。指定 UUID 严格匹配；AS / Ray Query 和测量为可选能力。桌面显式要求 Win32 present / swapchain，离线不要求 WSI。VkResult 在预期失败边界保存在 Failure.system_error 的 vulkan category 中。
