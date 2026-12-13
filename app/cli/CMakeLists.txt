add_library(qcodex_cli STATIC
    src/commands/animation/animation.cpp
    src/commands/animation/playback.cpp
    src/commands/audio/audio.cpp
    src/commands/catalog/commands.cpp
    src/commands/catalog/output.cpp
    src/commands/catalog/parser.cpp
    src/commands/catalog/references.cpp
    src/commands/composition/commands.cpp
    src/commands/composition/composition_graph.cpp
    src/commands/composition/offline_sequence.cpp
    src/commands/composition/roster.cpp
    src/commands/diagnostics.cpp
    src/commands/dictionary/dictionary.cpp
    src/commands/export/exports.cpp
    src/commands/names/exchange.cpp
    src/commands/names/name_exports.cpp
    src/commands/names/names.cpp
    src/commands/preview/capture.cpp
    src/commands/preview/commands.cpp
    src/commands/preview/material_scan.cpp
    src/commands/preview/preview.cpp
    src/commands/preview/preview_audit.cpp
    src/commands/preview/read.cpp
    src/commands/sources/capabilities.cpp
    src/commands/sources/capabilities_query.cpp
    src/commands/sources/commands.cpp
    src/commands/sources/output.cpp
    src/commands/sources/parse_audit.cpp
    src/commands/sources/parser.cpp
    src/commands/sources/resource_library.cpp
    src/console/cancellation.cpp
    src/dispatch.cpp
    src/frontend.cpp
    src/parser.cpp)
add_library(QCoDex::Cli ALIAS qcodex_cli)
target_include_directories(qcodex_cli PUBLIC include PRIVATE src)
target_compile_definitions(qcodex_cli PRIVATE QCODEX_VERSION="${PROJECT_VERSION}")
target_link_libraries(qcodex_cli
    PUBLIC QCoDex::ApplicationOperations QCoDex::Settings
    PRIVATE QCoDex::Sources QCoDex::Assets QCoDex::Catalog QCoDex::Preview QCoDex::Export
        QCoDex::Sequences QCoDex::NameDictionary QCoDex::Io QCoDex::Crypto
        QCoDex::Animation QCoDex::TaskContracts QCoDex::Localization QCoDex::Diagnostics
        QCoDex::Render QCoDex::Vulkan QCoDex::Materials QCoDex::MeasurementSession QCoDex::RenderDoc)
set_target_properties(qcodex_cli PROPERTIES AUTOMOC OFF AUTOUIC OFF)

target_link_libraries(qcodex_cli PRIVATE QCoDex::Serialization)

target_link_libraries(qcodex_cli PUBLIC QCoDex::CatalogContracts)
