include("${PROJECT_SOURCE_DIR}/cmake/EmbedText.cmake")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
qcodex_embed_text("${CMAKE_CURRENT_BINARY_DIR}/generated/material_declarations.inc" "${CMAKE_CURRENT_SOURCE_DIR}/resources/material-bundle" DECLARATIONS_ONLY)
add_library(qcodex_asset_material_declarations STATIC src/material_declarations.cpp)
add_library(QCoDex::AssetMaterialDeclarations ALIAS qcodex_asset_material_declarations)
target_include_directories(qcodex_asset_material_declarations PUBLIC include PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(qcodex_asset_material_declarations PUBLIC QCoDex::MaterialContracts PRIVATE QCoDex::MaterialLibrary)
add_subdirectory(fastfile)
add_subdirectory(model)
add_subdirectory(layouts/ff24)
add_subdirectory(layouts/ff25)
add_subdirectory(layouts/frostbite)
add_library(qcodex_asset_readers STATIC src/provider.cpp src/source.cpp src/composition.cpp src/names.cpp
    src/layout_packages.cpp)
add_library(QCoDex::AssetReaders ALIAS qcodex_asset_readers)
target_include_directories(qcodex_asset_readers PUBLIC include)
target_link_libraries(qcodex_asset_readers PUBLIC QCoDex::CacheContracts QCoDex::SourceContracts QCoDex::AssetContracts QCoDex::MaterialContracts QCoDex::CompositionContracts QCoDex::ExportContracts QCoDex::PreviewContracts QCoDex::NameContracts PRIVATE QCoDex::DiagnosticContracts QCoDex::MaterialLibrary QCoDex::AssetReadersFf24 QCoDex::AssetReadersFf25 QCoDex::AssetReadersFrostbite QCoDex::AssetMaterialDeclarations)

target_link_libraries(qcodex_asset_readers PRIVATE QCoDex::LocalizationContracts)

target_link_libraries(qcodex_asset_readers PRIVATE QCoDex::Measurement QCoDex::Diagnostics QCoDex::Crypto QCoDex::Io
    QCoDex::Serialization QCoDex::Toml)
target_link_libraries(qcodex_asset_material_declarations PRIVATE QCoDex::Measurement)
