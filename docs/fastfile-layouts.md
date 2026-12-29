# FastFile 布局更新

FF24 和 FF25 读取器在启动时装入 TOML 布局。运行中的读取始终使用已装入的快照。默认文件随程序部署在 `asset-layouts/`，本地覆盖放在配置目录下的 `asset-layouts/`，文件名与默认文件相同。普通安装的配置目录位于 EXE 旁。便携安装使用便携根目录的 `config/`。修改后重启程序即可使用新布局。

FF25 用 `ff25-feature-settings.toml` 的 `sections` 引入 AI、车辆和角色等分卷。可以按资产所属分卷修改或发放 TOML。分卷使用同一个结构及根种类命名空间，引用可以跨文件，重复定义在校验时拒绝。入口和所有分卷一同决定布局版本。

结构声明给出大小、字段编码、计数、引用和子体次序。C++ 读取器负责逻辑流、引用绑定、压缩和载荷算法。目录、原始资产页、预览和导出从各自实际读取的来源取得对应布局。原始页按原生遍历已观察的绑定展开引用。

FF24 登记 250 种类型，其中 240 种有原生盘面读取路径。FF25 登记 424 种，其中 420 种有原生读取路径。只登记类型的条目继续报告实际支持状态，已核验的有界源字节仍可查看。布局中的未知字段使用原字节或已确认的编码显示。

### FF25 按来源构建选择布局

同一个 FF25 版本号可以对应不同游戏构建。通用结构分卷用来源的 `changelist` 区分布局。例如 `ff25-feature-settings.toml` 中的 ComMap 根保持 16 字节，构建 29648188 使用 496 字节的子体。只改根长度无法描述这个差异。

```toml
[root."29"]
record = "ComMap"
build = { changelist = 29648188, record = "ComMapCod25" }
```

`build` 命中时优先使用指定记录。其他构建和没有构建号的来源沿用原有候选规则。若差异只在标签分支，修改 `wire_reference` 的 `choices` 即可。按声明顺序选取首个匹配项，将已核验的构建分支放在通用候选前。单项使用 `changelist` 或 `wire`，不能混用。例见 `ff25-particle-layouts.toml` 中的标签 4、7、74、76。

仅当来源的分发函数确实没有该标签时，才在对应标签声明 `absent_changelist`。该构建继续执行字段的未知标签规则。不要用它绕过长度、引用或范围错误。修改后用同一程序重启，核对受影响的实际记录、原始页和其他构建的读取结果。

### cod25 地图与流式引用

cod25 构建 29648188 发布 407 个游戏类型。FF25 提供方把不同构建的类型按名称哈希合并，TOML 的根编号是提供方编号。不要把游戏序号直接当成根编号。例如 cod25 的 gfx_map 序号为 40，对应提供方根 41。

地图引用按记录所属来源的有效构建信息解析。配对更新时取已校验的目标元数据。几处等长结构尤其需要注意。

- `ff25-feature-settings.toml` 的 `[world_body].build` 选择世界表体。构建 29648188 对应 `WorldB370Cod25`。天气行、尾部数组与世界外壳分别声明，改动数组时还需核对计数来源和 `read_order`。
- MapEnts 的 2376 字节根和地图分区的 400 字节根都存在等长变体。引用跨文件时，由被引用记录的来源决定其字段布局。
- `ff25-streaming.toml` 中 `StreamingInfoCod25` 使用 224 字节目录。文件行宽 40 字节，额外名称行宽 32 字节，从索引 1 开始参与候选收集。读取和展示共用这份声明。
- `[map_sources]` 声明名称扩展掩码及实体、AI 子集的请求标志。目录、构建号、地图名称键和元数据摘要共同限定候选。未能确定唯一来源时保留诊断，不能按文件遍历顺序选取同键记录。

结构读取成功表示该记录按预期长度走完。内容读取还需验证绑定、外流和对应内容解码。原始页的 `walk_completed`、预览支持状态和内容审计结果分别报告。更新旧的自定义分卷时，应以同版发布配置为基准重新合并本地字段改动。

### FF25 配置记录与共享引用

