add_library(qcodex_pipeline_contracts INTERFACE)
add_library(QCoDex::PipelineContracts ALIAS qcodex_pipeline_contracts)
target_include_directories(qcodex_pipeline_contracts INTERFACE include)
target_link_libraries(qcodex_pipeline_contracts INTERFACE QCoDex::AssetContracts QCoDex::Materials QCoDex::Render)

add_library(qcodex_pipeline_geometry STATIC src/pose.cpp src/scene_environment.cpp)
add_library(QCoDex::PipelineGeometry ALIAS qcodex_pipeline_geometry)
target_link_libraries(qcodex_pipeline_geometry PUBLIC QCoDex::PipelineContracts PRIVATE QCoDex::Localization)

add_subdirectory(forward)
add_subdirectory(qcodex)
add_subdirectory(ff)
add_subdirectory(bf)
