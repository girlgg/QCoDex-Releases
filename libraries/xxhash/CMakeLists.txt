add_library(qcodex_xxhash INTERFACE)
add_library(QCoDex::XxHash ALIAS qcodex_xxhash)
target_include_directories(qcodex_xxhash SYSTEM INTERFACE thirdparty)
