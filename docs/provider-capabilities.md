# 能力查询

```powershell
QCoDex-Cmd.exe capabilities --resource <安装ID>
QCoDex-Cmd.exe domains --resource <安装ID>
QCoDex-Cmd.exe preview-list --resource <安装ID> --asset <资产ID>
QCoDex-Cmd.exe export list --resource <安装ID> --asset <资产ID>
```

`capabilities` 和 `domains` 也接受 `--source <FF/FP文件或目录>`，按文件格式查询，不读取资产正文或下载资源。目录或安装包含多个格式时，`capabilities` 返回实际成员格式的声明集合；要求单一格式的 `domains` 可用单文件 `--source` 明确选择。

领域的 `preview`、`export`、`references` 返回 `wired`、`raw_only` 或 `unsupported` 及原因。`registered_operations` 表示入口已登记，具体资产还需通过来源、依赖和输入检查。

原样提取与格式转换分别声明；地图或辅助记录可提取不代表能转换场景或运行游戏逻辑。FF24 `sndasset` 声明驻留和外部 Raw Opus 的播放与 WAV / FLAC 转换。外部流本地缺失时，按已核验的原生 CDN 目录读取应用缓存或按需下载。FF25 `sndasset` 同时读取已核验的本地流和内联 Raw Opus。具体资产仍取决于原生分支及来源是否可用。动画 FBX / glTF 要求完整骨架绑定。当前绑定以命令结果为准。

Frostbite 的原始资产工厂通过 `accepts_catalog_records` 声明对同格式的额外目录记录开放。按资产查询时，提供方先核验所选发生项和格式，实际 EBX 布局及引用在读取时报告。已有显式场景、模型、材质、贴图和音频绑定保持优先。

常见错误：`unsupported_type` 为类型未支持，`unsupported_operation` 为操作未支持，`source_changed` 为来源或读取修订变化。

FF25 内容读取从完整 `AssetRef` 开始，先读取选中来源，再按实际类型和原始资产键从冻结 Catalog 定位所需定义。地图预览在已核验的可见范围内按键查找外部图像时，同键候选保留目录顺序的第一项及完整来源。其余依赖若有多个不同定义则返回 `ambiguous_dependency`。目录未就绪或未完整发布时保留相应依赖诊断。每个来源继续使用本格式的范围、补丁及原生引用校验；共享池 token 和外部流 full key 不作为资产键查询。文件内明确声明的分片继续通过同一来源入口读取，并保留实际加载顺序及输入租约。
