# 目录查询

```powershell
QCoDex-Cmd.exe catalog-status --resource <安装ID>
QCoDex-Cmd.exe asset-types --resource <安装ID>
QCoDex-Cmd.exe catalog-query --resource <安装ID> --search <名称或键> --limit 20
QCoDex-Cmd.exe asset --resource <安装ID> --asset <资产ID>
QCoDex-Cmd.exe sources --resource <安装ID> --text <路径或对象键> --limit 20
```

也可使用 `--source <目录或 FF / TOC 文件>`，与 `--resource` 互斥。查询读取目录快照，不刷新或读取资产正文。

- `catalog-status`：显式读取来源状态列表及目录摘要、发现范围、完整性、代次和 `query_indexes_ready`。
- `asset-types`：已发布类型与槽数；数量不代表可预览或导出。
- `catalog-query`：名称 / 键搜索与分页；返回 `qcodex.catalog-page/2`，仅含目录摘要，不随每页附带全来源列表。连续前后翻页使用文件路径（不区分 ASCII 大小写）、文件身份和槽序号组成的稳定位置；游标绑定查询条件、目录代次、词库及显示名称修订，过期后重新查询。显式页码跳转先利用来源计数跳过整个来源，再定位页内 ID；定位后恢复按位置连续翻页。详情与名称只读取本页 ID。原始哈希和标准化名称键使用各自的索引谓词，高位原始键不误匹配截断后的名称键；`asset:<ID>` 用于稳定身份定位。文本搜索首屏不等待完整计数，`matched_exact: false` 时按是否还有候选继续翻页。桌面随后在独立后台任务中统计，显示“正在统计”，成功后更新精确匹配数和总页数；失败或取消显示未完成并允许重试。旧请求的计数不会覆盖新条件。CLI 可用相同条件加 `--count-only` 只返回精确计数；会话内配合 `--page 1 --generation <代次>` 核验与首屏相同的目录和名称修订。
- `asset`：完整来源引用、类型、名称证据和内容标志。
- `sources`：物理输入与内嵌资产输入；最多 500 项，无分页。容器对象另用 `catalog-objects`。

`asset-references --resource <安装ID> --asset <ID> --discover --depth <1..4> --max-nodes <1..100000>` 按需读取原生声明引用。配置和动画包直接读取自己的字段，不要求先转换为模型或解码所有片段；深度大于一时沿实际有向引用逐层发现，反向关系仍只来自已发现资产。节点返回完整来源引用，同键多来源全部保留；原字段、数组位置、原键及条件随边保存。声明候选不等于已经选定默认装备或动作。`truncated` 为 true 时不能把当前节点数当完整清单；缺少读取能力的叶保留覆盖说明。

`record-data --resource <安装ID> --asset <ID>` 可读取 FF24 类型 66 的有界原生记录：保留原 88 字节、实际脚本消费者读取的字符串槽、原索引、合法 NULL 表项、条件分支与原 qword。它不把 ScriptString 索引当作资产键，也不以该记录替代 `native.original` 的完整原生导出。

Frostbite 的 Enlighten 数据可通过 `preview-read --previewer builtin.preview.data` 和桌面原始资产页检查。拥有对象解析原始 `ResourceRef`，并用文件 GUID 与导出 GUID 核验法线图集。两个目标的原始资产身份可在字段详情查看。数据库列出放置查找表、查找值、主 UV 缩放偏移和工作区的原始计数及字节范围。`workspace_atlas_regions` 显示参与大图集更新的工作区、原始 texel 矩形和预计算块偏移。展开 `solver` 可查看已核验的 GESG 版本 37 的分组数、输入工作区数和实际写入的 texel 数。字段详情保留各自的源位置。

FF25 的 `camo` 在已核验的 1296 字节布局中由 `record-data` 报告单源有效行数 `camo_source_layer_count`，以及从零编号的 `camo_layer_control[i]` 和打包到层内 +0x58 的原始字 `camo_layer_word_58[i]`。控制列遇零停止，最多七行。计数只描述这条记录，不能据此判断哪把武器选用了它。1272 字节布局不套用这些偏移。

