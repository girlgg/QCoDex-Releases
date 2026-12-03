file(READ "${PROJECT_SOURCE_DIR}/cmake/dependencies.json" qcodex_glaze_manifest)
string(JSON qcodex_glaze_archive GET "${qcodex_glaze_manifest}" glaze archive)
string(JSON qcodex_glaze_hash GET "${qcodex_glaze_manifest}" glaze archive_sha256)
string(JSON qcodex_glaze_directory GET "${qcodex_glaze_manifest}" glaze directory)
qcodex_unpack_dependency(qcodex_glaze_root
    ARCHIVE "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/glaze/${qcodex_glaze_archive}"
    SHA256 "${qcodex_glaze_hash}"
    DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/source"
    PREFIX "${qcodex_glaze_directory}"
    REQUIRED_FILES include/glaze/json.hpp LICENSE)
add_library(qcodex_glaze INTERFACE)
add_library(QCoDex::Glaze ALIAS qcodex_glaze)
target_include_directories(qcodex_glaze SYSTEM INTERFACE "${qcodex_glaze_root}/include")
target_link_libraries(qcodex_glaze INTERFACE QCoDex::ProjectOptions)
set_target_properties(qcodex_glaze PROPERTIES QCODEX_LICENSE_FILE "${qcodex_glaze_root}/LICENSE")

add_library(qcodex_serialization INTERFACE)
add_library(QCoDex::Serialization ALIAS qcodex_serialization)
target_include_directories(qcodex_serialization INTERFACE include)
target_link_libraries(qcodex_serialization INTERFACE QCoDex::Glaze)
