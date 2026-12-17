# Third-party components

QCoDex uses third-party software and an embedded environment image. Original notices for bundled dependencies are preserved in the portable package's `licenses/` directory and are accessible through the About dialog. Each component retains its original terms.

| Component | Version or identification | Terms and notices |
| --- | --- | --- |
| Dear ImGui docking / SDL3 | Fixed source archives; see `app/desktop/thirdparty/source.json` | Original terms; `licenses/desktop/` |
| CPython | Fixed embedded distribution; see `app/python/thirdparty/source.json` | Original terms; `licenses/python/` |
| LuaJIT | Fixed FF24-compatible fork; see `libraries/luajit/thirdparty/source.json` | Original terms; `licenses/luajit/` |
| Microsoft Visual C++ runtime | x64 MSVC v145 redistributable DLLs | Microsoft terms; `licenses/msvc/` |
| DirectXShaderCompiler | v1.9.2609 | Microsoft, MIT and LLVM notices; `licenses/dxc/` |
| Autodesk FBX SDK | 2020.3.7, with SDK-supplied static dependencies | Original SDK agreement and Autodesk statement; `licenses/fbxsdk/` |
| Oodle runtime | Oodle 8 Windows x64, included in the Windows portable package | Proprietary component subject to the applicable RAD Game Tools / Epic Games Tools terms |
| Opus / libFLAC / minimp3 | 1.5.2 / 1.5.0 / pinned header | Opus and minimp3: `licenses/audio/`; FLAC: `licenses/export/` |
| SPIRV-Tools / SPIRV-Headers / SPIRV-Reflect | Fixed versions used by this release | Apache-2.0 / MIT / Apache-2.0; `licenses/shader-compiler/` |
| Vulkan-Headers | 1.4.341 | Apache-2.0 OR MIT; `licenses/vulkan/` |
| Glaze | 9.1.0 | MIT; `licenses/glaze/` |
| OpenCV | 4.13.0, static core / imgproc / imgcodecs | Apache-2.0, retained BSD terms and SoftFloat / fdlibm notices; `licenses/opencv/` |
| libpng / zlib | 1.6.53 / 1.3.1, bundled through OpenCV | Original component licenses; `licenses/opencv/libpng/`, `licenses/opencv/zlib/` |
| Tracy | 0.14.1 static client | BSD-3-Clause; `licenses/tracy/` |
| LZ4 | 1.10.0 | BSD-2-Clause; `licenses/lz4/` |
| VulkanMemoryAllocator | 3.3.0 | MIT; `licenses/vma/` |
| xxHash | 0.8.3 | BSD-2-Clause; `licenses/xxhash/` |
| SQLite | 3.50.2 | Public domain; `licenses/sqlite/` |
| bcdec | Fixed upstream header | MIT selection; `licenses/bcdec/` |
| Radiance decoder adaptation | image 0.25.10 source | MIT; `licenses/radiance/` |
| Additional format reference notice | Original retained notice | MIT; `licenses/notices/` |
| Intel Open Image Denoise | 2.5.1 Windows GPU runtime and bundled device backends | Original licenses and third-party notices in `licenses/denoise/` |
| NVIDIA OptiX / CUDA headers | 9.1.0 / 13.0.96 API headers used at build time | Original terms in `licenses/denoise/`; execution uses the system NVIDIA driver |
| Studio Small 09 | Sergej Majboroda / Poly Haven, embedded 1k HDR | CC0; `licenses/environment/` |

## Distribution scope

Fixed dependency archives and their notices are described in [dependency setup](docs/dependency-deployment.md). The RenderDoc SDK header and replay adapter notices are retained in `licenses/renderdoc/`; Tracy client terms are in `licenses/tracy/`.
