# 离屏捕获

Preview 的无窗口捕获与桌面共用几何转换、材质准备和Render 场景 / 视图与原生 Vulkan 执行器。归档捕获不创建 Qt 窗口、不读取游戏或联网；输出须为新文件。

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
| `material_view`、`display_flags` | 材质观察模式与辅助显示 |
| `material_display` | `native`（默认）、世界法线 `geometry`、`wire` 或 `face_orientation` 检查；独立于三种技术，检查材质不运行降噪 |
| `environment` | HDR 的 `path`、`rotation_radians`、`strength`（0–10）、`show_background`；省略路径用内置图 |
| `background_rgb` | 线性 RGB 背景，与 environment 互斥；相机与连续直穿透明层可见，不产生环境照明 |
| `lights` | 最多 8 个 directional / rectangle。地图使用已准备的原始主灯和局部灯，模型和材质预览的工作台灯组按文档竖直方向转换。显式数组替换主灯和局部灯，空数组关闭这些直接光源。报告以 `lighting.map_directional_reference` 标明实际选择 |
| `map_sky` | 缺省 `true`，按相机的原始地图坐标选择并合成普通天空。设为 `false` 关闭。`view.map_sky` 记录绘制状态，带区域选择的地图另报告 `view.map_sky_region` 和 `view.map_sky_atlas`。遮罩混合路径还报告位置和半宽 `view.map_sky_mask_blend`。普通天空主层位移路径使用固定相位零，并报告 `view.map_sky_distortion_reference_phase`。 |
| `map_environment_state` | 缺省沿用相机所在的普通环境。可显式重放 `preview-read` 的 `environment_states` 列出的原状态编号，同时选择对应的天空和原主光。报告保留实际状态与碰撞行。 |
| `map_directional_lighting` | 缺省 `true`，使用已冻结的原场景方向光。可单独关闭作同视图对照。地图报告 `lighting.map_directional_region` 和 `lighting.map_directional_selector`，零选择器表示作者关闭。已选用原灯时，`lighting.map_directional_emits` 记录提交的辐亮度是否包含正值。显式 `lights` 采用请求中的光源。 |
| `map_color_grade` | 缺省 `true`，前向原生材质显示时使用已准备的地图调色体纹理，`false` 关闭该步骤。报告的 `view.map_color_grade` 标明本次合成选择 |
| `map_veil` | 缺省 `true`，前向原生 Lit 使用普通 Vision 的 Veil 权重在 HDR 中合成泛光。设为 `false` 可用同一相机和曝光对照。报告的 `view.map_veil` 和 `view.map_veil_weight` 记录实际选择及权重。 |
| `map_local_exposure` | 缺省 `true`。前向原生 Lit 使用普通 Vision 的权重、亮度死区和中心加权测光。FF24 普通模式的对数亮度导引经三次降采样和逐级回采样，`view.map_local_exposure_pyramid` 记录实际选择。设为 `false` 可保持同一全局曝光并单独关闭局部曝光。`view.map_local_exposure_weight` 和 `view.map_local_exposure_log_luminance_deadzone` 记录帧参数。 |
| `map_atmospheric_fog` | 缺省 `true`，前向的原生材质和几何检查显示使用已准备的静态大气雾，`false` 关闭该步骤。报告的 `view.map_atmospheric_fog` 标明本次执行状态 |
| `map_atmospheric_fog_state` | 缺省 `0`，使用已识别的地图默认大气雾。正整数选择 `preview-read` 的 `atmospheric_fog_states` 所列文档索引。报告以 `view.map_atmospheric_fog_state` 记录实际应用的索引 |
| `map_water_coverage` | 缺省 `true`，前向几何检查显示已准备的水块。原生材质前向帧在分层光学来源完整时，从水前色深计算透射，并应用支持的方向光散射。报告使用 `view.map_water_coverage` 和 `view.map_water_transmission` 记录执行分支 |
| `map_water_reflection` | 缺省 `true`，原生 Lit 的静态常量水面可用实际水前视深和场景色显示屏幕反射参考。设为 `false` 可保留透射并单独关掉反射。`view.map_water_reflection` 表示本帧启用该路径。原 GGX 图像可用时，以当前视角和各原剖面的基态平滑度计算反射能量。`view.map_water_environment_brdf` 和 `view.map_water_smoothness_layers` 记录本帧绑定及准备的层。仍使用屏幕命中和基态几何法线 |
| `map_water_hg_phase` | 缺省 `true`。启用时在水体散射中采样原 64×64×16 HG 相函数，报告的 `view.map_water_hg_phase` 记录绑定情况。关帧保留历史零各向异性响应 |
| `map_water_waves`、`map_water_wave_time` | 已核验的原波分量以地图原单位位移水面近网格。缺省启用，原时钟固定为 0 秒。关闭波浪时仍保留已启用的透射和反射。报告记录实际绑定的波分量数与源时间 |
| `map_water_moving_normals` | 缺省启用。在已核验的普通视图路径中按原流向图、原 WaterVis 法线和同一源时间修改近处反射方向。可固定相机、曝光和源时间后单独关闭。报告记录本次路径和可用水块数。FF25 采用可读的最高连续原法线 mip 后缀，来源报告保留实际级别。 |
| `view.map_water_layer_pages` | 捕获报告按覆盖图、高度图、光学遮罩的顺序记录每页布局。每行依次给出原图层宽、高、页内列数、行数。绘制按原图层索引与边缘采样规则访问。 |
| `map_cloud_shape` | 缺省 `true`，前向几何检查显示静态云形，具备 R8 垂直剖面时按剖面密度着色。原生材质前向视图在密度来源完整时积分透射率。报告使用 `view.map_cloud_shape`、`view.map_cloud_profile`、`view.map_cloud_density` 和 `view.map_cloud_world_probe` 记录执行分支，`view.map_cloud_ambient_occlusion` 表示入射探针使用原蓝噪声和云体自遮挡，`view.map_cloud_directional_scattering` 表示云采用当前选中的原地图方向光、原相函数表和短射线遮挡 |
| `map_cloud_directional_scattering` | 缺省 `true`。设为 `false` 时保留场景灯、云密度及间接光，仅关闭已准备的云内方向散射。固定同一相机和曝光即可观察直射影响。已准备原散射输入时，`view.map_cloud_directional_gain` 报告本帧使用的云体或空间混合倍率。`view.map_cloud_directional_scattering` 还要求启用该效果且原主光实际发光。 |
| `map_spot_lighting` | 缺省 `true`，启用所选地图中已准备的静态局部灯。显式 `lights` 输入会使用给定的灯组。`view.map_spot_lights_prepared` 记录共用局部灯缓冲中的点灯和点状聚光灯数量。`view.map_area_spot_lights_prepared` 记录前向帧可供支持的材质读取的有限宽度聚光灯数量。照明是否可见取决于受体和镜头。 |
| `view.map_rectangular_lights_prepared` | 捕获报告字段。记录同一局部灯开关下，前向帧中已准备的原始无投影矩形发光面数量。 |
| `map_baked_lighting` | 缺省 `true`。采用了光照图合同的前向原生材质以及几何检查可读取本区的烘焙体和表面光照图。`view.map_baked_sample_rows_prepared` 记录实际烘焙采样行，扣除各分区的保留空行。`view.map_lightmap_atlases_prepared` 记录已准备的原生分区图集数，`view.map_lightmap_receivers_prepared` 记录所选显示路径中具备坐标和光照图消费合同的已准备网格数 |
| `map_baked_volumes`、`map_surface_lightmap` | 缺省均为 `true`。在烘焙光总开关打开时分别控制放置烘焙体与原生表面三图着色，关闭项的 `view` 计数为零。FF25 按已选 World 原状态的二进制指数还原表面图集和天空间接光的线性照度，报告记录实际尺度 `view.map_surface_lightmap_scale`。 |
| `map_sky_irradiance` | 缺省 `true`。原生前向 Lit 使用已冻结的 SVD 纹理、块图集及 DetailMask 混合天空间接光和表面照度。已核验的 FF25 静态模型程序以相同接光资源和原烘焙体混合。报告 `view.map_sky_baked_volume_blend_radius` 记录已冻结的来源距离半径，旧归档缺少该值时仍按原遮罩权重计算。多状态来源按重放的原光照编号选择首个匹配掩码，普通视图使用编号 0。`false` 可在固定镜头独立关闭。报告的 `view.map_sky_irradiance` 记录本帧实际开关和资源状态，`view.map_sky_irradiance_variant` 记录实际消费的零基 SVD 行。`view.map_sky_irradiance_fallback_texture_row` 记录本帧实际绑定的 World 高处回退纹理行。`view.map_sky_irradiance_fallback_region` 记录以来源相机选择并上传的高处回退球谐视区。 |
| `map_sky_irradiance_fallback_transition` | 可选原接光过渡，例如 `{"state": 2, "weight": 0.5}`。A 由 `map_environment_state` 选择，缺省为 0。B 的范围为 0–3，权重为 0–1。两状态有不同的原 SVD 行且各有照度指数时，前向 Lit 使用换算到 A 尺度后插值的基底偏置。直接边界同样插值。原高处回退球谐可用时，按同一权重重放回退系数。作者开启边界重投影时，由当前视区实际选中的原球谐重算边界。帧继续绑定 A 的纹理和最终照度倍率。报告记录实际使用的基底过渡、回退视区过渡及 `view.map_sky_irradiance_boundary`。边界由当前帧重算时，`view.map_sky_irradiance_boundary_reprojected` 为 `true`。 |
| `map_sky_irradiance_blocks` | 缺省 `true`。在天空间接光开启时独立控制已准备的局部块图集。报告的 `view.map_sky_irradiance_blocks` 记录本帧资源和开关状态，实际像素变化取决于原块索引、受体、遮罩及相机距离。 |
| `map_reflection_probes` | 缺省 `true`。已支持的 FF25 前向原生 Lit 材质使用原默认状态的静态八面体探针和 GGX 查表。设为 `false` 独立关闭。可使用原盒边缘参数及几何法线调制权重。有亮度上限的探针在接收面有原生烘焙照度时参与，使用当前可用的原生烘焙输入。报告记录场景准备行数和当前视锥选择行数。动态重光照仍保留来源。 |
| `map_static_decals` | 缺省 `true`。已适配的前向原生材质可使用地图静态贴花中已核验的颜色、反射率、投影法线、光泽和遮蔽输入。FF24 和 FF25 的普通投影遵循各自原生的遮罩选择及法线合成模式。几何检查可显示颜色。`view.map_static_decal_volumes_prepared` 记录可供消费的体积数。`view.map_static_decal_projected_normals_prepared` 记录原生路径可用的投影法线体积数。可见结果取决于纹理、受体和镜头 |
| `map_weather_row` | 显式选用 `preview-read` 中原始 World 天气表的零基行号。缺省使用各行相同的基底。捕获报告的 `view.map_weather_row` 与 `view.map_surface_wetness` 记录选择和对应数值 |
| `map_weather_phase` | 直接指定已绑定原降雨曲线的相位，优先于由天气时间换算的值。两种设置都省略时使用相位 0。 |
| `map_weather_time` | 指定地图预览的流逝秒数。具备原时长的所选天气行按其循环或末端保持规则换算相位，同一时间也用于前向雨、风动画和已适配的 Frostbite 远景水面细节采样。捕获报告记录请求时间、可用相位和本帧正降雨权重。 |
| `map_surface_weather` | 缺省 `true`，前向原生材质可使用已准备的湿度与雨滴权重。FF24 使用同图 HwConfig 与相机选中的 World 静态降雨投影，FF25 使用所选原始天气行。FF24 的 `view.map_projected_weather_region` 和 `view.map_projected_weather_depth` 记录所选原区号和深度是否绑定。`view.map_surface_rain_strength` 记录实际帧的正权重。`view.map_global_wind` 表示已在该前向帧生成全局风页。FF25 原生前向可消费槽 25 的分类表面层。`view.map_classified_weather_default_amount` 记录作者默认强度，`view.map_classified_weather_regions` 记录参与当前区域格计算的区域体数。当前区域分支使用已读首组投影、区域优先级、边缘及格顶遮挡。第二组投影在原通道位 0x10 置位时以 R 通道提供槽 25 分类值，`view.map_classified_weather_secondary_regions` 记录已准备的区域体数。已核验的 MP PS6E91 和 SP PS010AC7 还从同一深度级联做逐像素遮挡滤波。原作者行启用独立高度调制时，`view.map_classified_weather_source_height_amount` 保留其非零来源值。已核验的 MP PS6E91 槽 25 在这些行仍执行区域和默认分类。SP PS010AC7 的原材质高度输入、其它投影通道和原帧页缓存仍待接入。FF25 的 `view.map_dynamic_weather_depth_view` 报告当前相机在来源坐标中的级联中心、覆盖范围和高度区间，已读取原瓦片时还报告各级联相交的已准备瓦片数。此字段记录投影参数和来源准备情况。实际表面覆盖还取决于材质分类、原几何和原贴图 |
| `map_global_wind` | 缺省 `true`。启用原表面天气时，设为 `false` 可单独关闭风页和材质风纹，保留当前湿度、降雨及捕获时刻。`view.map_global_wind` 记录这一帧实际选择的状态。 |
| `map_classified_weather` | 缺省 `true`。启用原表面天气时，设为 `false` 可单独关闭 FF25 槽 25 的分类表面层，两帧可沿用相同的湿度、降雨、风和动态天气深度。已核实的原生本地表面程序按原 R8 门控和表面分类消费槽 25，其中包括 PS010AC7 的 `primary_local_channels` 变体。 |
| `map_classified_weather_secondary_projection` | 缺省 `true`。设为 `false` 可单独关闭 FF25 第二组投影对槽 25 的贡献，区域范围、优先级、深度和其它来源仍参与计算。报告以 `view.map_classified_weather_secondary_projection` 记录本帧是否启用此输入。 |
| `map_classified_weather_sparse` | 缺省 `true`。前向原生 Lit 用活动变体的原三维瓦片对槽 25 取样。设为 `false` 可单独关闭这组查表。报告以 `view.map_classified_weather_sparse_tiles` 和 `view.map_classified_weather_sparse` 记录已准备的瓦片数及本帧开关。 |
| `map_classified_weather_pixel_occlusion` | 缺省 `true`。设为 `false` 可单独关闭已核验材质的槽 25 逐像素遮挡，保留区域格顶遮挡。天气行与深度级联已准备时，`view.map_classified_weather_pixel_occlusion` 记录本帧是否允许逐像素比较。 |
| `material_overrides` | 完整 identity 与逻辑键 → 参数的 materials 映射；按具体程序 editable 声明校验并由提供方重新准备；设置 `only_material` 时只选择该保留来源材质，未隔离时逻辑键仍须唯一 |
| `only_material` | 报告材质表中的 ID，仅过滤显示几何 |

