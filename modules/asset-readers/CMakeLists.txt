add_subdirectory(fastfile)
add_subdirectory(model)
add_subdirectory(layouts/ff24)
add_subdirectory(layouts/ff25)
add_subdirectory(layouts/frostbite)
add_library(qcodex_asset_readers STATIC src/provider.cpp src/source.cpp src/composition.cpp src/names.cpp
    src/layout_packages.cpp)
add_library(QCoDex::AssetReaders ALIAS qcodex_asset_readers)
target_include_directories(qcodex_asset_readers PUBLIC include)
target_link_libraries(qcodex_asset_readers PUBLIC QCoDex::CacheContracts QCoDex::SourceContracts QCoDex::AssetContracts QCoDex::MaterialContracts QCoDex::CompositionContracts QCoDex::ExportContracts QCoDex::PreviewContracts QCoDex::NameContracts PRIVATE QCoDex::DiagnosticContracts QCoDex::MaterialLibrary QCoDex::AssetReadersFf24 QCoDex::AssetReadersFf25 QCoDex::AssetReadersFrostbite)

target_link_libraries(qcodex_asset_readers PRIVATE QCoDex::LocalizationContracts)

target_link_libraries(qcodex_asset_readers PRIVATE QCoDex::Measurement QCoDex::Diagnostics QCoDex::Crypto QCoDex::Io
    QCoDex::Serialization QCoDex::Toml)
