# 依赖与部署

固定依赖的 SHA-256 清单和许可位于所属模块 `thirdparty/`。构建使用仓库中随附的依赖、已安装的 FBX SDK 和本地 NVIDIA 归档。CMake 离线校验固定输入，并将归档解包到当前构建目录。

| 依赖 | 集成方式 |
| --- | --- |
| FBX SDK 2020.3.7 | 预先安装 Autodesk 的 VS 2022 版本。固定静态 SDK 经独立桥接 DLL 使用，许可部署到 `licenses/fbxsdk` |
| Opus / FLAC / minimp3 | 固定源码，仅构建产品使用的编解码库；minimp3 单头文件校验 SHA-256 后离线编译 |
| Vulkan-Headers、DXC、SPIRV-Tools / Headers | 固定归档；Qt 与原生渲染共用 Vulkan 头，部署 dxcompiler.dll；ShaderCompiler 的工具链身份由这些固定归档及 Reflect 来源清单在 CMake 配置时生成 |
| LZ4 1.10.0 | `libraries/compression/thirdparty/lz4/` 固定官方源码与 BSD-2-Clause 许可；离线核验 SHA-256，使用 `LZ4_decompress_safe` 解 raw block |
| Oodle 8 x64 | Windows 便携包将 `oo2core_8_win64.dll` 放在两个 EXE 所在目录。自行构建时，读取 Oodle 压缩的来源需要在同一位置提供合法取得的运行库 |
| Glaze 9.1.0 | 固定官方源码归档、MIT；`libraries/serialization/` 提供 `QCoDex::Glaze` 与小型 `QCoDex::Serialization` 辅助，结构映射归实际读写模块，要求 C++23 与 MSVC `/Zc:preprocessor` |
| OpenCV 4.13.0 | 固定官方源码归档、Apache-2.0；仅静态 core / imgproc / imgcodecs，使用归档内 libpng 1.6.53 / zlib 1.3.1，不启用测试、示例、GUI、视频、DNN、CUDA、OpenCL、IPP 或内部线程 |
| OIDN 2.5.1 / OptiX 9.1.0 / CUDA headers 13.0.96 | OIDN 使用随源码提供的官方 Windows GPU 归档。OptiX / CUDA 由构建者准备固定归档，编译时使用 API 头，运行时加载系统 NVIDIA 驱动。许可、通告和来源清单部署到 `licenses/denoise/` |
| Qt 6.12.0 | 独立 Vulkan kit，需预先准备 |

## 外部 SDK 与归档

