add_library(qcodex_sqlite STATIC thirdparty/sqlite3.c src/connection.cpp)
add_library(QCoDex::SQLite ALIAS qcodex_sqlite)
target_include_directories(qcodex_sqlite SYSTEM PUBLIC thirdparty)
target_include_directories(qcodex_sqlite PUBLIC include)
target_compile_definitions(qcodex_sqlite PRIVATE SQLITE_THREADSAFE=1 SQLITE_DEFAULT_FOREIGN_KEYS=1
    SQLITE_OMIT_LOAD_EXTENSION SQLITE_DQS=0 SQLITE_ENABLE_FTS5)
set_target_properties(qcodex_sqlite PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)
if(MSVC)
    set_source_files_properties(thirdparty/sqlite3.c PROPERTIES COMPILE_OPTIONS "/W0;/utf-8")
endif()

target_link_libraries(qcodex_sqlite PUBLIC QCoDex::DiagnosticContracts PRIVATE QCoDex::Io QCoDex::Measurement)
