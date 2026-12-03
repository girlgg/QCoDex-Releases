add_library(qcodex_image STATIC src/pixels.cpp src/radiance.cpp src/preview.cpp)
add_library(QCoDex::Image ALIAS qcodex_image)
set_target_properties(qcodex_image PROPERTIES AUTOMOC OFF AUTOUIC OFF)
target_include_directories(qcodex_image PUBLIC include)
target_include_directories(qcodex_image SYSTEM PRIVATE thirdparty/bcdec)
target_link_libraries(qcodex_image PUBLIC QCoDex::ProjectOptions QCoDex::DiagnosticContracts)

target_link_libraries(qcodex_image PRIVATE QCoDex::LocalizationContracts)

target_sources(qcodex_image PRIVATE src/png.cpp)
include(opencv.cmake)
