# 国际化

桌面默认跟随系统 UI 语言偏好；显式 `localization.language` 配置优先。产品把中文变体（包括繁体区域）统一映射到 `zh-Hans`，其他未支持语言回退英文。标签匹配交给 QLocale，不自行解释完整 BCP47。CLI、机器报告和日志显式使用英文；桌面的全局 Qt translator 只服务 `qsTrId`，不会改变这些输出。

## 消息与呈现

`QCoDex::LocalizationContracts` 只提供普通 C++ 数据和轻量构造。`Text` 明确区分拥有的 UTF-8 原文、不可变 `Message` 引用和已有文本段组合。消息拥有稳定 ID、参数和可选 numerus 数量；`Argument` 保留有符号整数、无符号整数、浮点、布尔和嵌套文本，不通过字符串内容猜测消息身份。

```cpp
failure = diagnostics::Failure{
    "source_unavailable",
    localization::message("message.commands.unknown_command", {command})};
```

业务和工作线程只生成这些值，不读取当前桌面语言。`Failure.message`、任务进度 / 历史摘要及动态展示标签在最终边界呈现。原始资源名、用户名称、路径、技术标识、来源原文及 JSON 字段名仍为普通字符串。可编辑灯光默认名称在设置边界成为普通英文名称，保存和切换语言均不自动改写用户名称。

`QCoDex::Localization` 私有使用 Qt Core 的 QTranslator、QLocale 和 QString。app 的启动上下文拥有只读翻译目录，在启动工作线程前绑定，结清工作后解除。选定语言未命中时显式查询完整英文 QM；两者均缺失时记录稳定 `missing_translation` 诊断并返回 ID。直接 QTranslator 查询只选取复数形式，适配处还会替换 `%n` / `%Ln`。数字使用显式 locale，64 位整数不经 double；位置参数由 QString::arg 一次替换，插入参数中的 `%1` 等文字不会再次解释。当前产品最多使用 15 个参数，呈现适配和资源检查允许 16 个。

桌面用 `UiText` / QVariant 携带消息，QML 用 `L10n.text(value)`、`L10n.format(id,args,count)` 和 `L10n.join(values,separator)` 呈现，静态文案继续 `qsTrId`。空值判断也在呈现后执行。`Localization::changed` 触发 `QQmlEngine::retranslate`；消息值、模型角色和已保存任务标题保持原数据，不因语言变化重载来源、文档或 GPU 资源。

CLI 和格式报告的序列化函数显式呈现所属消息字段和列表，再写原有 JSON schema。不存在任意 JSON 树递归翻译、字符串内 JSON 再翻译或控制字符解码。材质 `{text_id,args}` 只在材质声明文本字段读取边界转换；规则和 HLSL 技术字段原样保留。用户预览文档在 v8 的明确二进制字段边界保存消息引用及有类型实参；v7 不作为兼容后门读取，其他原始文档与用户输入不自动清理。

本地化不拥有异常类型。普通失败继续 `diagnostics::Failure`，取消构造在 diagnostics；原生 API 的必要异常边界保留标准异常 / 系统错误及原始技术信息。故障记录机制不要求翻译目录已初始化。

## 语言资源与工具

空标签使用普通空原文；Qt 将原有空 ID 的非空历史译文维护为 vanished 记录；空英文记录按标准工具行为移除，不请求空译文回退。

唯一维护资源为 `app/resources/i18n/qcodex_<语言ID>.ts`。英文和简体中文各保留完整稳定 ID，英文也经 lrelease 生成独立 QM，保证 ID 模式的回退。普通构建只验证变更的 TS 并运行标准 `lrelease -idbased -nounfinished`，QM 经 Qt 资源系统嵌入两个 EXE；部署不需要外部 JSON 包。

现有 kit 没有 Linguist 工具时，使用官方 Qt 6.12 qttools 源码归档离线准备，只构建 lrelease / lupdate：

```powershell
pwsh -File scripts/prepare-linguist.ps1 -Archive <qttools-everywhere-src-6.12.0.tar.xz> -QtRoot <Vulkan-kit>
pwsh -File scripts/build.ps1 -QtRoot <Vulkan-kit>
```

工具默认位于 `out/dependencies/linguist/bin`，亦可用 CMake `QCODEX_LINGUIST_ROOT` 指向现有工具目录。固定来源与 SHA-256 见 `cmake/dependencies.json`；准备脚本不下载归档，也不修改所选 Qt kit。

新增消息先在英文 TS 中添加稳定 ID、完整英文和必要 numerus 标记，再维护其他语言译文；代码只保留 ID 和实参，英文 TS 是文案的唯一真相。翻译维护是显式动作：

```powershell
cmake --build out/build/windows-release --target qcodex_update_translations
```

该目标用 `scripts/localization/messages.py` 收集纯 C++ 消息构造、QML 和材质 TOML 的实际 ID，并校验声明实参；随后调用标准 lupdate 更新 TS。适配脚本不编译翻译、不解释复数规则。TS 的重复 ID、英文完整性、numerus 和占位符一致性也在语言资源构建时检查。

新增语言：用 Qt Linguist 维护新的 TS（设置正确的 Qt language 标记及稳定 ID），在 `app/runtime/launch.cpp` 的产品目录声明中添加 ID、本地名称和资源路径，再执行维护目标及普通构建。CMake 自动发现 TS；复数形式由 Qt 工具和翻译器管理。配置保存语言 ID 或 `auto`。关于页始终读取部署的原始许可，不翻译作者名和许可正文。
