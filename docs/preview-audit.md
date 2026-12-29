# 批量预览

BF 材质检查中，`techniques` 内的 `surface_candidate: true` 标出当前区段按视图技术和顶点程序选出的表面记录。可用 `compiled_key`、`technique` 和 `record` 回查。像素程序和绑定仍需单独核验，候选标记本身不能证明 GPU 执行。

GPU 审计通过 `--capture-settings` 选择[渲染管线](preview-capture.md)。整批沿用同一选择，逐项检查实际场景的 `actual_pipeline`、`recorded_display` 和 GPU 完成情况。普通检查沿用工作台。状态 `inspected_acceptance_pending` 表示检查结束、视觉验收待定。

桌面构建复用交互视口的读取与准备路径：

```powershell
QCoDex-Cmd.exe preview-audit --resource <安装ID> --asset <资产ID> --lod 0 --gpu --output-dir <输出目录>
```

### 粒子定义检查

```powershell
QCoDex-Cmd.exe preview-audit --resource <安装ID> --particles --output-dir <目录A>
QCoDex-Cmd.exe preview-audit --resource <安装ID> --particles --asset <资产ID> --output-dir <目录B>
QCoDex-Cmd.exe preview-audit --resource <安装ID> --particles --gpu --output-dir <目录C>
```

按提供方登记的粒子类型冻结目录。默认只查定义，可用 `--limit` 分批、`--resume` 续扫。显式指定一个或多个 `--asset` 时，额外沿当前已支持的组件解析原生子定义、材质和图像声明。以上两种 CPU 范围分别保存，均不解码图像或提交 GPU。粒子检查均不加载地图，不接受 `--lod`。

- `results.jsonl` 按发生项记录，`lod` 为 null。组件和候选数组保留原始顺序。模块的 state、phase 从零开始，tag 为原生编号。17、29 的 candidates 是声明槽的低 63 位值，不能直接用来选择同名的另一份资源。FF25 普通模型粒子的 17 号模块在读取到控制字时记录 `inputs.model_controls`。默认控制保留 20 号选模后的原子面绑定，17 的候选行不计作替换材质。模型声明检查不解码各档几何流。核验驻留请继续使用 `preview-read` 查看场景诊断，再用 [捕获统计](preview-capture.md) 核对实例写入。
- 模块的 `inputs` 仅列出提供方已读取的诊断值。FF25 的 26 记录 `space`、`reference` 和 `state_flags`，33、34、38 记录 `axis`，7 记录 `channels`、`unknown_channels`、`capacity` 和 `component_capacity`（定义与组件容量）。掩码按无符号整数保存。容量不符与未知位可以同时出现。空对象或缺项不能当作零值，仍应结合启用状态、阶段和组件问题判断。
- `inspected` 表示结构检查完成，仍须看组件 issues。`empty` 表示声明的组件数为零。`partial` 表示有组件未读完。`read_failed` 须看 error，FF24 目前只支持普通数据和原始记录查看。未确认的布局不按 FF25 解读。
- `particles.dependencies` 用于定向检查和 GPU 检查，列出能准备的定义、材质、请求图像与诊断。无此字段时不能推断系统没有依赖。`summary.json` 的 overlapping_categories 按发生项计数，同一资产内相同类别只计一次。模块启用、成功准备和屏幕可见分别判断。