FF25 的 `streaminginfo` 在同一 `record-data` 入口列出已核验的文件表。`declared_transient_file` 依赖使用当前来源声明的目录槽，按原生文件索引顺序输出。目录中的文件名与原始键先通过格式提供方核验。该记录描述源文件声明。实际打开的地图分区由 World 读取器按所引用的文件索引绑定。

FF25 MP 和 SP 的 `vtmdata` 在 `record-data` 中报告原颜色索引组数 `vtm_color_index_set_count`，以及解析并核验长度后的组数和描述符对总数 `vtm_color_index_set_table`。零组保留为空源。该记录可用于区分原包提供的颜色索引数据、空源及读取失败。

`vtm_page_sources` 按页槽统计驻留、流式和空值。驻留页核验载荷和纹理范围。流式页保留原资源键和解压后需要覆盖的纹理范围。`vtm_page_texture_layout` 与 `vtm_stream_page_extent` 分别按纹理格式和页所需的最小解压长度计数。

FF25 MP 和 SP 的 `stterrain` 报告地形合成启用字段 `terrain_avt_enabled`、运行时地形层数、程序化贴花行数、投影贴花定义数 `terrain_avt_projected_decal_count`、区域数 `terrain_avt_projected_decal_region_count`、原图像表容量和被引用的非空槽数。`preview-read` 的 `terrain_texture_bindings` 保留各行图像槽及原始发生项。`projected_decal_image_slots` 报告定义中的图像。`projected_decal_regions` 按原区域顺序报告平面投影和页投影的范围计数、首行和来源诊断。完整驻留实例随预览归档保存。由地形原根声明的高 LOD 索引随同一快照保存，`high_lod_topology` 报告原网格、顶点与索引数。同源 `vhmdata` 通过 `height_source` 报告原高度偏置、量程、配置和页树。同一图像的重复槽保留原索引，实际 R16 高度字节随场景归档保存。启用图像读取时，`surface_textures` 报告地形图层和实际放置的投影贴花使用的各原图像槽、选中 mip、格式、原生载荷字节数和来源摘要，读取失败时保留该槽诊断。 FF25 MP 的 1016 字节地形根可包含 112 或 128 字节的地表行。本地行通过原始正文范围核验选用布局，128 字节地表行中的子层及粒子系统引用由各自声明读取。

FF25 World 的 `world_sparse_weather_*` 字段报告地图基准瓦片表的原网格选择值、控制字节和声明行数。`weathertile` 报告活动瓦片的原槽和变体数。两类记录共用变体图像报告。现代布局同时保留变体的两组三轴取样系数。SP 的原运行时按活动瓦片和天气状态选择实际变体。

FF25 地图分区的 `zone_reflection_probe_descriptors` 报告原描述表是否存在及记录数，并统计被分区选择器的原 `0x40` 位筛除的行。报告同时核对原索引和描述表的长度。当帧可见探针还取决于区域、活动状态和视图。

FF25 World 的 `world_reflection_probe_partition_routes` 按原分区槽统计候选映射的首个配对及后续配对，保留两组引用的描述行范围。首个配对供原分区选择器读取，活动分区可在运行时接管该槽。

FF25 World 的 `world_reflection_probe_octahedron_addresses` 汇总普通反射探针引用的八面体纹理槽和盘面重光照条件。地图分区的 `zone_reflection_probe_octahedron_rows` 列出每个光照状态的图像数、已核对字节范围的驻留载荷、流对象声明、原格式零行和未解析来源。流对象是否可读、每帧入图集和场景受光分别核验。

FF25 World 的 `world_ctskylight_image_source` 报告天空间接光的直属图像、块索引和 3D 图集。`world_ctskylight_block_lookup` 记录作者是否启用块修正、原图槽是否声明及两级网格与图集的寻址数值。`world_ctskylight_state_mask` 保留实际状态掩码。此报告读取原图头和原表行。扩展 World 主体的 `world_fallback_probe_region` 保留根视区的原始索引、中心和半宽，坐标均为原地图单位。

