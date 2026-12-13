# 导出 CLI

```powershell
QCoDex-Cmd.exe export list --resource <安装ID>
QCoDex-Cmd.exe export describe --exporter builtin.model.cast
QCoDex-Cmd.exe export plan --resource <安装ID> --asset <资产ID> --output <目录>
QCoDex-Cmd.exe export run --resource <安装ID> --all --type <类型ID> --output <目录>
```

`list` 查询实际绑定；安装包含多个格式时按真实成员汇总 `identities` 和绑定，单格式仍保留 `identity`，混合安装不声明统一格式。`describe` 返回该注册导出器自己的参数描述与默认 `configuration`。`plan` / `run` 必须明确选择 `--asset` 或 `--all`；后者可用 `--text`、`--type`、`--source`、`--generation` 筛选。规划固定来源和范围，执行独立重读原始来源。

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

## 文件布局

- 输出根直接保存资产及依赖，并保留跨进程互斥文件 `.qcodex-export.lock`；计划和报告留在数据根 `staging/export-plans/`。
- `--filename` 默认 `{name}`，取资产名称末段；`#` 指定编号宽度。批量无 `#` 时自动加序号，冻结顺序不因失败而改变。`--individual-directories` 为每项建立同名目录。
- 模型 CAST / FBX 在同一文件保存所选 LOD；glTF 多 LOD 使用 `<名字>_lodN.gltf` 及 `.bin`。
- CAST 贴图位于 `_images/<材质名>/`，`<材质名>_images.txt` 保存 `semantic,image_name`。语义写原始数字标识 `unk_semantic_0x...`，不猜贴图用途。

`run` 与桌面共用应用持有的批量任务，按冻结计划顺序发布，下一项原始读取可与当前项编码重叠（最多两项输入驻留）；桌面可在资产边界暂停 / 继续，关闭导出面板不终止任务。CLI 在调用线程等待同一 Task，并向 stderr 合并输出阶段、计数和单位；stdout 仍为原有报告 JSON。取消 / 失败报告保留成功、失败、跳过及取消项和实际输出，退出码读取同一核心终态。

### 模型蒙皮

CAST 模型统一用 `sm=linear` 写出，保留基础网格和已核验的原始骨骼索引、权重。普通 DQ、weight-blend、帧重建、帧因子及提供方标记为仅参考姿态的曲面仍携带蒙皮。报告按 LOD 和曲面列出近似项的顶点数与来源变形信息，包括预览使用蒙皮后细分的曲面。原始混合字作为来源元数据保存。

旧版 CAST 配置中的有效 `deformation_mode` 或 `allow_reference_pose` 会在读取时移除。新配置与桌面表单统一使用线性蒙皮。FBX / glTF 继续默认要求受支持的变形，`allow_reference_pose` 可将受限曲面写为无蒙皮参考几何。绑定动画导出仍核验原始模型的变形能力。

### 拼装部件

`compose --root <原生定义资产ID> --output <关系.json> --export-dir <目录>` 使用提供方核验的皮肤或武器外观。`--skin` 接受原生皮肤键。武器可用 `--blueprint` 选择已声明外观，用 `--attachment <槽ID>=<选项ID>` 选择提供方公开的档位。输出为各几何部件的 CAST 和贴图，以及显式请求保存的关系 JSON。关系保留完整部件引用、参考放置、挂接及骨骼映射。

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

C++ 后台入口为 `exporting::Service::start_export(request)` 与 `invoke_export(request, inspection, context)`，执行器在服务装配时绑定。每个绑定组的 GUI 参数确认只发生一次，接受的参数写入冻结计划，执行不再调用参数页。IO 根任务推进规划和串行来源准备，与单个 CPU 编码任务重叠；发布和报告按计划顺序推进，停止策略后的预取输入不编码。暂停在本项发布并结清读取后的安全边界生效；`RunResult` 保留实际发布报告，TaskView 观察不消费结果。

输出事务统一原始资产与渲染 PNG 的已有文件策略及依赖发布；两类输入保持独立身份。TXT / JSON / BIN 只在主 Registry 登记一次，各自核验完整正文及其输入类型，正文写入供模型 / 材质附属文件复用。产物关闭后以强只读 lease 保留摘要及收据，登记、清单和发布前复核可复用该观察范围内的 SHA-256；改名需要释放 lease 时重新建立观察，不省略来源、依赖和发布链校验。

FF24 `builtin.animation.original` 和 `builtin.model.original` 分别提取原生动画、模型的物理序列化及加载器引用，不要求曲线或几何能够解码。类型 116 等配置仍通过 `builtin.native.original` 保留原字段和声明来源；不求值混合空间或控制器。

模型导出配置的可选 `dependency_selections` 是 `{ "assets": [完整 AssetRef, ...] }` 对象。FF24 按实际类型和原键核对来源，同键冲突或未消除的歧义会失败；引用、依赖和 lease 在发布前继续核验。材质与图像读取使用原始 `native_fields`，未知语义不补默认。

### FastFile 原始脚本字符串

`builtin.native.original` 的 `native-index.json` 保留既有块、引用和字段。FF24 的 `source_scriptstrings` 指向 `context/scriptstrings.json`，索引借用 `context/directory-prefix.bin` 中的表头、各 8B 指针槽、编码字节和终止 NUL。地图编译记录的 `scriptstring_fields` 给出导出块号、块内偏移和原始 u32 序号，只在该包同一 FF 的表内查找。

FF25 由 `zones[].source_scriptstrings` 关联各来源的表索引。表索引中的 `ranges` 对应已有 `blocks/zone_*` 原始文件范围。地图字段按各字段的实际合同保留 u32、独立读取的伴随 u32、各自位置及完整身份。FF25 的完整脚本身份按提供方原码域核验，FF24 的局部序号在 FF25 中没有查表含义。

两个格式都保留有效解压正文坐标、表范围 SHA-256 和完整的来源观察。明确可直接追溯到基准压缩块时，索引列出物理组件及块区间。存在正文 FP 差分时会给出物理映射缺口。NULL 槽、可解码空字符串、无表、超界、未选定或不支持的编码以及不可读项分别保留状态，明文只作为派生值。
