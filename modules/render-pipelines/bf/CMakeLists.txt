include("${PROJECT_SOURCE_DIR}/cmake/EmbedText.cmake")
qcodex_embed_text("${CMAKE_CURRENT_BINARY_DIR}/generated/bf_sources.inc" "${CMAKE_CURRENT_SOURCE_DIR}/resources")
add_library(qcodex_bf_programs STATIC src/programs.cpp)
add_library(QCoDex::BFPrograms ALIAS qcodex_bf_programs)
target_include_directories(qcodex_bf_programs PUBLIC include PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(qcodex_bf_programs PUBLIC QCoDex::PipelineContracts PRIVATE QCoDex::MaterialSurfaceShaders)

add_library(qcodex_bf_pipeline STATIC src/bf.cpp src/frame.cpp src/particles.cpp src/ocean.cpp src/environment.cpp src/probe_grid.cpp)
add_library(QCoDex::BFPipeline ALIAS qcodex_bf_pipeline)
target_include_directories(qcodex_bf_pipeline PUBLIC include)
target_link_libraries(qcodex_bf_pipeline PUBLIC QCoDex::PipelineContracts
    PRIVATE QCoDex::BFPrograms QCoDex::MaterialSurfaceShaders QCoDex::ForwardModel QCoDex::Diagnostics)
