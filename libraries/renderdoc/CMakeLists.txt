add_library(qcodex_renderdoc STATIC src/capture.cpp src/replay.cpp src/replay.py)
add_library(QCoDex::RenderDoc ALIAS qcodex_renderdoc)
target_include_directories(qcodex_renderdoc PUBLIC include PRIVATE thirdparty)
target_link_libraries(qcodex_renderdoc PUBLIC QCoDex::DiagnosticContracts QCoDex::VulkanHeaders PRIVATE QCoDex::Io QCoDex::Measurement QCoDex::Serialization)

set_property(TARGET qcodex_renderdoc PROPERTY QCODEX_REPLAY_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/src/replay.py")
