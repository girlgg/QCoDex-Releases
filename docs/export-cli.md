# 导出 CLI

本文说明当前可用命令。[资产字段与多目标导出设计](export-architecture.md) 记录文件目标的 C++ 接口和后续扩展。Blender 和 Unreal Connect 支持模型、完整拼装及[离线地图静态几何](#地图静态几何)。

```powershell
QCoDex-Cmd.exe export list --resource <安装ID>
QCoDex-Cmd.exe export describe --exporter builtin.model.cast
QCoDex-Cmd.exe export plan --resource <安装ID> --asset <资产ID> --output <目录>
QCoDex-Cmd.exe export run --resource <安装ID> --all --type <类型ID> --output <目录>
```

`list` 查询实际绑定；安装包含多个格式时按真实成员汇总 `identities` 和绑定，单格式仍保留 `identity`，混合安装不声明统一格式。`describe` 返回该注册导出器自己的参数描述与默认 `configuration`。`plan` / `run` 必须明确选择 `--asset` 或 `--all`；后者可用 `--text`、`--type`、`--source`、`--generation` 筛选。规划固定来源和范围，执行独立重读原始来源。

## 地图静态几何

FF24 的 `native:24:00000032` 和 FF25 的 `native:25:02dbd7a1` 地图根支持 `builtin.scene.package`。在桌面导出选择 Map package，或指定地图发生项执行以下命令。只提取这两种地图根的原始序列化时请改用 `builtin.scene.original`，其他原始类型的绑定不变。

```powershell
QCoDex-Cmd.exe export run --resource <安装ID> --asset <地图ID> --exporter builtin.scene.package --output <输出目录>
```

请一起保留同目录下同名的 `.qcmap`、`.qcgeo`、`.qci`、`.qctex`。入口保存原型、分区、网格、材质、投影和数量，三个附件分别保存共享几何、放置和纹理。Blender 和 Unreal 接收插件 1.4 均可选择可信入口，先校验附件长度和摘要，也兼容旧版三文件几何包。已有交付按导出面板的文件策略处理。若已导出旧版文件，请使用新目录或选择覆盖，默认跳过已有目标。

- Blender 启用下文的接收插件，在 File → Import → QCoDex Map 选择入口。重建到当前集合，保存工程后保留。重复导入请选另一个父集合。
- Unreal 启用 QCoDex Connect，在 Tools → QCoDex Connect 选择入口，目标使用未占用的新目录。保存的关卡位于目标目录下的 `<入口名称>/Map`，需自行打开。命令行沿用 `-run=QCoDexConnect -Input=<文件.qcmap> -Destination=/Game/<目录>`。保存中断后检查已写入的包，再选择新目录重试。源网格保留三角形，若 UE 生成渲染索引时减少面数，仅接受差额恰好等于该网格重合顶点面数的情况，完成消息单列减少量。

两个版本都读取原始世界表面、模型放置和材质声明。模型选首个有网格的档位，多部件会产生多个对象或组件实例。地图按以下范围重建。

- `surfaces.slots` 将网格槽映射到材质，-1 表示未解析。材质保留原始字段、资源编号、图像槽和缺失诊断。按长边 1024 请求原生 mip，将首个二维平面转换为 RGBA8 PNG。每个 `images` 条目给出在 QCT1 附件中的字节范围，空范围保留诊断。此格式用于离线编辑，原始压缩纹理另用图像导出。
- 自动连接可确认的基础色，覆盖图按红通道 0.5 阈值近似剪裁，未识别的输入保留为可编辑贴图节点。Blender 图像随工程打包，Unreal 按采样方式共享纹理。实际游戏的多层混合、照明、风动与动态效果不在交付范围。
- FF24 保留可读取的原始世界网格和静态植被。FF25 有独立高度来源时，以最高可用高度页生成 Terrain 分块，按覆盖和裁洞表去面。放置点和裁洞所在块保留精细网格，远处降密并缝合边界。由虚拟纹理、图层及支持的地形贴花烘焙基础色、切线法线、粗糙度和环境遮蔽。地被按模型实例重建，`ground_cover` 为模型放置表的零基序号，对应 Blender 对象属性 `qc_ground_cover` 和 UE 组件标签 `GroundCover`。
- 两版均将读取到的独立静态颜色贴花裁到正向接收面，按投影 UV、遮罩和覆盖率生成图集。入口 `projections` 保留原投影及图集定位。静态剪裁不复现按视距、深度和法线连续衰减或仅改变表面法线的分支。地形内的贴花不会再生成投影网格。

检查入口 `diagnostics`、`surfaces.slot_issues` 和导出警告。统计仅涵盖实际读到的内容。Unreal 按文件流校验和读取几何与纹理库，单张 PNG 和布局文件各自须小于 2 GiB。跨地图缓存和地图实时推送见[地图导出设计](map-export.md)。

## 批量读取和统计

计划保留原有发生项和目标顺序。执行时，同一安装下连续且来源身份相同的项目共用一组文件句柄和依赖快照。即使同组，每条资产仍核对冻结引用、目录依赖、来源观察及文件状态。换组时释放上一组解析结果，在途编码独立持有发布所需的引用。预览数据不参与导出。

- `opened_groups` 和 `reused_groups` 统计目标准备时新开的来源组和再次核验使用的来源组。不同目标、预取均可计入。
- `source_reads` 和 `source_reuses` 统计原始读取请求及同一发生项内的复用。模型 LOD、图像选择和骨架绑定等按实际参数区分。StringTable 的 CSV 和字典 JSON 可共用一次解析。原始序列化使用独立读取合同。
- `package_builds` 和 `package_hits` 统计 FF25 配置及脚本文件批量读取成功构建或复用的包图。已命中解码结果的记录可以不进入包图查询。没有发生物理读取也可能发生来源核验。
- 详细结果在 `report_path` 指向的 JSONL 中，CLI 摘要的 `items` 只保留前 100 项。成功计数按目标文件计算，多个格式同时失败时，按资产统计需要合并同一发生项。

## RawFile、LuaFile、GscObj 和 GscGdb

FF24 与 FF25 的桌面和 CLI 共用以下绑定。默认的 `builtin.file.decoded` 写出逻辑文件，`builtin.native.original` 继续提供原始存储字节与来源索引。若要检查结构，可选 `builtin.file.json`，或通过 `preview-read --previewer builtin.preview.data` 浏览同一组字段。

| 类型 | 默认输出 | 结构与清单 |
|---|---|---|
| RawFile | 按扩展名散列选择后缀，未知时使用 `.bin` | 核验解压长度，去除容器声明的存储后缀，保持文件正文不变。JSON 提供 UTF-8 正文或最多 4096 字节的十六进制前缀及截断标识 |
| LuaFile | `.luac` | 读取 0x83 和 0x84 字节码的原型、指令、上值、常量池、子原型索引及原始调试区。`builtin.file.listing` 输出 `.luasm`，列出原始指令字和操作数，保留未命名的槽 |
| GscObj | `.gscbin` | 读取 0x8B、0x1A、0x1B 和 0x1C 程序的模块键、代码区范围、包含、导入、导出、字符串引用及重定位表。`builtin.file.listing` 输出 `.gscmap` 链接记录。代码区保留在程序文件中，`codeDecoded=false` 表示未解码 VM 指令 |
| GscGdb | `.gscgdb` | 按根布局中的长度和绑定读取调试载荷。内部调试记录尚未核实，结构标为 `partial` |

例如同时导出 Lua 字节码、结构和指令清单，三个目标共享同一次来源读取。

```powershell
QCoDex-Cmd.exe export run --resource <安装ID> --asset <资产ID> --output <目录> --exporter builtin.file.decoded --exporter builtin.file.json --exporter builtin.file.listing
```

解析只读取数据，不执行脚本，也不恢复源码。解压失败、长度不符或来源失效会使导出失败。逻辑字节可恢复但内部结构无法确认时，字节文件仍可导出，JSON 标出 `partial=true`，报告附带 `partial_structure` 诊断，对应清单返回 `unsupported_layout`。核验时应同时检查成功目标中的诊断。完整的原生容器、附属数组及上下文请使用原始导出器。

## ScriptBundle 与 StringTable

FF24、FF25 均可在桌面导出或使用 `export run`。按实际绑定选择默认格式，也可显式指定下表中的导出器。两类资产均保留 `builtin.native.original`。

| 资产 | 导出器 | 输出 |
|---|---|---|
| ScriptBundle | `builtin.scriptbundle.json`（默认） | 有序属性、子对象与列表 |
| StringTable | `builtin.stringtable.csv`（默认） | UTF-8 逻辑行，不添加推测的列标题 |
| StringTable | `builtin.stringtable.json` | 列类型、三组索引、值字典和辅助字 |

```powershell
QCoDex-Cmd.exe export run --resource <安装ID> --asset <脚本资产ID> --output <目录>
QCoDex-Cmd.exe export run --resource <安装ID> --asset <表格资产ID> --output <目录> `
    --exporter builtin.stringtable.csv --exporter builtin.stringtable.json
```

FF25 ScriptBundle 的 `representation` 决定 JSON 如何表示共享对象。默认 `auto` 在存在共享引用或原生读取计数超过 100,000 时使用图，其余保持原有树形结构。`tree` 强制展开，遇到环、原生读取超过 100 万项或展开超过 200 万个 JSON 值时报告资源限制。`graph` 强制按对象编号输出。FF24 仍支持 `auto` 和 `tree`，不提供图身份。

图文件使用 `schema=qcodex.scriptbundle.graph/1`。从 `root` 的 `$ref` 读取节点编号，例如 `n0`，在 `nodes` 按编号查找字典条目数组或列表对象。对象按首次访问顺序编号，仅在本文件内有效。递归访问时记录当前路径，避免重复展开环。`nodeCount`、`edgeCount`、`sharedReferences`、`backEdges` 分别统计节点、引用边、再次引用和回边，`elementCount` 为去重后的读取计数，`maxDepth` 是首次访问深度。图总是保留类型和原始载荷，`pretty` 开启时每个节点定义另起一行。共享引用本身不会触发 `partial`。可将以下配置传给 `--options`。

```json
{"version":1,"values":{"representation":"graph","pretty":true,"typed":true}}
```

ScriptBundle 默认 `typed=true`、`pretty=true`。根 `entries` 以源顺序保留重复键，`key` 和可用的 `secondary` 均为原始十六进制字。条目记录 `tag`、解释类型、`payload` 和解析后的 `value`，已核验名称单列。指针载荷只在该次来源布局内有意义。未知值保留标签和原始字，`partial` 提示投影仍有未解释的值。该 JSON 不承诺还原打包前的源文件或逐字节重新打包。

要将唯一键对象写成紧凑的键值对，可将以下内容保存到 `--options` 指定的文件。简洁模式仍用原始键，遇到重复键或缺键时该对象保留条目数组，未知类型保留完整条目。

```json
{"version":1,"values":{"typed":false,"pretty":false}}
```

StringTable 按 `columns[c].values[columns[c].indices_1[r]]` 取第 r 行第 c 列，行列从零开始。`indices_0`、`indices_2` 和 `auxiliary` 单独保留。符号写成十六进制字符串，超出安全整数范围的 i64 在 JSON 中写成十进制字符串。CSV 遇到逗号、引号和换行时使用双引号转义，空字符串写为两个引号，空引用留空。未知列类型拒绝 CSV 导出，可选择字典 JSON 查看标签。缺失必需数据或索引越界会报告错误。

FF25 的 ScriptBundle 文本和 StringTable 字典字符串共用预览的原生读取规则。首字节在 `0x80` 至 `0xBF` 时，读取器按来源绑定的 `source-text.json` 码域调用已有字符串正常化器。同一资产内复用同一原生位置的处理结果。普通文本保持原样，编码空串仍为字符串。缺少码域或单条字符串无法正常化时保留原始字节和诊断，不尝试其他构建的码域。

遇到非 UTF-8 字符串时，JSON 用 `{"rawBytesHex":"99ab"}` 这样的对象保存原字节，带类型的根标记 `partial=true`。CSV 用 `@bytes:99ab` 表示原字节。以 `@bytes:` 或 `@text:` 开头的正常字符串会多写一层 `@text:`，读取时只去掉最外层前缀。报告的 `invalid_utf8` 警告分别统计字典值或逻辑单元格。文件可成功写出，文本含义仍需核实。无法编码为 UTF-8 的诊断也会以十六进制记录，以便继续处理后续项。

## 一次导出多个文件目标

```powershell
QCoDex-Cmd.exe export run --resource <安装ID> --asset <模型ID> --output <目录> `
    --exporter builtin.model.cast --options cast.json `
    --exporter builtin.model.fbx --options fbx.json `
    --exporter builtin.model.gltf --options gltf.json
```

把 run 换成 plan 可只核对计划。每个 `--exporter` 新增一个目标，紧随其后的 `--options` 只配置该目标，省略则使用该工厂默认值。允许同一工厂使用不同配置。每个目标须支持范围内所有已绑定的类型。显式工厂与 profile、格式快捷参数互斥。

单目标保持原目录。多目标在输出根下依次使用 `1-builtin.model.cast`、`2-builtin.model.fbx`、`3-builtin.model.gltf` 等子目录，分别管理主文件、贴图和冲突。命名模板中的资产序号不会因目标数量变化。CLI 共用文件名模板、冲突策略和分目录开关，C++ 调用方也可逐目标配置。

计划的 `input_count` 是来源数，`targets` 是目标列表，`total` 是交付数。原有顶层输出和选择字段保留首目标信息。预览和报告按资产、目标顺序列出 `input_index` 和 `target_index`，均从零开始。每次交付独立发布，`--stop-on-failure` 也阻止同一资产后续目标发布。报告的 `source_reads` 与 `source_reuses` 分别统计原始读取尝试和导出层复用，包含预取。相同 LOD、依赖和图像请求的三个模型格式通常只需一次读取和两次复用。

## 配置

`--exporter <ID> --options <JSON文件>` 指定工厂及配置；省略 options 使用默认值。例如：

```json
{"version":1,"values":{"scale":0.01,"lod_mode":"all"}}
```

混合资产可用 `--profile <JSON文件>` 按绑定选择工厂：

```json
{"schema":"qcodex.export-profile/1","selections":[{"binding_id":"<绑定ID>","exporter_id":"builtin.model.cast","configuration":{"version":1,"values":{}}}]}
```

profile 与 exporter / options 互斥，也不能与便捷格式参数混用。`export-inspect` / `export-assets` 保留快捷入口，`--plan-only` 对应规划，`--out` 等同 `--output`。覆盖和失败策略用 `--existing`、`--stop-on-failure`；缺失的指定图像流正常经 CDN 补齐。

动画 CAST 可无绑定；FBX / glTF 需通过 `bind_model` 提供完整模型引用，取自单模型 `export list` 的 `sample`。缺骨、稳定标识歧义或模型仅支持参考姿态时拒绝绑定动画导出。绑定帧与预览共用有效姿态求值，导出仍独立重读原始来源，不消费预览快照。

CAST 动画同时写出源通知轨道，遵循 [官方 v2.01 Blender 插件](https://github.com/dtzxporter/cast/releases/tag/v2.01)的 `NotificationTrack`：同名通知合并为一个 `ntif` 节点，`n` 保存名称，`kb` 保存无符号整数帧数组，并保留同帧重复事件。名称优先使用来源已解析文本，否则保留原始标识哈希；两者均缺失时记录未导出的通知索引和帧。源 `frame_absolute` 取最近整数帧，不偏移到 Blender 的起始帧；导入插件负责起始帧偏移。此路径只保存通知，不解释游戏控制事件或转换声音别名约定。

## Live Connect

Windows 同机直连支持普通模型和完整拼装。选择一个仅可信用户可以写入的本地目录，两个插件可以同时绑定它。每种插件在同一目录只允许一个接收端。连接期间，向该目录发送实时请求的本机程序有权触发工程修改。只在使用时开启。

1. Blender 安装下文的 [ZIP 插件](#blender-工程)，进入对象模式并选定可写集合。从 File → Import → QCoDex Live Connect 选择目录。接收后手动保存。切换工程自动断开，也可在原菜单选择 Disconnect。
2. Unreal 安装 [QCoDex Connect](#unreal-connect)，在内容浏览器选择目标目录，点击 Tools → QCoDex Live Connect / Disconnect 并选择同一目录。插件自动保存该目录下按来源 ID 分配的 `QC_…` 子目录内的受管资产包，重复点击停止。不会保存关卡。
3. 桌面模型导出选择 Blender 或 Unreal Connect，勾选 Live Connect 并选上述目录。CLI 增加 `--live`。可只指定一个目标。实时模式不需要启动额外的 Blender 进程，不创建独立成品、不按格式分目录。请保留默认文件策略，不启用按资产分目录。

```powershell
QCoDex-Cmd.exe export run --resource <安装ID> --asset <模型ID> `
    --output <连接目录> --exporter builtin.model.blender --live

QCoDex-Cmd.exe compose --resource <安装ID> --root <定义ID> `
    --assembly --export-dir <连接目录> --lod-mode all `
    --model-format blender --model-format unreal --live
```

也可在关闭 Unreal 编辑器后运行以下命令持续接收，空闲超时按秒计，默认 300。不要与编辑器同时写同一工程。

```powershell
UnrealEditor-Cmd.exe "<工程.uproject>" -run=QCoDexConnect `
    -LiveFolder="<本地连接目录>" -Destination="/Game/Imports" -IdleSeconds=300 -unattended -nop4
```

每次导出主动发起一次交付。插件持续监听，返回就绪、工程身份、操作和保存状态。不会自动监听游戏文件变化或把工程编辑写回游戏。CLI 的结果项用 `project` 记录请求 ID、版本、工程、消息及 `saved`。成功状态为 `created`、`updated` 或 `unchanged`。最后一种表示来源版本已接收，不会修复手动删除的对象。每个目标独立提交。

### 增量范围与编辑保护

请将发送端和两个插件一同升级到实时协议 `qcodex.live/2`（插件 1.2）。离线 `.blend` 和 `.qcue` 保持原格式。重复导出时选同一来源与目标集合或内容目录。两个目标选同一连接目录可以共用缓存。

- 首次发送写入所需附件。再次发送仍核对原始来源、当前设置、依赖及内容摘要。几何、蒙皮、来源与材质按部件和 LOD 分块，贴图按图像分块，拼装关系单独成块。只改变贴图像素时可复用不变的几何与绑定，只改变放置时可复用局部顶点。相同版本不再修改工程。
- CLI 的 `project.written_blocks`、`written_bytes` 是本目标新写入的附件数和字节数，`reused_blocks`、`reused_bytes` 是复用量。桌面结果显示 Delta 与 Reuse。计数不含控制消息、入口清单和接收器内部读写。第二个工程首次创建时也可能全部复用。
- 连接目录下的 `.qcodex-blocks-v2` 包含原始资源，按来源保留最近一次成功交付用到的块。请使用可写、支持硬链接的本地 NTFS 目录。缺块、摘要不符或无法创建硬链接时重新编码。断开连接且无任务运行时可以清除该缓存，下一次会重建。缓存不参与工程保存。
- Blender 保留对象、局部变换编辑、约束、材质替换和已有节点图，更新未改动的受管图片和父节点放置。匹配的表面可更换几何与顶点组。检测到本地网格或权重编辑、形态键或共享数据时，拒绝覆盖受影响的表面。骨架层级和标识兼容时，可更新未改动的参考姿态。
- Unreal 只重建变化的 LOD，放置和骨骼映射会影响使用该节点的层。保留已有网格和共享骨架资产，更新网格的参考姿态和逆绑定矩阵。先保存本地网格修改。已替换的材质槽及检测到用户编辑的材质不会被重置。新材质和贴图可能创建新包，旧包保留。
- 可以从最高层追加更多 LOD。减少层、改变骨架层级、改换已有部件或材质身份等无法可靠匹配的改动可能返回 `live_conflict`。旧实时工程首次升级宜先发送相同来源及层，缺少局部网格基线的旧层将拒绝覆盖。离线导入的对象不会自动接管。保留两个版本时请选择新目标集合或内容目录。
- `live_disconnected` 表示尚未提交，请检查接收端与目录。`live_outcome_unknown` 表示提交后缺失有效回执，请先核对工程。插件失败可能留下内存修改或已保存的包，不提供跨包或跨工程回滚。

## Unreal Connect

**安装和输出**

[QCoDexConnect](../modules/export/unreal/QCoDexConnect) 是 Windows x64 的编辑器插件。将整个目录放入工程的 `Plugins/`，按工程使用的引擎版本构建 Editor 目标并启用插件。若使用已编译的插件包，将其解压到 `Plugins/`，确认路径为 `Plugins/QCoDexConnect/QCoDexConnect.uplugin`。当前构建基线为 UE 5.8.4。QCoDex 端可以在没有 UE 的机器上导出。

```powershell
QCoDex-Cmd.exe export run --resource <安装ID> --asset <模型ID> --output <目录> `
    --exporter builtin.model.unreal
QCoDex-Cmd.exe compose --resource <安装ID> --root <原生定义资产ID> `
    --assembly --export-dir <目录> --model-format unreal --lod-mode all
```

普通模型和[组装树中的单个模型](ui-operations.md#资产导出和组装)均可在桌面选择 Unreal Connect。完整拼装可以重复指定不同的 `--model-format`。多目标时接收目录为 `unreal/` 子目录。选择或传输文件时保留 `.qcue`、`.qcgeo`、`.sources.json`、拼装的 `.composition.json` 和贴图相对目录。贴图默认使用 PNG。可用 `--no-textures` 省略拼装贴图。

**接收到当前工程**

1. 在内容浏览器选择 `/Game` 下的目标目录。接收会创建并保存同名子目录内的新资产。已有目录会被拒绝，请更换目录或输出名称。
2. 从关卡编辑器 Tools → QCoDex Connect 选择可信的 `.qcue` 文件。也可先用 Tools → QCoDex Connect: Wait / Stop 选择一个已存在的专用可信输出目录，再从 QCoDex 导出。再次点击可停止等待。等待只处理目录顶层下一份新增或更新的交付，同时出现多份时请手动选择。跳过已有文件不会触发等待。
3. 在新目录中打开 Mesh 检查层级、材质和骨架。插件仅新建资产，不修改当前关卡。QCoDex 的成功报告只确认交付文件已发布。工程保存状态以接收端提示或命令行退出码为准，磁盘保存中途出错时，已经保存的包可能保留。

也可在关闭目标工程后使用同一插件的命令行入口，避免与打开的编辑器并发写入。

```powershell
UnrealEditor-Cmd.exe "<工程.uproject>" -run=QCoDexConnect `
    -Input="<完整路径.qcue>" -Destination="/Game/Imports" -unattended -nop4
```

**重建边界**

- 已声明正 Z 向上且每米单位数有效的来源按导出比例转换为厘米，并反射 Y。各部件按参考放置合入一个网格，节点没有重复施加变换。每个来源 LOD 对应独立的 UE 层，使用导入拓扑，屏幕切换阈值采用逐层减半的初值，可在工程内调整。
- 有骨架时创建 Skeletal Mesh、Skeleton、插槽及映射后的线性权重。多根时补一个公共根，未蒙皮的曲面在骨骼网格中刚性绑定根骨。无骨架的独立模型使用 Static Mesh。UE 构建可能合并顶点或量化权重，原生变形、细分和材质运算不保证完全重现。
- 贴图按附件创建 Texture2D，材质中保留有图像的原始槽参数，只连接已声明的 base_color。无法解码的图像会导致接收失败。活动网格最多写入前四层骨骼网格 UV 或前八层静态网格 UV 及第一层顶点色。网格的编辑器 Asset User Data 保留源资产 ID、来源 LOD 号、节点变换、对应骨名，以及原始清单、局部几何和 JSON 字节。保留插件以便后续读取这些附加数据。

## Blender 工程

安装 Blender 后，将 `blender.exe` 或 `blender-launcher.exe` 放在 PATH 中。也可在启动 QCoDex 前设置环境变量 `QCODEX_BLENDER` 为程序的绝对路径。导出时启动独立的后台 Blender，使用出厂设置并禁用工程脚本自动执行。桌面可从组装树的模型行右键导出完整拼装，命令行使用 `compose`。

```powershell
QCoDex-Cmd.exe export run --resource <安装ID> --asset <模型ID> --output <目录> `
    --exporter builtin.model.blender
QCoDex-Cmd.exe compose --resource <安装ID> --root <原生定义资产ID> `
    --assembly --export-dir <目录> --model-format blender --lod-mode all
```

单目标直接生成 `.blend`。组合多个格式时在 `blender/` 子目录交付。打开工程即可查看首个 LOD。切换层级时在 Outliner 中同时调整各 LOD 集合的视口和渲染开关。

**追加到当前工程**

1. 在 Windows Blender 的插件设置中从磁盘安装并启用 [qcodex_receive](../modules/export/blender/qcodex_receive) 插件 ZIP（压缩包顶层保留 `qcodex_receive/` 文件夹，包含 `__init__.py`、`writer.py`、`map_import.py` 和 `live.py`，升级前停用旧版单文件插件）。只需独立工程时可跳过插件。
2. 在对象模式选定可写 Collection，选择 File → Import → QCoDex (Receive next .blend)，指定一个已创建的专用可信输出目录。多格式时选择实际的 `blender/` 子目录。
3. 从 QCoDex 导出到该目录。插件只等待目录直接下新建或更新的一个工程，发布锁释放后将根集合追加到选定 Collection。Esc 可取消等待。已有且被跳过的文件不会触发接收。不要在这个目录同时投递多个工程或使用按资产分目录的批量模式。
4. Blender 提示追加成功后自行保存工程。目标集合已有同一来源时会拒绝重复追加，可以选择另一集合保留两个版本。导出报告只确认文件发布，插件接收和当前工程保存分别确认。

**重建范围**

- 部件父对象保留参考放置和来源标识，局部网格按导出比例缩放。每个 LOD 集合包含独立网格实例，共用一副参考骨架。依照原始 bone_map 建立顶点组，指向同一组合骨骼的权重合并。绑定使用 Armature 线性蒙皮，原生混合、帧重建与蒙皮后细分等近似在报告中列明。
- UV 按来源层号命名并翻转 V，保留顶点色、来源法线、切线和符号。按原始材质槽创建图像节点并打包图片，只连接已声明的 base_color，未知用途留在节点上。贴图和原始材质字段不等于完整游戏着色器。可用 `--no-textures` 省略拼装贴图。
- 同名 `.sources.json` 保存各层的来源、材质绑定、骨架和原始变形数据。拼装另带 `.composition.json`，保存节点、边、锚点和挂接关系。工程根集合也引用相应内嵌 Text，移动工程后仍可读取。重新构建时避免再次应用父对象变换。

## 文件布局

- 各目标目录直接保存资产及依赖，并保留跨进程互斥文件 `.qcodex-export.lock`；计划和报告留在数据根 `staging/export-plans/`。
- `--filename` 默认 `{name}`，取资产名称末段；`#` 指定编号宽度。批量无 `#` 时自动加序号，冻结顺序不因失败而改变。`--individual-directories` 为每项建立同名目录。
- 模型 CAST、FBX、Blender 在同一文件保存所选 LOD。glTF 多 LOD 使用 `<名字>_lodN.gltf` 及 `.bin`。
- CAST 贴图位于 `_images/<材质名>/`，`<材质名>_images.txt` 保存 `semantic,image_name`。语义写原始数字标识 `unk_semantic_0x...`，不猜贴图用途。

`run` 与桌面共用应用持有的批量任务，按冻结计划顺序发布，下一项原始读取可与当前项编码重叠。配置资产在来源边界且系统物理和提交余量充足时，还可并行准备下一组首项，最多在当前编码之外准备两项。拼装和遇错即停策略不启用跨组并行；桌面可在资产边界暂停 / 继续，关闭导出面板不终止任务。CLI 在调用线程等待同一 Task，并向 stderr 合并输出阶段、计数和单位；已结算的批次向 stdout 写出报告 JSON，含单项失败或不支持时为 `status=incomplete`，取消时为 `status=cancelled`。错误诊断仍写入 stderr，退出码保持非零。取消 / 失败报告保留成功、失败、跳过及取消项和实际输出，退出码读取同一核心终态。

### 模型通道和原始字段

模型按 LOD 独立读取并持有不可变来源。CAST、FBX、glTF 读取同一份几何通道，按原始层顺序写出有效 UV 和顶点色。FBX 每层翻转 V，主层名称保持 UVMap，其他层按顺序编号。glTF 的 TEXCOORD_n 对应 UV，COLOR_n 为四分量归一化无符号字节，按原色字从低到高保留。导出这些通道不表示目标软件已重建游戏的材质运算。

CAST 继续保留原始附加属性和四分量 tangents，常规切线仍写入 vt。FF24、FF25 独立材质 JSON 的 material 节点增加 native_fields 与 bindings，保留提供方声明的原始字段和 semantic、slot 数值对。slot 对应 slots 中的原始 index，不按贴图名称推测含义。各格式支持的原生附加字段范围不同，完整物理序列化仍由支持 Original 的来源提供。

### 模型蒙皮

CAST 模型统一用 `sm=linear` 写出，保留基础网格和已核验的原始骨骼索引、权重。普通 DQ、weight-blend、帧重建、帧因子及提供方标记为仅参考姿态的曲面仍携带蒙皮。报告按 LOD 和曲面列出近似项的顶点数与来源变形信息，包括预览使用蒙皮后细分的曲面。原始混合字作为来源元数据保存。

旧版 CAST 配置中的有效 `deformation_mode` 或 `allow_reference_pose` 会在读取时移除。新配置与桌面表单统一使用线性蒙皮。FBX / glTF 继续默认要求受支持的变形，`allow_reference_pose` 可将受限曲面写为无蒙皮参考几何。绑定动画导出仍核验原始模型的变形能力。

### 完整拼装

桌面组装树的「导出」使用当前模型行的原生选择。为区分同一根下的皮肤、角色组合和武器外观，桌面单项拼装的 `.composition.json` 保留原始 `root`、`roots` 并附带 `selection_id`，工程包 `asset_id` 和 Blender 集合 `qcodex_source` 使用该选择身份。切换语言、文件名或格式参数不会改变身份。原有 CLI 工程按原身份接收，首次从组装树导出会建立独立对象。Blender Live Connect 请使用 1.2.1 或更新版本的 QCoDex Receive。

```powershell
QCoDex-Cmd.exe compose --resource <安装ID> --root <原生定义资产ID> `
    --assembly --export-dir <目录>
```

默认交付最高层 CAST。也可以在同一计划里指定多种格式，例如同时导出三种格式的所有共同 LOD，并允许 FBX 和 glTF 对不支持的曲面回退到参考姿态。

```powershell
QCoDex-Cmd.exe compose --resource <安装ID> --root <原生定义资产ID> `
    --assembly --export-dir <目录> --lod-mode all `
    --model-format cast --model-format fbx --model-format gltf --allow-reference-pose
```

- 单目标直接写入指定目录，多目标按格式使用 `cast/`、`fbx/`、`gltf/`、`blender/`、`unreal/` 子目录。每个目标独立发布主文件、同名 `.composition.json` 和附件。已有主文件沿用 skip 策略。可用 `--no-textures` 关闭贴图。显式 `--output <关系.json>` 单独保存检查图，不代表任一目标已成功。
- `--lod-mode highest` 选择 0，`--lod-mode one --lod N` 精确选择一层。`all` 从第 0 层读取各部件目录，按编号递增导出共同可用层，报告缺层或不可用的编号。已选层读取失败会使该目标失败，不以别层替代。CAST 每层一个模型，FBX 多层使用一个 LODGroup，glTF 多层按 `_lodN.gltf` 和 `_lodN.bin` 成对写出。
- 每层共用一套组合骨架。位置应用参考旋转和平移后再缩放，法线和切线只旋转，关节按 `bone_map` 映射。CAST、FBX、glTF 的 `node_<节点号>_mesh_<来源网格序号>` 都已应用放置，重建时避免二次应用。关系文件保留根、来源引用、定义和锚点、挂接边、原始 placement、bone_map、组合骨架和选择证据。CAST 还记录 node_id、part_index 和原始关节。
- CAST 保留线性近似并报告相关曲面。FBX 和 glTF 默认拒绝不支持的原生变形。`--allow-reference-pose` 仅让受影响的曲面以无蒙皮参考几何写出。两种格式的 `.sources.json` 按资产 ID 和 LOD 保存来源骨架、网格原始关节和权重、混合及帧数据、细分、原始属性、材质槽、原生材质字段和图像对应关系。附件保留重建依据，导入主文件不会自动执行原生变形或材质算法。

当前完整拼装仅接受具备一套已核验组合骨架的图。若图只有成员关系、未完成挂接、存在未解析几何或映射越界，完整导出会失败。FF24 头身使用原生零标签映射，附加部件缺少放置时也不会自动补单位变换。角色与武器之间没有已核验的统一骨架时不能合并。

### 拼装部件

`compose --root <原生定义资产ID> --output <关系.json> --export-dir <目录>` 使用提供方核验的皮肤或武器外观。省略 `--assembly` 时按独立几何资产去重，可用 `--no-textures` 关闭图像写出。`--skin` 接受原生皮肤键。武器可用 `--blueprint` 选择已声明外观，用 `--attachment <槽ID>=<选项ID>` 选择提供方公开的档位。输出为各几何部件的 CAST 和贴图，以及显式请求保存的关系 JSON。关系保留完整部件引用、参考放置、挂接及骨骼映射。

节点 `role` 为 `geometry`、`skeleton_anchor` 或 `definition`。只有几何节点进入模型编码，原生零几何锚点保留在参考骨架及挂接图中。必需部件未解析时会报告实际失败原因。显式提供的完整模型引用须匹配所选原生部件或检查图中的原始模型键。

拼装使用关系文件中的参考放置。CAST 部件使用同一线性蒙皮写出路径，并在对应导出项记录近似曲面。

FBX 保持 Maya Z-up、米和 FBX 2014 输出约定；坐标系与单位是声明，不额外执行轴变换，导出缩放及 UV 的 V 翻转由格式适配处理。骨骼原始标识、参考 / 默认姿态、提供方载荷和绑定核验等既有 `QCoDex...` 属性继续保存，载荷只序列化、不解释。动画保留原始帧时间，明确帧率与时间范围，并对三条欧拉旋转曲线执行 SDK Unroll。SDK 同步写入阶段报告百分比并在 SDK 进度回调边界响应取消；不保证即时中断，失败 / 取消的事务临时输出不会发布。

模型 / 材质导出读取 `native_fields`，不依赖预览或视口。发布失败恢复本次替换，已提交产物不因迟到取消被报告为回滚。

FF25 由原生材质读取器同时建立材质槽和导出字段。已核验的 112 / 120 字节布局各自保留原始头和绑定的图像引用，不在模型导出中重新判读材质布局。

导出规划通过同一只读事务固定目录和名称视图，临时去重由 Database 管理；执行仍按冻结引用独立重读原始来源。各导出器拥有默认值、参数解析、校验及 `config/exporters/<导出器ID>.json`，不使用全局导出参数仓储。绑定到特定资产的参数只属于本次请求，不保存私有定位载荷副本。

## 交互与执行

桌面模型导出在独立窗口选择格式、参数和目标，各格式保留本次打开的草稿。窗口读取原始 LOD 以预览主文件，点击「导出」后冻结执行计划并读取完整正文、骨骼和声明贴图。其他资产及混合类型使用同一个独立窗口，按绑定和格式保存本次草稿，按组首项预览文件名。整个执行保留一个可观察的主任务，暂停在资产边界生效，取消保留实际已发布、失败、跳过及未完成数量。

CLI 使用同一格式的同步 `prepare` / 编码合同（单项 `execute` 组合这两步），默认值、JSON 解析和校验均来自注册实现。`export-image` 的单文件快捷入口也使用 PNG / DDS 导出器及相同来源校验和事务；不会消费预览副本。输入提供方未声明完整正文时，TXT / JSON / BIN 保留 `unsupported_export_source`，不会用元数据冒充正文。

音频 WAV / FLAC 保留 `builtin.audio.wav`、`builtin.audio.flac` ID 和 `qcodex.audio` 输入合同。桌面音频面板进入同一通用导出选择和参数流程，格式由实际绑定发现；导出独立准备原始 PCM，不读取播放器 / 波形缓存，也不应用播放选区或循环。FLAC 的压缩级别 5、4096 帧块和未指定扬声器位置的 metadata 由 FLAC 导出器维护。

PNG 导出独立重读所选原始 mip，使用首层 / 首面及中间深度切片，不消费缩略图或视口副本。曝光范围仍为 0.25..4，RGB 曝光在浮点转 RGBA8 前完成，Alpha 不乘曝光；例如原值 RGB=2、曝光=0.25 时得到约 128，避免先截断到 255 再变成 64。浮点值不自动启用色调映射，超出范围在最终 8 位量化时裁剪；普通整数按类型范围映射为显示值后应用显式曝光，PNG 不保留原始高位深。单通道导出先提取所选 RGBA 通道，再编码 Gray8。PNG 编码器只接收准备完成的 RGBA8 / Gray8，不处理预览参数或文件发布。DDS 保留原生载荷及既有二维单层封装限制，尺寸与 BC 边缘块计算复用标准布局核验。模型 / 材质 PNG 附件使用相同原生载荷及 mip 核验，不要求生成 RGBA 或预览尺寸字段；必需贴图缺失和提供方 unsupported 原因仍拒绝发布。

FF25 图像及附属图像共用安装内的明确共享流绑定，先读取本地 XSUB，再查询游戏缓存和应用缓存；请求最高质量或指定 mip 时正常下载缺失图像流；`local_highest` 只读取可用本地数据和缓存。图像声明尺寸与实际选中 mip 尺寸分别报告；完整原生 mip 链缺段时保留真实失败，不以单段可读替代完整导出验收。

C++ 后台入口为 `exporting::Service::start_export(request)` 与 `invoke_export(request, inspection, context)`，执行器在服务装配时绑定。每个目标内每个绑定组的 GUI 参数确认只发生一次，接受的参数写入冻结计划，执行不再调用参数页。根任务顺序推进规划和来源准备，可在配置来源切换时借用一个 IO 任务，与单个 CPU 编码任务重叠；发布和报告按计划顺序推进，停止策略后的预取输入不编码。暂停在本项发布并结清读取后的安全边界生效；`RunResult` 保留实际发布报告，TaskView 观察不消费结果。

输出事务统一原始资产与渲染 PNG 的已有文件策略及依赖发布；两类输入保持独立身份。TXT / JSON / BIN 只在主 Registry 登记一次，各自核验完整正文及其输入类型，正文写入供模型 / 材质附属文件复用。产物关闭后以强只读 lease 保留摘要及收据，登记、清单和发布前复核可复用该观察范围内的 SHA-256；改名需要释放 lease 时重新建立观察，不省略来源、依赖和发布链校验。

FF24 `builtin.animation.original` 和 `builtin.model.original` 分别提取原生动画、模型的物理序列化及加载器引用，不要求曲线或几何能够解码。类型 116 等配置仍通过 `builtin.native.original` 保留原字段和声明来源；不求值混合空间或控制器。

模型导出配置的可选 `dependency_selections` 是 `{ "assets": [完整 AssetRef, ...] }` 对象。FF24 按实际类型和原键核对来源，同键冲突或未消除的歧义会失败；引用、依赖和 lease 在发布前继续核验。材质与图像读取使用原始 `native_fields`，未知语义不补默认。

### FastFile 原始脚本字符串

`builtin.native.original` 的 `native-index.json` 保留既有块、引用和字段。FF24 的 `source_scriptstrings` 指向 `context/scriptstrings.json`，索引借用 `context/directory-prefix.bin` 中的表头、各 8B 指针槽、编码字节和终止 NUL。地图编译记录的 `scriptstring_fields` 给出导出块号、块内偏移和原始 u32 序号，只在该包同一 FF 的表内查找。

FF25 由 `zones[].source_scriptstrings` 关联各来源的表索引。表索引中的 `ranges` 对应已有 `blocks/zone_*` 原始文件范围。地图字段按各字段的实际合同保留 u32、独立读取的伴随 u32、各自位置及完整身份。FF25 的完整脚本身份按提供方原码域核验，FF24 的局部序号在 FF25 中没有查表含义。

两个格式都保留有效解压正文坐标、表范围 SHA-256 和完整的来源观察。明确可直接追溯到基准压缩块时，索引列出物理组件及块区间。存在正文 FP 差分时会给出物理映射缺口。NULL 槽、可解码空字符串、无表、超界、未选定或不支持的编码以及不可读项分别保留状态，明文只作为派生值。
