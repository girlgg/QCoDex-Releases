# IW block input, logical storage, patch control and string byte transforms shared by the format targets.
# Neither format reader links back to the top-level AssetReaders implementation.
add_library(qcodex_iw_fastfile STATIC src/blocks.cpp src/memory.cpp src/delta.cpp src/index_memory.cpp
    src/string_algorithm.cpp)
target_include_directories(qcodex_iw_fastfile PUBLIC include)
target_link_libraries(qcodex_iw_fastfile PUBLIC QCoDex::Io QCoDex::DiagnosticContracts QCoDex::Memory
    PRIVATE QCoDex::LocalizationContracts QCoDex::XxHash QCoDex::Measurement)
