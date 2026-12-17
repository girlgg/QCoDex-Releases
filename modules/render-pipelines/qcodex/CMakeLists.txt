add_library(qcodex_workbench_pipeline STATIC
    src/workbench.cpp
    src/prepared_view.cpp
    src/primitive_geometry.cpp
    src/scene_plan.cpp
    src/scene_techniques.cpp
    src/view_plan.cpp)
add_library(QCoDex::QCoDexPipeline ALIAS qcodex_workbench_pipeline)
target_include_directories(qcodex_workbench_pipeline PUBLIC include)
target_link_libraries(qcodex_workbench_pipeline PUBLIC QCoDex::PipelineContracts
    PRIVATE QCoDex::ForwardModel QCoDex::Localization QCoDex::Measurement QCoDex::Image QCoDex::Diagnostics)
