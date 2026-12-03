add_library(qcodex_toml STATIC src/document.cpp src/schema.cpp)
add_library(QCoDex::Toml ALIAS qcodex_toml)
target_include_directories(qcodex_toml PUBLIC include)
target_link_libraries(qcodex_toml PUBLIC QCoDex::Serialization QCoDex::DiagnosticContracts)

target_link_libraries(qcodex_toml PRIVATE QCoDex::LocalizationContracts QCoDex::Serialization)

target_link_libraries(qcodex_toml PRIVATE QCoDex::Diagnostics)
