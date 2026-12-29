include("${PROJECT_SOURCE_DIR}/cmake/EmbedText.cmake")
qcodex_embed_text("${CMAKE_CURRENT_BINARY_DIR}/generated/ff_sources.inc" "${CMAKE_CURRENT_SOURCE_DIR}/resources")
add_executable(qcodex_ff_energy EXCLUDE_FROM_ALL tools/energy.cpp)
set_target_properties(qcodex_ff_energy PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/tools")
target_compile_features(qcodex_ff_energy PRIVATE cxx_std_23)
target_compile_options(qcodex_ff_energy PRIVATE /utf-8)
set(energy_table "${CMAKE_CURRENT_BINARY_DIR}/generated/ff_energy.inc")
add_custom_command(OUTPUT "${energy_table}"
    COMMAND qcodex_ff_energy "${energy_table}"
    DEPENDS qcodex_ff_energy
    VERBATIM)
add_library(qcodex_ff_pipeline STATIC src/ff.cpp src/particle_runtime.cpp src/particle_marks.cpp src/particles.cpp src/terrain.cpp src/terrain_surface.cpp src/sun.cpp src/frame.cpp src/light_grid.cpp src/local_shadows.cpp src/probe_field.cpp "${energy_table}")
target_link_libraries(qcodex_ff_pipeline PRIVATE QCoDex::Serialization)
target_include_directories(qcodex_ff_pipeline PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
add_library(QCoDex::FFPipeline ALIAS qcodex_ff_pipeline)
target_include_directories(qcodex_ff_pipeline PUBLIC include)
target_link_libraries(qcodex_ff_pipeline PUBLIC QCoDex::PipelineContracts PRIVATE QCoDex::ForwardModel QCoDex::MaterialSurfaceShaders QCoDex::MaterialLibrary QCoDex::Image qcodex_iw_fastfile)
