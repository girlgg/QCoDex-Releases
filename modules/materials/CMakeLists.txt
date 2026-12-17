add_library(qcodex_material_programs STATIC src/program_assembly.cpp src/program_declarations.cpp src/program_inputs.cpp)
add_library(QCoDex::MaterialPrograms ALIAS qcodex_material_programs)
set_target_properties(qcodex_material_programs PROPERTIES AUTOMOC OFF AUTOUIC OFF)
target_include_directories(qcodex_material_programs PUBLIC include)
target_link_libraries(qcodex_material_programs PUBLIC QCoDex::MaterialContracts QCoDex::Serialization PRIVATE QCoDex::Toml QCoDex::Diagnostics)

add_library(qcodex_material_geometry STATIC src/geometry/projection.cpp src/geometry/pairs.cpp)
add_library(QCoDex::MaterialGeometry ALIAS qcodex_material_geometry)
set_target_properties(qcodex_material_geometry PROPERTIES AUTOMOC OFF AUTOUIC OFF)
target_include_directories(qcodex_material_geometry PUBLIC include)
target_link_libraries(qcodex_material_geometry PUBLIC QCoDex::AssetContracts QCoDex::DiagnosticContracts)

include("${PROJECT_SOURCE_DIR}/cmake/EmbedText.cmake")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
qcodex_embed_text("${CMAKE_CURRENT_BINARY_DIR}/generated/engine_bundle.inc" "${CMAKE_CURRENT_SOURCE_DIR}/resources")
add_library(qcodex_materials STATIC src/manifest.cpp src/hlsl_generate.cpp src/compiler.cpp src/layout.cpp src/hlsl_scan.cpp src/instance.cpp src/source_materials.cpp src/image_uploads.cpp src/render_state.cpp src/execution.cpp src/pass_bindings.cpp src/pass_planner.cpp)
add_library(QCoDex::Materials ALIAS qcodex_materials)
target_sources(qcodex_materials PRIVATE src/texture_inspection.cpp)
target_include_directories(qcodex_materials PUBLIC include PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(qcodex_materials PUBLIC QCoDex::AssetContracts QCoDex::MaterialContracts QCoDex::MaterialPrograms QCoDex::ShaderCompiler QCoDex::Render PRIVATE QCoDex::Assets QCoDex::Crypto QCoDex::Image)

target_link_libraries(qcodex_materials PRIVATE QCoDex::Localization QCoDex::Diagnostics)

target_link_libraries(qcodex_materials PRIVATE QCoDex::MaterialSurfaceShaders)

target_link_libraries(qcodex_material_programs PRIVATE QCoDex::Measurement)

target_link_libraries(qcodex_material_programs PRIVATE QCoDex::Localization)