FF25 `gfx_map` 的 `world_ctskylight_image_source` 逐槽核对 DetailMask、高度图、SVD 系数和基底的原图头。`world_ctskylight_bounds` 记录原 XY 范围与原始来源是否满足普通路径的盘面条件。`world_ctskylight_state_table` 和 `world_ctskylight_state_mask` 保留按光照状态选择的 SVD 行。对多状态表，`world_ctskylight_state_buffer` 报告原描述符和盘面绑定状态，`world_ctskylight_state_buffer_metadata` 保留两个 16 字节纹理描述的原字。预览读取再验证 SVD 流键、有效纹理长度和每个状态的内容。扩展 World 光照状态行的 `world_ctskylight_fallback_buffer` 与 `world_ctskylight_fallback_buffer_metadata` 报告高处回退图的独立描述和盘面可读范围。图像是否已在原运行时就绪由独立的帧状态控制。

FF24 和 FF25 的 `gfx_map` 报告 `world_surface_partition`。该字段按原表面选择给出使用分区和表面数，偏移以原 World 主体为基准。两种格式的 `gfx_map_trzone` 均报告光照图、烘焙体和静态贴花的空引用、已声明空记录、声明计数或解析诊断。FF25 另报告原始分区号和 MP 的归属 World 键。启用和出图仍由渲染报告核对。FF25 的源关系图超出原有边界时，原始字段仍可查询，报告同时保留关系图的诊断。

FF24 的 `gfx_map` 报告 World 内联的 `world_compressed_sun_shadow`，`gfx_map_trzone` 报告分区的 `zone_compressed_sun_shadow`。偏移分别以 World 主体和分区头为基准。字段区分零字节声明、已核验原始范围和解析失败，分区另有空引用状态。已核验范围分别给出原 `compressedSunShadow` 和 `compressedSunShadowStreamingData` 的声明字节数。

`world_compressed_sun_shadow_declared_enabled` 保留内联头 +0x54 第 0 位。原渲染器启用矩阴影时还检查 World 是否已准备、压缩载荷长度和 GPU 缓冲句柄。

`world_compressed_sun_shadow_forest` 的偏移以阴影字节流为基准。它报告原分辨率、树块边宽、表步长，以及原矩贴图生成器访问的空项、常量项和树引用。树引用会核验所指树头的字节范围。当前字段描述 World 的原始根表，活动分区的替换由原运行时更新链决定。

`world_compressed_sun_shadow_moment_texel_size` 和 `world_compressed_sun_shadow_moment_depth_range` 分别报告原 `cs_update_msm_prepassed` 从阴影字节流 +8 读取的归一化采样间距，以及从 +20 读取的 World 深度上界与范围倒数。深度上界以地图原单位记录，范围倒数以原单位的倒数记录。帧内 clipmap 的层级、采样锚点和历史纹理由原渲染状态提供。

`world_compressed_sun_shadow_projection` 给出从地图原单位到阴影 UV 和轴向深度的三行变换。`zone_compressed_sun_shadow_root` 从分区的原根索引表和字节偏移表配对读取，给出原候选字节、流送键以及范围内的树头编码。运行时使用候选字节的低两位。分区行偏移以原根索引表为基准，树偏移以此分区的阴影载荷为基准。

`world_compressed_sun_shadow_streaming` 在 World 启用原阴影流送时统计本次记录实际取得的内联恒启用分区、外部槽、条件分区和可替换根项。普通场景另解析外部槽，并在静态深度报告中保留实际消费的分区身份。

`zone_surface_lightmap_layer_formats` 按已声明层保留权重、照明和方向图的原生格式字节。字段偏移以分区内的光照图集记录为基准。

`com_map_authored_light_count` 与 `com_map_authored_light_table` 汇总 ComMap 中两份原灯表的行数、类型和原强度分布。FF24 的字段偏移以 ComMap 原头为基准，FF25 则以其原灯光子体为基准。FF25 的 `com_map_directional_light_row` 分别报告两份表的方向光行、共享 ID、原强度和 `+0xa8`、`+0xe0`、`+0xe4`、`+0xe8` 的原始字。字段偏移指向原灯表引用，行号在值中保留。实际帧还需选中对应的环境行，并绑定灯光所需的其他来源。

FF25 `gfx_map` 另报告原始 `world_water_system` 引用及解析状态。已解析水体的提供方、瓦片数和网格尺寸偏移以 WaterSystem 主体为基准。FF25 `gfx_map` 同时报告 World 天气表行数。各行保留天气状态、配置、基础云体与覆盖云体的原 token、实绑键及可读取的作者启用字段。`world_weather_row_count` 的偏移以 World 主体为基准，四个行字段的偏移以天气表为基准。

