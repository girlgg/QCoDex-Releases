add_library(qcodex_catalog_contracts INTERFACE)
add_library(QCoDex::CatalogContracts ALIAS qcodex_catalog_contracts)
target_include_directories(qcodex_catalog_contracts INTERFACE include)
target_link_libraries(qcodex_catalog_contracts INTERFACE QCoDex::AssetContracts QCoDex::DatabaseContracts)

add_library(qcodex_catalog STATIC src/service.cpp src/catalog_state.cpp src/refresh.cpp src/query.cpp src/name_index.cpp src/display_names.cpp src/name_exports.cpp src/name_imports.cpp src/references.cpp)
add_library(QCoDex::Catalog ALIAS qcodex_catalog)
target_include_directories(qcodex_catalog PUBLIC include PRIVATE src)
target_link_libraries(qcodex_catalog PUBLIC QCoDex::Delegates QCoDex::CatalogContracts QCoDex::CacheContracts QCoDex::AssetContracts QCoDex::Assets PRIVATE QCoDex::Delegates QCoDex::Database QCoDex::Sources QCoDex::Io QCoDex::Crypto QCoDex::FileDigests QCoDex::Serialization QCoDex::NameDictionary QCoDex::LocalizationContracts QCoDex::Diagnostics QCoDex::Measurement)

target_link_libraries(qcodex_catalog PRIVATE QCoDex::Localization)

target_link_libraries(qcodex_catalog PRIVATE QCoDex::Glaze QCoDex::XxHash)
