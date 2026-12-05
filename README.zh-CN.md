# QCoDex

[English](README.md)

QCoDex 是面向 Windows x64 的游戏资源浏览、预览与导出工作台，提供桌面程序和命令行工具。

## 下载与使用

到 [Releases](https://github.com/girlgg/QCoDex-Releases/releases) 下载 Windows x64 便携 ZIP。各版本的更新内容、升级说明和附件都在对应的发布页。

- 需要 Windows 11 x64，以及支持 Vulkan 1.3 和所需设备功能的显卡与驱动。
- 将 ZIP 完整解压到可写目录。运行 `QCoDex.exe` 打开桌面程序，或运行 `QCoDex-Cmd.exe --help` 查看命令行用法。
- 选择自己的游戏安装。Windows 便携 ZIP 已包含部分资产来源所需的 Oodle 8 x64 运行库。
- 升级前备份 `config/`、`data/` 和用户工程。涉及特定版本的升级步骤见该版本发布页。

从 0.5.5 起，可通过便携版的「帮助 → 检查更新」获取后续更新。从 0.5.4 或更早版本升级时，请将完整 ZIP 解压到新的可写目录，再迁移已备份的数据。详见[便携部署与更新](docs/dependency-deployment.md#部署)。

支持图像、模型、材质、动画和地图预览，以及受支持的模型、图像与音频导出。实际能力取决于来源格式和所需数据。Frostbite / BF6 预览的已接入范围与支持缺口见预览文档。[预览范围](docs/preview-documents.md) · [桌面操作](docs/ui-operations.md) · [导出命令](docs/export-cli.md)

## 从源码构建

准备 MSVC x64、Windows SDK、PowerShell 7 和 Python 3.11 或更新版本。使用带依赖通告的 Vulkan Qt 6.12.0 kit，并准备 Qt Linguist 工具。安装 Autodesk FBX SDK 2020.3.7（VS 2022），再取得固定版本的 NVIDIA OptiX 和 CUDA 归档。[依赖准备](docs/dependency-deployment.md)

在仓库根目录执行，参数使用本机的对应路径。

```powershell
pwsh -File scripts/build.ps1 -QtRoot <Qt-kit> -FbxSdkRoot <FBX-SDK> `
    -OptixArchive <OptiX-tar.gz> -CudaArchive <CUDA-zip>
```

如使用独立安装的 Linguist，传入 `-LinguistRoot <工具目录>`。Release 构建在 `out/build/windows-release/bin/` 生成两个 EXE。Debug 构建使用 `-Configuration Debug`。

自行构建后若需读取 Oodle 压缩资源，将合法取得的 Oodle 8 x64 `oo2core_8_win64.dll` 放在两个 EXE 所在目录。

## 代码目录

| 路径 | 内容 |
| --- | --- |
| `app/` | 桌面与命令行入口、运行时装配、共享应用操作和便携更新器 |
| `modules/` | 资源格式、目录、预览、材质与导出 |
| `libraries/` | 共享库、Vulkan 渲染与依赖适配 |
| `cmake/`、`scripts/` | 构建配置与 Windows 工具 |
| `docs/` | 使用指南和架构文档 |

反馈时请附上 QCoDex 版本、Windows 版本、显卡和驱动、复现步骤与完整错误信息。[提交 Issue](https://github.com/girlgg/QCoDex-Releases/issues)

QCoDex 第一方源码采用 [MIT 许可](LICENSE)。第三方组件沿用[各自的原始条款](THIRD-PARTY-NOTICES.md)，程序随附的依赖通告位于 `licenses/`。
