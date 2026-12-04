add_library(qcodex_iw_model STATIC src/assembly.cpp src/encoding.cpp src/material_preview.cpp)
target_include_directories(qcodex_iw_model PUBLIC include)
target_link_libraries(qcodex_iw_model PUBLIC QCoDex::AssetContracts QCoDex::DiagnosticContracts
    PRIVATE QCoDex::Measurement)