FF25 读取器也会按实际读取顺序核验根变体。Vehicle 的 13768 字节变体在 `+0x34a8` 读取带标签数据，GameType 的 1040 字节变体在 `+0x3d8` 读取属性。NameplateSettings 有 1120 字节的根，Suit 有 10016 字节的根。SuitAnimationPackage 的根仍为 56 字节，数组可使用 1224 字节的行。只比较根大小无法选定这种子体布局。

名称池保留首次登记的值。读取已登记的不可变名称时，只在首次登记之前的未解析记录中查找可能更早的同键写入。后续记录对同一键的引用不改变这项判断。此前有未限定范围的缺口、可能存在更早的写入或存储仍不可信时，读取器保留依赖诊断。共享缓存和资产注册表分别核验。

`preview-read` 的 `body_range.walk_completed` 表示读完声明范围。通用配置记录含有未解释字段时，预览仍可以是 `partial`。ScriptBundle 的属性覆盖情况还可通过 JSON 的 `partial` 字段检查。

### FF25 模型布局

FF25 模型布局的 `schema_version` 为 2。`SharedBuffer.overlays` 声明外流分支的 `geometry_stream_key`，并在该分支的原始页中替换驻留分支的长度和标志字段。两种解释可使用同一段原始字节。更新已有模型覆盖时，从随当前程序附带的声明带入该分支。

`ff25-model.toml` 的 `XModel` 决定根子体次序。`XModelSkeleton` 声明骨架计数、私有子体引用和矩阵字段，`ff25-model-children.toml` 声明模型的嵌套行和按来源选版的子记录。`Subdivision` 的载荷声明给出计数源、整数截位、单位字节和逻辑流，原生遍历、原始页和模型预览都采用这些值。将 `XModelLod.size` 从 72 改为 80 前，先核对真实来源的行宽及字段位置，再验证整段读取边界。原始页可用 `preview-read --data-path /lods` 查看实际绑定和行距。

`ff24-model.toml` 给出模型、LOD、骨架、表面集及其子结构的声明。`ff24-xanim.toml` 给出动画根、通知、轨道和流包装的声明。`read_order` 按实际盘面消费顺序列出子体，`count` 指向同一结构中的计数字段。字段的名称、偏移和编码也用于原始资产页，可用 `preview-read --data-path /surfaces/0/color_offset` 检查实际来源的字段位置和原始值。

FF24 的骨架数组可指定字段计数，也可用 `count_role` 指定总骨骼数或扣除根骨骼的数量。原生遍历、绑定姿态、原始字段和 CAST 源读取共用行距。需要保留原盘面字节的模型与材质私有快照携带解释这些字节所需的坐标。

`ff25-xanim.toml` 声明两种标量布置的起点、共同的子记录顺序及解包动画流的槽表。动画读取和原始资产页通过旋转、平移分组和总骨骼数选择根布局。原始页可展开本地描述，动画读取和导出沿来源绑定的流进一步解码曲线。

`ff24-text.toml` 给出本地化字符串、NetConstStrings、KeyValuePairs 以及字符串行的声明。`localize` 命令和原始资产页共享这些字段位置。`projection_groups` 可把多个 `overlays` 合成为一个分支的原始字段视图，例如 FF24 动画外部流包装。

FF25 的 `ff25-text-and-table-layouts.toml` 同时供目录的文本可用性、有界读取、共享池回退和原始页查询使用。NetConstStrings 根据根标签选择字符串行或原始字行。VisionSet 的尾长度保留声明整数宽度的加一回绕。字符解码仍使用请求选择的码域。

`ff24-configuration.toml` 声明配置资产及材质动画、向量场和粒子模拟的有序子体。`action = "asset"` 指定原生引用类型，`action = "cstring"` 读取已绑定字符串，`action = "array"` 使用声明的计数、对齐与元素。数组的 `element` 可以引用同一文件中的子记录，原始页沿真实绑定展开元素。`presence` 指定原生读取器的本地内联方式。`action = "payload"` 读取非空槽对应的本地原始载荷。`eager_count` 先求计数，支持按计数字段宽度计算的 `count_factors`，也可通过 `count_if_nonzero` 选择使用计数或零长度。

