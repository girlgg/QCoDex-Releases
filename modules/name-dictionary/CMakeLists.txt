add_library(qcodex_name_contracts INTERFACE)
add_library(QCoDex::NameContracts ALIAS qcodex_name_contracts)
target_include_directories(qcodex_name_contracts INTERFACE include)
target_link_libraries(qcodex_name_contracts INTERFACE QCoDex::SourceContracts QCoDex::DiagnosticContracts)

target_link_libraries(qcodex_name_contracts INTERFACE QCoDex::LocalizationContracts)

add_library(qcodex_name_dictionary STATIC src/csv.cpp src/cdb.cpp src/network.cpp src/service.cpp)
add_library(QCoDex::NameDictionary ALIAS qcodex_name_dictionary)
target_include_directories(qcodex_name_dictionary PUBLIC include PRIVATE src)
target_link_libraries(qcodex_name_dictionary PUBLIC QCoDex::NameContracts QCoDex::Delegates
    PRIVATE QCoDex::Database QCoDex::Io QCoDex::Crypto QCoDex::Serialization QCoDex::HttpRequest QCoDex::Compression)

target_link_libraries(qcodex_name_dictionary PRIVATE QCoDex::LocalizationContracts QCoDex::Diagnostics)

target_link_libraries(qcodex_name_dictionary PRIVATE QCoDex::Measurement)
