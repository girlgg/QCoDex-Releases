add_library(qcodex_animation STATIC src/animation.cpp src/skinning.cpp src/two_bone_ik.cpp)
add_library(QCoDex::Animation ALIAS qcodex_animation)
target_include_directories(qcodex_animation PUBLIC include)
target_link_libraries(qcodex_animation PUBLIC QCoDex::AssetContracts)
target_link_libraries(qcodex_animation PUBLIC QCoDex::DiagnosticContracts)

target_link_libraries(qcodex_animation PRIVATE QCoDex::LocalizationContracts)