```json
{"schema":"qcodex.preview-capture/1","edge":512,"environment":{"strength":1,"show_background":true}}
```

材质覆盖的浮点值可用数组，整数用 `{"type":"u32","values":[1]}` 等类型化值。来源逻辑键必须唯一。`--validation` 要求本机已有 Vulkan 校验层。

`preview-capture` 从零秒取样。可用 `render --time` 和相同的渲染设置固定地图环境采样时间，序列帧时间按 `--frames` 与 `--fps` 计算。FF25 已适配的前向材质使用该时间计算雨滴局部法线，相位按原 43,200 秒周期回绕。

本机算法程序可用 `--material <algorithm> --primitive sphere|plane` 替代 document；命名程序通过 `--material-program <program>` 明确选择。省略该选项只查找实际声明的空名程序，不选择算法中的其他程序作为默认值。PNG 经 ApplicationOperations 注入的 `builtin.rendered.png` 工厂编码和事务发布；颜色已在共同输出完成转换。离线图片 / 序列、尺寸、命名及任务控制见[统一渲染与离线输出](rendering.md)。

## 原始 GPU 输出

Lit 模式可在设置内指定：

```json
{"raw_outputs":{"identity":{"provider":"<ID>","game":"<ID>","build":"<ID>"},"owner_material":"<逻辑键>","resources":["<已声明资源>"],"scene_sample_depth":false,"max_bytes":536870912}}
```

