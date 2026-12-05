add_library(qcodex_asset_readers_ff24 STATIC src/provider.cpp src/formats/ff24.cpp
    src/native/fastfile.cpp src/native/scriptstrings.cpp src/native/images.cpp src/native/streams.cpp src/native/cdn.cpp src/export_bindings.cpp src/preview_bindings.cpp
    src/native/serialization/source_state.cpp
    src/native/serialization/structured_models.cpp
    src/native/serialization/structured_assets.cpp
    src/native/serialization/structured_scripts.cpp
    src/native/serialization/structured_animation.cpp
    src/native/serialization/structured_techniques.cpp
    src/native/serialization/structured_physics.cpp
    src/native/serialization/structured_effects.cpp
    src/native/serialization/structured_model_auxiliary.cpp
    src/native/serialization/structured_sound.cpp
    src/native/serialization/structured_gameplay_config.cpp
    src/native/serialization/structured_gameplay_characters.cpp
    src/native/serialization/structured_gameplay_packages.cpp
    src/native/serialization/structured_gameplay_behavior.cpp
    src/native/serialization/structured_tables.cpp
    src/native/serialization/structured_configuration.cpp
    src/native/serialization/structured_material_animation.cpp
    src/native/serialization/structured_world_geometry.cpp
    src/native/serialization/structured_world_entities.cpp
    src/native/serialization/structured_gameplay_animation.cpp
    src/native/serialization/structured_vehicle.cpp
    src/native/serialization/structured_ai_markup.cpp
    src/native/serialization/structured_animation_nodes.cpp
    src/native/serialization/structured_spatial.cpp
    src/native/serialization/structured_terrain.cpp
    src/native/serialization/structured_water.cpp
    src/native/serialization/structured_scriptable.cpp
    src/native/serialization/structured_weapons.cpp
    src/native/serialization/index.cpp src/native/serialization/content.cpp
    src/catalog/source.cpp src/catalog/source_input.cpp src/catalog/inspection.cpp src/catalog/names.cpp src/catalog/images.cpp src/catalog/records.cpp src/catalog/dependencies.cpp src/catalog/materials.cpp src/native/material_fields.cpp src/native/material_programs.cpp src/native/material_program_inputs.cpp src/native/material_specialized.cpp src/native/material_instance.cpp src/native/shader_programs.cpp)
add_library(QCoDex::AssetReadersFf24 ALIAS qcodex_asset_readers_ff24)
target_sources(qcodex_asset_readers_ff24 PRIVATE src/native/xanim.cpp src/native/blend_shapes.cpp src/catalog/animations.cpp)
target_sources(qcodex_asset_readers_ff24 PRIVATE src/native/animation_references.cpp)
target_sources(qcodex_asset_readers_ff24 PRIVATE src/native/animation_curve.cpp)
target_sources(qcodex_asset_readers_ff24 PRIVATE src/native/blend_space.cpp)
target_sources(qcodex_asset_readers_ff24 PRIVATE src/catalog/audit.cpp)
target_sources(qcodex_asset_readers_ff24 PRIVATE src/name_lookup.cpp src/catalog/name_labels.cpp)
target_link_libraries(qcodex_asset_readers_ff24 PUBLIC QCoDex::NameContracts)
target_sources(qcodex_asset_readers_ff24 PRIVATE src/native/model_export.cpp)

target_sources(qcodex_asset_readers_ff24 PRIVATE src/composition/roster.cpp src/composition/roster_names.cpp src/composition/characters.cpp src/composition/weapons.cpp src/composition/service.cpp src/composition/character_preview.cpp src/composition/weapon_preview.cpp)
target_sources(qcodex_asset_readers_ff24 PRIVATE src/composition/graph.cpp)
target_link_libraries(qcodex_asset_readers_ff24 PUBLIC QCoDex::CompositionContracts PRIVATE QCoDex::Catalog QCoDex::Assets)
target_sources(qcodex_asset_readers_ff24 PRIVATE src/catalog/models.cpp src/catalog/model_physics.cpp src/native/model_geometry.cpp src/native/model_skeleton.cpp src/native/model_reference_skin.cpp src/native/material_vertices.cpp)
target_link_libraries(qcodex_asset_readers_ff24 PRIVATE QCoDex::Animation)
target_include_directories(qcodex_asset_readers_ff24 PUBLIC include)
target_link_libraries(qcodex_asset_readers_ff24 PUBLIC QCoDex::SourceContracts QCoDex::AssetContracts QCoDex::ExportContracts)
target_link_libraries(qcodex_asset_readers_ff24 PRIVATE QCoDex::Measurement QCoDex::Crypto QCoDex::DiagnosticContracts QCoDex::Io qcodex_iw_fastfile QCoDex::Compression QCoDex::HttpRequest QCoDex::Image)

target_sources(qcodex_asset_readers_ff24 PRIVATE src/native/serialization/native_capture.cpp src/native/serialization/native_read.cpp src/catalog/native_export.cpp)

target_link_libraries(qcodex_asset_readers_ff24 PUBLIC QCoDex::PreviewContracts)

target_link_libraries(qcodex_asset_readers_ff24 PRIVATE QCoDex::AssetMaterialDeclarations QCoDex::MaterialPrograms)

target_link_libraries(qcodex_asset_readers_ff24 PRIVATE QCoDex::Localization QCoDex::Diagnostics)

target_sources(qcodex_asset_readers_ff24 PRIVATE src/catalog/scenes.cpp src/native/packed_geometry.cpp)

target_link_libraries(qcodex_asset_readers_ff24 PRIVATE QCoDex::Serialization)

target_link_libraries(qcodex_asset_readers_ff24 PUBLIC QCoDex::CatalogContracts)

target_link_libraries(qcodex_asset_readers_ff24 PRIVATE QCoDex::Sources)

target_link_libraries(qcodex_asset_readers_ff24 PRIVATE qcodex_iw_model)

target_link_libraries(qcodex_asset_readers_ff24 PRIVATE QCoDex::Cache)
target_sources(qcodex_asset_readers_ff24 PRIVATE
    src/catalog/configuration.cpp src/catalog/data_record.cpp src/native/model_audit.cpp src/native/sun_shadow.cpp)

target_sources(qcodex_asset_readers_ff24 PRIVATE src/native/tag0.cpp src/native/model_cloth.cpp src/native/physics_library.cpp src/native/physics_asset.cpp)
target_sources(qcodex_asset_readers_ff24 PRIVATE src/native/sndasset.cpp src/catalog/sound.cpp)
target_link_libraries(qcodex_asset_readers_ff24 PRIVATE QCoDex::Audio)
