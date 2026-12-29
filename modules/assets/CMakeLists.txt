add_library(qcodex_asset_contracts INTERFACE)
add_library(QCoDex::AssetContracts ALIAS qcodex_asset_contracts)
target_include_directories(qcodex_asset_contracts INTERFACE include)
target_link_libraries(qcodex_asset_contracts INTERFACE QCoDex::AudioContracts QCoDex::DiagnosticContracts QCoDex::SourceContracts QCoDex::MaterialContracts QCoDex::NameContracts)

target_link_libraries(qcodex_asset_contracts INTERFACE QCoDex::LocalizationContracts)

add_library(qcodex_assets STATIC src/source_service.cpp src/image.cpp src/reference_description.cpp)
add_library(QCoDex::Assets ALIAS qcodex_assets)
target_link_libraries(qcodex_assets PRIVATE QCoDex::Measurement)
target_include_directories(qcodex_assets PUBLIC include)
target_link_libraries(qcodex_assets PUBLIC QCoDex::AssetContracts PRIVATE QCoDex::Image QCoDex::Io)

target_link_libraries(qcodex_assets PRIVATE QCoDex::LocalizationContracts QCoDex::Diagnostics)
