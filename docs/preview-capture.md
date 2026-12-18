# 离屏捕获

`--capture-settings` 和离线 `--render-settings` 使用相同的可选字段 `pipeline`。省略或填 `qcodex` 使用工作台。以下设置选择 [FF 前向路径](rendering.md#渲染管线)。

```json
{"schema":"qcodex.preview-capture/1","pipeline":"ff","technique":"forward","material_display":"native","width":384,"height":288}
```

桌面按来源自动选择。命令行复核 FF 时显式指定 `pipeline: "ff"`。未指定中心、半径、视线或上方向且未隔离材质时，地图和桌面共享局部取景。地图对角线至少 32 米时，均匀选取最多 1024 个局部灯样本，以 8 米范围内至少 8 个样本的最密集邻域为候选，各轴中位数为中心，取景半径 3.25 米，裁剪保留世界范围。报告的 `view.framing.basis` 为 `map_focus`。条件不足则使用文档范围。

FF24 必需图像绑定无法解析时，查看 `diagnostic_materials` 中的来源错误、槽号和键。遇到 `dependency_index_incomplete` 需核对目录覆盖，补全索引再从来源生成新归档。重放旧归档不会查询更新后的目录。

未知名称按参数错误处理。FF 逐来源核验原生 Fastfile 24 或 25 几何，接受模型、静态场景、有限几何预览及具有相容部件的组合。独立动画、非 FF 来源、材质球和不兼容的显示或技术会失败。离线渲染的主模型可附加匹配的骨骼动画。报告中的 `capture_settings.pipeline` 是请求值，`actual_pipeline` 为实际管线，`recorded_display` 来自实际录入的显示绘制。FF 显示可记录为 `/ff-display` 或时间合成的 `/ff-temporal`。`camera_prepass_draws` 是计划内配对的相机预绘制项数，`surface_components` 表示是否计划分量合成。两者都不能代表实际通过深度测试的像素数。需另查 `diagnostic_materials` 判断是否画了诊断占位。录制、`gpu_completed`、输出发布和桌面呈现分别判断。

**一次渲染多个对象**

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
- 若使用带灯世界，将 `{"id":3,"source":"world.qcpv"}` 放在首个可见位置，保持其原始变换。模型使用该世界的坐标。一次只接一个世界，FF 要求所有对象同格式、同单位、同上轴。固定 `model_center` 和 `model_radius` 可避免自动取景变化。显式 `lights` 替代原生灯，单独关闭局部灯可设 `map_spot_lighting` 为 false。
- 对象装配不与单材质隔离、材质覆盖、分离变形或原始 GPU 输出组合。对象列表只用于该请求，不改原始来源和导出。

单模型的 `model_format` 是提供方、格式家族和布局版本。FF25 在线读取可附带 `installation_candidate`（cod25、cod26 或 sp26）以及有效 `effective_changelist`。前者仅为根文件目录候选，后者取读取器实际解析的正文修订。缺证据时目录为 unknown，修订可缺省。独立归档不冻结安装提示，不能通过 `source_variant`、文件名或着色程序键补猜子版本。

Preview 的无窗口捕获与桌面共用几何转换、材质准备和Render 场景 / 视图与原生 Vulkan 执行器。归档捕获不创建桌面窗口、不读取游戏或联网；输出须为新文件。

```powershell
QCoDex-Cmd.exe preview-capture --document <文件.qcpv> --capture-settings <设置.json> --output <新文件.png>
```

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
| `temporal_frames` | FF Lit 的固定机位连续捕获。默认 0 使用无抖动单帧。1 至 32 表示总提交帧数，包含输出帧。1 只取首个抖动相位，2 起可以配对，建议用 7、8 分别捕获并比较。每次调用有独立历史。FF24 使用线性探针的地图从第二帧起可用上一帧 HDR 计算屏幕反射。首帧和无历史单帧保留环境反射，比较地面或玻璃时应固定帧数和曝光设置。不能同时指定非零水面矩历史，不用于性能采样或离线 render。 |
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
| `map_spot_lighting` | 缺省 `true`，启用所选地图中已准备的局部灯。FF24 世界按来源初值和当前相机筛选。报告的 `local_light_selection.boxes` 是通过影响盒测试的数量，`ids` 按紧凑槽顺序列出来源局部号。关闭局部灯仍可检查候选，着色阶段跳过这些灯。没有影响盒的来源不填充此列表。显式 `lights` 输入会使用给定的灯组。`view.map_spot_lights_prepared` 记录共用局部灯缓冲中的点灯和点状聚光灯数量。`view.map_area_spot_lights_prepared` 记录前向帧可供支持的材质读取的有限宽度聚光灯数量。照明是否可见取决于受体和镜头。 |
| `view.map_rectangular_lights_prepared` | 捕获报告字段。记录同一局部灯开关下，前向帧中已准备的原始无投影矩形发光面数量。 |
| `map_baked_lighting` | 缺省 `true`。采用了光照图合同的前向原生材质以及几何检查可读取本区的烘焙体和表面光照图。`view.map_baked_sample_rows_prepared` 记录实际烘焙采样行，扣除各分区的保留空行。`view.map_lightmap_atlases_prepared` 记录已准备的原生分区图集数，`view.map_lightmap_receivers_prepared` 记录所选显示路径中具备坐标和光照图消费合同的已准备网格数 |
| `map_baked_volumes`、`map_surface_lightmap` | 缺省均为 `true`。在烘焙光总开关打开时前者同时控制静态放置体和 FF 动态探针图集，后者控制原生表面三图着色。顶层 `probe_lighting` 中的 `regions`、`queries`、`irradiance_draws` 和 `sh_draws` 分别为准备的区域、查询点和两类接收绘制数。关闭体积仍可保留这些计划计数，不能据此判断 GPU 命中数。FF24 组合模型按对象合并包围盒，无实例密度时按每轴 96 个来源单位估算分格，单点取中心。若人物区域为零，先核对原始材质的 TechSet 依赖和配对程序签名，补齐来源后从原资产重新准备组合。FF24 使用 World 声明的线性倍率，FF25 使用所选光照状态的二进制指数。烘焙体、图集和天空间接光共用原始解码尺度，报告记录实际尺度 `view.map_surface_lightmap_scale`。 |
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
| `only_material` | 报告材质表中的 ID，仅过滤显示几何 |

原始圆盘方向光在 `lighting.lights` 中使用 `source.w = 0` 和 `axis_u.w = 1`。该行的 `axis_u.xyz` 依次记录本帧提交的角半径余弦、正弦和直接镜面倍率。材质程序按自己的原始光照算法使用这些参数。

```json
{"schema":"qcodex.preview-capture/1","edge":512,"environment":{"strength":1,"show_background":true}}
```

### FF 曝光与历史

`auto_exposure` 默认为 `true`。FF 普通彩色视图有地图或环境输入时按场景 HDR 测光。独立灯架和材质检查不自动调亮。对比灯强、间接光或散射时，设置 `"auto_exposure": false`，两张图使用同一 EV、环境、机位和输出尺寸。地图的局部曝光、光晕与调色还取决于实际提供的输入。

FF24 地图的自动模式在来源提供有效三点曲线时，按场景亮度计算目标中灰，再施加用户的 `exposure` 补偿。未提供曲线时使用固定中灰目标。手动模式直接用 2 的 `exposure` 次幂乘线性 HDR，不额外套用游戏相机补偿。局部曝光只作用于场景项，泛光独立参与合成。普通彩色视图通过 64³ 显示表输出 SDR，材质检查和深度检查不走该表。

单帧 `preview-capture` 独立测光，不引入前一次捕获的抖动、反弹光或颜色。连续视图使用已提交的前帧，开启 `screen_occlusion` 后可从前一帧不透明颜色估计屏幕反弹。重建视图、镜头连续性中断、检查模式或姿态改变时，历史颜色可能不可用。单张 PNG 不能验证时间适应。

### FF 单方向光捕获

在 FF 前向原生模型中，给显式灯数组中的一盏方向光指定 `sun`。例如：

```json
{"schema":"qcodex.preview-capture/1","pipeline":"ff","width":3840,"height":2160,"lights":[{"kind":"directional","direction":[-1,0.7,-0.8],"radiance":[1.107,0.9758,0.8446],"sun":true}]}
```

- 显式列表缺省不选太阳。矩形灯不能指定，多选会失败。省略列表时沿用已选择的地图主光或灯架中唯一的方向光。`lighting.sun_light` 是最终列表的零基索引，空值表示未指定。选中不保证辐亮度有效或存在合格的投影体。
- `material_view` 选 `sun_depth` 可看整张反向深度图，近亮远暗，未写处黑。建议 2048 × 2048。选 `sun_visibility` 按相机看接收面，黑色遮挡、白色可见。使用普通不透明表面检查，背景与混合层不代表接收值。两者跳过曝光和色调映射，PNG 灰阶不能代替 D16 原值。
- `sun_cascades` 取 1–3，默认 1。`sun_depth` 始终显示覆盖全场景的最外层。内层跟随视点。`sun_contact_shadows` 默认关闭，在 FF25 中启用屏幕接触修正。画面之外仍由灯空间几何投影决定。
- `shadow_sample_phase` 取 0–15，默认 5 表示两轴零位移。`shadow_dither` 默认关闭。两者用于支持相应投影遮罩的 FF25 材质。相位固定，不随动画帧自动递增。
- FF24 世界有局部投影来源时，默认从当前视图灯表分配最多 128 个深度页。配对不透明表面读取逐灯可见性，包含局部接触遮挡。此项独立于间接光的 `screen_occlusion`。报告中的 `local_light_selection.shadow_ids` 按自动深度页顺序列出来源局部号，`shadow_instances` 是投影批次上传的灯与实例组合数，不代表独立模型数或最终可见像素。关闭地图局部灯或手选投影时这两项为空列表和零。
- `spot_shadow_lights` 默认为空。非空时覆盖自动分配，选择场景已准备的原生锥形灯，最多四个互异的零基索引，顺序仅决定投影页。索引对应场景准备表，不随相机距离排序改变，也不等于 `local_light_selection.ids` 中的局部号。使用地图灯时省略显式 `lights`，保留 `map_spot_lighting`。无效索引、重复索引或无法建立投影会导致准备失败。
- `screen_occlusion` 在 FF 捕获中与桌面一致，缺省开启。显式设为 false 可关闭。开启后影响间接漫反射，可用 `material_view` 的 `screen_visibility` 查看剩余可见度。未开启时有效接收面为白色。用 `indirect_diffuse` 和 `indirect_specular` 分开看环境与场景间接光。判断贡献时选择支持表面分量的不透明材质，锁定曝光，避开透明叠层和诊断材质。
- 固定相机、灯和环境，仅移除 `sun` 即可比较直接光。FF 支持实体与已核验的静态单遮罩投影。相机裁剪和太阳裁剪独立选择。无有效投影请求或缺少遮罩输入时仍可接收。默认使用固定相位，不重建游戏帧噪声。符合条件的 FF25 透射材质另外累积光学厚度，灯深度图不显示这些系数。太阳接收在同一灯图上进行四次加权线性比较。FF24 首级另按插值法线修正接收深度，两版 FF25 的普通比较保持固定深度偏移。动画会更新几何投影，无法据此验证原生实体淡出。检查过滤变化时先固定灯深度，再对照可见性和主色。

材质覆盖的浮点值可用数组，整数用 `{"type":"u32","values":[1]}` 等类型化值。来源逻辑键必须唯一。已适配的 FF25 三层发光材质可用 `preview_third_layer_height` 在 0–1 内设定工作台高度参考，缺省使用原高度覆盖关闭时的零值。该参考仅影响原 R114 高度采样求出的第三层发光权重。`--validation` 要求本机已有 Vulkan 校验层。

`preview-capture` 从零秒取样。可用 `render --time` 和相同的渲染设置固定地图环境采样时间，序列帧时间按 `--frames` 与 `--fps` 计算。FF25 已适配的前向材质使用该时间计算雨滴局部法线，相位按原 43,200 秒周期回绕。已适配的 FF25 局部发光材质以离线帧时间驱动原生位移贴图采样或图集选格。图集按材质自身的行列数、速率和初相循环，原游戏逐对象格号另由材质检查器报告。此材质时间独立于地图天气时间，静态捕获和普通工作台视图取零秒。

本机算法程序可用 `--material <algorithm> --primitive sphere|plane` 替代 document；命名程序通过 `--material-program <program>` 明确选择。省略该选项只查找实际声明的空名程序，不选择算法中的其他程序作为默认值。PNG 经 ApplicationOperations 注入的 `builtin.rendered.png` 工厂编码和事务发布；颜色已在共同输出完成转换。离线图片 / 序列、尺寸、命名及任务控制见[统一渲染与离线输出](rendering.md)。

## 原始 GPU 输出

Lit 模式可在设置内指定：

```json
{"raw_outputs":{"identity":{"provider":"<ID>","game":"<ID>","build":"<ID>"},"owner_material":"<逻辑键>","resources":["<已声明资源>"],"scene_sample_depth":false,"max_bytes":536870912}}
```

同一逻辑键对应多个保留来源材质时，可在 `raw_outputs` 中指定 `owner_source_asset`，以报告中的来源资产 ID 和逻辑键共同选择 owner，并保留完整场景。也可用 `only_material` 选择报告中的材质 ID 并隔离其几何；raw owner 仍须匹配该材质的逻辑键、来源选择和完整 identity。省略来源选择时仍要求逻辑键唯一。

仅接受本帧已启用、实际写入的 preparation 输出和可选样本深度。当 `resources` 为空且 `scene_sample_depth` 为 true 时，从正常帧计划单独读回原不透明样本深度。身份与已绘制材质的来源核验仍生效。声明了 `path_screen` 的路径处理还可选择实际 `path_samples`、`path_depth` 和按 `accumulation.targets` 顺序编号的 `path_target_0` 等附件；不创建替代输入。路径 raw 记录最后一个完整样本 / record 的载荷，不是所有路径样本的分层历史；历史完成数与本帧 `frame_sequence` 分别记录。

前向原生 Lit 可在 `raw_outputs.resources` 选择 `map_weather_depth`，读取本帧生成的地图天气深度图层。单独选择该资源时，使用场景的身份即可，无需指定 `owner_material`；预算计入全部分层。原始输出为 `VK_FORMAT_R32_SFLOAT`，层按从粗到细排列，纹素以 World 高度区间归一化。该图层可用于核对遮挡源、级联位置及深度值。

延迟原生 Lit 可单独选择本帧生成的 `receiver_source_material`、`receiver_color_overlay`、`receiver_metalness_overlay`、`receiver_smoothness_overlay` 和 `receiver_normal_overlay`。这些图像使用 `VK_FORMAT_R16G16B16A16_SFLOAT`，只需要场景身份。源材质的 RGB 是底色，A 是金属度，负值表示该像素没有准备这些原始输入。各覆层的 A 是已累积的覆盖率。

已启用 FF24 水面矩阴影的前向 Lit 捕获可选择 `map_water_sun_moments`，读取本帧实际绑定的四层 `VK_FORMAT_R16G16B16A16_UNORM` 编码矩，按源级联 2 至 5 排列。使用场景身份即可，无需指定 `owner_material`。选择帧间更新时，这些矩取自最后一次更新的帧。

资源最多 16 项；支持 buffer 及单采样单 mip 的 RG8Unorm / RGBA8Unorm / RGBA16Unorm / R11G11B10Ufloat / R32Float / RGBA16Float / RGBA32Float 二维或二维数组图像。附件按实际 Vulkan 格式原样保存 `.bin`，不转成 RGBA。`max_bytes` 为 1–512 MiB 的读回峰值预算（包含三份带行对齐的载荷）；raw 与性能采样互斥。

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

在支持的地图上，捕获结果的 `terrain_patches` 统计相机裁剪后的块数，预通道与主色共享该列表。`terrain_shadow_patches` 依次列出各太阳级联与已启用锥形灯的块数。它们是提交数量，部分覆盖还会在片元阶段裁切。`terrain_page_side` 为本次选取的高度表单边页数，`terrain_page_layers` 为去重后的实际纹理层数。无地形来源时没有有效相机计数。高度页统计不包含地表颜色与层号页。FF25 地形预览需要重新读取版本 2 的私有载荷。启用 `all_images` 与 `decode_images` 可准备可用的精细页。缺页沿父层回退，缺少有效地表时使用中性几何参考。选择 `base_color`、`world_normal`、`roughness`、`ambient_occlusion`、`sun_depth` 或 `sun_visibility` 可分别核对颜色、着色方向、粗糙度、材质遮蔽、投影范围与接收结果。