`ff24-scriptbundle.toml` 声明 FF24 ScriptBundle 的内嵌对象、双数组和标签分支。其他配置根可用 `record = "ScriptObject"` 与 `action = "script_object"` 读取内嵌对象，字段宽度取自该对象的声明。原始页按源字节位置展开子对象。配置引用和角色组装从同一布局的 `projection` 取得属性数组与标签角色，并沿各自冻结的来源读取。

FF24 OperatorList、Operator 和 OperatorSkin 的原始字段、皮肤引用、默认皮肤与显示键来自 `ff24-configuration.toml`。武器蓝图的 `inline_array` 在父记录内按元素声明与 `fixed_count` 逐行读取子体。原始页沿同一声明展开已绑定的引用，武器组装按装备槽读取对应原行。

FF24 BlendSpace2D 的 `alternative_element` 在读取根计数后，用选择字段的掩码决定每一行的实际类型。动画引用、内容检查和原始页沿该声明读取同一组行及索引。地表与瞄具的有符号计数先读取槽和数量，再判定是否消费行。地表末尾载荷在子记录中声明逻辑流 11。

FF24 的 AIAnimSet 和 AIAsm 在遍历子体前读取 `root_selector`。嵌套记录的 `selected_payload` 按该值选择引用的记录、对齐和物化方式。原始页与动画配置查询沿同一分支读取已绑定的记录。

FF24 的 Vehicle 配置按内嵌记录与已绑定子体展开，包括末行较短的轴记录。AIMarkup 的 `recursive` 引用继续读取同一记录，目标的 `recursion_limit` 指定可进入的递归子体深度。

FF24 Attachment 和 Weapon 的 `name_field` 使来源名称和原始页使用同一个字段。WeaponDefinition 的 `direct_reference_order` 指定领域引用报告使用的直接槽及其顺序。原生遍历仍执行完整 `read_order`，配装从同一布局取得模型槽、组表及武器定义。

FF24 的 AnimClass 与 PlayerAnim 使用命名计数和子表。动画引用查询与内容审计读取同一份声明。字段的 `stream` 可以指定单个载荷的逻辑流，返回后继续执行父记录中的下一步。Mayhem 的 `selected_payload` 在每条动画记录内选用自己的数据和通道布局。`count_terms` 指定按顺序读取的乘数，可引用 `count_parent` 指定的直接父记录。`count_product_width` 指定回绕的整数宽度，`count_divisor` 在乘积后取整数商。通知复用 XAnim 的行、参数和脚本索引规则。

FF24 StreamingInfo 将根资产组、分区文件行和已绑定的范围表放在同一布局中。`kind_from_parent` 读取组内的目标类型，`indexed_array` 从该行对应的已绑定父计数表取得长度。原始页可用 `preview-read --data-path /directory/0/transient_files` 查看地图场景读取器使用的分区文件表。效果地图和效果分区还共用 `WorldEffectRuntime`，`count_round_up` 按原生整数宽度对齐元素数。

FF24 Terrain、VhmData、VtmSurfaceMaps 和 CollisionTile 使用同一套原始字段与原生遍历。地形和 World 中的 `data_reference` 与 `streamed_payload` 复用已核验的长度、选择位和流规则。原始页按位置和结构大小展开嵌套记录，因此父结构与位于首字段的子结构可以共用起始字节。

FF24 WaterSystem、WaterBuoyancy 和 WaterVisibility 在布局中声明水体网格、瓦片和图像槽。地图读取复用网格及水体图像声明，并按同一份瓦片选择器核对元数据报告和原始页。

FF24 CollisionMap、ComMap 和 GlassMap 的根及子表由布局声明。地图实体和碰撞地图复用原碰撞描述。灯光预览和记录报告从 ComMap 声明取得两组灯表、共同 ID 表及行内字段。

FF24 AIPaths、NavigationMesh、TacticalGraph 和 AIRegionGraphs 复用声明的有符号计数和引用槽规则。内嵌 `variant` 可用 `selector_mask` 选取路径树的分支或叶。`count_terms` 的 `difference` 按原顺序读取范围起止，按声明的整数宽度计算页数。先完成除法再使用 `count_post_bias`。

