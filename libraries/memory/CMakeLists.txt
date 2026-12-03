add_library(qcodex_memory_contracts INTERFACE)
add_library(QCoDex::MemoryContracts ALIAS qcodex_memory_contracts)
target_include_directories(qcodex_memory_contracts INTERFACE include)
target_link_libraries(qcodex_memory_contracts INTERFACE QCoDex::ProjectOptions QCoDex::DiagnosticContracts)

add_library(qcodex_memory STATIC src/budget.cpp)
add_library(QCoDex::Memory ALIAS qcodex_memory)
target_link_libraries(qcodex_memory PUBLIC QCoDex::MemoryContracts PRIVATE QCoDex::Measurement)
