# 国际化

英文和简体中文由项目维护，源文件位于 `app/resources/i18n/languages/`。构建和便携发布将语言包部署到实际运行的 EXE 同级 `languages/`，每种语言一个目录。直接编辑或放入语言包后，重新启动即可应用。

每个目录的 `language.json` 声明持久语言 ID、按该语言书写的名称和可匹配的 Windows 显示语言。

```json
{
  "id": "zh-Hans",
  "name": "简体中文",
  "windowsLocales": ["zh-Hans", "zh-CN", "zh-SG", "zh-Hans-CN", "zh-Hans-SG"]
}
```

其余 JSON 文件按模块维护 UTF-8 字符串映射，文件名用于组织词条，同一语言包内 ID 唯一。例如 `updates.json` 可包含 `"ui.UpdateDialog.check": "检查更新"`。保留现有消息 ID 和 `%1`、`%n` 等占位符。计数消息可用 `<ID>.other` 提供数量不为 1 时的词条，省略时沿用本语言的基础词条。

程序启动时扫描清单。桌面默认按 Windows 显示语言顺序匹配，`config/localization.json` 中的显式设置优先，缺少匹配或词条时使用外置英文包。CLI 和诊断日志使用英文。运行时保留英文和当前桌面语言的词条，其他包只读取清单。桌面切换语言时保留文档及 GPU 资源。

新增词条时先在 `en-US/` 对应模块登记 ID 和英文，再维护 `zh-Hans/`。增加语言只需新增包目录及清单，词条可逐步补齐。维护项目语言包时可检查占位符和已有代码引用。

```powershell
python scripts/localization/messages.py --root . --check
```
