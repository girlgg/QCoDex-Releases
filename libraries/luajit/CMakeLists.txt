# 构建固定的 Windows x64 LuaJIT 分支。生成文件只写入构建目录。
qcodex_unpack_dependency(lua_root
    ARCHIVE "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/luajit-ff24.zip"
    SHA256 e8855f63d5ae1db9a729c7dd9eddb2d63698bacecbafcdd41fe5238262076575
    DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/thirdparty"
    REQUIRED_FILES addons/lua/third_party/luajit/src/lj_bcread.c addons/lua/native/adapters/lua/wire_reader.cpp)
set(lua "${lua_root}/addons/lua")
set(jit "${lua}/third_party/luajit")
set(src "${jit}/src")
set(gen "${CMAKE_CURRENT_BINARY_DIR}")
set(dasm "${jit}/dynasm")

add_executable(qcodex_minilua "${src}/host/minilua.c")
add_custom_command(OUTPUT "${gen}/luajit.h" "${gen}/buildvm_arch.h"
    COMMAND qcodex_minilua "${src}/host/genversion.lua" "${src}/luajit_rolling.h" "${jit}/.relver" "${gen}/luajit.h"
    COMMAND qcodex_minilua "${dasm}/dynasm.lua" -LN -D WIN -D JIT -D FFI -D ENDIAN_LE -D FPU -D P64
        -o "${gen}/buildvm_arch.h" "${src}/vm_x64.dasc"
    DEPENDS qcodex_minilua "${src}/vm_x64.dasc" "${src}/host/genversion.lua" "${dasm}/dynasm.lua"
    VERBATIM)
set_target_properties(qcodex_minilua PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${gen}/tools")
file(GLOB builders "${src}/host/buildvm*.c")
add_executable(qcodex_buildvm ${builders} "${gen}/luajit.h" "${gen}/buildvm_arch.h")
set_target_properties(qcodex_buildvm PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${gen}/tools")
target_include_directories(qcodex_buildvm PRIVATE "${gen}" "${src}" "${dasm}")
set(libs lib_base.c lib_math.c lib_bit.c lib_string.c lib_table.c lib_io.c lib_os.c
    lib_package.c lib_debug.c lib_jit.c lib_ffi.c lib_buffer.c)
list(TRANSFORM libs PREPEND "${src}/")
foreach(mode bcdef ffdef libdef recdef folddef peobj)
    set(inputs ${libs})
    set(output "${gen}/lj_${mode}.h")
    if(mode STREQUAL "peobj")
        set(inputs "")
        set(output "${gen}/lj_vm.obj")
    elseif(mode STREQUAL "folddef")
        set(inputs "${src}/lj_opt_fold.c")
    endif()
    add_custom_command(OUTPUT "${output}" COMMAND qcodex_buildvm -m ${mode} -o "${output}" ${inputs}
        DEPENDS qcodex_buildvm ${inputs} VERBATIM)
    list(APPEND generated "${output}")
endforeach()

file(GLOB runtime "${src}/lj_*.c" "${src}/lib_*.c")
add_library(qcodex_luajit STATIC ${runtime} ${generated} "${lua}/native/adapters/lua/wire_reader.cpp")
add_library(QCoDex::LuaJIT ALIAS qcodex_luajit)
target_include_directories(qcodex_luajit SYSTEM PUBLIC "${src}" "${gen}" "${lua}/native/core/types")
target_compile_features(qcodex_luajit PRIVATE cxx_std_17)
foreach(target qcodex_minilua qcodex_buildvm qcodex_luajit)
    target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_DEPRECATE)
    target_compile_options(${target} PRIVATE /utf-8)
endforeach()
