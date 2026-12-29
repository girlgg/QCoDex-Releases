add_library(qcodex_app OBJECT entry/main.cpp runtime/launch.cpp runtime/runtime.cpp)
add_executable(qcodex_gui WIN32)
add_executable(qcodex_cmd)
target_link_libraries(qcodex_gui PRIVATE qcodex_app)
target_link_libraries(qcodex_cmd PRIVATE qcodex_app)
set_target_properties(qcodex_cmd PROPERTIES OUTPUT_NAME QCoDex-Cmd
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
# Both subsystem links call the same launch object, like UE's additional Console app.
# Worker threads inherit the original native parser's 16-MiB stack reserve.
if(MSVC)
    target_link_options(qcodex_gui PRIVATE /ENTRY:wWinMainCRTStartup /STACK:16777216 /DEBUG)
    target_link_options(qcodex_cmd PRIVATE /SUBSYSTEM:CONSOLE /ENTRY:wWinMainCRTStartup /STACK:16777216 /DEBUG)
    target_sources(qcodex_gui PRIVATE resources/qcodex.manifest)
    target_sources(qcodex_cmd PRIVATE resources/qcodex.manifest)
endif()

set_target_properties(qcodex_gui PROPERTIES
    OUTPUT_NAME QCoDex
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

set(qcodex_layout_outputs)
foreach(layout_entry ff24/ff24-roots.toml ff24/ff24-rawfile.toml ff24/ff24-stringtable.toml ff24/ff24-model.toml ff24/ff24-xanim.toml ff24/ff24-material.toml ff24/ff24-shaders.toml
                     ff24/ff24-text.toml ff24/ff24-sndasset.toml ff24/ff24-sound-tables.toml ff25/ff25-sndasset.toml
                     ff24/ff24-configuration.toml ff24/ff24-scriptbundle.toml ff25/ff25-feature-settings.toml
                     ff25/ff25-ai-layouts.toml ff25/ff25-vehicle-layouts.toml ff25/ff25-character-layouts.toml ff25/ff25-misc-layouts.toml
                     ff25/ff25-animation-inputs.toml ff25/ff25-animation-graph.toml ff25/ff25-streaming.toml ff25/ff25-soundbank.toml
                     ff25/ff25-sound-modifiers.toml
                     ff25/ff25-material-inputs.toml
                     ff25/ff25-auxiliary.toml
                     ff25/ff25-effect-inputs.toml
                     ff25/ff25-configuration-inputs.toml
                     ff25/ff25-text-and-table-layouts.toml
                     ff25/ff25-map-entity-layouts.toml
                     ff25/ff25-hardware-and-schema-layouts.toml
                     ff25/ff25-graphics-auxiliary.toml ff25/ff25-scenario-and-definition-layouts.toml
                     ff25/ff25-bone-and-transition-layouts.toml
                     ff25/ff25-ordered-payload-layouts.toml
                     ff25/ff25-vector-field.toml
                     ff25/ff25-ai-asm.toml
                     ff25/ff25-equipment-sfx.toml
                     ff25/ff25-blueprint-layouts.toml
                     ff25/ff25-weapon-tunables.toml
                     ff25/ff25-weapon-layouts.toml
                     ff25/ff25-attachment-layouts.toml
                     ff25/ff25-particle-layouts.toml
                     ff25/ff25-scriptables.toml
                     ff25/ff25-model-children.toml
                     ff24/ff24-physics-events.toml ff25/ff25-physics-events.toml ff24/ff24-image.toml ff25/ff25-image.toml ff25/ff25-xanim.toml
                     ff24/ff24-physics-debug.toml ff25/ff25-physics-debug.toml
                     ff24/ff24-physics-fx.toml ff25/ff25-physics-fx.toml
                     ff24/ff24-physics-asset.toml ff25/ff25-physics-asset.toml ff25/ff25-physics-asset-tag0.toml
                     ff24/ff24-physics-library.toml
                     ff25/ff25-material.toml ff25/ff25-techset.toml
        ff25/ff25-model.toml ff25/ff25-rawfile.toml ff25/ff25-stringtable.toml
        ff25/ff25-fixed-roots.toml ff25/ff25-array-roots.toml)
    cmake_path(GET layout_entry PARENT_PATH layout_format)
    cmake_path(GET layout_entry FILENAME layout)
    set(layout_source "${PROJECT_SOURCE_DIR}/modules/asset-readers/layouts/${layout_format}/resources/asset-layouts/${layout}")
    set(layout_output "${CMAKE_BINARY_DIR}/bin/asset-layouts/${layout}")
    add_custom_command(OUTPUT "${layout_output}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/bin/asset-layouts"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${layout_source}" "${layout_output}"
        DEPENDS "${layout_source}"
        VERBATIM)
    list(APPEND qcodex_layout_outputs "${layout_output}")
endforeach()
add_custom_target(qcodex_asset_layouts DEPENDS ${qcodex_layout_outputs})
add_dependencies(qcodex_gui qcodex_asset_layouts)
add_dependencies(qcodex_cmd qcodex_asset_layouts)

get_target_property(qcodex_oodle_runtime QCoDex::Compression QCODEX_OODLE_RUNTIME)
foreach(executable qcodex_gui qcodex_cmd)
    set_property(TARGET ${executable} APPEND PROPERTY LINK_DEPENDS "${qcodex_oodle_runtime}")
    add_custom_command(TARGET ${executable} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:${executable}>/licenses/luajit"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${PROJECT_SOURCE_DIR}/libraries/luajit/thirdparty/COPYRIGHT"
            "${PROJECT_SOURCE_DIR}/libraries/luajit/thirdparty/source.json"
            "$<TARGET_FILE_DIR:${executable}>/licenses/luajit"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:${executable}>/licenses/vma"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${PROJECT_SOURCE_DIR}/libraries/vulkan/thirdparty/vma/LICENSE.txt"
            "${PROJECT_SOURCE_DIR}/libraries/vulkan/thirdparty/vma/source.json"
            "$<TARGET_FILE_DIR:${executable}>/licenses/vma"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${qcodex_oodle_runtime}" "$<TARGET_FILE_DIR:${executable}>/oo2core_8_win64.dll"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:${executable}>/licenses/lz4"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${PROJECT_SOURCE_DIR}/libraries/compression/thirdparty/lz4/LICENSE"
            "${PROJECT_SOURCE_DIR}/libraries/compression/thirdparty/lz4/source.json"
            "$<TARGET_FILE_DIR:${executable}>/licenses/lz4"
        VERBATIM)
endforeach()

target_include_directories(qcodex_app PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(qcodex_app PRIVATE QCoDex::Image QCoDex::QCoDexPipeline QCoDex::FFPipeline QCoDex::BFPipeline)
target_link_libraries(qcodex_app PUBLIC QCoDex::PortableUpdate)
target_link_libraries(qcodex_app PRIVATE QCoDex::Mcp)
target_link_libraries(qcodex_app PUBLIC
    QCoDex::Diagnostics QCoDex::Cli QCoDex::Sources QCoDex::AssetReaders QCoDex::MaterialLibrary QCoDex::Sources QCoDex::Jobs QCoDex::Io
    QCoDex::Database QCoDex::Cache QCoDex::Preview QCoDex::Settings QCoDex::Assets QCoDex::Catalog QCoDex::Export QCoDex::Sequences QCoDex::HttpRequest QCoDex::NameDictionary QCoDex::MaterialPrograms shell32 ole32)
target_compile_definitions(qcodex_app PUBLIC QCODEX_VERSION="${PROJECT_VERSION}"
    QCODEX_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    QCODEX_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    QCODEX_VERSION_PATCH=${PROJECT_VERSION_PATCH})
if(WIN32)
    enable_language(RC)
    target_sources(qcodex_gui PRIVATE resources/qcodex.rc)
    target_sources(qcodex_cmd PRIVATE resources/qcodex.rc)
    target_compile_definitions(qcodex_gui PRIVATE QCODEX_ORIGINAL_FILENAME="QCoDex.exe")
    target_compile_definitions(qcodex_cmd PRIVATE QCODEX_ORIGINAL_FILENAME="QCoDex-Cmd.exe")
    set_source_files_properties(resources/qcodex.rc PROPERTIES
        INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/resources"
        OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/qcodex.ico")
endif()

add_custom_command(TARGET qcodex_gui POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:qcodex_gui>/licenses/bcdec"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${PROJECT_SOURCE_DIR}/libraries/image/thirdparty/bcdec/LICENSE"
        "${PROJECT_SOURCE_DIR}/libraries/image/thirdparty/bcdec/source.json"
        "$<TARGET_FILE_DIR:qcodex_gui>/licenses/bcdec"
    VERBATIM)
add_custom_command(TARGET qcodex_gui POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:qcodex_gui>/licenses/radiance"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${PROJECT_SOURCE_DIR}/libraries/image/thirdparty/radiance/LICENSE-MIT"
        "${PROJECT_SOURCE_DIR}/libraries/image/thirdparty/radiance/ORIGIN.txt"
        "$<TARGET_FILE_DIR:qcodex_gui>/licenses/radiance"
    VERBATIM)
add_custom_command(TARGET qcodex_gui POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:qcodex_gui>/licenses/xxhash"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${PROJECT_SOURCE_DIR}/libraries/xxhash/thirdparty/LICENSE"
        "${PROJECT_SOURCE_DIR}/libraries/xxhash/thirdparty/source.json"
        "$<TARGET_FILE_DIR:qcodex_gui>/licenses/xxhash"
    VERBATIM)
add_custom_command(TARGET qcodex_gui POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:qcodex_gui>/licenses/sqlite"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${PROJECT_SOURCE_DIR}/libraries/sqlite/thirdparty/LICENSE"
        "${PROJECT_SOURCE_DIR}/libraries/sqlite/thirdparty/source.json"
        "$<TARGET_FILE_DIR:qcodex_gui>/licenses/sqlite"
    VERBATIM)

    add_custom_command(TARGET qcodex_gui POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:qcodex_gui>/licenses/environment"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${PROJECT_SOURCE_DIR}/libraries/render/resources/environment/NOTICE.txt"
            "$<TARGET_FILE_DIR:qcodex_gui>/licenses/environment/NOTICE.txt"
        VERBATIM)
    target_link_libraries(qcodex_app PUBLIC QCoDex::Desktop QCoDex::Materials QCoDex::Render
        QCoDex::Instance QCoDex::Crypto QCoDex::Vulkan)
    get_target_property(qcodex_dxc_notices qcodex_dxc QCODEX_NOTICE_FILES)
    get_target_property(qcodex_spirv_tools_license QCoDex::ShaderCompiler QCODEX_SPIRV_TOOLS_LICENSE)
    get_target_property(qcodex_spirv_headers_license QCoDex::ShaderCompiler QCODEX_SPIRV_HEADERS_LICENSE)
    get_target_property(qcodex_vulkan_license QCoDex::VulkanHeaders QCODEX_LICENSE_FILE)
    get_target_property(qcodex_vulkan_notices QCoDex::VulkanHeaders QCODEX_NOTICE_DIRECTORY)
    add_custom_command(TARGET qcodex_gui POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:qcodex_dxc>" "$<TARGET_FILE_DIR:qcodex_gui>"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:qcodex_gui>/licenses/dxc"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            ${qcodex_dxc_notices}
            "$<TARGET_FILE_DIR:qcodex_gui>/licenses/dxc"
        VERBATIM)
    add_custom_command(TARGET qcodex_gui POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory
            "$<TARGET_FILE_DIR:qcodex_gui>/licenses/shader-compiler/spirv-tools"
            "$<TARGET_FILE_DIR:qcodex_gui>/licenses/shader-compiler/spirv-headers"
            "$<TARGET_FILE_DIR:qcodex_gui>/licenses/shader-compiler/spirv-reflect"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${qcodex_spirv_tools_license}"
            "$<TARGET_FILE_DIR:qcodex_gui>/licenses/shader-compiler/spirv-tools"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${qcodex_spirv_headers_license}"
            "$<TARGET_FILE_DIR:qcodex_gui>/licenses/shader-compiler/spirv-headers"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${PROJECT_SOURCE_DIR}/libraries/shader-compiler/thirdparty/spirv-reflect/LICENSE"
            "${PROJECT_SOURCE_DIR}/libraries/shader-compiler/thirdparty/spirv-reflect/source.json"
            "$<TARGET_FILE_DIR:qcodex_gui>/licenses/shader-compiler/spirv-reflect"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${PROJECT_SOURCE_DIR}/cmake/dependencies.json"
            "$<TARGET_FILE_DIR:qcodex_gui>/licenses/shader-compiler"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory "${qcodex_vulkan_notices}"
            "$<TARGET_FILE_DIR:qcodex_gui>/licenses/vulkan"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${qcodex_vulkan_license}"
            "$<TARGET_FILE_DIR:qcodex_gui>/licenses/vulkan"
        VERBATIM)

get_target_property(qcodex_imgui_notice QCoDex::Desktop QCODEX_IMGUI_NOTICE)
get_target_property(qcodex_sdl_notice QCoDex::Desktop QCODEX_SDL_NOTICE)
add_custom_command(TARGET qcodex_gui POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:qcodex_gui>/licenses/desktop"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${qcodex_imgui_notice}"
        "$<TARGET_FILE_DIR:qcodex_gui>/licenses/desktop/Dear-ImGui.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${qcodex_sdl_notice}"
        "$<TARGET_FILE_DIR:qcodex_gui>/licenses/desktop/SDL3.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${PROJECT_SOURCE_DIR}/app/desktop/thirdparty/source.json"
        "$<TARGET_FILE_DIR:qcodex_gui>/licenses/desktop/source.json"
    VERBATIM)

get_target_property(qcodex_audio_notices QCoDex::Audio QCODEX_NOTICE_FILES)
get_target_property(qcodex_export_notices QCoDex::Export QCODEX_NOTICE_FILES)
add_custom_command(TARGET qcodex_gui POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:qcodex_gui>/licenses/export"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        ${qcodex_export_notices}
        "$<TARGET_FILE_DIR:qcodex_gui>/licenses/export"
    VERBATIM)
add_custom_command(TARGET qcodex_gui POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:qcodex_gui>/licenses/audio"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        ${qcodex_audio_notices}
        "$<TARGET_FILE_DIR:qcodex_gui>/licenses/audio"
    VERBATIM)

add_custom_command(TARGET qcodex_gui POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:qcodex_gui>/licenses/notices"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${PROJECT_SOURCE_DIR}/modules/asset-readers/layouts/ff24/resources/notices/format-reference/LICENSE"
        "$<TARGET_FILE_DIR:qcodex_gui>/licenses/notices/format-reference-MIT.txt")

# A command-line-only target build still prepares the complete shared deployment.
add_dependencies(qcodex_cmd qcodex_gui)

# The product target always emits both subsystem links.
add_custom_target(qcodex ALL DEPENDS qcodex_gui qcodex_cmd qcodex_updater qcodex_gui_launcher qcodex_cmd_launcher)
target_link_libraries(qcodex_app PUBLIC QCoDex::MeasurementSession QCoDex::RenderDoc)
execute_process(COMMAND git rev-parse --short=12 HEAD WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    OUTPUT_VARIABLE qcodex_revision OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
target_compile_definitions(qcodex_app PUBLIC QCODEX_REVISION="${qcodex_revision}" QCODEX_BUILD_CONFIGURATION="$<CONFIG>")
add_custom_target(qcodex_renderdoc_deployment
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:qcodex_gui>/diagnostics" "$<TARGET_FILE_DIR:qcodex_gui>/licenses/renderdoc"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_PROPERTY:QCoDex::RenderDoc,QCODEX_REPLAY_SCRIPT>" "$<TARGET_FILE_DIR:qcodex_gui>/diagnostics/renderdoc-replay.py"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${PROJECT_SOURCE_DIR}/libraries/renderdoc/thirdparty/renderdoc_app.h" "${PROJECT_SOURCE_DIR}/libraries/renderdoc/thirdparty/source.json" "$<TARGET_FILE_DIR:qcodex_gui>/licenses/renderdoc"
    VERBATIM)
add_dependencies(qcodex_gui qcodex_renderdoc_deployment)

get_target_property(qcodex_glaze_license QCoDex::Glaze QCODEX_LICENSE_FILE)
get_target_property(qcodex_opencv_license QCoDex::Image QCODEX_OPENCV_LICENSE)
get_target_property(qcodex_opencv_root QCoDex::Image QCODEX_OPENCV_ROOT)
get_target_property(qcodex_opencv_softfloat_notices QCoDex::Image QCODEX_OPENCV_SOFTFLOAT_NOTICES)
add_custom_command(TARGET qcodex_gui POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory
        "$<TARGET_FILE_DIR:qcodex_gui>/licenses/glaze"
        "$<TARGET_FILE_DIR:qcodex_gui>/licenses/opencv"
        "$<TARGET_FILE_DIR:qcodex_gui>/licenses/opencv/libpng"
        "$<TARGET_FILE_DIR:qcodex_gui>/licenses/opencv/zlib"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${qcodex_glaze_license}"
        "${PROJECT_SOURCE_DIR}/libraries/serialization/thirdparty/glaze/source.json"
        "$<TARGET_FILE_DIR:qcodex_gui>/licenses/glaze"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${qcodex_opencv_license}"
        "${qcodex_opencv_root}/doc/LICENSE_BSD.txt"
        "${qcodex_opencv_root}/doc/LICENSE_CHANGE_NOTICE.txt"
        "${qcodex_opencv_softfloat_notices}"
        "${PROJECT_SOURCE_DIR}/libraries/image/thirdparty/opencv/source.json"
        "$<TARGET_FILE_DIR:qcodex_gui>/licenses/opencv"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${qcodex_opencv_root}/3rdparty/libpng/LICENSE"
        "$<TARGET_FILE_DIR:qcodex_gui>/licenses/opencv/libpng"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${qcodex_opencv_root}/3rdparty/zlib/LICENSE"
        "$<TARGET_FILE_DIR:qcodex_gui>/licenses/opencv/zlib"
    VERBATIM)

# Only the client notices belong to normal product deployment; offline tools are optional.
add_custom_command(TARGET qcodex_gui POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:qcodex_gui>/licenses/tracy"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${PROJECT_SOURCE_DIR}/libraries/measurement/thirdparty/LICENSE"
        "${PROJECT_SOURCE_DIR}/libraries/measurement/thirdparty/source.json"
        "$<TARGET_FILE_DIR:qcodex_gui>/licenses/tracy"
    VERBATIM)

add_custom_target(qcodex_language_deployment
    COMMAND "${CMAKE_COMMAND}" -E copy_directory_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/resources/i18n/languages" "$<TARGET_FILE_DIR:qcodex_gui>/languages"
    VERBATIM)
add_dependencies(qcodex_gui qcodex_language_deployment)
get_target_property(qcodex_python_root QCoDex::Python QCODEX_PYTHON_ROOT)
get_target_property(qcodex_python_extensions QCoDex::Python QCODEX_PYTHON_EXTENSIONS)
get_target_property(qcodex_python_manifest QCoDex::Python QCODEX_PYTHON_MANIFEST)
add_custom_target(qcodex_python_deployment
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:qcodex_gui>/python" "$<TARGET_FILE_DIR:qcodex_gui>/licenses/python"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${qcodex_python_root}/python314.dll" "${qcodex_python_root}/python3.dll"
        "$<TARGET_FILE_DIR:qcodex_gui>"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${qcodex_python_root}/python314.zip" ${qcodex_python_extensions}
        "$<TARGET_FILE_DIR:qcodex_gui>/python"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${qcodex_python_root}/LICENSE.txt" "${qcodex_python_manifest}"
        "$<TARGET_FILE_DIR:qcodex_gui>/licenses/python"
    VERBATIM)
add_dependencies(qcodex_gui qcodex_python_deployment)
target_link_libraries(qcodex_app PUBLIC QCoDex::Localization)

find_package(Python3 3.11 QUIET COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_custom_target(qcodex_check_translations
        COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/scripts/localization/messages.py"
            --root "${PROJECT_SOURCE_DIR}" --check
        VERBATIM)
endif()

# OIDN dispatches to its packaged CPU/CUDA/HIP/SYCL devices; no CUDA SDK is needed at runtime.
file(GLOB qcodex_oidn_runtime "${qcodex_oidn_denoise_root}/bin/*.dll")
add_custom_command(TARGET qcodex_gui POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different ${qcodex_oidn_runtime} "$<TARGET_FILE_DIR:qcodex_gui>"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:qcodex_gui>/licenses/denoise"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${qcodex_oidn_denoise_root}/doc" "$<TARGET_FILE_DIR:qcodex_gui>/licenses/denoise/oidn"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${qcodex_optix_denoise_root}/LICENSE.txt" "$<TARGET_FILE_DIR:qcodex_gui>/licenses/denoise/OptiX-LICENSE.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${qcodex_cuda_denoise_root}/LICENSE" "$<TARGET_FILE_DIR:qcodex_gui>/licenses/denoise/CUDA-LICENSE.txt"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${PROJECT_SOURCE_DIR}/libraries/render/thirdparty/denoise/source.json" "$<TARGET_FILE_DIR:qcodex_gui>/licenses/denoise/source.json"
    VERBATIM)
