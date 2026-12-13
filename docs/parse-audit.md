# 基础解析检查

FF25 模型和角色的结构检查会对加载时未决的 Scriptable、MaterialAnimation 和 WeatherLayerMask 字面量引用再次核验。先查询当前加载链中已完成注册的真实定义，需要跨文件时使用冻结目录，核对来源、类型、低 63 位键、唯一性及注册可见性。跨文件验收应使用已索引相关文件的安装目录。默认副本不能作为真实定义，缺少来源或存在歧义时仍报告未决。

每条记录的 `values.resolved_local_references` 和 `values.resolved_external_references` 仅统计这次核验补齐的同来源和其他来源引用。报告的 `components` 包含实际打开的依赖。离线核验确认可读取的资产定义，无法据此还原特定游戏会话的加载顺序或运行时指针。

`parse-audit` 检查真实来源结构和已有信息读取器；`scripts/parse_audit.py` 顺序调用并将结果写入 `out/parse-audit/progress.sqlite`，不渲染或联网。

在仓库根直接运行：

```powershell
python scripts/parse_audit.py scan --source <安装目录> --resume
python scripts/parse_audit.py summary
python scripts/parse_audit.py failures --status failed --limit 20
```

`--file`、`--type` 限定范围，`--structure-only` 只查结构，`--asset-limit` 限制新解码对象。默认每文件 300 秒、4096 MiB 提交内存，可用 `--timeout`、`--memory-mib` 调整；每轮一个读取进程。`--binary` 指定构建，`--data-root` 指定运行数据目录，默认位于输出目录的 `data/`。

| 状态 | 含义 |
| --- | --- |
| `complete` | 对应 checker 的基础信息通过 |
| `partial` | 信息有缺项 |
| `structure_only` | 仅结构已加载 |
| `raw_only` | 仅载荷范围可读 |
| `input_missing` / `unsupported` / `failed` | 缺依赖 / 未支持 / 读取失败 |
| `uninspected` | 未检查或达到预算 |

续跑只复用二进制、报告处理修订、选项和来源观察未变的完成结果；超时、崩溃、取消和 stale 不算成功。驱动脚本的物理修订仍随运行记录保存，锁等待和调度改动不使已经完成的来源读取失效；报告校验或发布语义改变时须提升 `DRIVER_REVISION`。文件无法打开时资产数未知，不按零计。

`summary`、`files`、`failures` 只读 SQLite，`compare --before <库> --after <库>` 比较结果。结构 / 基础信息完成不代表组装、播放、导出或视觉效果已验收。

扫描写入最多等待已有读事务 30 秒；只读命令保持短事务。长时间持有数据库读取会妨碍扫描发布，不应把只读连接留到后续来源处理结束。

FF24 检查按物理来源准备一次原生 Memory，保留每个原始条目序号、完整键及头部位置。模型检查复用实际 surface 解码、原成员 / 权重、绑定参考姿态与依赖 / 流读取；XAnim 检查复用正常原始通道解码，保留原帧域、事件、流与原布局值。配置检查投影原字段、条件和声明引用。程序 / 动态骨骼或布料只完成结构读取时，结果继续记录未执行求值的具体原因。尚未走到的条目与未知键不作为零资产或成功条目统计；`values.native_key_known` 说明该条目的键是否实际取得。

地图实体、分区、出生点和出生设置复用各提供方的原生结构遍历。地图行可报告 `scriptstring_slots` 以及已核验的分区和编译表计数。结果保留目录序号和来源诊断。固定根或结构读取通过只覆盖本次报告中的原始字段和读取分支，运行时的游戏规则、出生选择及脚本行为由消费者实现。

FF24 物理库复用数据预览的原生解析器。`physics_library_tag0_declared_fields` 检查原始选择字节、TAG0 声明字段和源内引用，并报告各实际分支的记录数或 TYPE 引用数。`padding_bytes`、`initialization_bytes`、`unparsed_bytes` 分别统计实际解析记录与引用对象中的布局填充、装载初始化槽和未解释字节；存在未解释字节时保留 partial。`referenced_objects` 统计按 ITEM 去重的非空表面速度目标。
