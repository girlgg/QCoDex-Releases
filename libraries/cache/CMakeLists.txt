add_library(qcodex_cache_contracts INTERFACE)
add_library(QCoDex::CacheContracts ALIAS qcodex_cache_contracts)
target_include_directories(qcodex_cache_contracts INTERFACE include)
target_link_libraries(qcodex_cache_contracts INTERFACE QCoDex::ProjectOptions QCoDex::MemoryContracts)

add_library(qcodex_cache STATIC src/cache.cpp)
add_library(QCoDex::Cache ALIAS qcodex_cache)
target_include_directories(qcodex_cache PUBLIC include)
target_link_libraries(qcodex_cache PUBLIC QCoDex::CacheContracts QCoDex::Memory PRIVATE QCoDex::Diagnostics QCoDex::Measurement)