`world_weather_state_secondary_count`、`world_weather_state_secondary_row` 和 `world_weather_state_secondary_parameter` 分别列出原 WeatherState 的次级行计数、原行键以及参数位模式。偏移依次相对于实际 WeatherState 主体、次级行表、行内参数表。记录保留对应 World 天气行和次级选择索引。

`world_weather_state_clock_duration` 和 `world_weather_state_clock_end` 以已绑定的 WeatherState 主体为基准，报告原持续分钟数、按原运算换算的毫秒时长和原结束字节。时长换算不可用时报告零毫秒。结束字节为 1 时保持在末端，其余值循环。

`world_weather_primary_precipitation` 报告已核验的紧凑 FF25 MP WeatherState 主降水选择，保留 +0x60 的原索引、实绑 Weather 键、作者开关、模式、区域选择掩码、独立查询倍率和采样后转换模式。索引 0x400 表示没有主选择。`world_weather_primary_precipitation_knot` 列出原缓存所用通道 0 和 1 的原相位、值和插值；其偏移指向实绑 Weather 的原曲线描述符。三次区间额外报告三个局部相位系数、原区间宽度倒数及按原式计算并饱和的中点采样。这些字段用于核对来源和采样，实际帧绑定由天气渲染路径报告。

`world_weather_surface_height_strength` 以已绑定的 Weather 配置为基准，报告表面天气高度边缘倍率的原始位模式、作者值和对应 World 行的表面天气启用状态。帧常量发布、局部遮挡与表面响应另行核验。

Weather 配置的 world_weather_surface_lower_layer_amount 和 world_weather_surface_classified_layer_amount 分别保存原偏移 +0x4c 与 +0x38 的位模式、作者值和原启用状态。零默认值与图组绑定相互独立，区域页或活动覆盖仍可提供动态强度。

`world_weather_surface_optical_mode` 报告独立的光学模式原字节及其生效条件。模式为 1 且表面天气启用时，原帧使用 `world_weather_surface_optical_inputs` 所列的 RGB 颜色、RGB 透射率和参考厚度。目录按原位置保留这 7 个浮点位模式，包括开关关闭时的作者数据。

`world_weather_state_surface_layer` 按原序报告 WeatherState 的六个 WeatherLayer 引用槽及其实际源绑定。记录保留空槽、已声明未解析和已绑定状态。帧构造会按活动天气与层类型选择其中的资源。

`world_weather_spatial_layer` 报告 World Lit 帧槽 18–25 指向的原层、图组，以及作者开关。偏移以 WeatherState 的原层指针为基准。作者启用的图组保留原程序所选图组及四个图像 token，可区分声明为空的角色。实际准备的图像载荷见 `preview-read` 的 `weather.surface_layer_textures`。帧强度另受原运行时区域页和材质分类控制。

`world_weather_volume_count` 和 `world_weather_volume_array` 按 World 天气行报告原天气体计数、共享该计数的七个数组、原 token 及实绑长度和步长。偏移以整个 World 天气行数组为基准，`slot` 为单行内的偏移。已绑定的 60 字节边界用 `world_weather_volume_bounds` 报告原体索引、中心、三个轴和局部半长。当前 176 字节描述符用 `world_weather_volume_descriptor` 报告原槽组量、边缘倒宽、优先级、通道选择及首组投影变换。`world_weather_volume_first_projection` 按原体顺序核验描述符首个索引对应的图像发生项，区分原索引缺席、已声明空槽与绑定失败。`preview-read` 的 `spatial_volumes` 保留同一原体序列的边界与槽组量，并用 `classified_input` 报告所读分类参数及原图来源。实际帧门控和权重页由渲染路径分别决定。

`world_weather_volume_second_projection` 记录 FF25 描述符 +0x30 的原索引和天气行 +0x70 的图像绑定。有关联索引时，`world_weather_volume_second_projection_transform` 保留原 UV 范围、缩放、偏移及越界 RGBA。

紧凑 FF25 MP 的 `world_weather_rain_group_count` 和 `world_weather_rain_group` 报告原累计组数、组内 Weather 模式及
原 Image 绑定。 `world_weather_volume_rain_projection` 按区域记录组索引和第三投影的 UV 范围、缩放、偏移及越界红值，
保留原白图回退与未解析图像的区别。

