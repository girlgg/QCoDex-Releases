if(NOT WIN32)
    message(FATAL_ERROR "The native file backend currently targets Windows.")
endif()
add_library(qcodex_io STATIC
    src/file.cpp src/writable_file.cpp src/read_only_file.cpp
    src/file_lock.cpp src/atomic_file.cpp src/temporary_file.cpp src/path.cpp src/error.cpp)
add_library(QCoDex::Io ALIAS qcodex_io)
target_include_directories(qcodex_io PUBLIC include)
target_link_libraries(qcodex_io PUBLIC QCoDex::DiagnosticContracts QCoDex::ProjectOptions)
target_link_libraries(qcodex_io PRIVATE bcrypt)

target_link_libraries(qcodex_io PRIVATE QCoDex::LocalizationContracts QCoDex::Measurement)
