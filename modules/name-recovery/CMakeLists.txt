add_library(qcodex_name_recovery STATIC src/search.cpp src/compute.cpp)
add_library(QCoDex::NameRecovery ALIAS qcodex_name_recovery)
target_include_directories(qcodex_name_recovery PUBLIC include)
target_link_libraries(qcodex_name_recovery PUBLIC QCoDex::NameContracts PRIVATE QCoDex::Render QCoDex::Vulkan QCoDex::ShaderCompiler)