`world_weather_depth_region_count` 和 `world_weather_depth_region` 报告原俯视天气深度视区计数、记录及图像是否可绑定。对于已核验的动态布局，`world_weather_depth_step_selector` 和 `world_weather_depth_height_range` 记录原启用选择和作者 Z 包络。天气预览的 `weather.dynamic_depth` 报告已准备的默认分辨率及从粗到细的级联纹素步长。 ColMap 的 `collision_weather_depth_tile_count` 与 `collision_weather_depth_tile` 保留原网格位置、候选数与首项源。普通地图预览报告已核验瓦片的原发生项、来源坐标和深度树节点数。 `indoorexclusiontile` 的 `record-data` 同时核验已读节点数、有效叶数和默认完整状态的高度范围。

`world_weather_surface_author_enable` 报告 FF25 `gfx_map` 各天气行绑定的原 Weather 配置 +0x08 字节及启用状态。168、176 和 184 字节布局均可报告该开关。`world_weather_surface_base_wetness` 保留相应 Weather 配置的作者湿度，普通预览报告所选行的有效值。

`world_weather_state_phase_interval_count` 与 `world_weather_state_phase_interval` 报告原脚本区间。每条记录保留原脚本槽，并以 `start <= phase < end` 的规范化相位范围描述触发窗口。次级状态参数同时报告原值字和用于计时的相位门槛。

`world_environment_preset_source` 的偏移以 World 主体为基准。模式 8 的行计数、启用标志、选择槽和区域计数以环境预设主体为基准。`world_environment_preset_mode_8_lane_18` 以已绑定的 140 字节行表为基准，保留作者逐行值。`world_environment_preset_mode_8_region` 列出四类原 80 字节区域表的逐行选择、作者系数和掩码。字段偏移以对应区域表为基准，表槽以环境预设主体为基准。`world_environment_preset_mode_8_reference` 报告普通参考帧的倍率、本模式关闭或需要空间混合。帧内值由原运行时按相机、区域和状态选择后混合。

`world_environment_preset_spatial_table` 记录已核对来源和长度的空间单元、索引、形状及辅助体。偏移以环境预设主体为基准。具有空间分格的地图另报告 `world_environment_preset_spatial_grid` 和 `world_environment_preset_spatial_grid_axis`，保留各轴的原世界边界、整数起点和分格步长。形状数量按原类型和辅助引用汇总为 `world_environment_preset_spatial_shapes`。

FF24 `gfx_map` 的 `world_water_system` 保留同一原始水体绑定状态和瓦片数。覆盖选择器计数来自每个 48 B 瓦片的 +20，分别列出原全白代码图 `0xffff` 和 `0x4000`。`preview-read` 另报告实际绑定的覆盖代码图、原始图摘要和使用该图的水块数量。

FF24 和 FF25 的 `col_map` 报告 `collision_environment_row_count`、各行 `collision_environment_sky` 和 `collision_environment_light_selector`。行记录保留原凸体组数量、材质和天空序列 token，以及原方向光选择器。FF25 另列备用行数、备用状态索引的原上界、第二材质 token 和以度为单位的原主光角宽。计数偏移以碰撞图主体为基准，行记录偏移以环境区数组为基准。选择器是在原地图命名空间中查找灯光的输入。原 token 的绑定状态和像素输出在场景预览中核对。

FF24 和 FF25 的 `gfx_map` 报告反射探针计数及已解析的球谐数据字节数。FF25 已核对的 World 布局还报告原状态掩码与探针实例索引表范围。这些字段记录来源，实际间接光的着色与出图由渲染报告核对。

FF24 的 `world_reflection_probe_image_table` 和 `world_reflection_probe_image_reference` 分别报告原反射探针块中的两组图像表和各项引用。偏移为 World 中的原图像表指针槽，表项按原序记录。可解析的类型 21 引用报告原图像键、标志、尺寸、层数、格式及 mip 数。图像预览可从原 FF 驻留区或 XSUB 流读取已核验的 256×256、单层六级 BC6H 八面体纹理，并保留原数组维度。场景中的探针选择仍须核对对应的运行时索引。

