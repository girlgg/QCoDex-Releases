file(READ "${CMAKE_CURRENT_SOURCE_DIR}/dependencies.json" qcodex_export_manifest)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/dependencies.json")
foreach(field name directory archive archive_sha256 license)
    string(JSON ${field} GET "${qcodex_export_manifest}" dependencies 0 ${field})
endforeach()
qcodex_unpack_dependency(flac_source
    ARCHIVE "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/${archive}"
    SHA256 "${archive_sha256}"
    DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/source"
    PREFIX "${directory}" REQUIRED_FILES CMakeLists.txt "${license}")
function(qcodex_add_flac_dependency)
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_TESTING OFF CACHE BOOL "Dependency tests disabled by project policy" FORCE)
    set(BUILD_CXXLIBS OFF)
    set(BUILD_PROGRAMS OFF)
    set(BUILD_EXAMPLES OFF)
    set(BUILD_DOCS OFF)
    set(WITH_OGG OFF)
    set(ENABLE_MULTITHREADING OFF)
    set(INSTALL_MANPAGES OFF)
    set(INSTALL_PKGCONFIG_MODULES OFF)
    set(INSTALL_CMAKE_CONFIG_MODULE OFF)
    add_subdirectory("${flac_source}" "${CMAKE_CURRENT_BINARY_DIR}/flac" EXCLUDE_FROM_ALL)
endfunction()
qcodex_add_flac_dependency()
add_library(qcodex_export_contracts INTERFACE)
add_library(QCoDex::ExportContracts ALIAS qcodex_export_contracts)
target_include_directories(qcodex_export_contracts INTERFACE include)
target_link_libraries(qcodex_export_contracts INTERFACE QCoDex::RenderContracts QCoDex::AssetContracts QCoDex::Serialization QCoDex::TaskContracts)

add_library(qcodex_export STATIC src/naming.cpp src/factory_settings.cpp src/generic.cpp src/service.cpp src/async.cpp src/transaction.cpp src/live.cpp src/model.cpp src/geometry.cpp src/animation.cpp src/audio.cpp src/material.cpp src/image_attachments.cpp src/native.cpp)
add_library(QCoDex::Export ALIAS qcodex_export)
target_include_directories(qcodex_export PUBLIC include PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS blender/qcodex_receive/writer.py)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/blender/qcodex_receive/writer.py" blender_writer)
configure_file(src/formats/blender_writer.hpp.in generated/blender_writer.hpp @ONLY)
target_link_libraries(qcodex_export PUBLIC QCoDex::ExportContracts QCoDex::Jobs PRIVATE QCoDex::Composition QCoDex::Catalog QCoDex::Crypto QCoDex::FileDigests QCoDex::Database QCoDex::Io QCoDex::TaskContracts QCoDex::Fbx QCoDex::Animation ole32)

target_link_libraries(qcodex_export PRIVATE QCoDex::Localization QCoDex::Diagnostics QCoDex::Assets)

target_link_libraries(qcodex_export PRIVATE QCoDex::Image)

target_sources(qcodex_export PRIVATE
    src/options/animation.cpp
    src/options/audio.cpp
    src/options/binary.cpp
    src/options/common.cpp
    src/options/image.cpp
    src/options/material.cpp
    src/options/model.cpp
    src/options/native.cpp
    src/options/structured.cpp
    src/options/text.cpp
    src/formats/blender.cpp
    src/formats/unreal.cpp
    src/formats/map.cpp
    src/map_decals.cpp
    src/formats/cast.cpp
    src/formats/dds.cpp
    src/formats/fbx.cpp
    src/formats/flac.cpp
    src/formats/generic.cpp
    src/formats/gltf.cpp
    src/formats/image.cpp
    src/formats/material_json.cpp
    src/formats/original.cpp
    src/formats/configuration.cpp
    src/formats/png.cpp
    src/formats/wav.cpp
    src/registry.cpp
)

set_property(TARGET qcodex_export PROPERTY QCODEX_NOTICE_FILES "${CMAKE_CURRENT_SOURCE_DIR}/dependencies.json" "${flac_source}/COPYING.Xiph")
target_link_libraries(qcodex_export PRIVATE FLAC::FLAC)

target_link_libraries(qcodex_export PRIVATE QCoDex::Localization)

target_link_libraries(qcodex_export PRIVATE QCoDex::Serialization)

target_link_libraries(qcodex_export PUBLIC QCoDex::CatalogContracts)
