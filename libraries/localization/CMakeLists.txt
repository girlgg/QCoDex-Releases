add_library(qcodex_localization_contracts INTERFACE)
add_library(QCoDex::LocalizationContracts ALIAS qcodex_localization_contracts)
target_include_directories(qcodex_localization_contracts INTERFACE include)
target_link_libraries(qcodex_localization_contracts INTERFACE QCoDex::ProjectOptions)

add_library(qcodex_localization STATIC src/message.cpp src/catalog.cpp)
add_library(QCoDex::Localization ALIAS qcodex_localization)
target_link_libraries(qcodex_localization
    PUBLIC QCoDex::LocalizationContracts
    PRIVATE QCoDex::Diagnostics QCoDex::Io QCoDex::Serialization)
