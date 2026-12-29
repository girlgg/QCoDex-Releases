# 资产字段与多目标导出设计

## 批量来源寿命

导出执行按冻结顺序维护当前来源组，使用目录服务核验安装目录、来源 ID、来源代次、路径、修订、观察和读取器身份。发生项之间仅延续文件与依赖快照和提供方的批量准备结果。每个发生项的正文输入按读取选项复用，到最后一个目标准备完成即释放。编码阶段继续核对所持收据、引用与 lease。单个任务按顺序编码和发布，允许与下一目标读取重叠。在配置来源边界，物理和提交余量均达到在途预算与准备预算之和时，可额外并行准备下一组首项。两个来源使用独立的输入和计数。拼装和遇错即停策略禁用额外并行。

FF25 在配置读取时由 `RecordBatch` 持有当前不可变包图。包图使用来源与依赖身份、布局、读取范围和缓存代次核验，原生会话仍由 CPU 预算登记。超过空闲缓存目标的包可在活动组内继续读取。ScriptBundle 的观察字段按原生视图分开保存，读取单元回滚时不发布观察。每次访问仍核对目标序号、类型、原始键和正文范围。诊断使用 Tracy 的 `Ff25::NativeZoneLoads`、`Ff25::PackageGraphHits`、`Ff25::PackageGraphBytes`、`Ff25::DecompressedBlocks` 与 `Ff25::PayloadDecodedBytes`。

Assets 字段统一、文件多目标计划和共享读源已实现。普通资产和完整角色或武器拼装均可作为一个交付对象。已接入两个工程目标的同机实时交付。通用集合与独立 Exchange 仍是设计方向。现有命令见[导出 CLI](export-cli.md)，现有模块边界见[目录规范](directory-conventions.md)。下文的 C++ 片段只列出变化或关键签名，省略未改成员，不能据此判断某个提供方或目标已支持对应能力。

## 设计决定

1. Assets 保存同一份原始领域数据。通用字段和已声明的附加属性跟随实际对象。Export 只持有不可变来源和本次需要的派生结果。
2. Plan 区分来源输入 Input、用户要交付的对象 Subject 和交付目标 Delivery。三者是计划记录，不各建一套服务。目录引用、拼装关系和场景实例仍由现有模块解释。
3. 文件、离线包、Blender 和 Unreal 共用 Service、Registry、Exporter 及同一批次报告。文件通过 Transaction 发布。Blender 可追加发布的工程集合，Unreal Connect 可接收文件并保存工程资产。实时连接共用工程包、事务校验和双向回执。

## Assets 的字段归属

[SourceModel](../modules/assets/include/qcodex/asset/source.hpp) 拥有 [ModelGeometry](../modules/assets/include/qcodex/asset/model.hpp)、[AppearanceData](../modules/assets/include/qcodex/asset/material.hpp) 和可选物理数据。已移除独立的 ModelSourceData、MeshSourceData 和重复材质槽数组。旧布局只在 v189 预览归档读取时迁移。

### 模型、骨架与网格

将原始附加属性直接归入所属类型。骨骼或网格重排时属性随对象移动，组合骨架只继承有明确来源对应的属性。合成骨骼不能继承某个原始骨架的整份头部或绑定姿态核验结论。

| 所属类型 | 目标字段 | 迁移来源与约束 |
|---|---|---|
| ModelGeometry | `std::vector<SourceProperty> source_properties` | 原 properties，保留模型头、LOD 原始记录等 |
| SkeletonData | 同名同类型 | 原 skeleton_properties，保留普通骨数、挂接帧及 bind_pose_verified 的现有含义 |
| Bone | 同名同类型 | 原 bone_properties[i]，骨骼匹配仍使用 identifier |
| MeshData | 同名同类型 | 原 meshes[i].properties，保留原始字、刚性记录和未解释的变形字段 |
| MeshData | `std::vector<std::vector<Vec2>> uv_layers` | 主 UV 进入第 0 层，后续层来自原 MeshSourceData |
| MeshData | `std::vector<std::vector<std::uint32_t>> color_layers` | 迁移当前已提供的逐顶点打包颜色，未核验的通道顺序不推断 |
| SourceModel | `bool native_fields_loaded = false` | 取代用 native_export 是否存在判断原始字段是否准备完成 |

