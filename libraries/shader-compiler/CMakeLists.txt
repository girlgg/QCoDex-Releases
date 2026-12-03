file(READ "${PROJECT_SOURCE_DIR}/cmake/dependencies.json" manifest)
# The same fixed archives unpacked below define the compiler ABI identity.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/cmake/dependencies.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/spirv-reflect/source.json")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/spirv-reflect/source.json" reflect_manifest)
string(JSON reflect_commit GET "${reflect_manifest}" commit)
string(JSON declared_reflect_commit GET "${manifest}" spirv_reflect commit)
if(NOT reflect_commit STREQUAL declared_reflect_commit)
    message(FATAL_ERROR "SPIRV-Reflect source and dependency manifests disagree")
endif()
set(toolchain_identity "")
foreach(dependency IN ITEMS hlsl_compiler shader_compiler)
    string(JSON commit GET "${manifest}" ${dependency} commit)
    string(JSON archive_hash GET "${manifest}" ${dependency} archive_sha256)
    string(APPEND toolchain_identity "${dependency}:${commit}:${archive_hash};")
endforeach()
string(JSON headers_commit GET "${manifest}" shader_compiler dependencies 0 commit)
string(JSON headers_hash GET "${manifest}" shader_compiler dependencies 0 archive_sha256)
string(APPEND toolchain_identity "spirv_headers:${headers_commit}:${headers_hash};reflect:${reflect_commit};")
foreach(source IN ITEMS spirv_reflect.c spirv_reflect.h)
    string(JSON source_hash GET "${reflect_manifest}" files ${source} sha256)
    file(SHA256 "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/spirv-reflect/${source}" actual_source_hash)
    if(NOT actual_source_hash STREQUAL source_hash)
        message(FATAL_ERROR "SPIRV-Reflect ${source} does not match its fixed source manifest")
    endif()
    string(APPEND toolchain_identity "${source}:${source_hash};")
endforeach()
configure_file(src/toolchain_identity.hpp.in generated/toolchain_identity.hpp @ONLY)
foreach(component IN ITEMS tools headers dxc)
    if(component STREQUAL "tools")
        set(key shader_compiler)
    elseif(component STREQUAL "headers")
        set(key shader_compiler dependencies 0)
    else()
        set(key hlsl_compiler)
    endif()
    string(JSON archive GET "${manifest}" ${key} archive)
    string(JSON expected GET "${manifest}" ${key} archive_sha256)
    string(JSON directory GET "${manifest}" ${key} directory)
    if(component STREQUAL "dxc")
        set(prefix_arguments)
        set(required inc/dxcapi.h lib/x64/dxcompiler.lib bin/x64/dxcompiler.dll
            LICENCE-MIT.txt LICENSE-LLVM.txt LICENSE-MS.txt)
    else()
        set(prefix_arguments PREFIX "${directory}")
        set(required CMakeLists.txt LICENSE)
    endif()
    qcodex_unpack_dependency(${component}_root
        ARCHIVE "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/packages/${archive}"
        SHA256 "${expected}"
        DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/source/${component}"
        ${prefix_arguments}
        REQUIRED_FILES ${required})
endforeach()
set(spirv_tools_root "${tools_root}")
set(spirv_headers_root "${headers_root}")
add_subdirectory(toolchain)
add_library(qcodex_dxc SHARED IMPORTED GLOBAL)
set_target_properties(qcodex_dxc PROPERTIES
    IMPORTED_IMPLIB "${dxc_root}/lib/x64/dxcompiler.lib"
    IMPORTED_LOCATION "${dxc_root}/bin/x64/dxcompiler.dll"
    INTERFACE_INCLUDE_DIRECTORIES "${dxc_root}/inc"
    QCODEX_NOTICE_FILES "${dxc_root}/LICENCE-MIT.txt;${dxc_root}/LICENSE-LLVM.txt;${dxc_root}/LICENSE-MS.txt")

add_library(qcodex_spirv_reflect STATIC thirdparty/spirv-reflect/spirv_reflect.c)
set_target_properties(qcodex_spirv_reflect PROPERTIES AUTOMOC OFF AUTOUIC OFF)
target_compile_definitions(qcodex_spirv_reflect PUBLIC SPIRV_REFLECT_USE_SYSTEM_SPIRV_H)
target_include_directories(qcodex_spirv_reflect SYSTEM PUBLIC thirdparty/spirv-reflect
    "${spirv_headers_root}/include")

add_library(qcodex_shader_compiler STATIC src/hlsl.cpp src/cache.cpp src/disk.cpp src/spirv_reflection.cpp)
set_target_properties(qcodex_shader_compiler PROPERTIES AUTOMOC OFF AUTOUIC OFF)
add_library(QCoDex::ShaderCompiler ALIAS qcodex_shader_compiler)
set_target_properties(qcodex_shader_compiler PROPERTIES
    QCODEX_SPIRV_TOOLS_LICENSE "${spirv_tools_root}/LICENSE"
    QCODEX_SPIRV_HEADERS_LICENSE "${spirv_headers_root}/LICENSE")
target_include_directories(qcodex_shader_compiler PUBLIC include PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(qcodex_shader_compiler PUBLIC QCoDex::ProjectOptions QCoDex::DiagnosticContracts
    PRIVATE QCoDex::Crypto QCoDex::Serialization QCoDex::Io qcodex_dxc qcodex_spirv_reflect SPIRV-Tools SPIRV-Tools-opt)

target_link_libraries(qcodex_shader_compiler PUBLIC QCoDex::LocalizationContracts)
target_link_libraries(qcodex_shader_compiler PUBLIC QCoDex::Jobs)
target_link_libraries(qcodex_shader_compiler PRIVATE QCoDex::Measurement)

target_link_libraries(qcodex_shader_compiler PRIVATE QCoDex::Cache)
target_link_libraries(qcodex_shader_compiler PUBLIC QCoDex::CacheContracts)
