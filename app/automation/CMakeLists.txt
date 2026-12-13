add_library(qcodex_automation STATIC src/channel.cpp src/pipe.cpp)
add_library(QCoDex::Automation ALIAS qcodex_automation)
target_include_directories(qcodex_automation PUBLIC include)
target_link_libraries(qcodex_automation PUBLIC QCoDex::Serialization QCoDex::Diagnostics PRIVATE advapi32)
