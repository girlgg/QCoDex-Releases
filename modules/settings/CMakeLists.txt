add_library(qcodex_settings STATIC src/repository.cpp src/storage.cpp )
add_library(QCoDex::Settings ALIAS qcodex_settings)
target_include_directories(qcodex_settings PUBLIC include)
target_link_libraries(qcodex_settings PUBLIC QCoDex::RenderContracts QCoDex::MemoryContracts QCoDex::DiagnosticContracts QCoDex::PreviewLighting PRIVATE QCoDex::Serialization QCoDex::Io)
