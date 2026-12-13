# 编辑器自动化

在编辑器中打开工程后，可用内置 Python 控制台或 MCP 操作同一个工程。修改进入工作台的撤销历史。显式保存会写入原工程文件。

## Python 控制台

在「查看」菜单打开「Python 控制台」。输入命令后按 Enter，多行代码完成后输入一个空行。变量在当前编辑器会话中保留。「运行 Python 脚本」可选择本地 `.py` 文件，也可以在控制台调用 `qcodex.run_script(path)`。

```python
import qcodex

sequence = qcodex.sequence_get()
clip = sequence['clips'][0]
sequence = qcodex.sequence_move_clip(sequence, clip['id'], start_seconds=2.5)
print(sequence['dirty'], sequence['revision'])
sequence = qcodex.sequence_save(sequence)
```

`qcodex.asset_search(text='', source_id='', type_ids=(), limit=25, cursor='')` 查询当前选中安装的索引。把条目中的 `asset_ref` 传给 `qcodex.preview_open(asset_ref)` 可打开对应资产。`qcodex.sequence_undo(sequence)` 撤销当前工程的最近一次编辑。`qcodex.EditorError` 提供 `code` 和可用时的 `current` 快照。脚本在 QCoDex 进程内以当前用户身份运行。

## MCP

在编辑器的「查看」菜单选择「启用本地自动化」，也可用 `QCoDex-Cmd.exe ui --automation` 启动。MCP 客户端的启动配置如下，命令路径指向实际使用的便携包或构建。

```json
{
  "mcpServers": {
    "qcodex": {
      "command": "C:\\Apps\\QCoDex\\QCoDex-Cmd.exe",
      "args": ["mcp", "--attach"]
    }
  }
}
```

支持 MCP `2026-07-28` 的发现入口和 `2025-11-25` 的初始化入口。代理通过当前 Windows 登录会话的命名管道调用桌面。找不到已启用自动化的编辑器时返回 `editor_unavailable`。

| 工具 | 输入及状态 |
| --- | --- |
| `asset_search` | `text`、`source_id`、`type_ids`、`limit` 和 `cursor` 可选。用 `next_cursor` 继续分页 |
| `preview_open` | `asset_ref` 取自 `asset_search` 的原始字符串。返回面板 ID 和来源状态 |
| `sequence_get` | 返回当前工程、编辑会话、修订、片段、未保存状态与撤销重做可用性 |
| `sequence_move_clip` | 传入 `document_id`、`edit_session`、`expected_revision`、`clip_id` 和 `start_seconds` |
| `sequence_undo` | 传入工程 ID、编辑会话和期望修订 |
| `sequence_save` | 传入工程 ID、编辑会话和期望修订。`saved` 表示本次实际执行了保存 |

`expected_revision` 取自最近一次返回的 `revision`。收到 `revision_conflict` 时重新读取工程并决定是否重试。出现传输中断时先读取当前状态，确认上一次动作是否已经提交。