| 构建参数 | 路径 |
| --- | --- |
| `-FbxSdkRoot` | [Autodesk FBX SDK 2020.3.7（Windows VS 2022）](https://damassets.autodesk.net/content/dam/autodesk/www/files/fbx202037_fbxsdk_vs2022_win.exe) 的安装根目录，包含 `include/` 和 `lib/` |
| `-OptixArchive` | [OptiX 9.1.0 固定提交的 TAR.GZ](https://codeload.github.com/NVIDIA/optix-dev/tar.gz/f1f6dd803f3159992d248178f6e09421c6eb8b6d) |
| `-CudaArchive` | [CUDA CUDART 13.0.96 Windows x64 ZIP](https://developer.download.nvidia.com/compute/cuda/redist/cuda_cudart/windows-x86_64/cuda_cudart-windows-x86_64-13.0.96-archive.zip) |

直接配置 CMake 时，使用 `QCODEX_FBX_SDK_ROOT`、`QCODEX_OPTIX_ARCHIVE` 和 `QCODEX_CUDA_ARCHIVE`。版本和哈希分别记录在 [FBX 清单](../libraries/fbx/thirdparty/manifest.json)和 [降噪依赖清单](../libraries/render/thirdparty/denoise/source.json)。

## Qt 准备

将 `cmake/dependencies.json` 所列五个官方源码归档放到同一目录，然后在仓库根执行：

```powershell
pwsh -File scripts/prepare-qt.ps1 -ArchiveRoot <归档目录> -Configuration Release
```

Debug 改用对应配置。源码写入 `out/dependencies/qt-sources/`，kit 写入 `out/dependencies/qt-vulkan/<配置>/`；不修改外部源码或安装。已有 kit 可用 build.ps1 的 `-QtRoot`、`QCODEX_QT_ROOT` 或 `CMAKE_PREFIX_PATH` 选择，须满足版本、Vulkan 与通告检查。

`out/dependencies/qt-vulkan/<配置>/` 和 `out/dependencies/linguist/` 是构建依赖。Qt / Linguist 的临时编译目录放在 `.local/tasks/prepare-qt/<配置>/`、`.local/tasks/prepare-linguist/`，成功安装后自动清理，删除失败时尝试转移到 `.local/tasks/deferred-cleanup/`，供后续清理。构建失败时保留工作目录供定位。

`out/build/<配置>/` 保留当前产品和增量构建缓存；其中 EXE 同级的 `config/`、`data/` 是实际配置和运行数据，清理构建产物前须单独保留，不能将整个 `out/` 视为临时目录删除。历史捕获、扫描及性能测量的可重建大文件由所属任务在结束时清理，必要验收证据与研究结论分别保留。

Qt Linguist 的 lrelease / lupdate 由 kit 或独立工具前缀提供。已有 kit 缺少工具时，使用 `scripts/prepare-linguist.ps1 -Archive <官方 qttools 6.12.0 归档> -QtRoot <kit>` 离线核验并只构建这两个目标，输出到 `out/dependencies/linguist`。使用已有的独立工具时，向 `scripts/build.ps1` 传入 `-LinguistRoot <工具前缀>`，该前缀下的 `bin/` 包含两个程序。固定归档 SHA-256 见 `cmake/dependencies.json`。TS 经标准 lrelease 编译并嵌入双 EXE，翻译维护动作与增量构建见[国际化](localization.md)。

已有 kit 只补通告时运行 `scripts/qt/prepare-notices.ps1 -QtSourceRoot <源码目录> -QtRoot <kit目录>`。

## 部署

每次构建都生成 GUI `QCoDex.exe` 与 Console `QCoDex-Cmd.exe`，复用同一组启动和业务对象。桌面链接后用当前 kit 的 windeployqt 部署共享运行库和 QML 模块，IDE 与脚本共用此步骤。构建 `qcodex_cmd` 目标也会先准备 GUI 和完整部署目录。OIDN 的全部依赖 DLL 随双 EXE 部署；发布时保留 OpenImageDenoise 与设备后端 DLL。OptiX 仍需实际兼容的 NVIDIA 驱动及 Vulkan / CUDA 同 UUID 设备，不能只凭头文件存在宣称可用。

`licenses/` 保存原始许可、来源清单及 Qt 补丁配方，关于页从本地读取；内置环境图的 CC0 来源保存在 `licenses/environment/NOTICE.txt`。Opus 与 minimp3 的许可及来源清单位于 `licenses/audio/`，FLAC 的 `COPYING.Xiph` 及来源清单位于 `licenses/export/`。

构建输出末尾会列出独立更新器的路径。默认 Release 路径是 `out/build/windows-release/portable-tools/QCoDex-Updater.exe`，开发用 GUI 与 Console 位于同一个构建目录的 `bin/`。构建 Release 后运行 `pwsh -File scripts/package-portable.ps1`。它从实际构建的双 EXE 读取并核对产品版本，生成 `out/releases/<版本>/QCoDex-<版本>-windows-x64.zip` 和用于发布说明的 SHA-256 输出。正式发布使用 `v<版本>` 标签，在 `girlgg/QCoDex-Releases` 上传 ZIP。用 GitHub Release 资产的 `digest` 字段校验用户下载和应用内下载。

便携包根保留 `QCoDex.exe` 与 `QCoDex-Cmd.exe` 两个固定入口，由 `active-version` 选择 `versions/<版本>/` 内完整的双 EXE、运行库、Qt 插件与 QML、`diagnostics/renderdoc-replay.py` 和许可。更新器位于 `versions/<版本>/QCoDex-Updater.exe`。包内 `package-manifest.json` 记录版本、布局格式和每个程序文件的 SHA-256。打包从 Visual Studio x64 Redist 补齐应用本地 CRT。随包分发的是产品和运行库，用户 `config/`、`data/`、调试符号、导入库、历史 EXE、`qmltooling/`、安装器及未使用的 `dxil.dll` 属于包外。配置和默认数据均以便携根为基准。

打包后从 ZIP 独立解压，校验文件哈希、PE 依赖、CLI 和可见桌面启动 / 退出。首个支持更新的版本需要解压到新目录后迁入兼容的数据。之后通过「帮助 → 检查更新」下载或选择官方 ZIP，再点击「退出并更新」。安装暂存和恢复记录位于便携根的 `updates/`。Windows 11 自带的 `tar.exe` 用于解压已校验包。产品通过带继承句柄的会话启动更新器。更新器等待 GUI 与 CLI 归还安装使用权，备份配置与数据库，试启动新版，工作区初始化后才切换 `active-version`。失败时用事务记录恢复升级前的数据与入口。升级启动器或 ZIP 布局协议时发布新的完整便携包。

`qcodex-fbx.dll` 单独使用与固定 Release SDK 一致的 `/MD` 和 `_ITERATOR_DEBUG_LEVEL=0`，仅私有链接 SDK 及其第三方依赖，不链接 Localization、JSON 或 Diagnostics。应用及普通静态库保留各自 Debug CRT 配置。跨 DLL 仅传借用 UTF-8 字符串、指针 / 数量描述、诊断码和回调；对象在 DLL 内创建与销毁，创建失败详情复制到调用方提供的固定缓冲区。正常 SDK 失败返回操作来源和可用的原始 status，由导出适配本地化；非预期异常不跨 ABI，`noexcept` 交给进程故障处理。双 EXE 仍使用同一桥接 DLL 和许可部署。

## C++23、固定结构与图像边界

第一方统一声明 `cxx_std_23`。Ninja 的 MSVC include 前缀在当前进程环境中按原始字节探测，避免无控制台启动时 CMake 自动解码本地化输出后丢失头文件依赖；脚本统一使用 UTF-8 输出。MSVC 配置先检查 `/std:c++23preview`，再在项目作用域覆盖 CMake 的 C++23 编译选项映射；不修改安装的 CMake，也不使用 `/std:c++latest` 开启后续标准实验功能。其他第三方按各自要求构建。

Glaze 直接读取 Settings 的六种 v1 配置文档，保留原键名与 schema；候选文档完成解析、范围与数组长度校验及来源复核后才发布整个快照。文件不存在时使用产品默认值；已有文件中除下载代理字段（默认 system / 空地址 / 空 bypass）和灯光 panel_open（默认 false）外所有字段必需。environment_path 必须出现，允许 null 表示无路径；其他字段拒绝 null，整数保持类型宽度 / 符号 / 范围检查，拒绝字符串、小数和指数形式。未知字段、尾随内容、错误 schema、灯组 / 面板 / 颜色数组长度均拒绝。通过 Glaze customization 以原始数值 token 与 from_chars 核验整数，避免其默认指数整数转换；写出时启用控制字符转义，保留名称中的原始控制字符。保存只反射持久字段，仍通过 IO 锁和原子发布，不持久化运行时视口状态。

`libraries/serialization` 管理固定 Glaze 归档及严格 JSON 输入、整数 token 和控制字符转义选项，不拥有业务 schema。HTTP 预算账本和续传区间、名称元数据和 CLI session 使用普通声明结构直接解析；预算账本的未知扩展保留原始 JSON，整数不经浮点转换。ShaderCompiler 使用普通记录与明确 SPIR-V 字节容器直接读写 CBOR。FF24 材质程序选择直接消费读取器已核验的原生配置，不再经过通用动态事实路由器。提供方的图像私有载荷同样直接使用带字节容器的 CBOR 记录，来源核验仍由读取器执行。

JSON 与私有 CBOR 均通过 `libraries/serialization` 的固定 Glaze 依赖读写。已知协议使用所属模块的普通记录和有限结构映射；实际配置语言使用 Glaze 原生值。CBOR 明确区分数值数组和原始 byte string，整数保留完整有符号 / 无符号 64 位范围。Qt 反射值留在 Desktop 的真实界面边界，不经另一种 DOM 转换。适配使用普通 Failure。

Image 的公开 SurfaceView / PixelBuffer 不暴露 OpenCV。OpenCV 借用调用期间有效的紧密缓冲；仅需要转换时分配，完整成功后更新输出。RGBA8 / Gray8 PNG 通过明确 RGBA→BGRA 重排编码，保留 Alpha；原始高位深、符号、浮点、sRGB 标记和 BC / DXGI 布局仍由专用适配保留，整数显示的全范围映射和特殊浮点 / 打包格式保留专用数值适配，避免 convertTo 的舍入、符号或通道约定差异；曝光与色调映射只作用于显式显示请求的 RGB。导出仍独立读取原始来源。

缩小 nearest 使用 INTER_NEAREST，保留 floor(dst * src / dstSize) 采样。既有 triangle 调用标识现在采用 INTER_AREA 面积平均抗混叠，替代原伸展三角核；这是滤波行为变化，不与 INTER_LINEAR 或原核声称逐像素等价。RGBA 四通道分别过滤，不自动转线性光或预乘 Alpha。

所选 OpenCV 的 HDR decoder（`modules/imgcodecs/src/grfmt_hdr.cpp`）通过文件路径读取，且不检查 RGBE_ReadPixels_RLE 返回值；本产品需要从借用内存严格拒绝截断、在分配前限制尺寸、保持 -Y/+X、RGB 浮点与不烘焙头部曝光。因此关闭 OpenCV HDR codec，保留现有 Radiance 专用内存解码，不建立临时文件往返或同责双实现。

runtime 在创建 Jobs 和业务服务前设置 OpenCV 单线程；构建也用 OPENCV_DISABLE_THREAD_SUPPORT 关闭内部并行，由现有 Jobs 控制请求并发。缩放和 PNG 在整体调用前后检查取消，通道操作按有限分段检查；不承诺第三方调用中即时中断。仅资源 / 编码失败在 OpenCV 调用边界转为普通 Failure，已校验调用的契约错误继续交给程序故障处理。

源码归档、SHA-256 和固定来源由所属 thirdparty/source.json 与 cmake/dependencies.json 记录，CMake 离线解包。禁用 ADE 及外部优化下载；OpenCV 下载重试列表为空，配置不会绕过累计下载预算。Glaze、OpenCV、BSD 历史条款、SoftFloat / fdlibm 及 libpng / zlib 许可随双 EXE 部署到 licenses。

## Tracy 采集与离线工具

客户端固定 Tracy 0.14.1（BSD-3-Clause），源码、SHA-256 与许可在 `libraries/measurement/thirdparty/`，普通双 EXE 部署只包含静态客户端与 `licenses/tracy`，不强制携带 profiler GUI 或 TracyServer。默认只监听 localhost、关闭广播、系统采样与第三方崩溃处理；客户端生命周期归 runtime 的唯一 Session。

`pwsh -File scripts/prepare-tracy.ps1` 从仓库固定归档离线生成 `out/tools/tracy/bin/`。其中 `tracy-capture.exe`、`tracy-csvexport.exe`、`tracy-report.py`、`qcodex-tracy-tools.json` 和 `licenses/` 应作为一组部署；可复制到产品 `diagnostics/tracy/` 或用开始命令的 `--tools` 显式选择。转换需要 Python 3.11+，官方 CSV 工具和客户端必须同为 0.14.1，产品核对工具版本和停止协议标记。

工具依赖固定 Capstone 6.0.0-Alpha10（BSD 与所附 LLVM 等条款）、Zstd 1.5.7（BSD-3-Clause / GPL-2.0 选择许可）、PPQSort 1.0.6（MIT）；版本、来源与 SHA-256 在 `tools/tracy/thirdparty/sources.json`。直接使用本地源码构建，不调用 CPM 联网；PPQSort 仅应用 Tracy 发行版自带的 nodebug / semaphore 两个修补。第三方完整许可随工具 `licenses/` 保存。

官方 capture 在 Windows 仅支持 Ctrl+C / 定时停止并会分配控制台。构建只在解包生成目录复制其源文件，增加 `-q <named-event>` 停止检查并禁止分配控制台；原归档不修改，collector、断开、压缩和 `.tracy` 写入沿用官方实现。产品通过 CREATE_NO_WINDOW 和独占 Windows Job 管理辅助进程树；停止等待进程退出及文件完成后原子发布原始文件。`tracy-csvexport` 源码保持官方原样，以制表符分隔输出。

操作命令与指标解释见[性能观察](performance.md)。

TOML 主材质和 FF25 规则 / 输入声明使用 Glaze 原生树，`Toml` 补齐固定版本动态 map 尚未支持的表数组装配；键、转义及值仍直接交 Glaze 读取。声明展开、匹配、继承与参数绑定留在所属模块。toml++ 已退出产品依赖及通知部署。提供方 input data 直接按 CBOR 主类型解码，保留整数宽度；动态语言不接收 CBOR 字节串，二进制资源继续使用所属强类型字节合同。

RenderDoc 不作为产品必需运行库分发；官方 SDK header 与来源记录保持私有。模块的 `libraries/renderdoc/src/replay.py` 部署到两个 EXE 共用的 `diagnostics/renderdoc-replay.py`，调用方只选择安装、捕获与输出目录。启动隐式层只设置 Vulkan 专用环境，不改通用 TEMP/TMP；回放子进程使用独立临时环境并关闭更新检查，结束前显式释放 Replay 资源。

ShaderCompiler 部署只使用固定 DXC、SPIRV-Tools、SPIRV-Headers、SPIRV-Reflect 的实际许可和来源；已退出生产构建的 Tint、Abseil、Jinja2、MarkupSafe 旧许可副本不再随模块保留。

## Vulkan 内存分配

VulkanMemoryAllocator 固定 3.3.0，独立 MIT header、完整许可和 SHA-256 来源记录位于 `libraries/vulkan/thirdparty/vma/`，并列入 `cmake/dependencies.json`。该 header 离线复用，无引擎宏、源码或构建依赖；独立 checkout 不要求本机外部 SDK 路径，也不联网获取 VMA。实现只在 Vulkan 私有翻译单元编译，上层接口不暴露 VmaAllocation。两个 EXE 均部署 `licenses/vma/LICENSE.txt` 和 `source.json`。
