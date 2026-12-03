add_library(qcodex_sequence_contracts INTERFACE)
add_library(QCoDex::SequenceContracts ALIAS qcodex_sequence_contracts)
target_include_directories(qcodex_sequence_contracts INTERFACE include)
target_link_libraries(qcodex_sequence_contracts INTERFACE QCoDex::AssetContracts QCoDex::CompositionContracts)

target_link_libraries(qcodex_sequence_contracts INTERFACE QCoDex::LocalizationContracts)

add_library(qcodex_sequences STATIC src/library.cpp src/document_codec.cpp src/scene.cpp src/timeline.cpp)
add_library(QCoDex::Sequences ALIAS qcodex_sequences)
target_include_directories(qcodex_sequences PUBLIC include)
target_link_libraries(qcodex_sequences PUBLIC QCoDex::SequenceContracts QCoDex::Animation QCoDex::DiagnosticContracts PRIVATE QCoDex::Io QCoDex::Serialization bcrypt)

target_link_libraries(qcodex_sequences PRIVATE QCoDex::Localization)

target_sources(qcodex_sequences PRIVATE src/edit_session.cpp src/editing.cpp)
