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

foreach(executable qcodex_gui qcodex_cmd)
    add_custom_command(TARGET ${executable} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:${executable}>/licenses/vma"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${PROJECT_SOURCE_DIR}/libraries/vulkan/thirdparty/vma/LICENSE.txt"
            "${PROJECT_SOURCE_DIR}/libraries/vulkan/thirdparty/vma/source.json"
            "$<TARGET_FILE_DIR:${executable}>/licenses/vma"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:${executable}>/licenses/lz4"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${PROJECT_SOURCE_DIR}/libraries/compression/thirdparty/lz4/LICENSE"
            "${PROJECT_SOURCE_DIR}/libraries/compression/thirdparty/lz4/source.json"
            "$<TARGET_FILE_DIR:${executable}>/licenses/lz4"
        VERBATIM)
endforeach()

target_include_directories(qcodex_app PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(qcodex_app PRIVATE QCoDex::Image)
target_link_libraries(qcodex_app PUBLIC QCoDex::PortableUpdate)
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
    qt_add_resources(qcodex_app "qcodex_branding"
        PREFIX "/qcodex" BASE "resources"
        FILES resources/qcodex.ico resources/qcodex.svg)
    target_link_libraries(qcodex_app PUBLIC QCoDex::Desktop qcodex_desktopplugin QCoDex::Materials QCoDex::Render QCoDex::Instance QCoDex::Crypto QCoDex::Vulkan)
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
    if(WIN32)
        # IDE builds must deploy the same QML imports as scripts/build.ps1.
        # Imported tool targets select the kit used by this build configuration.
        add_custom_command(TARGET qcodex_gui POST_BUILD
            COMMAND Qt6::windeployqt
                "$<IF:$<CONFIG:Debug>,--debug,--release>" --no-translations
                --qmldir "${PROJECT_SOURCE_DIR}/app/desktop/qml"
                "$<TARGET_FILE:qcodex_gui>"
            COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "$<TARGET_FILE_DIR:Qt6::qmake>/../licenses/qt"
                "$<TARGET_FILE_DIR:qcodex_gui>/licenses/qt"
            COMMENT "Deploying Qt runtime, QML imports and notices"
            VERBATIM)
    endif()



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

# Product language resources are compiled by Qt lrelease. Source ID discovery is a maintenance action.
find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
set(QCODEX_LINGUIST_ROOT "${PROJECT_SOURCE_DIR}/out/dependencies/linguist" CACHE PATH "Qt Linguist tools prefix")
find_program(QCODEX_LRELEASE lrelease HINTS "${QCODEX_LINGUIST_ROOT}/bin" "${QCODEX_QT_ROOT}/bin" REQUIRED)
find_program(QCODEX_LUPDATE lupdate HINTS "${QCODEX_LINGUIST_ROOT}/bin" "${QCODEX_QT_ROOT}/bin" REQUIRED)
file(GLOB translation_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/i18n/*.ts")
set(qm_files)
foreach(ts IN LISTS translation_sources)
    get_filename_component(stem "${ts}" NAME_WE)
    set(qm "${CMAKE_CURRENT_BINARY_DIR}/i18n/${stem}.qm")
    add_custom_command(OUTPUT "${qm}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/i18n"
        COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/scripts/localization/messages.py" --root "${PROJECT_SOURCE_DIR}"
        COMMAND "${QCODEX_LRELEASE}" -idbased -nounfinished "${ts}" -qm "${qm}"
        DEPENDS ${translation_sources} "${PROJECT_SOURCE_DIR}/scripts/localization/messages.py"
        VERBATIM)
    list(APPEND qm_files "${qm}")
endforeach()
qt_add_resources(qcodex_app qcodex_i18n PREFIX "/i18n" BASE "${CMAKE_CURRENT_BINARY_DIR}/i18n" FILES ${qm_files})
target_link_libraries(qcodex_app PUBLIC QCoDex::Localization)
add_custom_target(qcodex_update_translations
    COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/scripts/localization/messages.py"
        --root "${PROJECT_SOURCE_DIR}" --collect "${CMAKE_CURRENT_BINARY_DIR}/i18n/ids.cpp"
    COMMAND "${QCODEX_LUPDATE}" "${CMAKE_CURRENT_BINARY_DIR}/i18n/ids.cpp" -locations none -ts ${translation_sources}
    VERBATIM)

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