FF24 的 `world_reflection_probe_octahedron_address` 报告 52 字节探针行的原图像地址。图像号取低 16 位，分区模式下高 12 位选择分区，`0xfff` 回到 World 图像表。`world_reflection_probe_descriptor` 报告 World 常驻描述，`world_reflection_probe_candidate_route` 保留分区候选的配对数及首个配对。`zone_reflection_probe_source` 核对分区头中的候选号、244 字节描述和图像载荷描述。激活、排序、纹理层分配和水面着色仍由运行时及渲染验证覆盖。

FF24 的 `zone_reflection_probe_image` 报告原驻留六级八面体图的字节数与 SHA-256，或原流键与声明长度。普通 `preview-read` 在 `reflection_probe_sources` 中保存常驻候选及解析到原描述的分区候选。外部分区沿同 World 的 `StreamingInfo` 文件表绑定，核对文件名、原键与分区头身份。空间盒、衰减距离和视差平面来自 244 字节描述。图像地址分别绑定 World 图像表、分区驻留载荷或分区声明的流对象，均核对六级八面体 mip。未绑定的来源保留诊断，水面实际采样由渲染报告验收。

FF24 的 `world_ct_sky_image_reference` 报告原天空间接光的细节遮罩、高度图、SVD 系数与基底，以及局部块索引与图集。可解析的原类型 21 引用显示图像键、原格式和范围。`world_ct_sky_block_enable` 保存 World +0x740 的原标量及其正值启用条件。

两种格式的 `gfx_map` 另报告回退球谐探针。内联原记录和变体表保留绑定、原行数及每行 29 个半精度字段中的非零和非有限值计数。FF24 内联偏移以 World 主体为基准，FF25 以原环境帧为基准并另报告碰撞备用上限、光照状态上限及回退状态表。已核验的 128 字节状态行还报告原光照掩码和换算指数。行偏移以所属表为基准。运行时实际选中的探针需另行核对。

FF24 和 FF25 的 `gfx_map_trzone` 另报告原神经光照网格头的存在状态和声明环境状态数。FF25 的 `zone_neural_light_grid_authored_point` 独立报告已核验的原回退采样坐标或作者关闭，状态缓冲的故障另有诊断。`zone_neural_light_grid_state` 列出已绑定原网格的尺寸。`zone_neural_light_grid_buffer` 保留原着色器槽、字节范围、步长及元素数。FF24 列出九个共用缓冲和独立的 `t9`，FF25 列出 `t0` 至 `t7` 及 `t8` 的变体和掩码。网格头的偏移以分区头为基准，状态记录以原指针表为基准，缓冲范围以各自的原分配为基准。

FF24 的 `gfx_map` 报告原方向光命名空间首段长度。FF25 的 `gfx_map` 报告原灯记录表长度和已核验布局的范围字段。`preview-read` 的 `lighting.rows` 逐行报告原选择器、作者关闭状态和冻结的 ComMap 灯光来源。

搜索中空格表示与，`|` 表示或，`!` 表示非，支持括号和双引号；优先级为 `! > 空格 > |`。例如 `zimo body`、`zimo | ghost`、`(zimo | ghost) !frontend` 和 `"完整名称片段"`。`AND`、`OR`、`NOT` 等英文单词始终纳入普通包含搜索，不作为运算符。引号中的内容按字面包含匹配，包含 `|`、`!`、`%`、`_` 也不解释为运算符或通配符；引号内的键不转换为定位条件。未加引号的原始键、标准化键及 `asset:<ID>` 可作为表达式叶子，仍保留原有定位语义。非法语法报告从 1 起的 UTF-8 字节位置与原因。CLI、桌面、计数和分页共用同一解析器与数据库谓词；`!` 只在已选来源和类型范围内求补，词库匹配继续遵守人工选择或唯一候选规则。

资产游标绑定安装的目录、名称和词库事实修订及本进程显示名称快照；其他连接修改这些事实后，新读取使旧游标过期，定义关系写入不会使资产游标过期。数据库读取视图本身仍固定完整事务快照；Database 重新打开后也须重新查询首页，多次命令连续浏览可用 `session` 保持同一进程。

同一 `ReadSession` 固定数据库和名称缓存，单条与分页选择一致；导出规划保持冻结名称。桌面名称发布后建立新会话刷新显示，不将实时覆盖混入既有冻结结果。来源筛选首次解析来源身份，同一会话复用映射；连续页游标只核验其单个文件身份。同一会话复用查询计数与类型摘要。精确总数及类型分布读取随来源事务维护的摘要；没有类型或单元过滤时，总数与跨来源跳页直接使用来源摘要。类型小表只在同一数据库快照内跨读取会话复用；名称提交只更新涉及来源的已命名数量。