同一逻辑键对应多个保留来源材质时，可在 `raw_outputs` 中指定 `owner_source_asset`，以报告中的来源资产 ID 和逻辑键共同选择 owner，并保留完整场景。也可用 `only_material` 选择报告中的材质 ID 并隔离其几何；raw owner 仍须匹配该材质的逻辑键、来源选择和完整 identity。省略来源选择时仍要求逻辑键唯一。

仅接受本帧已启用、实际写入的 preparation 输出和可选样本深度。当 `resources` 为空且 `scene_sample_depth` 为 true 时，从正常帧计划单独读回原不透明样本深度。身份与已绘制材质的来源核验仍生效。声明了 `path_screen` 的路径处理还可选择实际 `path_samples`、`path_depth` 和按 `accumulation.targets` 顺序编号的 `path_target_0` 等附件；不创建替代输入。路径 raw 记录最后一个完整样本 / record 的载荷，不是所有路径样本的分层历史；历史完成数与本帧 `frame_sequence` 分别记录。

前向原生 Lit 可在 `raw_outputs.resources` 选择 `map_weather_depth`，读取本帧生成的地图天气深度图层。单独选择该资源时，使用场景的身份即可，无需指定 `owner_material`；预算计入全部分层。原始输出为 `VK_FORMAT_R32_SFLOAT`，层按从粗到细排列，纹素以 World 高度区间归一化。该图层可用于核对遮挡源、级联位置及深度值。

资源最多 16 项；支持 buffer 及单采样单 mip 的 RG8Unorm / RGBA8Unorm / R11G11B10Ufloat / R32Float / RGBA32Float 二维或二维数组图像。附件按实际 Vulkan 格式原样保存 `.bin`，不转成 RGBA。`max_bytes` 为 1–512 MiB 的读回峰值预算（包含三份带行对齐的载荷）；raw 与性能采样互斥。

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
