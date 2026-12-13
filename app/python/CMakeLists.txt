set(python_inputs "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty")
file(READ "${python_inputs}/source.json" python_manifest)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${python_inputs}/source.json")
string(JSON runtime_archive GET "${python_manifest}" runtime archive)
string(JSON runtime_hash GET "${python_manifest}" runtime sha256)
string(JSON sdk_archive GET "${python_manifest}" sdk archive)
string(JSON sdk_hash GET "${python_manifest}" sdk sha256)
qcodex_unpack_dependency(python_sdk
    ARCHIVE "${python_inputs}/${sdk_archive}" SHA256 "${sdk_hash}" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/sdk"
    REQUIRED_FILES include/Python.h libs/python314.lib LICENSE.txt)
qcodex_unpack_dependency(python_runtime
    ARCHIVE "${python_inputs}/${runtime_archive}" SHA256 "${runtime_hash}"
    DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/runtime" REQUIRED_FILES python314.dll python314.zip LICENSE.txt)

add_library(qcodex_python STATIC src/host.cpp)
add_library(QCoDex::Python ALIAS qcodex_python)
target_include_directories(qcodex_python PUBLIC include)
target_include_directories(qcodex_python SYSTEM PRIVATE "${python_sdk}/include")
target_compile_definitions(qcodex_python PRIVATE Py_NO_LINK_LIB)
target_link_libraries(qcodex_python PRIVATE "${python_sdk}/libs/python314.lib" QCoDex::Io QCoDex::Automation)
file(GLOB python_extensions CONFIGURE_DEPENDS "${python_runtime}/*.pyd" "${python_runtime}/lib*.dll"
    "${python_runtime}/sqlite3.dll")
set_target_properties(qcodex_python PROPERTIES QCODEX_PYTHON_ROOT "${python_runtime}"
    QCODEX_PYTHON_EXTENSIONS "${python_extensions}" QCODEX_PYTHON_MANIFEST "${python_inputs}/source.json")