FF24 GraphicsZone 的几何分支、阴影、烘焙光照、贴花和反射探针由布局描述。`data_context` 为某个记录临时选用原生 DataReference 上下文，离开该记录时恢复父作用域。分区从其他包物化时，场景使用实际分区持有者的冻结布局。

FF24 GraphicsMap 的分区数组有固定槽数，另有实际在用的分区计数。原生遍历按声明读取每个槽，预览和诊断按实际计数核验几何引用。地图几何、静态放置、阴影、天空、天气和反射探针在原始页显示对应的子表及原生位置。`count_terms` 的 `sum` 先后读取两个同宽字段，`count_bias_if_nonzero` 在原计数非零时加上声明的增量。

FF24 World 和 XSurf 使用同一份压缩三角形表与顶点查找行。地图绘制行和静态放置记录的字段同样供原始页、场景以及材质重读使用。独立的 FF24 XModel 私有子记录从 `ff24-configuration.toml` 取得图像、材质槽和尾部数组的大小、计数及逻辑流。

FF24 MapEntities、MapEntityZone 和 EffectMap 声明各自的有序子体。`script_string` 保留原 FF 索引并在原始页使用同源字符串表。`count_parent` 连接记录和其父记录，计数中的 `parent = { field = "…", depth = 2 }` 可引用沿该链向上的两级计数。MapEntities 的水体光学剖面、瓦片与 WaterVis 槽也供地图场景读取。

FF24 根表的 `fixed_body = true` 表示已证实的原生包装只读取根记录。LightDefinition、FootstepVfx 和 Movie 则声明各自的有序图像、效果引用或有界字节载荷。

FF24 VFX 的 `selected_payload` 决定模块子记录的大小、对齐和后续读序，包含尺寸已知但内部用途未解释的分支。原始页沿共享、私有或普通别名的实际绑定查看所选记录。ImpactTypeToImpactFxTable 声明独立的名称、索引、特效表和流 11 尾载荷。

FF24 DDL 的 `linked_records` 通过每条定义的同型后继槽前进，保留读取范围和定义顺序。原始页按实际绑定列出定义，每条定义继续使用自己的字段和子表声明。DLog 和 SoundBankList 同样从各自的声明读取名称、散列、列或原始键数组。

FF24 HardwareConfig 和 EcsAsset 的 `tree_children` 声明同型子节点槽、计数和对齐。原生遍历按深度优先读取节点，原始页可逐层打开已绑定的节点数组。硬件设置的字符串由各自的标志控制。Font 的 `extra_count` 将载荷的尾字节计入已绑定范围。

FF24 SoundBank 和 SoundBankTransient 共用外层布局。独立声音表和音库内嵌声音表分别声明各自的槽位、数组及读取顺序。原始页可沿音库的别名子表查看已绑定的声音、调制器和扬声器映射。

FF24 EquipmentSfx 的 `count_from` 引用同一记录中先绑定的固定数组行。布局校验会检查读取顺序、行号和计数字段宽度。只有后续载荷槽非空时，读取器才从已绑定行获取该数量。

FF24 Scriptable 的选择记录声明共用状态、条件表达式和已知事件分支。`count_unless_equal` 在两个同宽字段相等时使用零长度，原生引用槽照常处理。递归事件和表达式按声明检查原有深度上限。XAnimNode 的五个已核验分支和 XCompositeModel 的固定表、计数表使用同一套动作。

`ff25-feature-settings.toml` 声明功能配置的根和子体。`root.*.alternatives` 按优先级连接已支持的来源变体和对应结构，`read_order` 指定实际消费顺序。数组可以用 `fixed_count` 或引用已声明的计数字段。`deferred_count` 在判定槽需要物化后求数量。`extent_after_reference` 保留先打开绑定再读取计数的格式路径。VehicleTrick 用 `repeat_assets` 在选择条件匹配时，按指定次序重访同一内嵌记录的引用。BehaviorSequencer 的 `variant` 根据选择字段跟进内嵌布局，`inline_array` 逐行跟进同一记录，原始页沿实际绑定展示这些分支。GameModeInit 的 `source_request` 声明在来源请求中止步的位置和条件。多个根与子体共享带标签数据和 GPU 缓冲区描述符。原始页可以通过 `preview-read --data-path /data_descriptor/count_18` 检查 OperatorList 已绑定的内嵌记录。

