# QCoDex

[简体中文](README.zh-CN.md)

QCoDex is a Windows x64 workbench for browsing, previewing and exporting assets from supported game installations. It includes a desktop app and a command-line interface.

## Download and run

Download the Windows x64 portable ZIP from [Releases](https://github.com/girlgg/QCoDex-Releases/releases). Each release page lists the changes, upgrade notes and available downloads.

- Use Windows 11 x64 and a GPU and driver that support Vulkan 1.3 and the required device features.
- Extract the entire ZIP to a writable folder. Open `QCoDex.exe` for the desktop app or run `QCoDex-Cmd.exe --help` for CLI commands.
- Select your own game installation. The Windows portable ZIP includes the Oodle 8 x64 runtime required by some asset sources.
- Back up your existing `config/`, `data/` and projects before upgrading. The release page lists any version-specific upgrade steps.

Starting with 0.5.5, the portable app can check for updates under **Window → Check for Updates**. When upgrading from 0.5.4 or earlier, extract the full ZIP into a new writable folder and migrate your backed-up data. See [portable deployment and updates](docs/dependency-deployment.md#部署).

QCoDex supports image, model, material, animation and map previews, plus exports for supported models, images and audio. Features depend on the source format and the available assets. Some Frostbite / BF6 previews are partial. See [preview support](docs/preview-documents.md), [desktop controls](docs/ui-operations.md) and [CLI exports](docs/export-cli.md).

## Build from source

Install Visual Studio C++ tools with C++23 support (VS 2022 17.13 or later), the Windows SDK, CMake 3.28 or later, Ninja, PowerShell 7 and Python 3.11 or later. Fixed dependencies are unpacked from repository archives. See [dependency setup](docs/dependency-deployment.md).

Run from the repository root:

```powershell
pwsh -File scripts/build.ps1
```

The Release build writes both executables to `out/build/windows-release/bin/`. Use `-Configuration Debug` for a Debug build.

For a local source build to read Oodle-compressed assets, place a lawfully obtained Oodle 8 x64 `oo2core_8_win64.dll` next to the executables.

<a id="代码导航"></a>
## Project layout

| Path | Contents |
| --- | --- |
| `app/` | Desktop and CLI entry points, runtime assembly, shared application operations and the portable updater |
| `modules/` | Asset formats, catalogs, previews, materials and exports |
| `libraries/` | Shared libraries, Vulkan rendering and dependency adapters |
| `cmake/`, `scripts/` | Build configuration and Windows tools |
| `docs/` | User guides and architecture documentation |

Report issues with the QCoDex version, Windows version, GPU and driver, reproduction steps and the full error message. [Open an issue](https://github.com/girlgg/QCoDex-Releases/issues)

QCoDex's first-party code is available under the [MIT License](LICENSE). Third-party components retain their [original terms](THIRD-PARTY-NOTICES.md). The application deploys dependency notices under `licenses/`.
