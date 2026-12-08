add_library(qcodex_preview_contracts INTERFACE)
add_library(QCoDex::PreviewContracts ALIAS qcodex_preview_contracts)
target_include_directories(qcodex_preview_contracts INTERFACE include)
target_link_libraries(qcodex_preview_contracts INTERFACE QCoDex::Serialization QCoDex::AssetContracts QCoDex::SequenceContracts QCoDex::TaskContracts)

add_library(qcodex_preview STATIC src/image_loading.cpp src/window_previewer.cpp src/configuration.cpp src/media_previewer.cpp src/service.cpp src/session.cpp src/session_source.cpp src/session_adoption.cpp src/names.cpp src/document.cpp)
add_library(QCoDex::Preview ALIAS qcodex_preview)
target_include_directories(qcodex_preview PUBLIC include)
target_link_libraries(qcodex_preview PUBLIC QCoDex::AssetContracts QCoDex::CompositionContracts QCoDex::PreviewContracts
    PRIVATE QCoDex::SourceContracts QCoDex::TaskContracts QCoDex::Catalog QCoDex::Jobs QCoDex::Io QCoDex::Crypto QCoDex::FileDigests)

target_link_libraries(qcodex_preview PRIVATE QCoDex::Localization QCoDex::Diagnostics QCoDex::Assets QCoDex::Image)

target_sources(qcodex_preview PRIVATE src/rendering/material_preparation.cpp src/rendering/geometry.cpp src/rendering/scene.cpp src/rendering/composition.cpp)
target_link_libraries(qcodex_preview PUBLIC QCoDex::Materials QCoDex::Sequences)

target_sources(qcodex_preview PRIVATE
    src/capture/headless_submission.cpp src/capture/preview_capture.cpp src/capture/offline_render.cpp src/capture/capture_settings.cpp src/capture/capture_geometry.cpp
    src/capture/raw_outputs.cpp src/capture/performance.cpp src/capture/performance_transitions.cpp)
add_library(qcodex_preview_lighting STATIC src/lighting.cpp)
add_library(QCoDex::PreviewLighting ALIAS qcodex_preview_lighting)
target_include_directories(qcodex_preview_lighting PUBLIC include)
target_link_libraries(qcodex_preview_lighting PUBLIC QCoDex::RenderContracts QCoDex::DiagnosticContracts)
target_link_libraries(qcodex_preview PUBLIC QCoDex::PreviewLighting)

target_sources(qcodex_preview PRIVATE src/rendering/description.cpp)

target_sources(qcodex_preview PRIVATE src/rendering/sequence_pose.cpp)

target_sources(qcodex_preview PRIVATE src/factory_configuration.cpp)

target_link_libraries(qcodex_preview PRIVATE QCoDex::Measurement)

target_sources(qcodex_preview PRIVATE src/audio.cpp)
target_link_libraries(qcodex_preview PUBLIC QCoDex::Audio)

target_link_libraries(qcodex_preview PRIVATE QCoDex::Localization)

target_link_libraries(qcodex_preview PUBLIC QCoDex::Serialization)

target_sources(qcodex_preview PRIVATE
    src/rendering/scene_geometry.cpp
    src/rendering/scene_decals.cpp
    src/rendering/primitive_geometry.cpp
    src/rendering/display_geometry.cpp
    src/rendering/display_passes.cpp
    src/rendering/scene_plan.cpp
    src/rendering/scene_capture.cpp
    src/rendering/prepared_scene.cpp
    src/rendering/scene_preparation.cpp)