FF25 根变体的 `also` 要求额外的来源选择条件同时匹配。字段的 `when` 指向该记录中的选择字段和允许值，如 VisualScript 只在对应标签下读取 CString。UnlockFeed 的原生长度按 u64 相乘回绕，声明用 `wrap_byte_extent` 选择这一行为。

两种格式的地图雾曲线和调色场景读取会使用来源快照中的 FogSpline 与 GradingClut。图像槽和原始参数位置与原始资产页共用。FF25 PostFxBundle 按来源选择根大小，尾部图像以声明的顺序和步长读取。

FF25 相机、事件和流几何的 `extent_before_reference` 在打开绑定前核验长度。`count_add` 求两个声明计数的和，`count_when` 用已知条件决定使用计数还是零长度。XCam 和 Mayhem 的通知行复用同一个声明，`script_string_physical` 消费原读取器在物理流中单独存放的脚本索引。

FF25 Perk 的 104、208、232 字节根布局在 `ff25-misc-layouts.toml` 中分别声明。三者都在 `+0x08` 读取 DataArray。208 和 232 字节布局的两个 ImpulseMotion 引用分别位于 `+0x60 / +0x78` 和 `+0x60 / +0x90`。原生类型序号随构建变化，配置按类型哈希映射后的内部种类引用资产。

FF25 Character 的 `retain_source` 保留由脚本字段和物理流值组成的完整源键，角色组装使用同一份布局查找头部、身体及辅助模型。240 字节根在 AI 设置前读到 `+0x88` 的脚本字段，处理 `+0x60` 引用后还要读 `+0x8c`。名称数组、变体数组和三个别名槽相对 232 字节根后移 8 字节。布局读取成功后，显示名称仍取决于角色声明的名称来源，完整结构检查还会单独核对资产引用。

FF25 Camo 保留 1272 字节根。1296 字节根先处理 `+0x150` 的脚本字段，再按顺序读取 37 个图像引用、`+0x130` 的 MaterialAnimationParams、两个粒子系统引用，最后读取 `+0x138` 的 MaterialAnimation。该槽引用已有定义，不能仅凭相同键值将其视为新的资产注册。

旧式列表用 `sign_extend_count` 保留原有的长度转换和越界诊断。MetaBoneList 按来源选择旧字节表或选择器行，选择器行按标签声明载荷尺寸。

FF25 WeatherState 的 `pool_choice` 对同一尺寸的两种记录先读取共用前导，再比较曲线表槽所指向的已核验名称池载荷。证据相同时使用来源的已知选择位。原始页沿选定记录显示子表，地图时钟、脚本区间、次级参数和天气层使用相同的字段位置。

FF25 World 的包装槽与五种已核验体尺寸由布局声明。`world_body.alternatives` 按来源选择主体，主体、环境帧、分区以及天气表都沿实际绑定读取。场景和原始页使用同一份分区绘制、反射探针、烘焙光照、贴花和神经光照网格定义。

FF25 分区允许主体和子表各自选择匹配的尺寸。数组的 `wire_element.before_binding` 在绑定前决定元素类型。此分支可用 `require_slot` 要求槽非空，并用 `preferred_wire` 指定来源已确定的优先项。子记录的 `wire_choice` 可按三种条件触发来源探测。`when_any` 中一组字段均非零即满足条件。`when_different` 要求指定引用槽非空且两个同宽字段不同。`when_positive` 要求槽非空且指定计数为有符号正值。任一条件成立即可探测。成功读取后记录实际选择，后续字段读取沿用同一变体。

同一槽可用 `asset_variant` 按选择值声明资产种类和诊断地址。内联资产数组可用 `owner_asset_slots` 保留相对于所属记录的引用诊断坐标，原始页仍可按数组行查看。确有重复读取的原生记录在 `read_order` 中重复列出字段，同时在 `repeat_reads` 中为每次额外读取声明一次。结构字段只声明一次。

