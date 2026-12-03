add_library(qcodex_render_contracts INTERFACE)
add_library(QCoDex::RenderContracts ALIAS qcodex_render_contracts)
target_include_directories(qcodex_render_contracts INTERFACE include)
target_link_libraries(qcodex_render_contracts INTERFACE QCoDex::DiagnosticContracts)

include("${PROJECT_SOURCE_DIR}/cmake/EmbedText.cmake")
qcodex_embed_text("${CMAKE_CURRENT_BINARY_DIR}/generated/scene_sources.inc" "${CMAKE_CURRENT_SOURCE_DIR}/resources")
add_library(qcodex_render STATIC src/program.cpp src/graphics_pipeline.cpp src/pass_renderer.cpp src/output_capture.cpp src/pass_resource_key.cpp src/staging_budget.cpp src/scene_source.cpp src/scene_data.cpp src/spatial.cpp src/environment.cpp)
add_library(QCoDex::Render ALIAS qcodex_render)
target_sources(qcodex_render PRIVATE src/device_cache.cpp)
target_include_directories(qcodex_render PUBLIC include PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(qcodex_render PUBLIC QCoDex::RenderContracts QCoDex::Vulkan QCoDex::ShaderCompiler QCoDex::Jobs PRIVATE QCoDex::Crypto QCoDex::MaterialContracts QCoDex::TaskContracts)

target_link_libraries(qcodex_render PRIVATE QCoDex::LocalizationContracts QCoDex::Diagnostics)

target_link_libraries(qcodex_render PRIVATE QCoDex::Measurement)

target_sources(qcodex_render PRIVATE src/camera.cpp)

set(qcodex_environment_file "${CMAKE_CURRENT_SOURCE_DIR}/resources/environment/studio_small_09_1k.hdr")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${qcodex_environment_file}")
file(READ "${qcodex_environment_file}" qcodex_environment_bytes HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," qcodex_environment_bytes "${qcodex_environment_bytes}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/generated/environment_bytes.inc.tmp" "${qcodex_environment_bytes}")
configure_file("${CMAKE_CURRENT_BINARY_DIR}/generated/environment_bytes.inc.tmp"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/environment_bytes.inc" COPYONLY)
file(REMOVE "${CMAKE_CURRENT_BINARY_DIR}/generated/environment_bytes.inc.tmp")
target_sources(qcodex_render PRIVATE src/environment_input.cpp)
target_link_libraries(qcodex_render PUBLIC QCoDex::Io)

target_sources(qcodex_render PRIVATE src/renderer.cpp src/scene_techniques.cpp)

target_link_libraries(qcodex_render PRIVATE QCoDex::MaterialSurfaceShaders)

target_sources(qcodex_render PRIVATE src/view_plan.cpp)

target_sources(qcodex_render PRIVATE src/image_upload.cpp)
target_link_libraries(qcodex_render PUBLIC QCoDex::Image)

include(denoise.cmake)

target_sources(qcodex_render PRIVATE src/denoise.cpp src/denoise_cuda.cpp)
