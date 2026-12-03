if(NOT WIN32)
    message(FATAL_ERROR "The instance backend currently targets Windows.")
endif()
add_library(qcodex_instance STATIC src/single_instance.cpp)
add_library(QCoDex::Instance ALIAS qcodex_instance)
target_include_directories(qcodex_instance PUBLIC include)
target_link_libraries(qcodex_instance PUBLIC QCoDex::DiagnosticContracts PRIVATE QCoDex::Diagnostics)

target_link_libraries(qcodex_instance PRIVATE QCoDex::LocalizationContracts)