FF25 XAnimSet 的事件槽用 `wire_reference` 先按当前行的选择字段选分支，再依次尝试 `choices` 声明的来源标记。附有 `root_kind` 的选择项只在相应根类型下生效。选择项省略 `record` 时，该来源的分支不消费引用子体。`select_after_binding` 将选择推迟到引用确实内联物化时，池内复用沿用已有绑定。若同一内嵌记录的布局由任一来源标记触发，`wire_choice.alternate_wire` 可声明第二个标记。

FF25 ParticleSystem 通过 `probe_slot` 在匹配标签后保留空槽行为，`unknown` 声明现有拒绝范围、豁免标签和诊断。粒子子体可各自指定数组顺序、来源变体和逻辑流，原始页从同一次遍历展开 `/components`。AIAsm 的 `selector_from_parent` 引用其父记录声明的选择字段。装备音效的 `count_from` 从已经绑定的固定行表取计数，向量场的 `count_from_image` 从已绑定图像所属来源的布局取计数。对话行的 `probe_zero_count` 保留零计数时原加载器的布局探测。

FF25 WeaponBlueprint 的 `attachments`、`overrides`、`images` 和附加部件槽同时供原生遍历、配装关系和原始页使用。`owner_asset_slots` 将内嵌行里的资产引用保留在所属记录的槽坐标上，适用于蓝图部件和 WeaponTunables 曲线组。

`wire_reference` 的选择项可用 `also` 指定任一额外标记也能触发同一分支。`bound_variant` 给已物化且宽度匹配的引用声明另一个可用布局。动画包与音效包按不同的内联绑定时机选用载荷，原始页保留最终绑定的子记录。

FF25 的 `ff25-streaming.toml` 为 StreamingInfo 声明目录变体、资源描述、姿态长度和三类文件名表。目录、来源请求和 World 按同一份绑定布局验证文件名、原键和行索引。姿态帧长度仍取同一绑定表中对应的原生行。原始页可沿 `/directory/Contents/file_rows/0/text` 查看已绑定目录中的首个文件名。GameModeInit 的来源请求也复用配置中的模块数组和前台模块槽。

FF25 `count_post_scale` 在计数除法后乘上声明的值，用于保留绘制位表原生的字节范围。绘制表的模型、材质、缓冲引用和逻辑流沿 `read_order` 读取。

FF25 Mayhem 按来源选择根，并跟进普通或压缩的描述符。`extent_after_reference` 先判断引用是否需要本地读取，再求 `count_terms` 的乘积与字节范围。FF25 按声明宽度拒绝乘法溢出。现版尾表可通过 `stream` 将子载荷读入指定的逻辑流。

