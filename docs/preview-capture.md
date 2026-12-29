# 离屏捕获

`--capture-settings` 和离线 `--render-settings` 使用相同的可选字段 `pipeline`。省略或填 `auto` 按已读取的文档来源选择管线。原生 Frostbite 来源选择 `bf`，纯 FF 几何选择 `ff`，其他来源和混合组合选择 `qcodex`。也可显式指定 `bf`、`ff` 或 `qcodex`。没有原生来源的手工材质默认使用工作台。以下设置选择 [FF 前向路径](rendering.md#渲染管线)。

```json
{"schema":"qcodex.preview-capture/1","pipeline":"ff","renderer":"auto","technique":"forward","material_display":"native","width":384,"height":288}
```

`renderer` 默认为 `auto`，FF24 可指定 `cod23`，FF25 可指定 `cod25` 或 `cod26`。不兼容的选择会失败。报告的 `actual_pipeline`、`actual_renderer`、`lighting_source` 分别标识管线、实际实现和灯光来源（`scene`、`preview` 或显式灯组 `explicit`）。地图默认不补工作台灯光，独立人物等无场景照明的对象使用默认预览灯组。详见[选择规则](rendering.md#渲染器选择与灯光归属)。

桌面按来源自动选择。命令行要限定 FF 时可显式指定 `pipeline: "ff"`。未指定中心、半径、视线或上方向且未隔离材质时，地图和桌面共享局部取景。地图对角线至少 32 米时，均匀选取最多 1024 个局部灯样本，以 8 米范围内至少 8 个样本的最密集邻域为候选，各轴中位数为中心，裁剪保留世界范围。BF 的预览取景半径为 14 米，镜头从地图主光所在方向俯视，仰角限制在 0.45 至 1.2 弧度。无水平主光方向时沿默认水平轴抬高 0.5 弧度。其他管线的取景半径为 3.25 米。报告的 `view.framing.basis` 为 `map_focus`。条件不足则使用文档范围。

BF 地图会按当前视锥和 LOD 检查显示屏表面。原生图集维度无效时，进入可见范围会返回 `bf_atlas_dimensions_invalid`。视锥外保留来源诊断，不绘制替代物。阴影按独立投影视图选择。材质扫描仍列出全场景的缺项。

原始附件清单中的材质采样器绑定以 `max_anisotropy` 记录请求的各向异性上限，1 表示关闭。

捕获报告的 `source_buffer_inputs` 按网格保留初始长度、SHA-256、顶点位置摘要、绑定和计划绘制。普通地图捕获的 `initial_hex` 留空。需要逐字节核对时使用 `raw_outputs`，可搭配 `only_material` 限制报告体积。独立模型捕获仍包含初始字节。

`mesh` 为本次视图的网格编号，`surface_index` 沿用来源几何的局部表面编号。BF 的 MeshSet 按对应 LOD 内的 Section 编号核对。场景合并后多个模型可有相同的局部编号，`source_asset` 可指向蓝图，`material_slot` 也可能已经重排。

BF 捕获中，`bf.projected` 和 `bf.compact_array` 的部件矩阵变体都使用 `matrixProjected`。检查绘制时同时核对材质算法和程序排列。两者都读取第四组 UV，只有紧凑数组变体还从颜色流读取权重。运动矢量使用 `matrixMotion`，静止帧的零速度只能验证该帧。

BF 植被的树干和叶片可以在同一模型内选用不同布局。捕获时按每项绘制的程序名核对。

| 实例记录 | 树干表面 | 叶片表面 | 运动矢量 | 树干深度 | 叶片深度 |
|---|---|---|---|---|---|
| 68 字节 | `matrixStem` | `matrixLeaf` | `matrixPlantMotion` | `matrixDepth` | `matrixLeafDepth` |
| 72 字节，含风场索引 | `matrixWindStem` | `matrixWindLeaf` | `matrixWindPlantMotion` | `matrixWindStemDepth` | `matrixWindLeafDepth` |

这两组表面和运动程序从第 8 个软件顶点流取部件号，深度从第 2 个流取号。72 字节布局的变换地址和流表各后移 4 字节，叶片深度的第 3 个流为风权重，法线和遮罩坐标分别位于第 4、5 个流。深度与阴影配对还会核对遮罩纹理和常量。72 字节排列可通过原始树木蓝图和视觉环境执行全局风。部件矩阵分别变换顶点和两端点，再加整株平移。叶片随机种子保留旋转前的位置或整株原点。缺少有效风场时 `bf_wind_unavailable` 提示静风，全零索引不报告缺风。68 字节排列不读取风场。使用 `only_material` 时只验收选定区段及其关联的深度和阴影绘制。

带树木蓝图的独立模型和完整预制体中的部分植被程序还会在材质检查的技术记录内列出 `wind_branches`。只有模型组显式指向唯一且布局已核验的非空端点表时才记录。用 `asset` 定位蓝图，`component` 和 `offset` 分别是组件及数组在 EBX 数据段中的字节偏移，`field_120` 保留组件的原始 16 字节值。表有 `rows` 行，非零枝条号 i 引用第 2i−1 和 2i 行，行号从 0 开始。`indexed_vertices`、`max_index`、`outside` 分别是区段内非零索引的顶点数、最高枝条号和超过本地表范围的顶点数。每个技术单独统计，表面和运动可引用同一批顶点。按原生风动画骨骼表的顺序将每行四个分量截断打包成 8 字节，`upload_bytes` 和 `upload_sha256` 给出待上传数据的字节数和摘要。同一表下的 `mesh_wind` 记录实例输入。`position` 是组件局部位置的 12 个小端字节，放置变换后得到 t0 的世界位置。`previous_w` 是偏移 12 的无符号整数，`current_w` 是偏移 28 的浮点位串（八位十六进制）。`first` 和 `second` 分别按偏移 32 和 48 的小端字节顺序保存四个 float，第三分量已取倒数。骨骼表相同的实例仍可能有不同积分参数。范围和摘要用于核对准备输入。确认实际执行还要查看绘制记录和风场捕获。

含部件掩码的树干、树叶区段在本地表唯一、存在非零索引且全部在范围内时，把端点表追加到软件顶点缓冲，用第 16 个流偏移定位。表面和运动从第 7 个流读枝条号与权重，预深度和阴影从第 3 个流读。非零枝条以奇数行端点为枢轴，对应的偶数行端点决定方向。运动绘制分别读取当前和上一帧的风场，叶片随机种子仍使用旋转前的位置或物体平移。全零索引区段不需要端点表或风场，不报告缺风，越界索引不钳制或跨模型取值。`bf_wind_index_outside` 报告超出本地表的顶点数和表行数，受影响的区段不执行枝条旋转。带有效枝条表的静态放置可使用选定视觉环境中的全局风，诊断为 `bf_wind_global_only`。没有风组件时保持静风。当前不包含局部矢量场、移动实例或天气混合。

BF 屏幕程序的 `set1_images` 记录绘制输入的完整引用。`runtime_target` 保留 ShaderBlockDepot 的默认目标。独立 ObjectBlueprint 的同一放置若有经过参数身份和属性连接核验的上游画布，另列 `placement_target`，其中 `producer` 定位画面生产者。两项的 `asset` 都定位目标描述资源，`width` 和 `height` 表示声明尺寸。静态连接无法证明画面已更新。

对已核验的画布输入，`producer_movie` 用 `asset` 和 `chunk` 定位视频描述及数据块，`width`、`height`、`frames`、`keyframes` 和 `duration_seconds` 记录源尺寸、帧数、关键帧数和时长（秒）。`producer_layers` 按源数组顺序列出图层对象 `object`、偏移 308 处的原始位值 `field_308`、属性入边 `input_keys` 和可选的静态纹理 `image`。这些字段只描述输入，不能据此确定播放时刻、图层可见性或最终合成像素。

缺少运行时像素时报告 `bf_runtime_target_required`，不会用静态遮罩或其他同名资源填充。隔离其他材质只能验证其自身绘制。

核对实际绘制时，先从 `source_buffer_inputs` 取得 `source_asset`、`material_slot`、`material_key` 和 `native_algorithm`，再用各条 `draws[].observation_id` 查找 `recorded_commands.source_draws`。编号只在本次视图有效。每项给出实际录制的 `draw_calls` 和 `instances`，同一绘制引用多个缓冲时按编号去重。没有记录的计划项未录入命令。计划中的 `vertex_entry` 和 `fragment_entry` 是产品着色入口，纯深度通道可以没有片元入口。

这项统计只覆盖使用来源缓冲的绘制。整帧总数还包括全屏通道等其他命令。检查 `gpu_completed` 后再用附件判定像素贡献，单凭录制数量无法判断深度测试、丢弃或遮挡结果。

FF24 必需图像绑定无法解析时，查看 `diagnostic_materials` 中的来源错误、槽号和键。遇到 `dependency_index_incomplete` 需核对目录覆盖，补全索引再从来源生成新归档。重放旧归档不会查询更新后的目录。

BF 已接入的人物、武器、镜片、分层、涂层、车漆、双面染色、图集表面和风场布料可用 `"material_view":"base_color"`、`"material_view":"world_normal"`、`"material_view":"roughness"` 和 `"material_view":"specular"` 检查底色、世界法线、粗糙度和法线入射镜面反射率。普通透明玻璃只读深度。写深度的透明技术先执行，再绘制普通透明。人物面罩按原始技术选择这两种深度行为，均使用双源透射。其他透明表面按程序选择双源透射或单目标预乘 Alpha 混合到 HDR。原始 G-Buffer、`bf_direct_light` 和 `bf_tile_lighting` 是透明合成前的结果。查看 `diagnostic_materials` 中的 `diagnostic_draw_omitted` 可核对未提交的区段。当前 BF 采用来源指定的单采样布局，设置中的工作台 MSAA 数不改变该布局。默认 `lit` 计算带阴影的方向光，按 RT2 类别还原漫反射和镜面反射并应用预积分表补偿，再合成 RT3 对应分量。地图点灯、聚光灯和矩形灯参与不透明分块光照和前向玻璃着色。无宽度聚光灯支持来源 IES 光型，有限宽度聚光灯使用椭圆积分。设置 `map_spot_lighting:false` 或显式 `lights` 会关闭地图局部灯。尚未接入世界阴影级联、局部灯阴影、环境光和 BF 后处理。启用环境照明时返回 `bf_environment_unsupported`，无灯且未请求直接光照附件时关闭直接光照。只请求总直接光照或分块光照时可以仅使用地图局部灯。请求太阳分量、阴影附件或传入非空灯组时需要恰好一盏方向光，否则返回 `bf_directional_required`。支持边界见 [BF 的材质与绘制](rendering.md#bf-的材质与绘制)。

未知名称按参数错误处理。FF 逐来源核验原生 Fastfile 24 或 25 几何，接受模型、静态场景、有限几何预览及具有相容部件的组合。独立动画、非 FF 来源、材质球和不兼容的显示或技术会失败。离线渲染的主模型可附加匹配的骨骼动画。报告中的 `capture_settings.pipeline` 是请求值，`actual_pipeline` 为实际管线，`recorded_display` 来自实际录入的显示绘制。FF 显示可记录为 `/ff-display` 或时间合成的 `/ff-temporal`。`camera_prepass_draws` 是计划内配对的相机预绘制项数，`surface_components` 表示是否计划分量合成。两者都不能代表实际通过深度测试的像素数。需另查 `diagnostic_materials` 判断是否画了诊断占位。录制、`gpu_completed`、输出发布和桌面呈现分别判断。

**一次渲染多个对象**

在 BF 的 PCSS 地图中，可以给 `scene_objects` 中独立放置的模型设置 `"foreground": true`。首个可见对象应为地图，不能将地图本身标成前景。标记按对象 ID 生效，相同来源的其他放置不受影响。省略时为普通世界对象。非 BF 地图组合或未启用 PCSS 的世界不接受可见前景放置。

BF 模型放置可设置 `temporal_class`，取值为 0 到 7 的整数，默认 0。这个值对应原生对象运行时提供的模板高三位，每次放置独立设置。世界地图本身不能设置非零分类。时域解析在反向深度邻域中选择分类，`bf_temporal_class` 的边缘可能因此不同于 `bf_surface_stencil`。例如 `{"id":2,"source":"character.qcpv","foreground":true,"temporal_class":1}` 让该模型在主视图中命中 0x28，分类 5 则优先命中运动模糊的 0x80 分支。分类需由调用方按场景提供，不能从角色名或材质类型推断。

前景选项用于主视图不透明深度和表面绘制的模板位 0x08，允许这些像素接收近层阴影。它不会切换第一人称投影、修改骨骼、移动对象或改变材质选择。可对照同机位的 `bf_sun_visibility` 和 `bf_scene_hdr` 检查结果。

可在前向捕获和离线渲染设置里加入 `scene_objects`。下例把当前模型放置两次，第二个实例沿来源 Y 轴移开并单独高亮。省略集合时直接绘制当前输入。

```json
{
  "schema": "qcodex.preview-capture/1",
  "pipeline": "ff",
  "technique": "forward",
  "material_display": "native",
  "width": 768,
  "height": 576,
  "scene_objects": [
    {"id": 1},
    {"id": 2, "translation": [0, 48, 0], "highlighted": true}
  ]
}
```

- 每项给出唯一正整数 `id`。`source` 为空或省略时引用主输入，必须有至少一个可见的主输入。其他值是显式指定的冻结 `.qcpv` 路径，相对路径以运行工作目录为准。只加载可信设置中列出的归档。相同路径只准备一次。
- `translation` 使用来源单位，默认零。`rotation` 为单位四元数 xyzw，默认无旋转。`visible` 默认 true，`highlighted` 默认 false。额外模型用参考姿态，重复主模型共享本次求值。独立动画与附着关系沿用既有序列或组合输入。
- 纯 BF 组合可以把没有独立环境的角色或装备场景作为附加对象。地图放在首位，角色的 `translation` 使用地图源坐标，附加角色沿用读取时的姿态，包括显式眼部通道或单帧视线目标求值结果。未输入时使用参考姿态。检查眼球时，可以固定相机比较完整脸部与隔离眼球的底色，区分眼睑遮挡和瞳孔贴图的偏移。角色单独预览的灯组不会覆盖地图光照。单独检查角色时，可在[读取预览](preview-documents.md)时指定世界环境依赖，捕获报告的 `lighting_source` 为 `scene`。可用 `bf_sky_specular` 检查天空反射，具备散射表面和配置时还可读取 `bf_sss_first`、`bf_sss_second`。带有另一套天空、灯光或水面的场景不能作为普通组装件插入。
- 若使用带灯世界，将 `{"id":3,"source":"world.qcpv"}` 放在首个可见位置，保持其原始变换。模型使用该世界的坐标。一次只接一个世界，FF 要求所有对象同格式、同单位、同上轴。纯 BF 组合捕获时，将主地图文档作为首个可见对象，省略它的 `source`。后续模型按程序声明使用该地图的高度页、合成地表或原始颜色图集。模型平移会改变采样位置。页资源不齐时保留对应的 `bf_ground_height_required`、`bf_ground_required` 或 `bf_terrain_colour_required`。固定 `model_center` 和 `model_radius` 可避免自动取景变化。显式 `lights` 替代原生灯，单独关闭局部灯可设 `map_spot_lighting` 为 false。
- 对象装配不与单材质隔离或分离变形组合。纯 BF 单帧组合捕获支持 `material_overrides`。每个编译键必须在可见文档中恰好命中一条材质记录。重复放置同一路径共用一次覆盖。两个文档有同名键时拒绝整个请求。附加模型先按主地图绑定世界页，再由来源提供方重新准备覆盖。报告中 `prepared_sources[].material_bindings[].id` 对应整组 `materials[].id`，`local_material` 保留原文档编号。纯 BF 组合在捕获时可读取场景级 BF 附件，所有可见来源须与请求的身份一致。此时保持 owner 为空，不能指定 owner 资产或请求通用场景深度。对象列表只用于该请求，不改原始来源和导出。

单模型的 `model_format` 是提供方、格式家族和布局版本。FF25 在线读取可附带 `installation_candidate`（cod25、cod26 或 sp26）以及有效 `effective_changelist`。前者仅为根文件目录候选，后者取读取器实际解析的正文修订。缺证据时目录为 unknown，修订可缺省。独立归档不冻结安装提示，不能通过 `source_variant`、文件名或着色程序键补猜子版本。

Preview 的无窗口捕获与桌面共用几何转换、材质准备和Render 场景 / 视图与原生 Vulkan 执行器。归档捕获不创建桌面窗口、不读取游戏或联网；输出须为新文件。

```powershell
QCoDex-Cmd.exe preview-capture --document <文件.qcpv> --capture-settings <设置.json> --output <新文件.png>
```

要核对骨骼运动产生的速度，用模型文档和同来源的原生动画文档捕获一帧。

```powershell
QCoDex-Cmd.exe preview-capture --document model.qcpv --animation-document clip.qcpv --animation-mode lerp_to_target --time 0.5 --fps 30 --capture-settings capture.json --output pose.png
```

`--time` 是目标秒数，默认 0。`--fps` 默认 30，只决定前一次采样的间隔。先提交 `max(0, time - 1/fps)`，再提交目标姿态，只发布第二帧和请求的附件。两个采样共用目标帧的相机，跨次比较时可显式固定中心和半径。超出片尾的采样停在末帧。模式默认 `lerp_to_target`，也可指定来源支持的 `additive` 或 `relative_rotation`。要求骨架已核验、动画流完整且有精确骨骼标识匹配。不可同时设置非零 `temporal_frames`。结果的 `animation` 和附件清单的 `provenance.animation` 记录动画来源、模式、请求时间、匹配数、变化关节数和两次求值的关节矩阵摘要。来源摘要针对提供方修订字符串，关节摘要针对传入渲染器的矩阵数组原始字节。可在 BF 的 `raw_outputs.resources` 中选择 `bf_velocity` 对照片头和运动帧。

设置 schema 为 `qcodex.preview-capture/1`：

| 字段 | 用途 |
| --- | --- |
| `technique` | `forward`、`deferred` 或 `path_tracing`，实际条件见[统一渲染](rendering.md) |
| `width`、`height` | 同时给出，1–16384，与 edge 二选一 |
| `path_samples`、`path_max_depth` | 路径追踪采样数和最大深度，默认 64 / 8 |
| `denoise_enabled`、`denoiser` | 路径追踪降噪；省略沿用 config/rendering.json，首次为启用 OIDN，可选 `oidn` / `optix`；显式 false 输出原始累积 |
| `parameters` | `--material` 的可编辑普通参数；原生来源继续使用 material_overrides |
| `edge` | 64–2048，64 的倍数，默认 1024 |
| `eye_direction`、`camera_up`、`model_center`、`model_radius` | 显式相机参数。方向向量使用源坐标，中心和半径使用源单位。省略方向向量时按来源竖直方向取缺省值 |
| `vertical_fov_degrees` | 垂直视场角，缺省 45 度，范围为 `(0, 180)`。缩小视场时保持目标包围球的构图并增大相机距离。报告记录实际视场角。 |
| `near_clip_meters` | 有限正数，默认 0.01 m；不由模型尺寸或观察距离推导 |
| `source_units_per_meter` | 仅为缺少尺度声明的旧归档显式补充每米来源单位数；与已有声明冲突时拒绝 |
| `exposure` | −5 至 5 |
| `material_view`、`display_flags` | 材质观察模式与辅助显示。FF 另支持太阳、屏幕遮蔽和间接光观察，见下文 |
| `material_display` | `native`（默认）、世界法线 `geometry`、`wire` 或 `face_orientation` 检查；独立于三种技术，检查材质不运行降噪 |
| `lighting_preset` | 无场景照明的资产默认使用 `portrait`（柔光人像）。另有 `neutral`、`silver`、`cinematic`、`night`、`dawn`、`overcast`、`hdri` 和 `single`。不能与 `lights` 同时指定。地图保留场景灯光。 |
| `environment` | HDR 的 `path`、`rotation_radians`、`strength`（0–10）、`show_background`；省略路径用内置图 |
| `background_rgb` | 线性 RGB 背景，与 environment 互斥；相机与连续直穿透明层可见，不产生环境照明 |
| `lights` | 最多 8 个 directional / rectangle。地图使用已准备的原始主灯和局部灯，模型和材质预览的工作台灯组按文档竖直方向转换。显式数组替换主灯和局部灯，空数组关闭这些直接光源。报告以 `lighting.map_directional_reference` 标明实际选择 |
| `map_sky` | 缺省 `true`，按相机的原始地图坐标选择并合成普通天空。设为 `false` 关闭。`view.map_sky` 记录绘制状态，带区域选择的地图另报告 `view.map_sky_region` 和 `view.map_sky_atlas`。遮罩混合路径还报告位置和半宽 `view.map_sky_mask_blend`。普通天空主层位移路径使用固定相位零，并报告 `view.map_sky_distortion_reference_phase`。 |
| `map_environment_state` | 缺省沿用相机所在的普通环境。可显式重放 `preview-read` 的 `environment_states` 列出的原状态编号，同时选择对应的天空和原主光。报告保留实际状态与碰撞行。 |
| `map_directional_lighting` | 缺省 `true`，使用已冻结的原场景方向光。可单独关闭作同视图对照。地图报告 `lighting.map_directional_region` 和 `lighting.map_directional_selector`，零选择器表示作者关闭。已选用原灯时，`lighting.map_directional_emits` 记录提交的辐亮度是否包含正值。显式 `lights` 采用请求中的光源。 |
| `map_color_grade` | 缺省 `true`，前向原生材质显示时使用已准备的地图调色体纹理，`false` 关闭该步骤。报告的 `view.map_color_grade` 标明本次合成选择。FF24 地图关闭创作调色后仍保留基础 SDR 显示变换 |
| `map_veil` | 缺省 `true`，前向原生 Lit 使用普通 Vision 的 Veil 权重在 HDR 中合成泛光。设为 `false` 可用同一相机和曝光对照。报告的 `view.map_veil` 和 `view.map_veil_weight` 记录实际选择及权重。 |
| `map_local_exposure` | 缺省 `true`。前向原生 Lit 使用普通 Vision 的权重、亮度死区和中心加权测光。FF24 普通模式的对数亮度导引经三次降采样和逐级回采样，`view.map_local_exposure_pyramid` 记录实际选择。设为 `false` 可保持同一全局曝光并单独关闭局部曝光。`view.map_local_exposure_weight` 和 `view.map_local_exposure_log_luminance_deadzone` 记录帧参数。 |
| `map_atmospheric_fog` | 缺省 `true`，前向的原生材质和几何检查显示使用已准备的静态大气雾。FF24 原生材质显示有局部介质和灯网格时还会积分体积光。`false` 同时关闭两者。`view.map_atmospheric_fog` 只反映静态雾 |
| `map_atmospheric_fog_state` | 缺省 `0`，使用已识别的地图默认大气雾。正整数选择 `preview-read` 的 `atmospheric_fog_states` 所列文档索引。报告以 `view.map_atmospheric_fog_state` 记录实际应用的索引 |
| `map_water_coverage` | 缺省 `true`，前向几何检查显示已准备的水块。原生材质前向帧在分层光学来源完整时，从水前色深计算透射，并应用支持的方向光散射。报告使用 `view.map_water_coverage` 和 `view.map_water_transmission` 记录执行分支 |
| `map_water_reflection` | 缺省 `true`，原生 Lit 的静态常量水面可用实际水前视深和场景色显示屏幕反射参考。设为 `false` 可保留透射并单独关掉反射。`view.map_water_reflection` 表示本帧启用该路径。原 GGX 图像可用时，以当前视角和各原剖面的基态平滑度计算反射能量。`view.map_water_environment_brdf` 和 `view.map_water_smoothness_layers` 记录本帧绑定及准备的层。仍使用屏幕命中和基态几何法线 |
| `map_water_direct_lighting` | 缺省 `true`。原生前向 Lit 使用选中的原地图主光、分层表面和原 GGX 查表。FF24 使用中心半角和反面光瓣，FF25 SP 使用太阳圆盘。两种模型都保留已绑定的泡沫方向响应与薄膜菲涅耳项，可与屏幕反射独立关闭。报告记录本帧的模型、适用的圆盘弧度半径和平滑度倍率。 |
| `map_water_static_sun_shadow` | 缺省 `true`。FF24 中心半角直射可使用 World 内联树与当前取得的原恒启用分区进行静态深度比较。原日光方向、空间覆盖和深度可用时才遮挡直射项。关闭此项可固定机位独立比较，`view.map_water_static_sun_shadow` 记录捕获中已绑定的分支。原矩滤波、活动分区更新和太阳消光由各自的输入链决定。 |
| `map_water_moment_sun_shadow` | 缺省 `false`。在已启用 FF24 水面静态日光深度时，设为 `true` 可生成并采样四层原格式矩纹理。稳定捕获在一帧内累计所选空间样本，矩退化、源深度区间缺失或超出当前级联覆盖时使用点深度。报告以 `view.map_water_moment_sun_shadow` 记录绑定。 |
| `map_water_moment_sun_edge` | 矩纹理边长档位，接受 128、256、512、1024，缺省 512。绑定矩纹理时，报告在 `view.map_water_moment_sun_edge` 记录实际边长。 |
| `map_water_moment_sun_blend` | 缺省 `true`，在原级联过渡区内插值两层编码矩。可设为 `false` 生成单层对照。报告以 `view.map_water_moment_sun_blend` 记录实际启用状态。 |
| `map_water_moment_sun_tile_filter` | 缺省 `true`。在 FF24 原压缩水面阴影瓦片近边界按帧序和原圆盘表扰动采样位置，按层选择最近读取并以扰动位置恢复深度区间。设为 `false` 时，跨源瓦片插值的样本使用点深度。报告以 `view.map_water_moment_sun_tile_filter` 记录实际启用状态。 |
| `map_water_moment_sun_history_frames` | 缺省 0，表示稳定单帧求值。设为 1 至 4 时，在固定相机上依次执行原默认采样档的时域更新，并捕获最后一次更新后的 Lit 帧。移动相机时，启用历史的同一视图按组保留有效矩纹理。报告在 `view.map_water_moment_sun_history_frames` 记录更新次数。 |
| `temporal_frames` | BF 或 FF Lit 的固定机位连续捕获。默认 0 使用单帧。1 至 32 表示总提交帧数，包含输出帧。BF 全景地图每帧最多增加一个驻留静态反射盒，可用 `bf_box_residency` 查看最后一帧。FF 设为 1 只取首个抖动相位，2 起可以配对，建议用 7、8 分别捕获并比较。每次调用有独立历史。FF24 使用线性探针的地图从第二帧起可用上一帧 HDR 计算屏幕反射。首帧和无历史单帧保留环境反射，比较地面或玻璃时应固定帧数和曝光设置。不能同时指定非零水面矩历史，不用于性能采样或离线 render。 |
| `bf_temporal_motion_divisor` | BF Lit 固定尺寸捕获的时域解析。默认 0 关闭。启用时给出正的有限除数，固定机位捕获须同时设置 `temporal_frames`。动画捕获使用前后两次姿态，保持 `temporal_frames` 为零。运动幅度倍率为 (1/60) / 除数，对应原生解析常量 c19.x。除数来自视图参数，未从资产自动解析。首帧无抖动并跳过历史混合，此后按八点序列抖动，历史在成功提交后推进。仅设置 `temporal_frames` 保留原有行为。 |
| `bf_motion_shutter` | BF 运动模糊的快门倍率，默认 0 关闭。启用时需要正的有限值、透视投影和 `bf_temporal_motion_divisor`。速度来自当前及历史姿态，快门倍率不改变动画采样时间。当前支持全分辨率、无额外分类掩码的排列。 |
| `bf_circular_dof` | 可选的 BF 圆形景深参数，需同时启用 `bf_temporal_motion_divisor`。按顺序给出近景开始模糊距离、近景达到最大模糊距离、远景开始模糊距离、远景达到最大模糊距离和全分辨率像素尺度。前四项以模型原生空间计，第二项小于第一项，第一项不超过第三项，第三项小于第四项。第五项为正，等于原生 c2.x，进入有符号弥散圈前乘 0.5，再除以 32。 |
| `bf_history_step_seconds` | BF Lit 连续捕获中相邻两帧的材质与特效时间差，单位秒，默认 0。正值需要至少两帧。最后一帧使用 `effect_time_seconds`，第一帧时间为末帧时间减去步长乘以帧间隔数，必须非负。相机保持固定。可用 `bf_velocity` 检查材质驱动的运动。 |
| `map_water_hg_phase` | 缺省 `true`。启用时在水体散射中采样原 64×64×16 HG 相函数，报告的 `view.map_water_hg_phase` 记录绑定情况。关帧保留历史零各向异性响应 |
| `map_water_waves`、`map_water_wave_time` | 已核验的原波分量以地图原单位位移水面近网格。FF24 和 FF25 的普通近网格按剖面总幅度使用原相机衰减曲线。正深度倍率剖面以原瓦片首路水深限制垂直位移。FF24 顶点与泡沫使用独立水深项，`preview-read` 的 `wave_tile_depth` 记录前者的来源，捕获报告以 `view.map_water_wave_depth_tiles` 记录本帧已准备的水块数，以 `view.map_water_wave_depth_atlases` 记录按原尺寸及 mip 布局建立的图集数。 FF25 按各水块至原岸线线段的最短距离衰减波幅。`preview-read` 的 `water.wave_shoreline` 记录原线段区间，捕获报告记录 `view.map_water_wave_shore_tiles` 和 `view.map_water_wave_shore_segments`。缺省启用，原时钟固定为 0 秒。关闭波浪时仍保留已启用的透射和反射。报告记录当前绑定的波分量数和源时间 |
| `map_water_height_normals` | 缺省启用。使用原 WaterSystem 尺寸对高度图求差并在顶点保存原量化方向，供前向水面反射使用。报告记录使用此输入的水块数。当前适用于静态高度水块及关闭波浪后的高度水块 |
| `map_water_vertex_foam` | 缺省关闭。显式开启时用原生 Lit 近水网格核验作者波峰窗口和光学层遮罩对表面色、反射率和平滑度的影响。固定相机、曝光与波时钟即可单独对照该参考。`view.map_water_vertex_foam` 与 `view.map_water_vertex_foam_layers` 记录已选路径和准备的剖面绑定数。 |
| `map_water_local_foam` | 缺省 `true`。已准备主遮罩及剖面参数的水面以瓦片水深、基础图及顶点泡沫为覆盖输入。局部泡沫沿原双相位重新采样，混合水面色、反射率和平滑度。`view.map_water_local_foam` 与 `view.map_water_local_foam_layers` 报告本帧路径和已准备的瓦片光学层数。当前覆盖原 World 单纹素数组、FF24 空 World 槽绑定的单纹素代码图，或基底图倍率为零的剖面。 |
| `map_water_local_foam_detail` | 缺省 `true`。FF25 已准备的主泡沫使用原细节图扰动屏幕反射法线并调整 GGX 平滑度。普通帧按正向视深在 750–1,000 原地图单位间淡出，FF24 普通帧关闭细节分支。`false` 只停用细节，可与固定相机、曝光和 `map_water_wave_time` 的帧对照。`view.map_water_local_foam_detail` 和 `view.map_water_local_foam_detail_layers` 记录已绑定的细节路径及光学行数，实际像素还受作者遮罩、视深及屏幕反射命中影响。已绑定 FF25 SP 水面直射时，B 通道同时参与太阳漫反射和镜面反射的方向响应。 |
| `map_water_thin_film` | 缺省启用。FF24 按第三路瓦片图的红通道和原剖面仿射项计算薄膜厚度。FF25 先转换 WaterVis 遮罩，再乘原瓦片深度。屏幕反射和已接入的太阳直射按各自角度读取原薄膜查表。报告记录 `view.map_water_thin_film` 和本帧已准备的水块数。 |
| `map_water_moving_normals` | 缺省启用。在已核验的普通视图路径中按原流向图、原 WaterVis 法线和同一源时间修改近处反射方向。可固定相机、曝光和源时间后单独关闭。报告记录本次路径和可用水块数。FF25 采用可读的最高连续原法线 mip 后缀，来源报告保留实际级别。 |
| `view.map_water_layer_pages` | 捕获报告按覆盖图、高度图、光学遮罩的顺序记录每页布局。每行依次给出原图层宽、高、页内列数、行数。绘制按原图层索引与边缘采样规则访问。 |
| `map_cloud_shape` | 缺省 `true`，前向几何检查显示静态云形，具备 R8 垂直剖面时按剖面密度着色。原生材质前向视图在密度来源完整时积分透射率。报告使用 `view.map_cloud_shape`、`view.map_cloud_profile`、`view.map_cloud_density` 和 `view.map_cloud_world_probe` 记录执行分支，`view.map_cloud_ambient_occlusion` 表示入射探针使用原蓝噪声和云体自遮挡，`view.map_cloud_directional_scattering` 表示云采用当前选中的原地图方向光、原相函数表和短射线遮挡 |
| `map_cloud_directional_scattering` | 缺省 `true`。设为 `false` 时保留场景灯、云密度及间接光，仅关闭已准备的云内方向散射。固定同一相机和曝光即可观察直射影响。已准备原散射输入时，`view.map_cloud_directional_gain` 报告本帧使用的云体或空间混合倍率。`view.map_cloud_directional_scattering` 还要求启用该效果且原主光实际发光。 |
| `map_spot_lighting` | 缺省 `true`，启用所选地图中已准备的局部灯。FF24 世界按来源初值和当前相机筛选。报告的 `local_light_selection.boxes` 是通过影响盒测试的数量，`ids` 按紧凑槽顺序列出来源局部号。关闭局部灯仍可检查候选，着色阶段跳过这些灯。没有影响盒的来源不填充此列表。显式 `lights` 输入会使用给定的灯组。`view.map_spot_lights_prepared` 记录共用局部灯缓冲中的点灯和点状聚光灯数量。`view.map_area_spot_lights_prepared` 记录工作台前向路径或 BF 管线已准备的有限宽度聚光灯数量。照明是否可见取决于受体和镜头。 |
| `view.map_rectangular_lights_prepared` | 捕获报告字段。记录同一局部灯开关下，前向帧中已准备的原始无投影矩形发光面数量。 |
| `map_baked_lighting` | 缺省 `true`。采用了光照图合同的前向原生材质以及几何检查可读取本区的烘焙体和表面光照图。`view.map_baked_sample_rows_prepared` 记录实际烘焙采样行，扣除各分区的保留空行。`view.map_lightmap_atlases_prepared` 记录已准备的原生分区图集数，`view.map_lightmap_receivers_prepared` 记录所选显示路径中具备坐标和光照图消费合同的已准备网格数 |
| `map_baked_volumes`、`map_surface_lightmap` | 缺省均为 `true`。在烘焙光总开关打开时前者同时控制静态放置体和 FF 动态探针图集，后者控制原生表面三图着色。顶层 `probe_lighting` 中的 `regions`、`queries`、`irradiance_draws` 和 `sh_draws` 分别为 FF 准备的区域、查询点和两类接收绘制数。关闭体积仍可保留这些计划计数，不能据此判断 GPU 命中数。FF24 组合模型按对象合并包围盒，无实例密度时按每轴 96 个来源单位估算分格，单点取中心。若人物区域为零，先核对原始材质的 TechSet 依赖和配对程序签名，补齐来源后从原资产重新准备组合。FF24 使用 World 声明的线性倍率，FF25 使用所选光照状态的二进制指数。烘焙体、图集和天空间接光共用原始解码尺度，报告记录实际尺度 `view.map_surface_lightmap_scale`。 |
| `map_sky_irradiance` | 缺省 `true`。原生前向 Lit 使用已冻结的 SVD 纹理、块图集及 DetailMask 混合天空间接光和表面照度。FF24 已核验的 World95e 普通色程序在顶点阶段混合 World CTSkyLight 与烘焙体，插值后供正面漫反射使用。已核验的 FF25 静态模型程序以相同接光资源和原烘焙体混合。报告 `view.map_sky_baked_volume_blend_radius` 记录已冻结的来源距离半径，旧归档缺少该值时仍按原遮罩权重计算。多状态来源按重放的原光照编号选择首个匹配掩码，普通视图使用编号 0。`false` 可在固定镜头独立关闭。报告的 `view.map_sky_irradiance` 记录本帧实际开关和资源状态，`view.map_sky_irradiance_variant` 记录实际消费的零基 SVD 行。`view.map_sky_irradiance_fallback_texture_row` 记录本帧实际绑定的 World 高处回退纹理行。`view.map_sky_irradiance_fallback_region` 记录以来源相机选择并上传的高处回退球谐视区。 |
| `map_sky_irradiance_fallback_transition` | 可选原接光过渡，例如 `{"state": 2, "weight": 0.5}`。A 由 `map_environment_state` 选择，缺省为 0。B 的范围为 0–3，权重为 0–1。两状态有不同的原 SVD 行且各有照度指数时，前向 Lit 使用换算到 A 尺度后插值的基底偏置。直接边界同样插值。原高处回退球谐可用时，按同一权重重放回退系数。作者开启边界重投影时，由当前视区实际选中的原球谐重算边界。帧继续绑定 A 的纹理和最终照度倍率。报告记录实际使用的基底过渡、回退视区过渡及 `view.map_sky_irradiance_boundary`。边界由当前帧重算时，`view.map_sky_irradiance_boundary_reprojected` 为 `true`。 |
| `map_sky_irradiance_blocks` | 缺省 `true`。在天空间接光开启时独立控制已准备的局部块图集。报告的 `view.map_sky_irradiance_blocks` 记录本帧资源和开关状态，实际像素变化取决于原块索引、受体、遮罩及相机距离。 |
| `map_reflection_probes` | 缺省 `true`，设为 `false` 独立关闭。FF24 普通水面在屏幕反射未命中时以原盒与八面体图计算静态反射，并使用水面自身的 GGX 查表。带照度约束的探针使用原 World CTSkyLight 的零阶照度作为亮度上限，由 `map_sky_irradiance` 控制。FF24 普通接收面使用材质能量表，受限探针按方向调制前的接收照度限亮。反射分区带有可用的 `gtso_lut` 时，按遮蔽、粗糙度和视角分配局部探针与低频反射，缺表时按盒剩余权重补低频。关闭探针移除空间辐射，仍可保留烘焙方向响应。已支持的 FF25 前向原生 Lit 材质使用原静态八面体探针与表面 GGX 查表，可使用原盒边缘参数及几何法线调制权重，有照度上限的探针需要接收面的原生烘焙照度。报告保存场景准备行数、当前视锥选择行数及实际选中的照度约束行数 `view.map_reflection_irradiance_limited_selected`。动态重光照仍保留来源。 |
| `map_static_decals` | 缺省 `true`。已适配的前向原生材质可使用地图静态贴花中已核验的颜色、反射率、投影法线、光泽和遮蔽输入。FF24 和 FF25 的普通投影遵循各自原生的遮罩选择及法线合成模式。几何检查可显示颜色。`view.map_static_decal_volumes_prepared` 记录可供消费的体积数。`view.map_static_decal_projected_normals_prepared` 记录原生路径可用的投影法线体积数。延迟原生视图将已适配的网格贴花合成到接收面的法线与光滑度。接收面提供原始底色和金属度时，支持这两个通道的贴花也在光照前合成，此时 GBuffer 使用七个颜色附件。可在同一镜头单独关闭以核对像素贡献 |
| `map_weather_row` | 显式选用 `preview-read` 中原始 World 天气表的零基行号。缺省使用各行相同的基底。捕获报告的 `view.map_weather_row` 与 `view.map_surface_wetness` 记录选择和对应数值 |
| `map_weather_phase` | 直接指定已绑定原降雨曲线的相位，优先于由天气时间换算的值。两种设置都省略时使用相位 0。 |
| `map_weather_time` | 指定地图预览的流逝秒数。具备原时长的所选天气行按其循环或末端保持规则换算相位，同一时间也用于前向雨、风动画和已适配的 Frostbite 远景水面细节采样。捕获报告记录请求时间、可用相位和本帧正降雨权重。 |
| `map_surface_weather` | 缺省 `true`，前向原生材质可使用已准备的湿度与雨滴权重。FF24 使用同图 HwConfig 与相机选中的 World 静态降雨投影，FF25 使用所选原始天气行。FF24 的 `view.map_projected_weather_region` 和 `view.map_projected_weather_depth` 记录所选原区号和深度是否绑定。`view.map_surface_rain_strength` 记录实际帧的正权重。`view.map_global_wind` 表示已在该前向帧生成全局风页。FF25 原生前向可消费槽 25 的分类表面层。`view.map_classified_weather_default_amount` 记录作者默认强度，`view.map_classified_weather_regions` 记录参与当前区域格计算的区域体数。当前区域分支使用已读首组投影、区域优先级、边缘及格顶遮挡。第二组投影在原通道位 0x10 置位时以 R 通道提供槽 25 分类值，`view.map_classified_weather_secondary_regions` 记录已准备的区域体数。已核验的 MP PS6E91 和 SP PS010AC7 还从同一深度级联做逐像素遮挡滤波。原作者行启用独立高度调制时，`view.map_classified_weather_source_height_amount` 保留其非零来源值。已核验的 MP PS6E91 槽 25 在这些行仍执行区域和默认分类。SP PS010AC7 的原材质高度输入、其它投影通道和原帧页缓存仍待接入。FF25 的 `view.map_dynamic_weather_depth_view` 报告当前相机在来源坐标中的级联中心、覆盖范围和高度区间，已读取原瓦片时还报告各级联相交的已准备瓦片数。此字段记录投影参数和来源准备情况。实际表面覆盖还取决于材质分类、原几何和原贴图 |
| `map_global_wind` | 缺省 `true`。启用原表面天气时，设为 `false` 可单独关闭风页和材质风纹，保留当前湿度、降雨及捕获时刻。`view.map_global_wind` 记录这一帧实际选择的状态。 |
| `map_nearest_rain_projection` | 缺省 `true`。已核验的 FF25 MP 现版模式 1 区域使用原累计组 Image 的 R 或原白图回退计算降雨与累计。设为 `false` 时用单位乘数作固定镜头对照。`view.map_nearest_rain_projected_regions` 记录启用第三投影的区域数。 |
| `map_nearest_wetness_projection` | 缺省 `true`。在已核验的 FF25 MP 二维页中，原首图的 R 或 G 乘以区域基础湿润。设为 `false` 使用原区域强度作对照，仅停用投影乘数。`view.map_nearest_wetness_regions` 记录覆盖序列的区域数，`view.map_nearest_wetness_projected_regions` 记录使用首图或原边界的区域数。 |
| `map_classified_weather` | 缺省 `true`。启用原表面天气时，设为 `false` 可单独关闭 FF25 槽 25 的分类表面层，两帧可沿用相同的湿度、降雨、风和动态天气深度。已核实的原生本地表面程序按原 R8 门控和表面分类消费槽 25，其中包括 PS010AC7 的 `primary_local_channels` 变体。 |
| `map_classified_weather_secondary_projection` | 缺省 `true`。设为 `false` 可单独关闭 FF25 第二组投影对槽 25 的贡献，区域范围、优先级、深度和其它来源仍参与计算。报告以 `view.map_classified_weather_secondary_projection` 记录本帧是否启用此输入。 |
| `map_classified_weather_sparse` | 缺省 `true`。前向原生 Lit 用活动变体的原三维瓦片对槽 25 取样。设为 `false` 可单独关闭这组查表。报告以 `view.map_classified_weather_sparse_tiles` 和 `view.map_classified_weather_sparse` 记录已准备的瓦片数及本帧开关。 |
| `map_classified_weather_pixel_occlusion` | 缺省 `true`。设为 `false` 可关闭已核验材质的槽 25 分类层及现版 MP 最近天气页的逐像素遮挡，保留区域格顶遮挡。`view.map_classified_weather_pixel_occlusion` 记录分类层开关，`view.map_regional_rain_pixel_occlusion` 记录已支持区域当前是否具备源深度和 Source40 噪声并启用比较。 |
| `map_surface_puddles` | 缺省 `true`。在已核验的 FF25 前向原生材质中使用原始基底积水、现版 MP 的二维区域积水和现版 SP 的三维区域积水。MP 在二维格心用首图选定的 R、G 或 B 通道乘以区域积水强度。SP 按原区域优先级、格顶遮挡及首组投影的 R 或 G 通道计算。水膜响应沿用原坡度、远距衰减及天气深度遮挡。设为 `false` 可独立关闭积水。`view.map_base_puddles` 记录当前帧发布的原始基底积水量，`view.map_regional_puddle_regions` 记录当前帧准备的二维页正源强度区域数，`view.map_nearest_puddle_projected_regions` 记录二维页使用首图或原边界的区域数，`view.map_spatial_puddle_regions` 记录三维页积水覆盖所用的完整区域数。 |
| `map_nearest_puddle_projection` | 缺省 `true`。设为 `false` 使用原区域积水强度，停用 FF25 MP 二维积水页的首组投影乘数。 |
| `material_overrides` | 完整 identity 与逻辑键 → 参数的 materials 映射；按具体程序 editable 声明校验并由提供方重新准备；设置 `only_material` 时只选择该保留来源材质，未隔离时逻辑键仍须唯一 |
| `only_material` | 报告材质表中的 ID，仅过滤显示几何。BF 可同时保留所选表面对应的独立深度绘制，详见下文 |

BF 时域解析可按 `raw_outputs.resources` 读回以下附件。该路径使用固定曝光比 1，只有显式指定 `bf_circular_dof` 才启用景深。相机投影抖动与颜色采样核同步，历史投影使用同一帧的抖动，静止物体不因采样位置改变而产生运动。

| 附件 | 格式和含义 |
| --- | --- |
| `bf_temporal_speed` | R16_SFLOAT，重投影运动幅度 |
| `bf_temporal_class` | R8_UINT，反向深度选出的模板高三位分类 |
| `bf_temporal_color` | RGBA16_UNORM，下一帧使用的亮度、色度和历史权重计数 |
| `bf_temporal_resolved` | RGBA16_UNORM，前三个分量与历史相同，第四分量为亮度量化相位 |
| `bf_motion_velocity` | RG16F，模板调制后的速度。模板 0x80 优先于 0x28 匹配。 |
| `bf_motion_depth`、`bf_motion_coverage` | R32F 去抖深度及 R8_UNORM 前景覆盖率，按四邻点重建。 |
| `bf_motion_rows`、`bf_motion_tiles` | RGBA16F，每 10 列及 10×10 块的最大速度与方差。边缘按实际样本数归约。 |
| `bf_motion_expanded` | RGBA16F，5×5 块邻域筛选后的像素位移、离散程度及半径。 |
| `bf_motion_pixels` | RG16F，逐像素运动半径与线性深度。 |
| `bf_motion_hdr` | B10G11R11_UFLOAT_PACK32，运动模糊后的场景色。启用景深时作为景深输入。 |
| `bf_temporal_hdr` | B10G11R11_UFLOAT_PACK32，锐化及抖色后的合成输入。存在局部模糊时，时域解析读取 `bf_custom_blur`，否则读取 `bf_scene_hdr`。 |
| `bf_coc`、`bf_temporal_coc` | 仅景深路径，R16_SFLOAT，时域解析前和解析后的有符号弥散圈，近景为负，远景为正。 |
| `bf_dof_far`、`bf_dof_near` | 仅景深路径，半分辨率 RGBA16_SFLOAT，复卷积输出的预乘颜色与覆盖率。 |
| `bf_dof_hdr` | 仅景深路径，全分辨率 B10G11R11_UFLOAT_PACK32，按远景、近景顺序合成后的线性颜色。 |

原始圆盘方向光在 `lighting.lights` 中使用 `source.w = 0` 和 `axis_u.w = 1`。该行的 `axis_u.xyz` 依次记录本帧提交的角半径余弦、正弦和直接镜面倍率。材质程序按自己的原始光照算法使用这些参数。

```json
{"schema":"qcodex.preview-capture/1","edge":512,"environment":{"strength":1,"show_background":true}}
```

### FF 曝光与历史

FF 地图默认开启 `auto_exposure` 并沿用场景测光。独立资产默认固定曝光，开启 HDRI 也不会触发自动提亮。为独立资产设置 `"auto_exposure": true` 会在普通彩色视图仅以前景测光，自动修正限制在 −1.5 至 +0.65 EV。对比灯强、间接光或散射时，设置 `"auto_exposure": false`，两张图使用同一 EV、环境、机位和输出尺寸。地图的局部曝光、光晕与调色还取决于实际提供的输入。

FF24 地图的自动模式在来源提供有效三点曲线时，按场景亮度计算目标中灰，再施加用户的 `exposure` 补偿。未提供曲线时使用固定中灰目标。手动模式直接用 2 的 `exposure` 次幂乘线性 HDR，不额外套用游戏相机补偿。局部曝光只作用于场景项，泛光独立参与合成。普通彩色视图通过 64³ 显示表输出 SDR，材质检查和深度检查不走该表。

单帧 `preview-capture` 独立测光，不引入前一次捕获的抖动、反弹光或颜色。连续视图使用已提交的前帧，开启 `screen_occlusion` 后可从前一帧不透明颜色估计屏幕反弹。重建视图、镜头连续性中断、检查模式或姿态改变时，历史颜色可能不可用。单张 PNG 不能验证时间适应。

### FF 单方向光捕获

在 FF 前向原生模型中，给显式灯数组中的一盏方向光指定 `sun`。例如：

```json
{"schema":"qcodex.preview-capture/1","pipeline":"ff","width":3840,"height":2160,"lights":[{"kind":"directional","direction":[-1,0.7,-0.8],"radiance":[1.107,0.9758,0.8446],"sun":true}]}
```

- 显式列表缺省不选太阳。矩形灯不能指定，多选会失败。省略列表时沿用已选择的地图主光或灯架中唯一的方向光。`lighting.sun_light` 是最终列表的零基索引，空值表示未指定。选中不保证辐亮度有效或存在合格的投影体。
- `material_view` 选 `sun_depth` 可看整张反向深度图，近亮远暗，未写处黑。建议 2048 × 2048。选 `sun_visibility` 按相机看接收面，黑色遮挡、白色可见。使用普通不透明表面检查，背景与混合层不代表接收值。两者跳过曝光和色调映射，PNG 灰阶不能代替阴影深度原值。
- `sun_cascades` 取 1–3，默认 1。`sun_depth` 始终显示覆盖全场景的最外层。内层跟随视点。`sun_contact_shadows` 默认关闭，在 FF25 中启用屏幕接触修正。画面之外仍由灯空间几何投影决定。
- `shadow_sample_phase` 取 0–15，默认 5 表示两轴零位移。`shadow_dither` 默认关闭。两者用于支持相应投影遮罩的 FF25 材质。相位固定，不随动画帧自动递增。
- FF24 世界有局部投影来源时，默认从当前视图灯表分配最多 128 个深度页。配对不透明表面读取逐灯可见性，包含局部接触遮挡。此项独立于间接光的 `screen_occlusion`。报告中的 `local_light_selection.shadow_ids` 按自动深度页顺序列出来源局部号，`shadow_instances` 是投影批次上传的灯与实例组合数，不代表独立模型数或最终可见像素。关闭地图局部灯或手选投影时这两项为空列表和零。
- `spot_shadow_lights` 默认为空。非空时覆盖自动分配，选择场景已准备的原生锥形灯，最多四个互异的零基索引，顺序仅决定投影页。索引对应场景准备表，不随相机距离排序改变，也不等于 `local_light_selection.ids` 中的局部号。使用地图灯时省略显式 `lights`，保留 `map_spot_lighting`。无效索引、重复索引或无法建立投影会导致准备失败。
- `screen_occlusion` 在 FF 捕获中与桌面一致，缺省开启。显式设为 false 可关闭。开启后影响间接漫反射，可用 `material_view` 的 `screen_visibility` 查看剩余可见度。未开启时有效接收面为白色。用 `indirect_diffuse` 和 `indirect_specular` 分开看环境与场景间接光。判断贡献时选择支持表面分量的不透明材质，锁定曝光，避开透明叠层和诊断材质。
- 固定相机、灯和环境，仅移除 `sun` 即可比较直接光。FF 支持实体与已核验的静态单遮罩投影。相机裁剪和太阳裁剪独立选择。无有效投影请求或缺少遮罩输入时仍可接收。默认使用固定相位，不重建游戏帧噪声。符合条件的 FF25 透射材质另外累积光学厚度，灯深度图不显示这些系数。太阳接收在同一灯图上进行四次加权线性比较。FF24 首级另按插值法线修正接收深度，两版 FF25 的普通比较保持固定深度偏移。动画会更新几何投影，无法据此验证原生实体淡出。检查过滤变化时先固定灯深度，再对照可见性和主色。

材质覆盖的浮点值可用数组，整数用 `{"type":"u32","values":[1]}` 等类型化值。来源逻辑键必须唯一。已适配的 FF25 三层发光材质可用 `preview_third_layer_height` 在 0–1 内设定工作台高度参考，缺省使用原高度覆盖关闭时的零值。该参考仅影响原 R114 高度采样求出的第三层发光权重。`--validation` 要求本机已有 Vulkan 校验层。

`preview-capture` 从零秒取样。可用 `render --time` 和相同的渲染设置固定地图环境采样时间，序列帧时间按 `--frames` 与 `--fps` 计算。BF 图集显示屏按该时间和表面指定的播放速率选择画面。FF25 已适配的前向材质使用该时间计算雨滴局部法线，相位按原 43,200 秒周期回绕。已适配的 FF25 局部发光材质以离线帧时间驱动原生位移贴图采样或图集选格。图集按材质自身的行列数、速率和初相循环，原游戏逐对象格号另由材质检查器报告。此材质时间独立于地图天气时间，静态捕获和普通工作台视图取零秒。

本机算法程序可用 `--material <algorithm> --primitive sphere|plane` 替代 document；命名程序通过 `--material-program <program>` 明确选择。省略该选项只查找实际声明的空名程序，不选择算法中的其他程序作为默认值。PNG 经 ApplicationOperations 注入的 `builtin.rendered.png` 工厂编码和事务发布；颜色已在共同输出完成转换。离线图片 / 序列、尺寸、命名及任务控制见[统一渲染与离线输出](rendering.md)。

## 地图精度与驻留

离屏与桌面使用同一套基于可见 LOD、原始 UV、视场和画面高度的 [贴图目标计算](../modules/preview/src/image_loading.cpp)。单独回放自含文档保留冻结贴图，不主动查找安装。要按当前机位从本地和缓存补载，请在读取和捕获时指定同一来源。示例中的 map.json 为预览工厂配置，view.json 为上文的 FF 捕获设置。

```json
{"schema_version":1,"values":{"stream_map_geometry":true,"map_material_mips":true}}
```

```powershell
QCoDex-Cmd preview-read --source $game --asset $id --configuration map.json --max-edge 4096 --output map.qcpv
QCoDex-Cmd preview-capture --source $game --document map.qcpv --capture-settings view.json --output view.png
```

- FF25 地图开启 `stream_map_geometry` 时，文档只保存首开取景输入。捕获与离线渲染必须指定原安装。使用最终机位先选可见放置、投影候选与原始档位，再获取几何、材质与贴图。`coarse_static_lods` 仅用于未启用按视图读取的文档。需要自含地图请在生成文档时关闭 `stream_map_geometry`。独立冻结全图仍可能需要大量内存。
- `camera_lods`、`shadow_lods` 为加载前按目标档统计的放置需求，同一放置可重合。`unbounded_instances` 为缺少可靠界而保留的候选，`rejected_instances` 为两类视图均不需要的放置。`visible_by_lod` 为实际主视图网格实例计数，一个放置可有多个网格。三种计数不可直接相减。
- 文档 v176 保存每张图的地图流式许可。旧文档需重读。CLI 的读取上限缺省为 1024，复核高清细节时请明确指定上限。受控的基础贴图通常从长边 512 起步。源图更小、分片缺失、精确绑定或非流式贴图可能不同。
- 捕获与离线 render 都可在文档之外提供安装来源。限定为原生地图且已准备可流式槽或开启按视图读取，按最终相机在 GPU 场景创建前完成本地读取，不修改原文档。未启用自动下载的桌面使用相同本地策略。明确绑定时会重新校验来源、修订与租约。
- 省略 `model_lod` 使用自动距离选择。填 0–6 固定模型目标档，不存在的档位按可用网格回退。固定几何和地形有独立规则。手动档同时作用于固定视图、帧录制、隔离检查和贴图需求。
- 绑定来源时，默认按预算调度。`highest_visible_mips: true` 则对当前可见、程序引用且可流式的槽尝试读取上限以内最高的本地连续 mip，跳过自适应预算。适合做静态画质对照，可能明显增加内存、显存和等待时间。缺少高档分片时仍使用已有可用内容。该选项不强迫着色器采样 mip 0。
- preview-capture 的 `visible_by_lod` 按最终录制可见范围统计绑定实例，数组从 LOD0 开始。固定单档网格计入第 0 项。它不表示唯一模型数或通过深度测试的像素数。`material_images_by_mip` 按已准备的材质表统计有载荷的图像槽，含非可见槽。`requested_images`、`upgraded_images`、`unmet_images` 分别为补图请求、实际升档、仍低于目标的槽数，部分升档同时计入后两者。

## 原始 GPU 输出

### BF 帧附件

BF 使用 `lit`、`base_color`、`world_normal`、`roughness` 或 `specular` 时，可以从下面的设置选择全部或部分原始附件。保留场景的来源身份，`owner_material` 留空，`scene_sample_depth` 设为 false。所有选中的资源共享读回预算。

```json
{
  "schema": "qcodex.preview-capture/1",
  "width": 768,
  "height": 768,
  "material_view": "base_color",
  "raw_outputs": {
    "identity": {"provider":"native","game":"frostbite","build":"toc-bundle-1"},
    "owner_material": "",
    "scene_sample_depth": false,
    "resources": ["bf_gbuffer_0","bf_gbuffer_1","bf_gbuffer_2","bf_gbuffer_3","bf_gbuffer_4","bf_velocity"],
    "max_bytes": 536870912
  }
}
```

| 资源 | 格式 | 核对内容 |
| --- | --- | --- |
| `bf_gbuffer_0` | A2B10G10R10_UNORM_PACK32 | 主轴法线，低十位为 R，最高两位为主轴 |
| `bf_gbuffer_1` | R8G8B8A8_SRGB | RGB 为编码后的底色，Alpha 沿用程序写值 |
| `bf_gbuffer_2` | R8G8B8A8_UNORM | 各程序的表面属性 |
| `bf_gbuffer_3` | R16G16B16A16_SFLOAT | 涂层按发光输入写 RGB。单方向光照图接收表面写入经方向校正的间接光和材质权重，Alpha 可为零。结合 RT2 的材质标记判断覆盖 |
| `bf_gbuffer_4` | R16G16B16A16_UINT | 前两分量低 24 位存八面体法线，各轴 12 位 |
| `bf_gbuffer_5` | R16G16B16A16_UINT | 类别 4 的第二层。XY、ZW 分别按高半字在前组合。其他类别不读取此处，值可能来自先前的绘制 |
| `bf_velocity` | R16G16_SFLOAT | 当前与历史齐次除法后的 XY 之差 |
| `bf_prepass_depth` | R32_SFLOAT | 相机深度预通道结束后的反向 Z，保留光栅偏置 |
| `bf_surface_depth` | R32_SFLOAT | 表面附件写入后的反向 Z，在运动矢量绘制之前读取 |
| `bf_distortion` | RGBA16_SFLOAT | 视差液面、水线屏幕材质、`bf.clear_glass` 与带有折射程序的 `bf.vehicle_glass` 的全分辨率扭曲场。RG 的中性值为 0.5，B 为模糊输入，A 为混合覆盖。水线程序的 B 可在实例权重和 A 同时为零时保留非零值。仅在视图包含该通道时可用，`bf_scene_hdr` 保留位移采样前的场景颜色 |
| `bf_gaussian_mips` | RGBA16_SFLOAT 连续缓冲 | 有全分辨率扭曲场或静态辉光输入时按需读回高斯金字塔。首级为当前 HDR，后续级宽高分别整除 2，最小为 1，直到 1×1。各级按行紧密连续排列，不含头部。降采样级的 A 重复 R。 |
| `bf_gaussian_resolve` | RGBA16_SFLOAT | 扭曲场 B 决定高斯采样层级，RGB 为按该层级过滤后的 HDR，A 为 1。位置在 RG 坐标偏移、调色和 SDR 编码之前。材质分量视图只读取第零级。 |
| `bf_bloom` | RGBA16_SFLOAT | 当前环境预设存在模式 0 或 1 的非零辉光输入时可读。宽高分别整除 2，最小为 1。RGB 为归一化权重累加结果，尚未乘预设 RGB 或叠入主颜色。A 为 1。 |
| `bf_custom_blur_mask` | RG16_SFLOAT | 眼表模糊遮罩和来源半径，未覆盖位置为零 |
| `bf_custom_blur_x`、`bf_custom_blur` | RGBA16_SFLOAT | 眼表模糊的横向与纵向输出，`bf_scene_hdr` 保留处理前的场景。三项模糊附件只在有相应绘制时可用 |
| `bf_transparent_depth` | R32_SFLOAT | 透明阶段结束时的相机反向 Z，包含写深度的面罩、透明窗和液面预深度，可与 `bf_surface_depth` 比较 |

这两份相机深度只在显式请求时读取，未覆盖位置为零。可逐像素对照表面覆盖和预通道偏置，二者均未线性化。

BF 的 `material_overrides` 使用十六进制编译键（包含 `0x` 前缀）。

载具玻璃可在对应材质的参数中指定 `"finish_enabled": {"type":"u32","values":[1]}`。带有折射场程序的排列会同时重准备前向表面和折射场。用同一机位比较 `bf_distortion` 和 `bf_scene_hdr`，前者 RG 偏离 0.5 表示位移，后者反映位移采样前的着色。开关打开后是否出现位移还取决于实际贴图。

`bf.matrix_weighted` 和 `bf.matrix_weighted_mask` 允许覆盖单元素 f32 的 `detail_normal_scale`、`detail_scalar_scale`、`array_threshold`，以及单元素 u32 的 `region_vertex_weight`。权重开关为零时，分区混合不再乘顶点颜色红通道。两者还支持三元素 f32 的 `tint_color`，对应原生 cb1+420。关闭三色分区和索引染色时，RGB 各为 0.5 会保持原色，此时切换染色遮罩没有颜色差异。带遮罩的排列还支持单元素 u32 的 `tint_mask_enabled`，控制是否将 t34 的 Alpha 用于染色。它不修改独立深度程序。

双层车漆 `bf.paint` 可覆盖 `paint_color`（三元素 f32）和单元素 f32 的 `paint_smoothness`、`tint_smoothness`、`paint_layer_weight`、`paint_normal_strength`、`paint_normal_uv_scale`、`normal_uv_scale`、`mask_uv_scale`。后两项控制细节和图案坐标。`paint_tint_disabled` 和 `paint_tint_uv2` 使用单元素 u32，前者为 0 时按染色采样 Alpha 混合颜色与光滑度，后者为 1 时选择 t5，为 0 时选择 t7。取 `bf_gbuffer_2` 的 Alpha 字节等于 244 的像素，红通道为层权重，`bf_gbuffer_5` 的第三个无符号半字高八位为量化光滑度。

双孔径镜片 `bf.optical` 支持九个来源参数。三元素数组 `tint_a`、`tint_b` 是正视和掠射颜色，`limit_a`、`limit_b` 约束第一道遮罩内的颜色上限。`aperture_origin`、`offset_a`、`offset_b` 是骨骼局部空间的三元素坐标与偏移。`diameter_a`、`diameter_b` 使用单元素数组，求交计算按原程序将直径下限设为 0.01。可以核对 `bf_gbuffer_2` 的 Alpha 字节 131 和红、蓝通道的遮罩结果。

人物透明面罩 `bf.visor` 与不透明面罩 `bf.opaque_visor` 的参数按各自的原始绑定重新准备。不透明面罩不含 `transmission_color`、`transmission_mix` 和 `base_opacity`。它使用 `t33` 污渍调节光滑度，并将 `t32` 的红通道写入 `bf_gbuffer_2` 的蓝通道。颜色使用三元素浮点数组，其余参数使用单元素浮点数组。只覆盖要更改的字段。

| 参数 | 含义 |
|---|---|
| `color_a`、`color_b`、`grazing_color` | 渐变的两种底色与掠射角颜色 |
| `boundary_b`、`boundary_a` | 两个纵向边界，实际坐标为 1 减参数值 |
| `weight_b`、`weight_a` | 在上述边界间插值的混合权重，边界重合时采用 `weight_b` |
| `transmission_color`、`transmission_mix` | 透射色及其向标量渐变权重的混合比例 |
| `grime_uv_scale`、`grime_strength`、`base_opacity` | 污渍 UV 倍率、采样强度与基础不透明度。污渍同时影响粗糙度和不透明度 |

带标记的透明面罩 `bf.marked_visor` 沿用上表的参数。使用 `lit` 检查标记和图案，`base_color` 只显示面罩底色。用 `effect_time_seconds` 选择采样时刻。

| 参数 | 含义 |
|---|---|
| `marking_color`、`pattern_color` | 静态标记和动态图案的 RGB 颜色 |
| `pattern_enabled` | 数组采样开关，零关闭，非零启用 |
| `region_rg`、`region_ba` | 两组采样矩形，依次为起点 U、V 和宽、高 |
| `rate_rg`、`rate_ba`、`parallax` | 两组图案各自的时间倍率与共用视差倍率 |
| `fade_start`、`fade_end`、`shift_start`、`shift_end` | 由视向与法线点积绝对值驱动的淡入和通道切换区间 |

BF 四权重、四组 UV 分层表面 `bf.skin_uv4` 与 `bf.skin_compact_uv4` 支持 `"surface_layer_enabled": {"type":"u32","values":[1]}` 启用附加层。启用后，`surface_layer_uv4` 的无符号值为零时用世界 XZ 采样局部表面和高度曲线，非零时用第四组 UV。权重图始终取第四组 UV。`surface_normal_scale` 接受单个浮点数组，如 `[0.0]`。比较同机位的 `bf_gbuffer_0`、`bf_gbuffer_1`、`bf_gbuffer_2` 和 `bf_gbuffer_4` 可区分法线、底色及属性变化。附加层的实际贡献还取决于原始权重图、高度和坡度参数。

分层材质支持 `detail_normal_scale`、`detail_scalar_scale`，布料支持 `scalar_scale`、`ripple_strength`、`phase_scale`。这些参数各为一个有限浮点数。BF 车身 `bf.vehicle_body` 与旋翼叶片 `bf.blade` 的 `detail_uv_scale` 接受两个有限浮点数，分别控制细节 UV 的两个轴。座舱透明层 `bf.canopy` 的 `grime_uv_scale` 接受单元素浮点数组，如 `[6.0]`，同时缩放污垢和水滴 UV。提供方按完整身份重新绑定表面常量。没有启用相应细节层时，修改倍率可能不改变输出。布料的裁剪、深度与阴影仍使用各自原始输入。示例中的键只适用于包含该条目的文档。

```json
{
  "material_overrides": {
    "identity": {"provider": "native", "game": "frostbite", "build": "toc-bundle-1"},
    "materials": {"0x3ccc112e7c06fbac": {"scalar_scale": [0.5]}}
  }
}
```

`bf_surface_stencil` 按视口尺寸输出不透明表面绘制结束时的 R8_UINT 模板值，与 `bf_surface_depth` 同步。按位与 0x08 可查看前景像素范围。光栅程序自身的模板参考值来自共享排列，和逐对象前景位按位或后再受模板写掩码限制。例如程序写 0x04，前景对象的对应像素可读到 0x0C。此时不能用等于 0x08 判断前景。该附件不受近层投影边界和光照强度影响。旧预览归档没有程序模板字节，需要从原始资产重新执行 `preview-read`。

阴影捕获要求单个方向光，即使 PNG 选择了底色等观察模式。`bf_shadow_depth` 保存主观察方向光深度。地图为 3072×3072 D32，独立模型为 1024×1024 D16。两者均为反向 Z，采样后按 R32_SFLOAT 保存，未覆盖位置为零。`bf_sun_visibility` 按视口尺寸保存过滤结果。PCSS 使用 R8G8_UNORM，R 为可见度，G 为自动透射响应。其余路径使用 R32_SFLOAT 保存可见度。可见度范围为 [0,1]，背景为 1，完全遮挡为 0。地图的 `bf_shadow_depth` 为最外层，`bf_shadow_near_depth` 和 `bf_shadow_middle_depth` 分别读取近层和中层，各为 3072×3072。反射盒全域阴影不写入这些附件。PCSS 远、中层按边界权重合成，仅在模板位 0x08 置位时与近层取最小值。近层深度图有内容不代表像素通过了模板判定。其余路径按各自的投影和滤波边界选择层。

带 ThermalEffect 程序的弹壳可请求 `bf_shell_thermal`。该附件按原始程序输出单通道无符号整数，格式为 `VK_FORMAT_R8_UINT`，每像素一个字节，背景清零。它有独立的深度缓冲，使用普通视图的相机和同一批存活粒子。数值表示原始附件内容，不能直接换算成摄氏温度。未绑定对应程序时不生成该附件。

地图有已支持的直接根发射器时，`bf_particle_data` 读回入选实例的 GPU 存储区。报告中的 `bf_world_spawn_sources`、`bf_world_simulation_sources` 分别表示生成与模拟的实例数，对应的 `bf_world_spawn_slots`、`bf_world_simulation_slots` 为本次调度请求处理的槽数。`bf_world_spawn_bytes` 为当前档位占用的总容量。60、64、80、100 字节记录仅完成生成。72 字节记录的前三组 float4 含基向量，第四组为位置和寿命，最后 8 字节是四个半精度属性。调度数不能代替粒子数据读回或像素验收。

独立网格碎片可请求 `bf_particle_data`，读回生成和模拟之后的 GPU 粒子缓冲。缓冲按各档所需的最大总字节数分配。按当前档位、成员顺序、起始字节和环形存活区间解释，不能把未使用的槽位或末尾空间计入存活数。按计算程序区分 88、100、156 和 164 字节四种步长。100 字节布局在偏移 88、92、96 各存一个 float32，分别为起始比例和两个图集维度。绘制程序使用自己的常量和槽号计算 UV，不能用这三个值推断绘制格子。每槽前四行是小端 float4。前三行的 xyz 为变换轴，w 依次为速度分量。第四行的 xyz 为位置，w 为剩余寿命（秒）。偏移 64 的四个半精度数记录旋转轴和角速度。156 和 164 字节布局在偏移 72 连续保存八个半精度三维碰撞点，120 起为半精度的最小点、最大点、半径相关的两个标量，136 起为三个 float32 表示的接触点，148 起为半精度法线与停止标记。164 字节弹壳另在偏移 156、160 保存两个 float32，分别表示重新发射的状态和生成时的近眼标记。结合 `bf_prepass_depth`、`bf_gbuffer_0` 与 `bf_velocity` 核对实际像素覆盖。固定 `effect_time_seconds` 且 `bf_history_step_seconds` 为零时，时间未变的提交复用同一份粒子状态。发射计数不足一组时可出现尚无实例的空帧。

只有实际绑定风场缓冲的绘制才会创建 `bf_mesh_wind`。每槽 64 字节，按两套积分各自的当前行、上一帧行排列，每行四个小端 float。零号槽保留静风。动态路径按完整实例记录去重，从 1 开始分配，表面、运动、预深度和阴影共享索引。首次提交和时间回退时由 `MeshWindClear` 清零。纯静风捕获只能验证初始化。

动态路径可以另外指定以下两项，均由 GPU 从积分所用绑定读出。

- `bf_mesh_wind_input` 为 t0 实例表，第 i 条对应输出槽 i+1。每条 64 字节，依次为上一位置与原始整数字段、当前位置与指数、两组积分参数。
- `bf_mesh_wind_parameters` 为 b0 的四行常量，共 64 字节。首行前三项是当前时间、积分步长、上次有效步长的倒数。原生 CPU 连续写入方向的起点为字节 40，当前程序从字节 48 读取三分量。保留这个偏差，尚未确认其他运行时分支是否会重排方向。

时间取自 `effect_time_seconds`，首次从零计时，每次提交最多积分一步，步长上限 0.033 秒。相同时间不推进历史。单帧捕获不会从零逐帧预热到指定时刻。

分块数据可额外选择以下三个缓冲。只请求这些缓冲时不要求灯光。RT2 的 Alpha 按字节取低四位，背景清为 15。分类程序按 8×8 像素归并，超出视口的线程贡献零。仅背景的块不进入普通光照列表，混合块可以同时出现在多个类别中。

| 资源 | 小端 uint32 布局 |
| --- | --- |
| `bf_tile_masks` | 块按行排列，每块一字，类别 k 对应位 k |
| `bf_tile_dispatch` | 每 65535 块一页，每页按类别 0 至 7 分别存 (X, 1, 1, 0)，X 为该页该类别的实际块数 |
| `bf_tile_grid` | 每类预留整幅块数，页内从对应起点紧密写入 X 个坐标。高 16 位为块 x，低 16 位为块 y。尾部填 0xffffffff |

原子分配不保证坐标顺序，核对时按页和类别比较集合。分派参数和列表复用相同的页号，块索引超过 Vulkan 单次 X 分派的保底上限时分开录制。

单个方向光下，还可以在上面的 `resources` 中加入 `bf_sun_diffuse_term` 和 `bf_sun_specular_term`，或只选择其中一项。两者为 R32G32B32A32_SFLOAT，RGB 分别保留方向光的漫反射和镜面计算中间值，Alpha 在表面为 1，背景为 0。可用 `"lights":[{"kind":"directional","sun":true,"direction":[0,-1,0],"radiance":[3,3,3]}]` 显式指定光线传播方向与线性辐亮度。请求这些分量时灯数或类型不符会返回 `bf_directional_required`。

这些中间值包含方向光可见度、入射余弦与光源辐亮度。漫反射项尚未乘底色，镜面项已包含法线入射反射率产生的菲涅耳响应。两项均未经过后续的辅助通道衰减、布料透射合成、能量补偿、逆 π 缩放或曝光。PNG 仍显示所选材质观察模式。

还可以按需选择以下资源。

| 资源 | 格式 | 核对内容 |
| --- | --- | --- |
| `bf_preintegrated_fg` | 128×128 RGBA16F | 每像素 4096 个样本。RG 为两个镜面积分，B 为漫反射积分，A 为球冠积分。单独观察此表时可切换底色模式，不依赖灯组 |
| `bf_sun_specular` | RGBA32F | 已乘 RT4.z 低字节衰减、镜面倍率、预积分能量补偿和逆 π 的方向光镜面项 |
| `bf_punctual_light` | RGBA32F | 无宽度点灯与聚光灯的直接贡献，包含已绑定的 IES 光型，Alpha 表示几何覆盖 |
| `bf_area_spot_light` | RGBA32F | 有限宽度聚光灯的椭圆积分直接贡献，Alpha 表示几何覆盖 |
| `bf_rectangular_light` | RGBA32F | 矩形灯经两层 LTC 矩阵求得的直接贡献，Alpha 表示几何覆盖 |
| `bf_direct_light` | RGBA32F | 方向光与地图点灯、聚光灯、矩形灯合成。地图源灯已乘场景倍率，RGB 尚未应用显示曝光补偿，Alpha 为几何覆盖标志 |
| `bf_sss_diffuse` | B10G11R11 UFLOAT PACK32 | 类别 2 和 6 滤波前的漫反射、透射及材质项。启用散射的配置推迟到底色回乘阶段才应用漫反射颜色。五项散射附件都需要面部或响应型人物材质，并绑定启用散射的视觉环境 |
| `bf_sss_specular` | RGBA32F | 不参与卷积的方向光和局部灯光镜面项之和 |
| `bf_sss_first` | B10G11R11 UFLOAT PACK32 | 首轮滤波结果，未通过半径阈值的像素保留量化后的输入 |
| `bf_sss_original` | B10G11R11 UFLOAT PACK32 | 首轮同时保存的原色，次轮按散射配置回注。低 11 位为红，中间 11 位为绿，高 10 位为蓝 |
| `bf_sss_second` | B10G11R11 UFLOAT PACK32 | 次轮滤波后经底色调制的散射贡献，未加高光。非散射像素清零 |
| `bf_tile_lighting` | 散射开启时 B10G11R11 UFLOAT PACK32，关闭时 RGBA32F | 启用散射时类别 2 和 6 在已量化的保留高光上叠加次轮散射贡献。独立读回的第二目标已单独量化，直接相加不能逐位重建混合结果。其他情况下为直接光照与材质间接光分量之和，存在探针时使用合成后的辐照度。Lit PNG 另经半浮点 HDR 附件、透明合成和 BF 的 SDR 合成 |
| `bf_normal_basis` | R32F | 贴花前 RT0 解出的主轴编号除以 6。编号按正负 X、正负 Y、正负 Z 的顺序从 0 到 5 |
| `bf_linear_normal` | RGBA32F | 贴花前解码的法线乘 0.5 再加 0.5，Alpha 为 1。按几何覆盖排除清屏值 |
| `bf_reflection_kernel` | RGBA32F | 32×5。每行是对应镜面级别的局部反射方向与按立体角估计的基础采样级别。 |
| `bf_reflection_tail` | RGBA16F | 85×6。卷积源从量化的 16 级重新缩小至 8、4、2、1，沿用翻面翻列后的方向。 |
| `bf_box_influence` | RGBA32F | 对当前深度处的全部已放置局部反射盒计算几何衰减。依次为最大权重、正权重盒数、最大项的场景序号（从 1 起，同权取首项）、其模式（空烘焙引用转为静态）。无命中写零。尚未计入运行时筛选、强度、立方图和遮挡。 |
| `bf_box_camera` | RGBA32F | 与 `bf_box_influence` 最大项对应的六面捕获参数。RGB 为世界空间眼点，A 为远裁剪距离。无命中写零。只描述该盒的相机，不表明已分配捕获槽。 |
| `bf_box_priority` | RGBA32F | 32×1，当前视角的静态候选表。依次为场景盒序号（从 1 起）、刷新分值、选槽分值、通过门限后的视角覆盖率。空项全零。有序号但覆盖率为零的记录仍是候选。 |
| `bf_box_residency` | RGBA32F | 32×1，按着色顺序列出场景盒序号（从 1 起）、图集槽号（从 0 起）、着色优先级和本帧是否填入。空项全零。需要 BF 全景和已放置的静态盒。 |
| `bf_box_depth` | R32F | 256×1536，本帧填入项（无更新时取首个候选）的六张 256×256 相机预通道反向深度，自上而下按来源面号 0 至 5 排列。深度为零表示无写入。仅包含有相机预通道的区段。 |
| `bf_box_surface_depth` | R32F | 同一组六面在不透明表面和贴花之后的反向深度。 |
| `bf_box_gbuffer_0` 至 `bf_box_gbuffer_5` | RGBA32F | 与六面深度相同的排列。按各附件的采样视图读取，RT1 的 RGB 已从 sRGB 解码，RT4 和 RT5 的无符号半字转为精确浮点整数。RT3 为光照合成前的辐射输入。 |
| `bf_box_coverage` | R32F | 六面表面深度对应的静态捕获覆盖率。按来源的天空开关、近远面与统一或分轴距离计算，未叠加体积介质。 |
| `bf_box_tile_lighting` | RGBA32F | 六个面分别执行分块着色，RGB 使用工作台场景的光照单位，A 表示写入。 |
| `bf_box_post` | RGBA32F | 无体积介质的静态分支。RGB 转入局部曝光并预乘覆盖率，A 为覆盖率。盒体要求覆盖天空背景时需要启用 BF 全景。 |
| `bf_box_cube` | RGBA32F | 2032×258。与六面深度对应的局部盒，每面 43 行，按 +X、−X、+Y、−Y、+Z、−Z 排列。面内从 256² 到 4² 七级连续存储，RGB 为局部曝光下的预乘镜面光，A 为滤波后的覆盖率。与 `bf_box_post` 的支持范围一致。 |
| `bf_box_sh` | R32F | 9×2。首行是从局部卷积第 3 级投影的九项亮度球谐系数，次行是按默认模式去振铃、除以局部曝光后的系数。 |
| `bf_box_specular` | RGBA32F | 主视图中全部驻留静态盒合成的镜面光，含表面响应、遮蔽、曝光与能量补偿。A 为主层消耗的覆盖率，双层皮肤取合并值。需要 BF 全景和已放置的盒体。 |
| `bf_sky_specular` | RGBA32F | 扣除局部盒覆盖后剩余的天空镜面光，已应用响应、遮蔽和曝光。W 为参与分块光照的有效像素标记。需要启用 BF 全景。 |
| `bf_reflection_cube` | RGBA16F | 1365×96。每面 16 行，按 +X、−X、+Y、−Y、+Z、−Z 排列。面内按 128、64、32、16、8、4 紧排，含局部曝光，W 保留为零。 |
| `bf_sky_cube` | RGBA16F | 128×1023。六面顺序同下，每面按边长 128、64、32、16、8 顺序占 21824 个像素，逐行紧排。默认探针从首级取样。 |
| `bf_distant_fp16` | RGBA16F | 341×6，按边长 16、8、4、2、1 排列的 GI 读回存储。面序为 −X、+X、+Y、−Y、+Z、−Z，每级保留原始光栅列序。W 保留为零。 |
| `bf_distant_sky` | RGBA32F | 开启地图静态全景天空时可用。341×6 调色前远景 RGB，W 按读回指令置为 1。每行按 +X、−X、+Y、−Y、+Z、−Z 排列中的一面，行内从列 0、256、320、336、340 起分别是 16、8、4、2、1 边长的逐行数据。见[天空采样](rendering.md#bf-静态全景天空) |
| `bf_distant_lighting` | RGBA32F | 与 `bf_distant_sky` 布局一致，额外要求同一配置的静态 GI 设置。逐方向调色并按原始开关替换下半球，调色结果仅发布 RGB，W 保留为零。 |
| `bf_environment_input` | RGBA32F | 2728×1。静态 GI 首次输入，列 0、2048、2560、2688、2720 对应起始边长 16、8、4、2、1。每段按级、面、行、列排列，末两项为六面平均和保留零值。W 表示与初始零缓存的 RGB 平均绝对差及其逐级均值。 |
| `bf_grid_transfer` | RGBA32F | 网格实际探针、虚拟点和接缝的四组系数。每个 8³ 砖占两行，每行 256 个位置，X 最快。每点连续四个像素，依次为红、绿、蓝和外部项各自的四个基函数。未写位置为零。 |
| `bf_resolved_radiance` | RGBA16F | 分块光照读取的间接光输入。原始 RT3.rgb 加当前探针光照乘 RT3.a，输出 Alpha 为零。地图需要有效全景与探针。 |
| `bf_grid_irradiance` | RGBA32F | 各网格层按读取顺序纵向排列，每层一个视口高度。RGB 为网格光照，W 为网格命中标志。 |
| `bf_probe_irradiance` | RGBA32F | 与网格光照相同的层布局。密集体积归一化后由当前网格补余，再补天空默认探针。W 是补默认项前的权重，−1 表示密集体积缺少所需系数。 |
| `bf_dense_irradiance` | RGBA32F | 视口大小。原始深度和 RT4 驱动的密集体积与静态默认探针照度，RGB 已乘场景曝光，W 为密集权重。未解析的有效采样写 (0,0,0,−1)，背景清零。仅用于单独核对密集分支。 |
| `bf_default_probe` | RGBA32F | 9×1。远景 FP16 立方图经 4096 个采样方向投影的二阶球谐系数。前三个分量来自天空，W 来自常量 1。四系数排列仅用前四项。 |
| `bf_probe_coefficients` | RGBA32F | 与 `bf_probe_transfer` 使用相同层布局，按 GEPI 映射重排。每个位置连续四像素对应常量、X、Y、Z，方向项的 RGB 乘二，W 来自 GEPI。需外部系数、无有效输入以及填充区域清零。 |
| `bf_probe_transfer` | RGBA32F | Enlighten GESH 四系数静态解，含已解的太阳一次反射和远景输入。宽 1024，初始启用层按优先级降序排列，每层另起一行，层高为位置数除以 256 向上取整。层内位置 i 位于 (4×(i%256), i/256 向下取整)。前三像素分别为 RGB 的常量、X、Y、Z 系数。第四像素 X=1 表示有效，零列行、依赖未解行及填充区为零。 |
| `bf_static_transfer` | RGBA32F | 静态太阳一次反射与远景输入的 GESG 传输结果，未乘灯图输出增益。按 `bf_static_transfer` 诊断中的图集序号纵向排列，左对齐。W 为 1 的像素来自实际求解行，空白区为零。 |
| `bf_static_irradiance` | RGBA16F | 与 `bf_static_transfer` 同坐标，按各层声明的 FP16 增益缩放，非负值在中点向上取整并限制到 65504。W 为零。 |
| `bf_direction_centers` | RGBA32F | 与静态光照图同层序的半分辨率方向中心。RGB 为方向编码，W 为按原始法线校正的分母。未写入中心全零。 |
| `bf_ocean_shore` | RGBA32F | 在未位移网格上插值地形高度、顶点 Y 减地形高度、岸线遮罩和覆盖标记。背景清零。地形高度使用固定驻留的主高度叶页，未模拟游戏逐帧流送。 |
| `bf_ocean_wave_mask` | R32F | 以未位移网格输出顶点程序读取的粗级波浪遮罩。按整数页表取得常量或采样 R8 纹理数组。背景为零，可用 `bf_ocean_base_coverage` 判断覆盖。仅接受叶节点都有可核对数据的树。 |
| `bf_ocean_overlap` | RGBA32F | 以未位移网格光栅化重叠波，RGB 为应用旋转、剪切、缩放后且未乘岸线遮罩的 XYZ 位移，覆盖处 A 为 1。要求原生开关开启、槽 0 可执行且顶点程序和波浪采样器已核验。无需读取高度图。 |
| `bf_ocean_cascade_slopes` | RGBA32F | 在位移后海面上插值位移前的 XZ，以四倍各向异性过滤采样各级法线图。RG 为槽 0、重叠层与槽 1 的坡度和，BA 为槽 3 与槽 2 的坡度和。未叠加距离衰减、交互位移和细节法线。要求来源的混合水体顶点、像素程序及采样器匹配，需重新读取场景。 |
| `bf_ocean_cascade_surface` | RGBA32F | RG 为高低频坡度按材质距离区间分别缩放后的和，低频另乘岸线遮罩的补值。BA 为槽 0、1 的泡沫乘遮罩补值和各自增益。 |
| `bf_ocean_foam_controls` | RGBA32F | 按顺序为噪声驱动的水深阈值、区域图经阈值和增益调整的权重、双相流动噪声与额外尺度调制的权重、破碎纹理红通道。区域增益为零时 G 恒为零。 |
| `bf_ocean_detail_samples` | RGBA32F | RG 为两次移动采样的 XY 平均值，BA 为固定采样的 XY。两组各减 0.5 后乘独立材质增益，尚未合成交互项与最终法线。以上三项需重新读取含海面材质的场景。后两项使用工作台效果时间、视图 LOD 偏移和重复寻址，采样器动态修正取 0。 |
| `bf_ocean_coastal_weights` | RGBA32F | R 为位移前海面高度减地形高度，经三角形插值，可为负。G 为按材质深度区间计算的权重，B 为使用泡沫噪声阈值的深度权重，A 为 B 乘距离增益。要求重新读取同时含粗遮罩、地形高度页与五张材质贴图的场景。此项不含交互波和最终泡沫合成。 |
| `bf_ocean_foam_field` | RGBA32F | 与沿岸权重共用深度和材质。R 为深度混合权重，G 为位移后世界 XZ 的椭圆权重，B 为级联泡沫的距离与深度衰减系数，A 为第三尺度噪声、椭圆和浅水增量相加的结果。A 未饱和，未加入交互项和最终泡沫。 |
| `bf_ocean_foam_sources` | RGBA32F | RG 为第三尺度 t32 的 GB。B 为级联泡沫较大值乘地形附加色 G 和衰减系数，A 为流动项乘两倍地形附加色 B 与材质增益。使用位移后世界 XZ 查组件 5 的原始 BC7 页，需要重新准备带完整页表的混合水面场景。未与交互波合并。 |
| `bf_ocean_normal_roughness` | RGBA32F | 从海面第二字重建朝上的单位法线 XYZ，A 为一减六位光滑度。静态混合排列按分块和双字判断有效性，以下三张解码图在无水面处均为零。 |
| `bf_ocean_linear_color` | RGBA32F | 表面第一字的 sRGB 解码到线性 RGB，A 为高八位除以 255。 |
| `bf_ocean_refraction` | RGBA32F | 无交错视图下的折射方向 XYZ，使用静态配置的折射比。A 为水面和同像素不透明表面在源空间的非负 Y 高差，反向深度为零时仍反投影至远平面。仅当底面高度非有限时记为 −1，并跳过此像素的海面合成。 |
| `bf_ocean_input_hdr` | RGBA16F | 海面折射读取的同帧快照，位于不透明光照与天空之后、海面合成之前。 |
| `bf_ocean_composed_hdr` | RGBA16F | 主视图写入海面后、透明材质之前的场景颜色。只在有完整静态海面、活动探针和全景的场景中可用。可按像素与输入快照和后续的 `bf_scene_hdr` 对比。同时请求太阳高光、太阳漫射、折射坐标、折射颜色、透射颜色、预积分响应或远景采样中的任一项时，由同一片元程序写入这七项和 HDR，需要八个颜色附件。此时仅保留实际合成的像素。单独请求这些分项时使用独立计算着色器，低粗糙度高光和采样边界可能产生浮点差异。 |
| `bf_ocean_refraction_uv` | RGBA32F | 从水面沿折射方向前进，距离取垂直高差与 5 的较小值。RG 为最终采样坐标，B 为选定的反向深度，A 为四邻存在前景而退回原坐标的标记。底面高度非有限或无水面时清零。 |
| `bf_ocean_refracted_hdr` | RGBA32F | 在选定坐标对折射输入做边界钳制、双线性采样。RGB 为采样值，A 为采样有效标记。此图保存合成前的采样值。 |
| `bf_ocean_reflection_fg` | RGBA32F | 用法线与视线点积和粗糙度平方读取本帧的 `bf_preintegrated_fg`。RGB 是查表结果，A 为 G 加上 0.0256 倍的 R 与 G 之差。未包含入射环境光。 |
| `bf_ocean_transmitted_hdr` | RGBA32F | 静态排列下从折射采样位置和深度反投影到底面。A 为该点到水面点的距离，RGB 为折射颜色乘以按此距离衰减的透射率。反投影无效时全零。未加入入射光、反射或最终混合。 |
| `bf_ocean_sky_sample` | RGBA32F | 使用当前远景全景卷积的第一个立方图，以反射方向、法线和粗糙度选择采样方向与级别。RGB 为曝光前的远景采样值，A 为视角响应。需启用全景，未包含屏幕反射或光照混合。 |
| `bf_ocean_sun_specular` | RGBA32F | 两项太阳输出均需方向光。静态室外阴影下的太阳圆盘高光，A 为 3×3 比较核的可见度。使用工作台方向光正交投影，未叠加远景缓存或云影。 |
| `bf_ocean_sun_diffuse` | RGBA32F | 太阳漫射项乘以海面散射相函数，A 为相函数。未叠加探针或折射输入颜色。 |
| `bf_ocean_probe` | RGBA32F | 以未沿法线偏移的海面位置读取密集体积、活动网格和默认探针的零阶 RGB。A 为体积和网格合计权重，−1 表示所需传输输入不完整。要求启用全景并存在活动探针。 |
| `bf_ocean_tiles` | R32_UINT | 每 32×16 像素输出一个掩码，低八位按行对应 4×2 个 8×8 区域。区域内有任一像素的表面第一字非零即置位，视口外不贡献。 |
| `bf_ocean_surface_words` | RG32_UINT | 混合水面静态排列的两个整数。第一个字从低位起为 sRGB 和线性密度各 8 位，第二个字从低位起为 X、Z 方向各 10 位，光滑度 6 位和固定的 63。对不透明视图深度的副本做反向深度测试，未覆盖和被遮挡处清零。只用于无交互模拟、波实体和裁剪体积的路径，未合成到场景颜色。 |
| `bf_ocean_shore_wave` | RGBA32F | 对作者启用的每个级联采样，将槽 0 和 1 乘以一减岸线遮罩后与槽 2 和 3 合并。以位移后的网格独立光栅化，RGB 为源空间位置，A 为岸线遮罩，背景全零。开启重叠层时按旋转、剪切和缩放重采样槽 0，逆变换水平位移，独立缩放高度，再乘以一减岸线遮罩。根据实际顶点程序使用主高度树推导的岸线遮罩或粗级波浪遮罩。两类页表各自校验，缺页时返回不支持。按不透明深度剔除遮挡。未叠加交互模拟或波浪实体，未应用材质或像素丢弃。要求所有启用槽都有可执行的频谱。 |
| `bf_ocean_boundary` | 2049 × uint | 从扫描桶生成近裁面水线。两侧均有数据时按整数横坐标插值，只有一侧时按纵坐标选择 0 或 65535。有效值除以 65535 再映射到 [−1,1]，单位为近裁面半对角线。双侧均空时，正负票总和达到像素数的 2% 向下取整才比较票数比率。先检查正票除以负票加五是否大于 1.2，命中取 65535，反向命中取 0。其他情况按无历史路径选择，眼坐标 Y 小于零时取 65535，否则取 0。插值乘积超出有符号 32 位范围时标记 0xfffffffe，不参与有效高度统计。 |
| `bf_ocean_screen_distance` | RGBA32F | 按像素中心反投影到近裁面。R 为沿平面上轴到水线的有符号距离，G 为距离小于等于零的遮罩，B 为插值水线相对平面中心的高度，R 和 B 使用场景长度单位。A 表示两个边界输入所在插值段均完整。任一样本缺失时输出 (0,0,0,0)。同一端点对的其他样本若发生有符号溢出，保留当前点可计算的 RGB 供排查，A 也为零。透明和扭曲阶段只使用 A 为一的像素。原生消费者识别的 0xffffcdcd 单独对应距离零，不能由工作台缺失标记推断。负高度视口的顶边对应裁剪坐标 Y=+1。水线屏幕材质自动请求此项，再分别应用透明与折射常量。预览两阶段均使用不透明场景深度、材质实例基础值、单位曝光与可见度，未接入动态覆盖、前景与大气。 |
| `bf_ocean_height_buckets` | 2048 × uint2 | 从非空水面整数对应的反向深度中，提取严格大于 0.97 的局部峰值，在相机近裁面投影并向两侧填充空桶。每个字高 16 位是横坐标，低 16 位是纵坐标。第一字向右查找最小值，缺失为 0xffffffff。第二字向左查找最大值，缺失为零。组内邻点要求整数表面有效，跨 8×8 组的邻点直接取深度。扫描桶不能直接用作 2049 项水线。 |
| `bf_ocean_side_counts` | 3 × uint | 顺序为正票、负票和边界点数。仅无边界且未观察到其他组边界的 8×8 组投票。解码 XZ 各 10 位，重建朝上法线，与眼到采样点的单位向量点乘，大于 0.00001 投正票，小于 −0.00001 投负票。有边界时票数可能随调度变化。 |
| `bf_ocean_depth` | R32F | 读取位移后海洋网格的反向深度。启用整数表面或水线时取自整数目标的同一次绘制，单独请求时只需位移网格。继承不透明场景深度，不做线性化。非零值可能来自陆地，判断水面覆盖需检查 `bf_ocean_surface_words`。 |
| `bf_ocean_base_coverage` | R32F | 用当前相机独立光栅化位移前的海洋块，清零背景，像素值减一为 `bf_ocean_instances` 的行号。包含远景四边，使用自身的反向深度，不与场景深度合并。用于定位网格覆盖和接缝，未应用波浪、岸线裁剪或水体材质。 |
| `bf_ocean_instances` | 4096 × float4 | 可见叶的源空间中心 XYZ 和边长。边长为零表示未使用。只接受单个无附加裁剪区域、无排除盒的模式 0 水体。预览以视口高度和透视投影纵向倍率控制细分，用六个视锥面和初始水平包围盒裁剪，未接遮挡和逐帧位移范围反馈。 |
| `bf_ocean_index_offsets` | 4096 × uint32 | 与实例同序的起始索引，单位为索引项。远景为 38400，普通块的偏移可以为零。需配合实例边长判断有效范围。这两项用于检查分块和拼接，不能证明水面已绘制。 |
| `bf_ocean_patch_positions` | 38430 × float4 | 按原生索引顺序展开的单位块三角形顶点，未应用实例变换或位移。前 25 组各 1536 点，保留末尾退化三角形。第 38400 项起为远景面及其四边。输入缓冲区为 293 个 float4 顶点和 38430 个 uint32 索引，在清单的 `prepared_input_resources` 中可核对两张表的初始摘要。需从来源重新生成含海洋网格的场景文档。 |
| `bf_ocean_displacement_0` 至 `bf_ocean_displacement_3` | RGBA16F | 按独立名称请求已连接且作者启用的海洋槽。XYZ 为色散、两轴逆变换与符号合并后的位移，W 为零，边长随级联。使用预览材质时钟，未应用游戏实例属性覆盖、水平缩放或水面着色。仅支持单一来源、5 或 9 点曲线和 16 至 512 的二次幂边长。须从原始场景重新生成带初始谱的文档，缺槽或同槽多水体时报告原因。 |
| `bf_ocean_displacement_mips_0` 至 `bf_ocean_displacement_mips_3` | 每项四个半精度浮点数 | 从用于顶点采样的纹理读回全部级。按 N×N、N/2×N/2 直至 2×2 连续排列，各级按行排列，无填充。每批最多生成四级，批内保留浮点中间值，跨批读回半精度值。 |
| `bf_ocean_vertex_wave_0` 至 `bf_ocean_vertex_wave_3` | RGBA32F | 以未位移网格投影，RGB 为顶点阶段采样并应用该槽 XYZ 系数后的位移插值，A 为覆盖标记。要求场景含已核对的混合水体顶点程序与 s2 采样器。需从原始场景重新生成带水面原点和位移系数的文档。未应用岸线权重、重叠、交互波及最终位置变换。 |
| `bf_ocean_max_displacement_0` 至 `bf_ocean_max_displacement_3` | 每槽一个 float4 | 对当前槽合并后的位移纹理逐分量取绝对值最大值。未乘实体的位移系数。该值用于检查波幅范围，尚未反馈到后续视图裁剪。 |
| `bf_ocean_differential_mips_0` 至 `bf_ocean_differential_mips_3` | RGBA8 UNORM | 各槽法线、泡沫与波厚图，从 N×N 到 2×2 按级连续排列，每像素四字节。每批最多生成四级，批内保留未量化的浮点中间值，跨批读取上一批末级的 RGBA8 值。 |
| `bf_ocean_differential_0` 至 `bf_ocean_differential_3` | RGBA8 UNORM | 由同槽位移生成。R 为滤波泡沫，GB 为法线 XZ 乘 0.5 加 0.5，A 为滤波波厚，未启用波厚时为 1。需从来源重新读取含差分参数的场景。预览在首帧或时间倒退时从零历史开始，按 `effect_time_seconds` 与零点或上次提交时刻之差衰减，不补算中间帧。为避免跨组读写竞争，更新和邻域滤波分两次调度，滤波总是读取更新后的值。 |
| `bf_static_direction` | RGBA8 | 将方向中心按原始邻域掩码展开至照度图尺寸。空洞保持清零，未从照度图推断有效性。 |
| `bf_scene_hdr` | RGBA16F | BF 合成前的场景颜色附件，包含透明绘制和当前地图的场景曝光。预览补偿 `exposure`、场景调色和 SDR 显示映射均在此后应用。材质检查时此处读到所选检查视图 |

BF 的 `probe_lighting` 按最后一帧的主视图报告。分块光照的 `dense_volume` 表示启用密集探针，`grid_slices` 是接入的网格切片数，`active_grid_slice` 为从零起的活动切片，未使用网格时为空。计算着色器路径不增加 FF 的查询和绘制计数。读取 `bf_probe_irradiance` 时，活动切片从第 `active_grid_slice × height` 行开始。

`reflection_candidates` 是参与选槽的静态候选数（最多 32），`resident_reflections` 是当前帧驻留数，`updated_reflection` 是新填入的场景盒编号（从 1 起），无更新时为空。驻留不保证可见表面落在盒内。核对 `bf_box_influence` 的几何覆盖和 `bf_box_residency` 的槽位后，再用 `bf_box_specular` 判断实际光照贡献。

清单中的 `visible_meshes` 和 `contributors` 对应实际录制时可见的网格和材质。核对像素时还需检查裁剪、深度和附件值。静态输入摘要包括对应绘制引用的原始软件顶点流、实例与变换缓冲。动态 BF 视图、方向光和风场专用缓冲尚未进入摘要，通用帧矩阵和光源由捕获报告另行记录。

### Lit 模式下的材质输出

可在捕获设置中加入以下字段。

```json
{"raw_outputs":{"identity":{"provider":"<ID>","game":"<ID>","build":"<ID>"},"owner_material":"<逻辑键>","resources":["<已声明资源>"],"scene_sample_depth":false,"max_bytes":536870912}}
```

指定 `only_material` 时，捕获与离线渲染都从保留几何的放置包围盒推导默认中心和半径。显式提供的中心或半径分别覆盖对应的自动值。

BF 的相机深度区段可能使用不同的材质键。隔离需要独立深度的表面时，管线核对放置、LOD 和按索引展开的三角形位置。允许重排三角形或循环移动起始顶点，绕序、重复次数和位置必须完全一致。若同槽静态深度的索引更少且表面无顶点变形，比较时排除两个角位置完全相同的零面积面。这处理了深度侧合并接缝顶点后被网格读取器移除的重复索引。两侧仍须有非空且完全相同的有效面集合，实际绘制沿用各自的索引。有原生变体绑定时，还核对网格、表行、原始槽与选择来源。若相机深度跨槽合并，部件矩阵路径还要核对逐顶点部件号和矩阵表。使用可见位的部件深度按每个角的部件号和对应可见位匹配。只有未选表面引用的全部部件都与候选深度互斥，才可整段排除该表面。四权重蒙皮的合并深度还要核对半精度局部位置、权重、骨骼矩阵和动画绑定关节。装备根下可有多组附件，未选区段只有与候选深度没有共同蒙皮点时才整体排除。所有跨槽合并都要求同来源全部相关表面的有向三角形及重复次数与深度区段完全一致，且选中和未选中表面没有重叠的同向面。只在请求副本中保留选中表面对应的原深度索引。只有唯一匹配的深度区段随表面保留。无法匹配时仍需满足 BF 的深度输入要求。

同一逻辑键对应多个保留来源材质时，可在 `raw_outputs` 中指定 `owner_source_asset`，以报告中的来源资产 ID 和逻辑键共同选择 owner，并保留完整场景。也可用 `only_material` 选择报告中的材质 ID 并隔离其几何；raw owner 仍须匹配该材质的逻辑键、来源选择和完整 identity。省略来源选择时仍要求逻辑键唯一。

仅接受本帧已启用、实际写入的 preparation 输出和可选样本深度。当 `resources` 为空且 `scene_sample_depth` 为 true 时，从正常帧计划单独读回原不透明样本深度。身份与已绘制材质的来源核验仍生效。声明了 `path_screen` 的路径处理还可选择实际 `path_samples`、`path_depth` 和按 `accumulation.targets` 顺序编号的 `path_target_0` 等附件；不创建替代输入。路径 raw 记录最后一个完整样本 / record 的载荷，不是所有路径样本的分层历史；历史完成数与本帧 `frame_sequence` 分别记录。

前向原生 Lit 可在 `raw_outputs.resources` 选择 `map_weather_depth`，读取本帧生成的地图天气深度图层。单独选择该资源时，使用场景的身份即可，无需指定 `owner_material`；预算计入全部分层。原始输出为 `VK_FORMAT_R32_SFLOAT`，层按从粗到细排列，纹素以 World 高度区间归一化。该图层可用于核对遮挡源、级联位置及深度值。

延迟原生 Lit 可单独选择本帧生成的 `receiver_source_material`、`receiver_color_overlay`、`receiver_metalness_overlay`、`receiver_smoothness_overlay` 和 `receiver_normal_overlay`。这些图像使用 `VK_FORMAT_R16G16B16A16_SFLOAT`，只需要场景身份。源材质的 RGB 是底色，A 是金属度，负值表示该像素没有准备这些原始输入。各覆层的 A 是已累积的覆盖率。

已启用 FF24 水面矩阴影的前向 Lit 捕获可选择 `map_water_sun_moments`，读取本帧实际绑定的四层 `VK_FORMAT_R16G16B16A16_UNORM` 编码矩，按源级联 2 至 5 排列。使用场景身份即可，无需指定 `owner_material`。选择帧间更新时，这些矩取自最后一次更新的帧。

资源最多 16 项。除上述 BF 帧附件外，还支持 buffer 及单采样单 mip 的 RG8Unorm / RGBA8Unorm / RGBA16Unorm / R11G11B10Ufloat / R32Float / RGBA16Float / RGBA32Float 二维或二维数组图像。附件按实际 Vulkan 格式原样保存 `.bin`，不转成 RGBA。`max_bytes` 为 1–512 MiB 的读回峰值预算（包含三份带行对齐的载荷）；raw 与性能采样互斥。

PNG 旁新建 `.outputs` 目录，保存 `.bin` 和 manifest，记录描述、摘要、来源及实际完成状态；raw 失败独立报告。上传摘要来自主机输入，不等同显存回读。资源、最终绑定和实例输入的 JSON 摘要使用各自的 `/2` 编码说明，直接编码普通证据记录；程序源码、原始 uniform / 上传字节和 GPU 输出载荷仍按各自声明的字节范围计算摘要。捕获配置保留已验证的原始 UTF-8 JSON 文本；清单的 `capture_settings_digest_format` 明确说明其摘要范围，实际 GPU 帧和灯光输入另行计算摘要。

组合模型的清单按实际索引绘制关联各部件的保留来源，不用首部件收据代替其他部件。`only_material` 的 ID 属于来源材质表；清单中的 render material ID 属于实际绘制，两者通过 `source_materials` 关联。

单图捕获与离线序列共用无窗口提交所有者：上传、帧读回及场景资源保留到真实 fence 退休。同步捕获可显式等待；异步序列通过 SubmissionObserver 恢复，不在帧推进中阻塞等待。原始输出、性能与双视图比较继续记录各自专用步骤。

捕获报告分开记录来源准备、诊断占位槽、上传、CPU 提交 / 等待和 GPU 时间；`diagnostic_materials` 保留原始槽位、材质键、已知原生程序及实际占位原因。离屏结果不含窗口 present。普通桌面继续 GPU 纹理合成，只有显式捕获读回。

在可定位原始材质的网格上，`conversion.materials` 的 `slot` 是网格槽编号，`sourceAsset` 与 `sourceMaterial` 标出所用资产及其来源材质表索引。可与 `material_inputs.materials` 的 `source_asset` 和 `local_material` 核对。隔离捕获仍使用来源材质表中的报告 ID。

前向地图使用原生材质显示时，已核验全部原始技术均混合颜色且只读深度的材质，如果原程序无法执行，其诊断绘制会从该帧的颜色和深度阶段省略。`diagnostic_materials[].diagnostic_draw_omitted` 记录此结果，槽位及原程序失败原因仍可定位。

独立原生材质的 `.qcpv` 文档也可直接用 `preview-capture --document` 捕获材质球。它与桌面复用来源核验、基本体输入限制、实例和图像准备；冻结文档无覆盖时消费已准备的来源值，有覆盖时经提供方重准备。无法准备的原生材质可捕获明确的诊断占位，并在报告中保留失败；不将其算作原生材质成功。该输出是离屏 GPU 结果，不表示桌面窗口 present 或原游戏整帧等价。

设置页只编辑并持久化降噪偏好；无模型或渲染设备时也能选择 OIDN / OptiX，不会主动探测设备。首次实际准备路径追踪降噪时，Render 按当前 Context 缓存能力，再检查实际 GPU 与外部互操作资源。设备替换后使用新缓存。不可用或执行失败不会更改偏好或自动换用其他降噪器，保留未降噪结果；`denoiseStatus` 的 requested / actual / state / error 描述本次执行，空状态表示尚无当前执行报告，前向及延迟模式不据此判为降噪失败。

## 来源尺度与深度

来源单位由格式提供方声明；显示裁剪使用 `near_display = near_clip_meters × source_units_per_meter × display_scale`，不修改资产、骨骼或导出坐标。FF24 / FF25 的原生 CoD 坐标保留英寸约定（每米 `1 / 0.0254` 单位），依据包括 [Activision Caldera 数据说明](https://github.com/Activision/caldera) 的英寸、Z-up 声明，以及 [Blender-CoD 作者的导入/导出单位实现](https://github.com/CoDEmanX/blender-cod/blob/master/io_scene_cod/__init__.py)。Frostbite 静态模型与场景沿用 Frostbite 的一单位一米约定。依据见 [EA 的 Frostbite PBR 课程说明](https://media.contentapi.ea.com/content/dam/eacom/frostbite/files/course-notes-moving-frostbite-to-pbr-v2.pdf)。内置单位球 / 面片明确按米定义。未知单位不默认为米，也不按人物身高推测。

主观察使用 D32 浮点深度与有限 Reversed-Z（近 1、远 0、背景 0）。远裁面按完整场景边界和相机位置计算，不再固定为归一化 1000；缩小显示范围或隔离材质不扩大物理近裁面。前向、延迟、路径追踪及离线图片 / 序列共用投影；主光线使用相同近远裁剪平面，次级及阴影射线保留各自偏移。`view` 捕获报告记录实际物理近裁面、显示近远裁面与深度约定；线性视深度仍为正距离，样本深度的第二通道为 Reversed-Z 设备深度。

Frostbite 提供方按原始地形高度方向和模型空间声明 Y 轴向上。归档 v17 保存该声明，桌面绕转、升降及默认离屏镜头使用相同的竖直轴。缺少该字段的归档继续使用 Z 轴向上缺省镜头。已有显式方向保持源坐标，计算近裁面仍要求已知来源单位或显式补充尺度。

### FF 地形观测

固定相机、无叠加的单帧 Lit 捕获可以省去检查视图绘制。太阳与局部投影都未启用时，保留深度附件清空，跳过模型投影绘制。要核对投影，请明确启用相应光源并检查投影计数。

在支持的地图上，捕获结果的 `terrain_patches` 统计相机裁剪后的块数，预通道与主色共享该列表。`terrain_shadow_patches` 依次列出各太阳级联与已启用锥形灯的块数。它们是提交数量，部分覆盖还会在片元阶段裁切。`terrain_page_side` 为本次选取的高度表单边页数，`terrain_page_layers` 为高度纹理的实际 GPU 数组层数。多页可以沿纵向共用一层，不能据此推算缺页。无地形来源时没有有效相机计数。高度页统计不包含地表颜色与层号页。FF25 地形预览需要重新读取版本 2 的私有载荷。打开地形伴随来源并启用图像解码时会准备本地 VTM 精细页，不再要求开启全量图像。大型地图的读取量与预览归档大小会相应增加。缺页沿父层回退，缺少有效地表时使用中性几何参考。选择 `base_color`、`world_normal`、`roughness`、`ambient_occlusion`、`sun_depth` 或 `sun_visibility` 可分别核对颜色、着色方向、粗糙度、材质遮蔽、投影范围与接收结果。

## 地图特效

以下四项也用于 FF25 独立粒子。通过 `preview-read` 读取粒子目录项，默认使用 `builtin.preview.particle`，再将得到的文档交给 `preview-capture`。无需打开地图或指定 LOD。

|字段|缺省|含义|
|---|---:|---|
|`map_effects`|true|当前视图是否绘制支持的动态特效，不改变静态地图、天气或表面材质|
|`effect_distortion_vectors`|true|FF 普通四边形偏移。允许所有已准入的偏移批次在都提供向量程序时先累加再取色。false 使用各批直接取色。两者都保留偏移，普通颜色批次不变|
|`effect_detail`|3|放置门槛上限，整数 0–3|
|`effect_quality`|3|发射器质量档，整数 0–3，独立于放置门槛|
|`effect_time_seconds`|0|静帧特效采样时刻，有限非负秒数，最大 10⁹。BF 同时用它采样材质时间。序列采用自身帧时间|

FF25 动态印记的 `impact_bindings`、`impact_samples`、`impact_instances` 分别统计视图准备的投影批次、当前投影采样和实际写入的实例。`component_N_marks` 按根组件归属。它们不计入四边形的 `packed`。独立预览使用原点参考面。深色印记可设 `background_rgb` 为灰色，此时应对照无印记帧，不能用非黑像素判断命中。地图只使用实际表面。

独立粒子的 `particles.nonblack_pixels` 统计回读中任一 RGB 通道非零的像素，忽略 alpha 和行尾填充。`component_N_packed` 对应根组件原始序号，`material_N_packed` 对应实际材质索引。只为有提交的项写入这两类计数。直接从目录打开的预览还可带有 `particle_preview` 和图像表索引到原始键的 `particle_image_keys`。它们用于本次检查，不要求归档保存可跳转来源。

FF 偏移批次建图时，`particles.displacement_request` 记录该视图选用的请求 16（向量）或 9（直接取色），`packed_displacement` 是当帧打包的偏移四边形数，已计入 `packed`。纯扭曲在黑底上可以是 `packed_black`。检查可见性时固定相机、光照、曝光与采样时刻，在粒子后方放置带纹理的模型，与停发基线比较，再将模型移到前方核对遮挡。

独立粒子还可指定 `effect_stop_seconds`（从根启动算起的停发秒数，0 至 10⁹）和 `effect_component`（从零开始的根组件编号）。省略时保持发射并显示全部组件。停发保留已出生粒子和原有子实例的更新，子实例遵循各自的停止条件。单独显示只改变输出，出生与存活仍按全系统计数。示例为 1 秒停止发射、1.25 秒查看拖尾。

```json
{"schema":"qcodex.preview-capture/1","effect_time_seconds":1.25,"effect_stop_seconds":1.0}
```

捕获报告的 `particles` 中，`root_births` 统计当前保留的根代次累计出生，`initial_rows` 与 `spatial_rows` 统计通过基础条件的放置，`eligible_components` 还要求组件可解释且档位相符。`live` 是存活数，`samples` 已经考虑淡出，`packed` 再扣除视锥外、资源不全和超出容量的记录。`record_bytes` 仅统计本帧打包数据。它们均不能证明通过深度测试或影响最终颜色。对照时保持其他参数和时间不变，单独改变 `map_effects`。

普通 FF 模型粒子单独统计。`model_samples` 为通过尺寸与输出筛选的实例样本，`model_instances` 为本视图实际写入的实例总数，`model_lod_N` 按实际档位拆分，`model_lod_fallback` 为实际档与目标档不一致的数量。`model_distance_cut`、`model_unavailable`、`model_invalid_transform`、`model_capacity_exceeded` 分别统计末档外、资源不可用、变换无效和实例容量不足。未发生的计数可能省略。`model_color_instances` 和 `model_emission_instances` 分别统计写入非全一颜色、发光四元量的实例，包含只有第四分量变化的情况。子面是否消费、是否改变像素需独立核对。一个实例可以有多个子面，实例数不能换算为绘制次数。检查可见性时对比相同机位和时间下的停发图。

FF25 的首层子系统使用同一时钟。多天气行地图用 `map_weather_row` 指定场来源，省略时只有单行地图会自动选中。切换行重新计算播放状态。报告中以下计数分别用于排查启动、受场和提交。

- `parent_particles` 是存活的父粒子数。`child_instances` 包括仍在拖尾的子组件。`missing_children`、`unsupported_children`、`filtered_children` 分别表示未取得可读定义、布局或功能不支持、质量档排除。
- `child_starts`、`child_births`、`child_soft_stops`、`child_hard_stops` 是仍驻留父代在当前模拟区间的累计启动、实际出生、停发、强停次数。回拨、重建、父代退休都会改变统计范围。
- `fields` 是所选行可用的程序场数。`field_hits` 是最近一次积分命中场的存活粒子数，重叠场只计一次。`compiled_particles` 表示使用编译数据求值的粒子，并不表示启动了 GPU 模拟。
- `packed_two_images`、`packed_three_images`、`packed_four_images` 分别按实际图像组合统计打包量，合计等于 `packed`。