资产详情先读取本页基础记录，再按去重后的名称域 / 名称键调用同一连接上的词库按键读取；每个复合键的名称、候选数和人工选择状态一次返回，不在每条详情 SELECT 中建立整份词库的聚合临时索引。单资产与关联资产详情复用相同的名称准备路径，歧义及派生候选规则保持一致。

宽范围文本查询先用单元计数摘要选择查询路径：较小的版本 / 类型 / 路径范围保留逐候选查询；较大范围先用 FTS5 trigram 索引定位去重文本，再用原始 LIKE 谓词核验完整字面子串。索引只提供候选，不改变大小写、下划线、百分号、反斜杠及布尔表达式的既有含义。少于三个 Unicode 字符的文本在需要完整候选时扫描去重文本；短词首屏仍可沿稳定顺序提前停止。精确资产身份和完整键继续走原有索引。

命中文本通过原始键与名称反查索引定位资产及词库复合键；仅解析库中存在对应资产的去重键，按完整 source_id / key_domain / name_key 读取有效名称后再关联资产。人工选择、歧义及派生候选仍使用 effective_dictionary 的规则，不在候选 SQL 内建立来源级解析聚合临时索引。按数据库快照和当前词库选择缓存最多四份各不超过 8 MiB 的全局候选 ID，独立统计连接可复用；安装、来源和类型范围随后应用，候选不会因另一筛选条件被提前裁掉。精确计数仍按完整筛选和事实修订缓存。

可重建的搜索文本与 FTS5 索引保存在同库，格式版本独立于业务表。已有库首次打开新搜索格式时重建投影，准备成本单列。资产原生键和名称证据直接进入投影。普通和派生词库候选只在其域与键已有资产时进入搜索投影。首次登记或最后一次移除该键时，目录事务同步维护引用。词库发布汇总差集后按文本批量更新。最后一个引用移除时同步删除倒排记录。词库人工选择只影响查询时解析。空库目录批量发布期间暂缓维护，结束时集中构建；未就绪快照回退到基础记录扫描及按键解析，query_indexes_ready 为 false。中断后的同格式待建状态在后续显式刷新结束时恢复，打开数据库不隐藏补建这批工作。搜索投影重建不修改原始资产、名称事实或业务 user_version。

`freshness: unverified` 表示本次查询未核对物理文件。名称和物理路径不作为资产身份；预览与导出仍重新校验完整来源。`query_ms` 只计服务查询墙钟，不含进程启动和 JSON 输出。

Frostbite 来源中，`ref.object_key` 标识该 TOC 内的 bundle header 视图或 `toc-chunks`。使用 `catalog-query --source <安装目录> --source-id <TOC来源ID> --unit <object_key>` 查询明确视图；`unit_ordinal` 和 `unit_locations` 保留原生 bundle 顺序及目录头位置。成员 `ordinal` 保持来源内原顺序，`locations` 列出物理路径、offset / stored_size、逻辑 offset / size、原始 token / metadata；EBX 候选还带自己的完整原生键与类型。多个位置保留真实歧义，不暗示内容相同或已选择最终版本。目录路径与范围均不代表模型 / 材质 / 贴图读取能力。

`catalog-objects` 从数据库按页读取已索引包对象，可按 `--source-id`、`--format` 和 `--search` 筛选。原始范围、remote_only、内嵌目录的来源修订和槽位范围分别保留；查询不再扫描或解包容器。外部载荷对象不自动冒充可预览的资产。

内部引用查询只读取匹配条目和游标。浏览器与 CLI 列表显式请求全局摘要，类型数量按冻结读取会话汇总一次，避免每个名称或引用查询重复扫描整个安装。

FF24 外部依赖按原生类型和键读取冻结目录中第一条真实定义，并核验该定义的完整来源。`model-data` 和 `preview-read` 可以用 `--dependency-asset <目录资产ID>` 明确指定来源。提供方核对指定资产的类型和键，同类型同键的冲突选项会被拒绝。预览归档保存完整选择。
