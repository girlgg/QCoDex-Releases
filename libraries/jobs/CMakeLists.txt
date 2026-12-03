add_library(qcodex_task_contracts INTERFACE)
add_library(QCoDex::TaskContracts ALIAS qcodex_task_contracts)
target_include_directories(qcodex_task_contracts INTERFACE include)
target_link_libraries(qcodex_task_contracts INTERFACE QCoDex::ProjectOptions QCoDex::LocalizationContracts QCoDex::DiagnosticContracts QCoDex::Delegates QCoDex::MemoryContracts)

add_library(qcodex_jobs STATIC src/executor.cpp src/task.cpp)
add_library(QCoDex::Jobs ALIAS qcodex_jobs)
target_include_directories(qcodex_jobs PUBLIC include)
target_link_libraries(qcodex_jobs PUBLIC QCoDex::TaskContracts QCoDex::Memory)

target_link_libraries(qcodex_jobs PRIVATE QCoDex::Diagnostics)

target_link_libraries(qcodex_jobs PRIVATE QCoDex::Measurement)
