add_library(qcodex_mcp STATIC src/stdio.cpp)
add_library(QCoDex::Mcp ALIAS qcodex_mcp)
target_include_directories(qcodex_mcp PUBLIC include)
target_link_libraries(qcodex_mcp PRIVATE QCoDex::Automation)
