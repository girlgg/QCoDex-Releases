add_library(qcodex_source_contracts INTERFACE)
add_library(QCoDex::SourceContracts ALIAS qcodex_source_contracts)
target_include_directories(qcodex_source_contracts INTERFACE include)
target_link_libraries(qcodex_source_contracts INTERFACE QCoDex::ProjectOptions QCoDex::LocalizationContracts QCoDex::DiagnosticContracts)

add_library(qcodex_sources STATIC src/reader_registry.cpp src/resource_service.cpp src/library.cpp)
add_library(QCoDex::Sources ALIAS qcodex_sources)
target_include_directories(qcodex_sources PUBLIC include)
target_link_libraries(qcodex_sources PUBLIC QCoDex::SourceContracts QCoDex::Memory
    PRIVATE QCoDex::Diagnostics QCoDex::Database QCoDex::Crypto QCoDex::Io)

target_link_libraries(qcodex_sources PRIVATE QCoDex::Localization)
