add_library(qcodex_forward_model STATIC
    src/model.cpp
    src/primitive_geometry.cpp
    src/reference.cpp
    src/irradiance.cpp
    src/scene_geometry.cpp
    src/scene_decals.cpp
    src/display_geometry.cpp
    src/display_passes.cpp
    src/model_plan.cpp
    src/scene_capture.cpp
    src/view_resources.cpp
    src/scene_techniques.cpp)
add_library(QCoDex::ForwardModel ALIAS qcodex_forward_model)
target_include_directories(qcodex_forward_model PUBLIC include PRIVATE ../src)
target_link_libraries(qcodex_forward_model PUBLIC QCoDex::PipelineContracts
    PRIVATE QCoDex::PipelineGeometry QCoDex::Localization QCoDex::Measurement QCoDex::Crypto
        QCoDex::Image QCoDex::Diagnostics QCoDex::MaterialSurfaceShaders)
