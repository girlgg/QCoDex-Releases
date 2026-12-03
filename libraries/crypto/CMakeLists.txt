add_library(qcodex_crypto STATIC src/sha.cpp)
add_library(QCoDex::Crypto ALIAS qcodex_crypto)
target_include_directories(qcodex_crypto PUBLIC include)
target_link_libraries(qcodex_crypto PUBLIC QCoDex::DiagnosticContracts
    PRIVATE QCoDex::Diagnostics QCoDex::LocalizationContracts bcrypt)

add_library(qcodex_file_digests STATIC src/file_digest.cpp)
add_library(QCoDex::FileDigests ALIAS qcodex_file_digests)
target_include_directories(qcodex_file_digests PUBLIC include)
target_link_libraries(qcodex_file_digests PUBLIC QCoDex::Io PRIVATE QCoDex::Crypto QCoDex::LocalizationContracts)