加 `--gpu` 后，所有选中发生项先做依赖检查。有图像请求时进入独立粒子预览与同一条 GPU 捕获链。默认 FF、960 × 540、0.5 秒。用 `--capture-settings` 替换完整设置时显式指定 `"pipeline":"ff"`，可配合 [停发、组件和取景](preview-capture.md#地图特效)。不同设置使用独立输出目录。

- `no_particle_bindings` 表示没有生成可用的请求图像，查看组件和依赖问题。与空定义一样跳过 GPU。即使原始候选里有贴图，也可能在更早的组件检查处停止。
- `particle_preview_failed`、`unsupported_particle_layout`、`render_failed` 分别定位预览准备失败、绘制准备拒绝的布局、其他渲染失败。查看 error 和 attempt_complete。
- `no_particle_submission` 表示回读完成但既没有打包四边形，也没有提交活粒子投影，先看 live、裁剪、上传和时刻。`packed_black` 与 `packed_nonblack` 按回读 RGB 是否全零区分。`packed_direct_uv` 是当帧不经图集的四边形数，与图像数量分组交叉，不累加。查看 `inspection.particles`、`inspection.particle_preview` 与 `inspection.particle_image_keys`。计数按整帧统计，只适合黑底独立粒子。保留原始 PNG 以核对尺寸和强度。算法完整度与视觉验收仍需另判。

### 模型与场景检查

- 默认遍历登记的模型类型；显式选定 World 类型可检查场景，二者分开运行。
- 可重复 `--asset`、`--lod`；省略 LOD 检查实际发现的全部 LOD。`--limit` 只限制本次新资产尝试，完整目录分母不变。
- CPU 模式不创建设备；`--gpu` 执行 Vulkan 捕获。`--max-edge` 默认 256，范围 1–4096；可用 `--capture-settings`、`--validation`；指定 mip 的缺失图像正常经 CDN 补齐。
- `--resume` 跳过完成项，`--retry-failed` 重试失败；程序、来源或固定配置变化须换输出目录。

manifest 固定输入和配置，results.jsonl 逐项提交，summary.json 保留未检查与失败项。准备、GPU 完成和视觉验收分别报告。

恢复会核对完整清单，并只消费日志中已提交的完整行；程序、完整来源引用、词库状态或固定选项变化都不能静默沿用旧结果。日志中的检查正文和 GPU 状态注记保持独立含义，读回完成仍不代表材质或视觉验收通过。

清单版本 2 用 EXE 的规范路径、大小及原始最后写入时间核对续跑，目录按标识、范围和全部冻结引用核对。版本 1 清单缺少这些程序观察值，重新运行时选择新的输出目录。

性能参数见[性能采样](performance.md)。

显式 `--asset` 通过同一 ReadSession 直接冻结所选引用，重复 ID 合并，不先枚举完整类型域；未指定资产时仍冻结该类型域。共享视图采样复用已上传场景的不可变资源，视图目标、描述符及历史保持独立。

## 材质问题报告

`material-scan` 与预览共用原始来源到材质实例及输入核验，编译故障与支持结论分别保留。扫描模型和地图文档时，已有逐表面诊断的槽沿用来源位置，其余槽按实际引用网格汇总绑定错误。即使程序编译成功，缺失的顶点流仍记入 `geometry_inputs`，未使用的槽不计为几何输入失败。输出 `report.md` 概览及 `issues.jsonl` 和 `issues.txt` 问题明细，只列 warning/error；按程序、technique、支持域和准确原因归并，保留影响数量与最多八个完整来源代表。`summary.json` 保存四类支持出现次数、检查阶段和范围完整性，不输出逐项成功材质。

`scan-state.jsonl` 是续扫检查点，保留来源身份、已提交准备事实和问题，省去未选候选、完整私有检查正文及编译成功详情；它不代表 GPU 或视觉验收。新报告使用独立的清单版本，不复用旧输出目录。

使用 `--compare <原报告目录>` 比较问题。只有来源清单相同且两次均完整、未取消、没有失败或未检查来源时，才列出新增、仍存及消失的问题。来源变化、取消或检查不完整时输出不可比较原因，不把缺少记录称为修复。


### 全模型原生材质普查

```powershell
QCoDex-Cmd.exe material-scan --resource <安装ID> --scope models --output-dir <新报告目录> --source-parallelism 2 --validate-programs
```

`models` 按提供方声明的模型类型固定当前已登记来源记录，保留同键不同来源。Jobs 按物理来源分发工作，包内按原始对象顺序处理；FF25 通过 `IModelMaterialsReader` 共享读取请求和包输入，在每个完整逻辑来源内共享依赖解析和原生材质解释器，读取全部 LOD 的材质槽声明，不读取顶点、索引或骨骼载荷，不解码图像，不上传 GPU。格式自身必须的解压和结构核验仍执行。不支持此普查合同的提供方明确报告失败，不回退到逐模型完整预览。

`--source-id` 可筛选一个完整目录来源，也可重复 `--asset` 明确选择模型；省略筛选时覆盖当前已登记全部模型。`--limit` 只用于明确的局部调查，报告不会把局部调查声明为完整普查。`--source-parallelism` 为同时处理的物理来源批次数（1–32），不改变共享工作池或设置 CPU 总内存硬上限。一次普查只有一条通知，顶层进度为模型已处理数 / 固定总数，来源和编译步骤只更新详情。

输出 `batches/source-*.json` 保存可定位的完整模型输入身份、全部 LOD 槽范围、模型—槽—来源区分材质关系及必要 warning/error；不保存私有材质 packet 或成功正文。`progress.json` 增量记录计数，最终 `summary.json` 和 `report.md` 列出实际范围、四类原生支持判定、失败、未绑定槽和未检查项。无材质槽或槽未绑定不算完整支持；模型读取失败不会冒充未解决材质。名称只用于显示。

`--resume` 逐来源核验完整模型身份、目录内容修订、可执行文件修订、全部观察到的输入及依赖成员后复用有效检查点；文件 lease 重新取得并持续持有到检查点发布，发布前再次核验。失败及来源输入未检查的批次重试，旧逐模型日志不兼容。更换程序、读取器、目录或依赖后重新扫描对应批次。程序变体由共享材质选择器选择，`--validate-programs` 在关系普查后另行调度每个实际程序变体的 HLSL/DXC 编译并复用现有编译缓存；编译故障独立统计。

### 地图、角色与武器的检查范围

```powershell
QCoDex-Cmd.exe material-scan --resource <安装ID> --scope maps --preview-asset <地图ID> --output-dir <地图报告目录>
QCoDex-Cmd.exe material-scan --resource <安装ID> --scope weapons --preview-asset <武器根ID> --output-dir <武器报告目录>
QCoDex-Cmd.exe material-scan --resource <安装ID> --scope characters --preview-asset <角色ID> --output-dir <角色报告目录>
QCoDex-Cmd.exe material-scan --resource <安装ID> --scope models --preview-asset <模型ID> --lod 0 --output-dir <模型报告目录>
QCoDex-Cmd.exe material-scan --resource <安装ID> --scope materials --asset <材质ID> --output-dir <材质报告目录>
```

可重复传入同一类 ID。maps 和指定模型检查由报告器内部打开预览服务并等待检查快照，不需要先打开视口。地图报告的 mesh_instances 统计静态表面及最高可用模型 LOD 的放置，all_lod_mesh_instances 统计所有档位。声明表面可能未放置。两项均不代表某个镜头实际可见的数量。单独查材质时须核对同一来源，脱离模型或世界上下文后可能走不同的输入选择。

场景报告中 `scene_failures` 按材质保留错误码、提供方分组和全部失败使用位置，不受八个代表样本的限制。模型、LOD、网格、表面与槽均为场景内零基索引。模型为空表示没有模型 LOD 归属，`placements=0` 仍保留。一个网格可能被多个档位引用，不宜将使用位置条数当成去重网格数。程序选择、位置与来源按各自的检查范围解释。

FF25 全 LOD 普查与指定模型共用功能识别及组装规则。普查只依据声明、绑定和图像头选择程序，`declarations_only` 不承诺像素、几何或实例输入可用。图像显式标记未请求时，仅普查允许使用已核验的二维声明。真实预览仍检查图像载荷。检查 `selected_programs`、`compiled_programs` 与 `compilation`，启用编译但没有候选时会显示 `no_programs_selected`。批次中的 `models[].slots` 按 `material` 索引关联 `materials`，`lods` 提供每档的槽范围。普查问题代表包含材质键、模型资产 ID、首个关联槽和可定位档位。

`weapons` 接收提供方声明的武器根，按已发布的默认装备、默认变体和蓝图检查实际组合。附件按选择携带的原生关系组装。已核验的 COD25 蓝图按同槽覆盖选择实际模型，随后检查新模型的材质。蓝图上的涂装可以直接来自这些材质。遇到不受支持的蓝图布局、缺槽或外观归属不明时，该分支仍报告组装失败。当前武器使用默认模型档位，不枚举任意配件排列、玩家迷彩或运行时实例覆盖。未能生成选择、附件覆盖不支持等问题按组装分支报告。用 `models` 检查单独武器模型可补充其他档位，但不代表整枪。

角色和武器的 `branch_statuses` 按上下文和读取状态计数。组装问题见 `composition` 阶段；根读取失败见 `source`。读取成功的分支仍可能存在材质错误或部分覆盖，原始 `branches` 保留各自的 coverage。清单版本 3、模型批次版本 2 和材质问题版本 2 需要新输出目录。

FF 材质逻辑键只用于标识和关联。首层颜色操作数不存在（`native_color_operand_absent`）、引用为空、引用不可读、绑定歧义、布局无法核实及像素读取失败应分开判断。缺少普通颜色操作数不证明游戏图像丢失。

FF25 会先识别视角图集、场景投影和辅助请求。以下诊断保留在失败列表中，表示普通表面无法独立执行该用途。不要按底色贴图丢失修复。

| 代码 | 应继续核对 |
|---|---|
| `native_sky_projection` / `native_sky_binding` | 前者已识别天空投影输入，须核对场景选择。后者连投影输入都未能绑定 |
| `native_request9_only` / `native_stencil_only` | 仅有请求 9 的辅助表面，或模板状态超出已核验范围的请求 0 |
| `native_additive_pair` / `native_effect_projection` | 双图加法请求的布局或状态不符合已核验的透射路径，或独立特效请求组 |

`native_atlas_variation`、`native_atlas_sun_depth` 为图集的部分支持警告。对已核验的 FF25 请求 18，报告器把层控制与实际 Technique 参数表联合判断。

- `native_scope_stencil_context` 表示已准备只写模板的几何。独立预览以参考值 2 标记位 1，使用网格深度，缺少游戏的动态参考值及顶点深度控制。此类材质没有颜色贴图。
- `native_scope_transmission_context` 表示双图镜片按居中、白色调制的 RGB 透射路径准备。缺少视差、瞄具缓冲、位 7 筛选和其他透明材质的联合合成。两张贴图必须都可用，绑定解析失败另报 `native_transmission_binding`。
- `native_slot_layer_layout` 表示层首、常量或纹理相对位置尚未核实。`native_slot_layer_controls` 表示已找到记录，但坐标、通道、层数或控制组合超出范围。`native_slot_layer_binding` 和 `native_layer_unavailable` 分别检查声明绑定与实际载荷。遇到不完整的层只保留此前已准备的层。
- `native_slot_runtime_weight` 表示文件层需要游戏的进度或屏幕遮罩。独立预览按未激活处理。出现 `l1_transition` 等纹理表示已绑定输入，不能证明该层在画面中有可见贡献。`native_slot_frame_emission` 表示辐亮度缺少帧补偿，静态预览使用单位系数。
- 多层程序新增了 `use_l1_transition` 等选择项。复核时从原始来源重新生成预览文档，旧 QCPV 可能缺少这些选择项。
- 在 `scan-state.jsonl` 中对照每条材质的 `textures`、`validation_stage` 和 `issues`。按 `l1_`、`l2_`、`l3_` 前缀统计实际绑定的附加层，同层多张图只计一层。这些编号表示组装后的局部顺序，顶点权重按来源中的层号选取。
- `native_slot_instance` 表示 PS 声明实体缓冲区，已准备的文件层允许实例覆盖。静态预览没有使用实体记录，运行时是否实际覆盖未知。
- `native_slot_external_layers` 表示外部层控制与实体、层列表两种绑定同时出现。不能从此计数推算实际迷彩数量。
- `native_slot_camo_omitted` 表示整枪材质启用了已识别的外部层路径，预览没有运行时迷彩选择。仅有武器上下文不会触发。该提示不能证明默认外观丢失了贴图。附件蓝图组装失败另见 `branch_statuses`。
- `native_slot_instance_unknown` 和 `native_slot_layer_route_unknown` 分别表示无法核实实体绑定或外部层路径。未识别的参数表不推断为静态路径。

参见[材质回查](ff-render-pipeline-panorama.md#04-材质的两轮回查)。

`material-scan --scope characters` 按真实角色与皮肤引用检查标准头身、已配置的前台组合，以及声明的第一人称手、腿模型。报告的 `context` / `character_context` 区分这些独立绘制场景；不把第一人称部件同时装进第三人称角色。缺少已声明部件、组合失败或槽未绑定均保留不完整状态，未声明的可选部件不产生虚假缺口。`skin_attempts` 仍按皮肤计数，分支覆盖另列；来源覆盖完成不表示原生算法、GPU 或视觉验收完成。

文档扫描按来源声明判断空几何：已核验的模型若没有材质槽，且全部 LOD 均明确为零表面的 `no_geometry_declared`，则参考骨架部件不会产生材质枚举缺口。已声明材质或表面的空几何、其他不可用原因、未绑定槽及组装放置失败仍计入不完整范围；来源诊断也继续保留。

文档扫描的 `errors` 只统计已生成的材质行。核对整件预览时还要查看 `coverage.complete` 和 `coverage.unbound_material_slots`。缺少材质行的网格如果带有提供方诊断，`coverage.unbound_slot_issues` 会保留该输入中的网格序号、表面、槽号、错误码和原始说明。未绑定项不计作已准备的材质，也不会新建材质行。

文档扫描读取预览来源已发布的逐表面材质准备结果。`coverage.unavailable_material_surfaces` 统计来源或网格输入未准备的表面，已枚举范围继续由 `coverage.complete` 表示。材质程序编译通过后，如果实际表面仍缺输入，报告保留原资产、LOD、表面、材质槽和诊断，并在 `geometry_inputs` 阶段计入问题。

原生算法支持、来源输入可用性、程序编译、真实顶点/实例输入、图像、GPU 以及视觉验收是独立范围。普查不创建准备后的渲染实例，光栅和路径追踪的真实执行验证均明确保留为未检查，降噪保留为未请求；不能用声明字段替代实际准备合同。需要实际预览时，使用已有 `--preview-asset` 或独立 `preview-audit` / 捕获入口验证有代表性的完整模型。

已登记模型全扫完只证明所列目录范围已处理。报告保留目录 `complete`、`full_scan` 和 `freshness`，不将未完成资源发现的安装声明为完整覆盖。