SourceValue、SourceProperty 及其校验位于 model.hpp。没有请求原始字段时不分配附加属性正文。FF25 的内容缓存按实际容量计入附加属性、各层向量及原生材质字段。

只有提供方完成请求范围内的原生字段读取、槽与属性校验后，才能设置 native_fields_loaded。空属性列表可以是合法结果。读取失败按原诊断返回，不能用空列表或该标记证明依赖、图像及 lease 有效。标记只覆盖当前来源和选中 LOD。

- 保留 MeshView 的网格借用和 slot(index) 外观绑定。primary_uvs()、层访问和 faces() 统一处理 base_mesh。派生网格只拥有实际改变的通道，禁止递归派生和同一通道重复存储。维持现有顶点数、有限数、拓扑、蒙皮及细分校验。
- 每层顶点数与 positions 一致。读取器保留原始层号，缺主层时不能把次层重命名为第 0 层。存在稀疏层号时在该编号保留空层，访问函数区分缺层，CAST、FBX、glTF 连续编号，清单输入记录 uv_source_layers 按网格索引列出有空层时各输出层对应的原始层号。无任何层时外层为空。
- 已有强类型字段能无损表达的同一份值只存一次。CAST 从同一切线通道写出 vt 和四分量 tangents，避免持有重复属性数组。原始量化字与解码值、原始骨骼字节与显示名称不能据此合并。保留属性名称冲突、类型和长度检查。
- 保留 ModelGeometry 的单位与竖直轴、SkinWeights 的原始影响槽及特殊变形、ModelPhysics 与诊断。原始蒙皮不执行 skin.reset()。目标按曲面选择原样、近似、参考几何或拒绝。原始表情数据和 AnimBlendShapeWeights 不足以证明完整变形目标。待几何增量、空间和标识可核验时再增加 MeshData 的领域字段。

### 材质与图像

```cpp
/// @brief 提供方生成的原生字段与绑定，slot 是原始槽号。
struct MaterialNativeFields {
    std::string fields_json;
    std::vector<MaterialSourceBinding> bindings;
};

/// @brief 仅列出材质关系相关字段，保留现有诊断、适配与私有载荷。
struct MaterialData {
    std::string logical_key;
    std::optional<std::string> name;
    std::vector<MaterialTextureSlot> texture_slots;
    std::optional<MaterialNativeFields> native_fields;
    std::optional<std::uint32_t> base_color;
};
```

MaterialSourceBinding 保留 semantic 和 slot，移至 material.hpp。AppearanceData::model_slots 指向 materials，MaterialTextureSlot::image 仍指向同一 AppearanceData::images。绑定通过原始槽号查找，不能假定槽号等于数组下标。校验槽号唯一性、绑定可定位性、图像索引、必需图像可用性和局部诊断，允许多条真实绑定指向同一槽。

FF24、FF25 模型与独立材质共用这一套关系。两者原先的原生名称回退均取自 logical_key。native_fields 仅由实际读取器填充。保留原生字段 JSON 的原名和来源，公共层不反解析 JSON 或 ProviderPayload 来推断语义。当前 CAST 将未核验的用途写为 extraN。场景完整读源尚待接入。

真实图像优先用已有 source_asset_id 在所属 SourceReceipt::dependencies 中核对完整引用。材质需要跨对象复用时由提供方补充同样可核验的依赖对应。无法唯一定位的内部资源保留所属来源与局部身份，不能按名称合并。ImageData 的 native_payload()、native_mips() 继续借用现有存储。完整 mip、单个 mip、解码像素及目标通道转换分别检查。

### 动画、场景与其他来源

