add_library(qcodex_database_contracts INTERFACE)
add_library(QCoDex::DatabaseContracts ALIAS qcodex_database_contracts)
target_include_directories(qcodex_database_contracts INTERFACE include)
target_link_libraries(qcodex_database_contracts INTERFACE QCoDex::MemoryContracts)

add_library(qcodex_database STATIC src/search_expression.cpp src/asset_search.cpp src/database.cpp src/connections.cpp src/schema.cpp src/temporary_set.cpp src/versions.cpp src/assets.cpp src/dictionary.cpp src/dictionary_index.cpp src/references.cpp)
add_library(QCoDex::Database ALIAS qcodex_database)
target_include_directories(qcodex_database PUBLIC include PRIVATE src)
target_link_libraries(qcodex_database PUBLIC QCoDex::DatabaseContracts QCoDex::DiagnosticContracts QCoDex::NameContracts PRIVATE QCoDex::Memory QCoDex::Measurement QCoDex::SQLite QCoDex::Io)
