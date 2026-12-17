add_library(qcodex_application_operations STATIC
    src/notification.cpp
    src/diagnostics.cpp
    src/catalog_loading.cpp
    src/load_session.cpp
    src/catalog.cpp
    src/lui.cpp
    src/composition.cpp
    src/export.cpp
    src/export_image.cpp
    src/materials/document_scan.cpp
    src/materials/scan.cpp
    src/materials/model_scan.cpp
    src/names.cpp
    src/names/recovery.cpp
    src/names/exchange.cpp
    src/render.cpp
    src/playback.cpp
    src/preview.cpp
    src/preview/audit.cpp
    src/preview/performance_input.cpp
    src/sequences.cpp
    src/sequences/audio.cpp
    src/sequences/preview.cpp
    src/sequences/source.cpp
    src/sources.cpp)
add_library(QCoDex::ApplicationOperations ALIAS qcodex_application_operations)
target_include_directories(qcodex_application_operations PUBLIC include)
target_link_libraries(qcodex_application_operations
    PUBLIC QCoDex::Lui QCoDex::NameRecovery QCoDex::Delegates QCoDex::DiagnosticContracts QCoDex::Serialization QCoDex::MeasurementSession QCoDex::RenderDoc QCoDex::Sources QCoDex::Assets QCoDex::Catalog QCoDex::Preview QCoDex::Export
        QCoDex::NameDictionary QCoDex::Sequences QCoDex::Composition QCoDex::CompositionContracts
    PRIVATE QCoDex::Jobs QCoDex::Io QCoDex::Animation QCoDex::Localization QCoDex::Diagnostics
        QCoDex::Materials QCoDex::Crypto QCoDex::Vulkan QCoDex::Render QCoDex::AssetReaders QCoDex::AssetReadersFf24)
set_target_properties(qcodex_application_operations PROPERTIES AUTOMOC OFF AUTOUIC OFF)

target_sources(qcodex_application_operations PRIVATE src/download_configuration.cpp src/releases.cpp)
target_link_libraries(qcodex_application_operations PUBLIC QCoDex::Settings QCoDex::HttpRequest)
target_link_libraries(qcodex_application_operations PRIVATE QCoDex::PortableUpdate QCoDex::FileDigests)