FF25 地形按来源选择根和地表行。高 LOD、AVT、贴花及地图元数据读取已绑定的同一批表。VHM 的银行、节点、纹理元数据及上传范围由布局声明，地被读取复用坐标、地表图层和高度页定义。896 字节根须结合构建区分 42 与 44 字节的图像索引记录。两者共用 568 字节地表层行，按同一世界来源绑定独立裁切图，不能按扩展布局的内联裁切树读取。参见[紧凑地形](ff25-visibility-shading.md#terrain896)。

FF25 世界放置按 WorldDraw 布局声明曲线、地被和环境实例的字段及行宽。紧凑布局和扩展布局的环境姿态分别为 28 和 32 字节。地被从同一来源解析地形伴随图，整页裁切先于高度回退。参见[非普通静态集合](ff25-visibility-shading.md#compact-placement)。

FF25 虚拟纹理图通过颜色索引组定位两枚独立的页引用。配置可用 `buffer_inline_element` 声明已证实的 GPU 描述符内联行，原始页和纹理读取使用该行定义。GPU 描述符仍按原有逻辑流读取完整字节范围。

FF25 水体的根按实际来源选版，网格、瓦片、岸线和图像槽供原生遍历、原始页和地图读取使用。`value_rows` 给按值读取的表提供逐行字段，绑定仍按原值载荷处理。体素格式的 `reference_variant` 用选择字段确定引用记录，`reference_record` 用 `target` 声明固定的引用记录。只有需要本地读取时才跟进这些子记录。

FF25 地形声明三个根及各自的子体。`wire_element` 在非空本地引用的计数读取后选择地表行，原始页沿实际绑定显示步长。地形的高 LOD、图像索引和贴花读取共用各来源的字段，`wrap_count_product` 保留部分字节表原有的无符号回绕计算。

FF25 BlendSpace2D 的 `alternative_element` 根据根中的标志位选用不同的引用行。WeatherTile、World 的稀疏天气表和预览共享瓦片行、坐标缩放及图像槽声明。既有流缓冲区的 `stream_buffer` 声明给出计数、选择标志及本地载荷掩码。

FF24 程序骨骼的 `variant` 步骤通过 `selector` 指向父记录中的选择字段，并用 `alternatives` 将选择值配对到内嵌结构。原始页展开选中的结构，未登记的选择值保留原字节。动态骨骼、曲线与布料的模型快照读取同一份声明中的范围和绑定。

FF25 ScriptBundle、ParachuteData、ContrailData 和 MapEditorPart 共享带标签数据声明。原有能在读取中断后检查固定前缀的功能配置根使用 `bounded_prefix`，从同一份字段位置投影该范围，按已绑定情况报告引用。

FF24 和 FF25 各用自己的 `*-sndasset.toml` 声明声音头和原生存储分支。原始资产页、音频准备和 WAV／FLAC 导出读取相同的字段。Raw Opus 的包边界和 PCM 帧数核验由原有解码器执行。

FF25 SndAsset 的 `storage_builds` 可以按有效目录元数据中的 `changelist` 声明存储位。存在配对 FP 时使用已校验的目标元数据。cod25 的 `29648188` 在同一 64 字节根中以 `0x30` 判断存储分支，已核验的内联 Opus 取值为 `0x20`。未登记的来源继续读取默认声明。

`ff24-sound-tables.toml` 声明固定声音表、SpeakerMap 的两个分支及全局声音表的数组和引用。两版的 `*-physics-events.toml` 声明物理 SFX／VFX 的规则组与有序子体，保留实际事件类型的引用解析方式。

两版的 `*-physics-debug.toml` 声明根、内嵌的世界网格表和实际缓冲区。字段用 `record` 引用同一文件中的内嵌结构时，宽度取自该结构的 `size`。`*-physics-fx.toml` 声明积分器、物理特效形状头和本地 TAG0 载荷槽。原始页和形状预览还共用该文件声明的内部形状类型、凸包行和质量属性。

两版的 `*-physics-asset.toml` 声明物理资产根、按类型绑定的效果和事件数组、模型的碰撞描述及 Ragdoll。模型碰撞用 `model_collision.ragdoll_selector` 选择引用类型，原始页沿原生读取实际绑定的位置展开。FF25 Ragdoll 的两种根分别声明内嵌描述和碰撞槽。

`ff25-physics-asset-tag0.toml` 声明碰撞载荷的原生类型表、成员和已核验字节范围。`projection` 的 `member` 按名称引用同一类型表，可使用 `bodyCinfos.offset` 这样的嵌套路径，字段偏移和宽度从成员声明取得。碰撞预览和原始页共用刚体、约束、凸包和变体布局。`constraint_sequence` 声明每个已核验约束的 atom 名称、类型值和展示顺序。

FF24 `ff24-physics-asset.toml` 中的 `Tag0*` 记录用于经过 TCRF 身份校验的原始页回退，以及相同来源下凸包数组和刚体向量的读取。绑定到外部反射库时，常规 TYPE 和 ITEM 仍从那份经过核验的反射来源取得。

`ff24-physics-library.toml` 声明物理库的载荷槽、选择顺序和预期列表类型。FF25 在 `ff25-array-roots.toml` 声明三个独立物理库的根和 TAG0 类型。两版内部都有自带类型元数据的载荷，原始页根据已绑定载荷里的类型、条目和引用表展开。

两版的 `*-image.toml` 声明图像头、驻留和流式分支以及流描述。FF25 分别声明两种流描述位域的位置、宽度和单位。原始资产页显示同一布局中的字段，预览、DDS 导出及材质图像准备沿来源读取。

`ff24-material.toml` 声明材质根、TechSet／DecalVolumeMaterial 分支、图像绑定及常量表。原始页、材质程序准备和导出从同一布局读取描述符与子表。`ff25-material.toml` 声明材质的两种根、绑定表、图像引用、常量及 GPU 状态槽。`ff25-techset.toml` 声明 TechSet、Technique、Shader 和着色器字节码包装。原始页展开已读取的槽，材质与原生导出沿同一绑定取得实际值及着色器数据。

`ff24-shaders.toml` 声明计算与库着色器、TechSet 掩码、Technique 的四个阶段槽和有序子体。私有着色器按声明的条件区分驻留载荷与外流资源键，DXBC 包装由同一文件描述，DXBC 自身仍按标准容器读取。

FF25 的独立计算着色器组、候选记录和库着色器载荷也在 `ff25-techset.toml` 声明。原始页沿原生读取已绑定的记录展开字段，原生着色器导出按每条记录的实际来源选择布局。

FF25 的 Weapon、Attachment、蓝图和武器参数使用自己的分卷。来源标签和配置字段决定原生子体，配装及命名读取同一份结构。Scriptable 可按来源标签选择根并递归展开不同的子体；子体通过显式计数源读取父记录的值。

FF24 地图的探针、光照、贴花和 HwConfig 使用地图与配置声明。FF25 World 的环境预设、天空光照、天气体、深度和投影也从已绑定的 World 布局取得字段。两版场景算法保留参考图、区域权重和解码的业务语义。

## 布局包

发布包包含 `manifest.json` 和 `asset-layouts/*.toml`。清单记录每份声明的 SHA-256。程序校验清单、文件摘要和各读取器实际接入的声明。安装完成后原子切换配置中的激活记录，当前包的上一份版本仍可回退。程序启动时遇到损坏的当前包会尝试上一份包或随程序部署的默认布局。手动覆盖通过声明校验后才应用。

在仓库根目录使用以下命令。便携发布也携带同一脚本，在对应的程序版本目录中运行，并在 `-Config` 传入便携根的配置目录。

```powershell
pwsh -File scripts/layout-package.ps1 -Action Pack -Package out/layouts.zip
pwsh -File scripts/layout-package.ps1 -Action Check -Package out/layouts.zip
pwsh -File scripts/layout-package.ps1 -Action Install -Package out/layouts.zip -Config <配置目录>
pwsh -File scripts/layout-package.ps1 -Action Rollback -Config <配置目录>
```

`Pack` 默认读取已构建的 Console 旁的布局文件。用 `-Layouts` 指定编辑后的完整 TOML 目录，用 `-Console` 指定用于校验的产品版本。已解包的发布目录可以直接交给 `QCoDex-Cmd.exe layout-package-check --directory <发布目录>`。

## 按来源选择布局包

同一安装中各物理资产根可选择不同的已安装布局包。用 `Install -KeepActive` 将包存入配置目录并取得清单摘要，默认激活记录继续使用当前版本。

```powershell
pwsh -File scripts/layout-package.ps1 -Action Install -Package out/layouts.zip -Config <配置目录> -KeepActive
```

在配置目录保存 `asset-layout-sources.toml`。每项 `root` 填实际 FF／FP 或嵌入 FastFile 的容器所在资产根的绝对路径，`package` 填安装命令返回的 `manifest_sha256`。

```toml
schema_version = 1

[[source]]
root = 'D:\Games\Example\assets'
package = '<manifest_sha256>'
```

重启后，匹配此根的 FF24 和 FF25 读取固定使用该包且核验对应的实际格式。其他根使用默认激活包和本地覆盖。来源绑定配置有错误时，程序保留有效的默认布局。回退默认激活包使用 `Rollback`，回退指定资产根则编辑对应的摘要值。

目录刷新会比较该来源当前的布局修订和上次发布时的修订。发生变化的来源重新读取，原始身份仍吻合的资产保留现有引用。

修改盘面尺寸、顺序或计数后，用目标 FF/FP 执行 `parse-audit` 并检查实际消耗边界。短范围读取可能先完成目标资产，后续发生项的校验才暴露错位。涉及字段、引用、预览或导出的改动也要运行相应的产品入口。