- SourceAnimation 保留 AnimDocument 原始曲线、时间域、根运动、事件和能力。按需调用 Animation 的绑定和求值。以实际 frame_domain 和 sample_count() 核对采样范围，保留原生 numframes。绑定、播放语义和目标曲线表达各自报告。绑定失败不能输出伪造姿态。
- SourceScene 复用 SceneGeometry 的分区、模型、实例、光照、天气等。[离线地图交付](export-cli.md#地图静态几何)独立读取来源，禁用取景裁剪、粗略预览和 map_base。通过 native_fields 读取材质声明与图像，由提供方解释地表、地被和原生槽语义，导出器按网格槽关联材质，生成静态投影图集。记录已读取内容和缺失诊断，尚无完整覆盖报告。稳定实例键仅在提供方有依据时公开，缺失时只保证本次局部索引。地图的交付、增量合并与验收见[地图模型库与双端重建设计](map-export.md)。
- SourceNative 继续直接交付原生块。SourceRecord、SourceAudio 和已完成的 RenderedFrame 保持各自合同。Original 不要求几何解码或动画求值成功，渲染帧不伪造 AssetRef。

## 当前文件导出接口

[Request 和 TargetRequest](../modules/export/include/qcodex/export/contracts.hpp) 直接表达同一范围的有序文件目标。每个目标有 output、filename、individual_directories、existing 和按绑定配置的 selections。stop_on_failure 属于整个 Request。默认格式仍由提供方绑定决定。CLI、桌面、拼装部件导出共用这一入口，桌面当前创建一个目标。

```cpp
exporting::Request request;
request.installation = installation;
request.scope = scope;
request.targets.push_back({cast_directory, {cast_selection}});
request.targets.push_back({gltf_directory, {gltf_selection}});
```

[Service::plan](../modules/export/src/service.cpp) 只遍历一次目录和名称视图，复用现有发生项去重。一个 FrozenRow 保存一次完整引用、名称、绑定摘要及按请求顺序排列的 deliveries。普通资产模式下单资产就是 Subject，input_index 同时标识来源和对象，target_index 对应目标数组下标。无需额外的图或对象表。两者从零开始，组合起来在计划内唯一标识一次交付。首行还保存已解析的目标路径、策略、配置与停止策略，随全部行计算 SHA-256。第二遍只读草稿，按来源数和来源序号展开文件名。计划句柄仅在进程内有效。

PlanInfo::input_count 统计来源，total 与 unsupported 统计交付。preview 最多投影前 100 项交付。执行前复核文件摘要、代次、每个目标的绑定、配置、路径与计数。每次准备和发布仍复核来源及租约。同步 step 和后台 run_async 通过同一个 take 取得已准备的交付或直接报告的项。预取最多领先一次交付，前项失败时按策略丢弃尚未编码的下一项，已提交文件仍计入成功。没有跨目标回滚。

[Exporter::prepare](../modules/export/include/qcodex/export/exporter.hpp) 接收以下借用。单次 execute 也走 prepare 和 PreparedExport::encode。FrameData 继续使用独立入口。

```cpp
struct PrepareRequest {
    const SourceData &source;
    const ExecuteRequest &target;
    ExportInputs &inputs;
    std::shared_ptr<const composition::GraphSnapshot> assembly;
};
```

[ExportInputs](../modules/export/src/export_inputs.hpp) 由 Execution 在同一行的目标准备之间持有。各格式仅在串行准备时访问它，编码只持有所需的不可变正文、目标配置、派生数据和告警。最后一个目标准备结束即释放该行的共享引用，仍在编码的正文由 PreparedExport 持有。内存占用与这一行的不同读取条件及 LOD 数有关。不同请求、不同冻结行之间没有导出层缓存。

| 输入 | 复用条件与边界 |
|---|---|
| 模型 | 相同 LOD、完整依赖选择、贴图开关。读取贴图时还要匹配 mip 和原生级链。按 LOD 复用，缩放和参考姿态策略留给各目标 |
| 动画 | 原始片段共享，绑定骨架按完整 AssetRef 匹配。绑定和采样分别执行 |
| 图像、材质 | 依据实际 mip 和原生级链区分。材质另区分是否读取贴图，保留图像收据。附件读取失败的结果不进入共享列表 |
| 音频、Original | 分别复用原始音频来源或原生范围及其 lease。Original 与解码模型、动画互不替代 |

报告 source_reads 统计共享入口的读取尝试，source_reuses 统计直接复用次数。包含预取、分 LOD 读取和绑定骨架。附件、目录核验、底层缓存命中与物理 I/O 不计为独立读源。完整示例见[导出 CLI](export-cli.md)。

## 当前完整拼装交付

[组装树](../app/desktop/src/native/assembly_pane.cpp) 的模型行只提交右键命中的单项。应用层用定义引用、角色皮肤和组合类型或武器外观重新组图并核对成员引用。桌面单项的 `selection_id` 由定义资产 ID 和原生选择计算，工程接收与增量缓存按这个身份区分同一根下的不同模型。`display_name` 仅用于命名。导出检查与计划共享组装绑定，窗口按几何部件预览共有 LOD。

[拼装操作](../app/operations/src/composition.cpp) 将提供方生成的 [GraphSnapshot](../modules/composition/include/qcodex/composition/graph.hpp) 交给 Request::assembly。图提供根和成员，调用方不另填筛选范围。普通部件交付仍走原有模型绑定。完整目标的绑定 ID 和合同均为 `qcodex.composition`，`builtin.composition.cast`、`builtin.composition.fbx`、`builtin.composition.gltf`、`builtin.composition.blender`、`builtin.composition.unreal` 复用 ModelConfiguration 和各自的普通模型编码器。

1. Plan 持有图的不可变副本，使用同一 ReadSession 复核 roots 与 resolved_assets 的完整引用并去重。input_count 包含定义和锚点，total 为目标数。单行以首个定义根标识交付对象，input_index 为 0。冻结摘要包含图、放置、骨架、成员引用与绑定、来源收据摘要和目标策略。lease 只在进程内持有。
2. [prepare_composition](../modules/export/src/model.cpp) 校验单一组合骨架、节点与边、几何来源、放置、坐标约定及骨骼映射。几何按完整 AssetRef 和实际读源条件复用 prepare_model。不同资产即使 LOD 相同也分开读取。定义和零几何骨架锚点保留关系，不要求其能独立写成模型文件。最高和指定层严格匹配。全部层模式在读取第 0 层后求各唯一几何部件可用编号的交集，报告跳过的层，再核对新增层的坐标、骨骼标识、父级与参考世界姿态。
3. ModelExport 的 documents 依次按 LOD 和图中首次出现的资产排列。可选 Assembly 持有图、组合骨架和按部件分组的节点借用，各层共用同一组实例。CAST、FBX 和 glTF 只在写出时应用 place_vector 和 mapped_joint。组合骨架使用参考世界姿态推导局部姿态。重复放置不复制来源模型。文件中的几何已包含放置，图内变换仍以来源单位表示。
4. [CAST](../modules/export/src/formats/cast.cpp) 每层重新开始 part_N 序号，保留来源属性、骨骼标识与原始父级和姿态、source_joints。[FBX](../modules/export/src/formats/fbx.cpp) 按层建立骨架和蒙皮簇，[glTF](../modules/export/src/formats/gltf.cpp) 每层独立建立骨架、逆绑定矩阵和网格。两者按部件偏移材质索引，共用变形能力检查和 `.sources.json`，按来源层保留原始材质、骨架和网格附加数据。source_properties 逐项记录 name、type 和 value，保留整数宽度和浮点精度标识，参考姿态回退不会删除附件中的原始权重。
5. [Composition 关系编码](../modules/composition/src/description.cpp) 供独立关系文件、计划摘要和拼装附件共用。提交前复核图和各部件 lease、定义和成员的目录引用。每个目标的全部层、关系文件及附件在同一个 Transaction 发布，逐目标报告结果。

## Blender 工程交付

[Blender 文件目标](../modules/export/src/formats/blender.cpp) 注册 `builtin.model.blender` 和 `builtin.composition.blender`。两者使用现有 ModelConfiguration、prepare_model 或 prepare_composition，按相同 LOD 与图像请求复用 ExportInputs。CAST、Blender 与 Unreal 共用线性近似诊断。Blender 复用原生通道附件和 Composition 描述，按 prepare_composition 固定的 node_ids 找回图中放置和骨骼映射。独立模型也写出来源附件。

[后台写入器](../modules/export/blender/qcodex_receive/writer.py) 随 CMake 配置内嵌到 Export。进程间只额外传递按来源顺序排列的局部顶点、拓扑和顶点通道。Blender 的临时流和 Unreal 的 .qcgeo 使用同一写入函数。变更流布局须同步两个消费者和 Unreal 清单版本。工程保留可编辑父对象和共享 Armature，网格保持局部空间。实际贴图打包进工程，未知材质用途不连线。后台进程退出后清理临时输入，沿用 SourceExporter 的来源、lease 和整项发布核验。取消可能等待当前 Blender 进程退出。

[接收插件](../modules/export/blender/qcodex_receive) 的离线模式在明确选择的可信目录等待一次，按同一文件锁避开发布和回滚窗口。使用 Blender 库追加根集合，保留工程当前内容。同一目标集合按来源键拒绝重复追加，仅实时模式执行增量合并。文件提交与 Blender 当前会话的接收分开报告，不自动保存打开的工程。操作见[导出 CLI](export-cli.md#blender-工程)。

## Unreal Connect 工程交付

[文件目标](../modules/export/src/formats/unreal.cpp) 注册 `builtin.model.unreal` 和 `builtin.composition.unreal`，复用 prepare_model、prepare_composition、ModelConfiguration、ExportInputs 和 Transaction。与 Blender 一同使用 [prepare_project](../modules/export/src/model.cpp)，按 LOD、唯一部件和网格顺序写出局部通道。实例由 node_ids 关联 Composition 的 placement 和 bone_map。原始权重、材质及骨架来自同一份 sources 记录。

- `qcodex.unreal/1` 入口按目标记录资产 ID、部件数、层数及是否拼装。files 直接取已登记附件的角色、相对路径、字节数、SHA-256 和元数据，入口最后发布。摘要只核对内容一致性，接收目录和文件必须来自可信方。
- `.qcgeo` 按网格依次保存位置 float3、三角形 uint32×3、法线 float3、切线 float4、UV 层 float2 和打包色层 uint32。每个数组及层列表以小端 uint64 元素数开头，空层占用自己的原始层号。通道不复制实例放置或骨骼映射。
- [编辑器及 Commandlet](../modules/export/unreal/QCoDexConnect/Source/QCoDexConnect/Private/QCoDexConnect.cpp) 共用[附件读取、材质创建和保存](../modules/export/unreal/QCoDexConnect/Source/QCoDexConnect/Private/Delivery.cpp)。单次等待使用输出目录锁核对发布窗口。[网格构建](../modules/export/unreal/QCoDexConnect/Source/QCoDexConnect/Private/Mesh.cpp) 使用 MeshDescription，每层独立提交，组合骨架按父级优先转换。关闭骨骼网格默认二次减面并核对各层构建后三角形数。节点按参考变换放置，原始附件随编辑器网格保留。
- 离线模式拒绝已有目录。实时模式更新受管网格。接收按 UE 包保存，不提供整批回滚。具体操作见[Unreal Connect](export-cli.md#unreal-connect)。

## 持续连接与增量更新

[操作与限制](export-cli.md#增量范围与编辑保护)适用于两个工程插件。TargetRequest::live 随目标一起冻结。模型与拼装沿用现有 Exporter ID、ModelConfiguration、ExportInputs 和 prepare_project。两个实时目标复用 encode_project_package，离线 Unreal 保持 `qcodex.unreal/1`，实时使用 `qcodex.live/2`。两者均以入口 SHA-256 标识版本，不将本次缓存命中状态写入版本。

### 发送端

1. [SourceExporter](../modules/export/src/source_exporter.hpp) 在输出锁内创建暂存目录，沿用原始来源和 lease 复核。实时目标单独核验附件树和摘要，省略离线交付清单。每次仍读源并计算差异，不能仅凭目录 ID 断言内容未变。
2. [工程编码](../modules/export/src/model.cpp) 按 LOD 和部件顺序生成块。每个序号的 `.qcgeo` 直接按几何写入器的长度和字节顺序计算摘要。`.bindings` 保存 meshes 数组，以表面属性、原生载荷、关节、权重及附加帧通道为输入键，命中后跳过逐顶点 JSON 编码。`.source` 保存其余来源和材质信息，紧凑记录以 `"meshes":[]}` 结尾，接收器在该处拼回数组，保留原始数值文本。关系图和来源元数据仍编码以比较内容。图像键含实际原生字节、布局、选中级、输出格式及 DDS 所需的连续级别。
3. [Transaction](../modules/export/src/live.cpp) 使用按来源隔离的本机缓存。文件名记录输入键和实际产物 SHA-256。命中时用硬链接组装事务视图，复核内容并持有只读 lease。缺块或损坏时只写对应块。逻辑清单始终完整，未变附件不重新传输字节。首次接收、重连和换工程都不依赖上次进程或工程有同样的缓存。收到成功回执后更新当前来源的缓存，清理过期块。维护失败不撤销已提交的工程。
4. 发送端以卷号、目录文件 ID 和格式选择本机消息管道。插件主线程轮询并拒绝远程客户端。`offer` 携带请求 ID、相对路径和版本。收到 `ready` 后复核来源与取消，再发 `apply`。握手等待 10 秒，提交回执等待 300 秒，占用本项执行线程。迟到取消不改变已提交结果。Exported 与 Item 的 ProjectReceipt 记录工程、保存状态和本机块读写统计。失联后不自动重发。

### 工程合并

- [Blender](../modules/export/blender/qcodex_receive/live.py) 按目标直接子集合的来源 ID、节点、LOD 和网格序号定位。来源指纹包括几何、蒙皮、骨骼映射及比例。仅变化的部件读取几何创建候选对象。替换前核对工程侧可编辑属性、顶点组和权重，保留原对象及材质分配。局部矩阵、骨骼参考姿态和受管贴图分别检查导入基线。原始记录仍由工程内嵌 Text 保存。
- [Unreal](../modules/export/unreal/QCoDexConnect/Source/QCoDexConnect/Private/Delivery.cpp) 按 SourceAssetId 定位受管网格，复用 UQCoDexSourceData 的原始记录、材质和图片引用。比较每层几何区间、蒙皮记录和节点的 placement、bone_map，按受影响层重建 MeshDescription。变更前核对本地 MeshDescription 哈希和材质 StateId。参考姿态使用原建骨流程按旧、新原始记录换算，层级一致且本地未冲突才更新网格，不覆盖共享 USkeleton。
- 该协议在本机共享文件系统上工作。接收器仍可读取已复用块来验证、拼装完整原始记录或重建依赖，不承诺只读取变化字节。原始来源与工程均有修改且无法安全合并时返回冲突。

## 后续集合与工程目标设计

以下接口描述后续扩展，当前文件路径以本节之前的实际合同为准。

### Plan 的最小记录

保留 [Service 和 Plan](../modules/export/include/qcodex/export/service.hpp) 的只读计划句柄、逐行冻结文件、摘要、分页和有界执行。以下是执行时的逻辑记录。编号只在计划内有效，文件中的引用沿用现有 wire::Reference 编解码。

```cpp
enum class InputId : std::uint64_t {};
enum class SubjectId : std::uint64_t {};
enum class DeliveryId : std::uint64_t {};

/// @brief 冻结的独立来源，绑定摘要沿用现有校验规则。
struct PlannedInput {
    InputId id;
    asset::AssetRef ref;
    std::string name;
    std::string binding_sha256;
};

/// @brief 同一来源可参与多个节点，放置和骨骼映射仍归 GraphSnapshot。
struct PartInput {
    std::uint32_t node_id;
    InputId input;
};

struct CompositionSubject {
    std::shared_ptr<const composition::GraphSnapshot> graph;
    std::vector<PartInput> parts;
};

/// @brief 一个资产、有序资产集合或已核验的拼装。
struct PlannedSubject {
    SubjectId id;
    std::variant<InputId, std::vector<InputId>, CompositionSubject> content;
};

struct FileDestination {
    std::filesystem::path directory;
    std::string stem;
    ExistingFiles existing;
};

struct ProjectDestination {
    std::string connection_id;
    std::uint64_t generation;
    std::string project_id;
    std::string location;
};

/// @brief 一次可独立报告的交付。Selection 复用已有绑定、导出器 ID 和强类型参数。
struct PlannedDelivery {
    DeliveryId id;
    SubjectId subject;
    Selection selection;
    std::variant<FileDestination, ProjectDestination> destination;
};
```

Subject 的 variant 仅区分组织方式。新增图像格式、模型格式或插件不增加分支。普通地图是一项 Input，实例保留在 SceneGeometry 内。Collection 仅用于明确要求整体交付的集合，普通批量仍按资产创建独立 Subject。方向、挂接和动画绑定不能从集合顺序推断。

### 请求与计划接口

保留 Scope 的资产、引用与筛选入口。单次 Request 描述一组范围和组织方式，各目标沿用按绑定选格式的 Selection。调用方无需创建计划编号。

```cpp
/// @brief 规划前的文件命名规则，stem 在冻结时按对象和目标展开。
struct FileOutput {
    std::filesystem::path directory;
    std::string filename = "{name}";
    bool individual_directories = false;
    ExistingFiles existing = ExistingFiles::skip;
};

/// @brief 一个目标可以对混合范围内的各个绑定分别选格式。
struct TargetRequest {
    std::variant<FileOutput, ProjectDestination> destination;
    std::vector<Selection> selections;
};

struct Request {
    source::SourceContext installation;
    Scope scope;
    bool as_collection = false;
    std::shared_ptr<const composition::GraphSnapshot> assembly;
    std::vector<TargetRequest> targets;
    bool stop_on_failure = false;
};
```

普通范围默认逐项交付。as_collection 表示作为一个有序集合交付。assembly 非空时按拼装交付，范围必须与图的根及成员对应。空 targets 或同时选择集合与拼装时拒绝规划。既有 CLI 的省略格式行为仍按绑定默认值解析。Plan::Impl 私有持有冻结记录，preview 只投影有限行元数据，调用方不需要管理三张表。

### 冻结与执行

1. Desktop 和 CLI 将现有单目标参数规范化为一项交付选择，多目标请求按目标分别收集 binding 选择和位置。output、filename、existing 在规划时解析到文件目标。stop_on_failure 属于整个任务。已有 profile、稳定格式 ID 和配置版本保留。
2. ApplicationOperations 组织 Composition。GraphSnapshot 的 roots、resolved_assets 和实际部件在 Export 的同一 Catalog::ReadSession 内逐项复核。不同目录代次或完整引用不符时拒绝沿用。ReferenceGraph 只用于发现可选关联，不能把 truncated 结果或未解析节点当成完整依赖。明确依赖、变体和动画绑定随参数冻结，计划内引用可编码为 InputId，恢复配置时核对完整引用。
3. 每项独立来源按完整发生项去重。保留 TemporarySet 和现有只读事务，单个 ReadSession 不并发使用。节点按 node_id 关联输入，重复放置保留多个节点。骨架锚点、原生定义和来源收据留在 GraphSnapshot。预览 ModelPart 不能作为导出正文。
4. 单资产沿用提供方绑定。组合对象由装配注册明确的组合输入合同与目标列表，复用 Selection.binding_id，不借用首个模型绑定。核对组合合同版本、每个必需来源的声明和目标支持范围。内部依赖不要求存在独立文件导出器。组合选择与成员绑定摘要都纳入计划摘要。
5. 单资产单交付沿用紧凑 FrozenRow。共享时按需落盘输入、对象和交付记录，保留原顺序与命名，不能为每个目标重复存储整份拼装图。进程内计划持有不可变图及 lease，冻结记录覆盖根、选择、节点、边、放置、骨架和来源证据的摘要。指针、lease、连接句柄不能序列化。现阶段不承诺跨进程恢复执行。
6. Execution 按冻结引用独立重读。实际消费的依赖由 SourceReceipt 补充并核验，不在执行中扩张用户选择或替换指定依赖。每次发布前核对根、成员、依赖、组装来源、lease、目标身份和请求代次。目录发生项、来源修订、跨版本逻辑键和目标对象身份分别管理。

例如同一武器部件挂在两个位置时，计划只保留一条模型 Input、两个 PartInput、一个拼装 Subject。选中 Blender 和 Unreal 产生两项 Delivery。现有部件 CAST 模式仍按几何输入分别交付，关系文件保留全部节点。只有支持完整拼装的目标才接收组合 Subject。

## 后续工程交付的 Exporter 接口

保留 [Exporter](../modules/export/include/qcodex/export/exporter.hpp) 的 descriptor、parse、serialize、validate 及 [Registry](../modules/export/src/registry.cpp) 的工厂检查。Service 仍提供 inspect、plan、preview、begin_execution、start_export 和 invoke_export。保持普通单目标 execute_one 入口，内部使用同一条准备路径。组合参数校验接收真实 Subject，不能用随意选出的样例资产代替。

### 共享读取

由 Execution 持有一个具体的读取对象。它在当前有界工作范围内持有 Catalog、来源上下文和冻结输入查找能力。以下以模型和动画为例，其他已有 Source 类型在实际需要时按同一方式接入。

```cpp
/// @brief 按计划读取不可变来源。成功输出拥有正文，核验仍覆盖到提交边界。
class ExportInputs {
public:
    bool model(InputId input,
        const asset::ModelReadOptions &options,
        std::shared_ptr<const asset::SourceModel> &output,
        diagnostics::Failure &failure,
        std::stop_token stop);

    bool animation(InputId input,
        const asset::AnimationReadOptions &options,
        std::shared_ptr<const asset::SourceAnimation> &output,
        diagnostics::Failure &failure,
        std::stop_token stop);
};
```

实现直接调用 Catalog::model_shared、animation_shared 等现有接口。ExportInputs 负责计划编号查找、兼容请求复用和来源持有，不重新实现 Catalog 的定位、读取前后核验或物理缓存。按来源准备顺序访问，CPU 编码只读自己持有的来源，不跨线程借用 ReadSession、临时 span 或读取对象。

模型工厂从强类型选项生成现有 ModelReadOptions，独立枚举 LOD。模型和材质必须请求 native_fields，按请求读取实际声明图像。合并相同来源、依赖选择、变体及兼容质量下的需求。先实现相同请求共享，扩大读取范围须证明能精确取得各自要求的子集。高质量请求失败不能直接判定本地质量目标失败，反之也不允许静默降级。转换结果仅在来源、依赖、算法和参数一致时复用，受现有预算约束。

### 准备与交付

集合可以继续扩展 PrepareRequest。保持现有 Exporter::prepare、PreparedExport::encode 和独立 FrameData 重载。实时工程交付已有实际回执，当前无需新增 PreparedTransfer 或额外执行器。若以后支持跨机器传输，需另行处理身份认证、能力协商和失联后查询提交结果。

现有 [SourceExporter](../modules/export/src/source_exporter.hpp) 继续适配强类型配置、准备、来源复核、事务和清单。[FBX](../modules/export/src/formats/fbx.cpp) 和 glTF 对普通模型和拼装分别注册 prepare_supported_model 和 prepare_supported_composition，CAST 使用 prepare_model 和 prepare_composition。三者共用读源和校验。复用现有 ModelExport 持有多 LOD 的不可变 SourceModel，目标输出路径、附属图像和警告只属于本次交付。

```cpp
/// @brief 写入本目标暂存文件，最终发布仍归公共事务流程。
bool encode_fbx_model(const ModelExport &model,
    const ModelConfiguration &options,
    Transaction &transaction,
    diagnostics::Failure &failure,
    std::stop_token stop,
    const ProgressSink &progress);
```

新增普通模型格式只需实现描述和必要的专属配置、目标限制判断、编码函数及工厂注册，核对提供方绑定。共用配置直接复用 ModelConfiguration，独有参数由各自 Options 持有。保留稳定 ID、输入合同和版本，桌面按 Inspection 中所有选中组的可用交集生成按钮，不再维护 [固定模型格式数组](../app/desktop/src/native/model_export_form.cpp)。特殊参数编辑只在确有交互需求时接入。

采样、图片转换和坐标处理由已有领域函数或实际共用函数提供。通用文件编码直接访问领域数据。跨进程的工程包只承载重建所需的原始附件和实例关系。

原生键只有在提供方确认其作用域和稳定性时才能用于跨版本匹配。SourceReceipt::input_sha256 是提供方输入修订，不能单独当作完整内容证明。增量判断还应包含实际依赖、转换参数、目标实现修订和工程修改状态。每个领域分别报告重建、近似、仅保留、来源未解析、目标不支持或失败，并保留原因。

## 迁移与核验边界

- 已迁移 FF24、FF25 模型及材质、[CAST](../modules/export/src/formats/cast.cpp)、FBX、glTF 和[预览文档字段](../modules/preview/src/document_fields.hpp)。模型准备使用 Catalog::model_shared 持有只读 LOD，受限曲面在目标端按实际能力写出，图像附件不重复执行几何策略判断。文件目标已能在一次计划内共享来源。
- 动画片段与绑定骨架已独立共享，后续按实际需要评估求值结果复用。
- 文件计划与模型工厂已迁移。持续核对单目标配置、命名、绑定摘要、批量顺序、暂停、取消与文件发布。已接入 [拼装操作](../app/operations/src/composition.cpp)，后续继续核对同一模型重复放置、定义节点、骨架锚点和缺失必需部件。
- 外部验收分别核对 Blender 当前工程、Unreal Connect、重复发送、用户修改、断线及迟到取消。文件写出、构建成功或插件连接均不能证明工程重建成功。
