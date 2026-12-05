add_library(qcodex_asset_readers_ff25 STATIC src/provider.cpp
    src/catalog/domains.cpp src/catalog/map_names.cpp src/catalog/localization.cpp
    src/composition/characters.cpp src/composition/roster.cpp src/composition/character_preview.cpp src/composition/roster_names.cpp src/composition/display_names.cpp
    src/composition/graph.cpp src/composition/graph_blueprint.cpp src/composition/offline_sequence.cpp src/composition/weapon_preview.cpp src/composition/weapon_editor.cpp src/composition/weapon_snapshot.cpp src/composition/weapon_defaults.cpp src/composition/weapon_components.cpp src/composition/weapon_roster.cpp src/composition/weapon_service.cpp
    src/names.cpp src/name_lookup.cpp src/name_exports.cpp src/name_exchange_rules.cpp src/name_imports.cpp src/name_import_audit.cpp src/name_publication.cpp src/native/name_labels.cpp
    src/export_bindings.cpp src/preview_bindings.cpp
    src/formats/ff25.cpp
    src/native/fastfile/localized_strings.cpp
    src/native/fastfile/localized_string_algorithm.cpp
    src/native/streams.cpp
    src/native/cdn.cpp src/native/cdn_cache.cpp
    src/native/containers.cpp
    src/catalog/inspection.cpp src/catalog/parse_audit.cpp
    src/catalog/bounded.cpp
    src/native/images.cpp src/native/image_resource.cpp
    src/native/geometry.cpp
    src/native/geometry_channels.cpp
    src/native/geometry_source.cpp
    src/native/models.cpp src/native/physics_asset.cpp src/native/physics_library.cpp
    src/native/model_export.cpp
    src/native/xanim.cpp src/native/xanim_channels.cpp src/native/xanim_events.cpp
    src/native/audio.cpp
    src/native/world.cpp
    src/native/world_deformation.cpp
    src/native/world_clutter.cpp
    src/native/world_height.cpp
    src/native/world_geometry.cpp
    src/native/world_transients.cpp
    src/native/world_source.cpp
    src/native/world_materials.cpp
    src/native/instance_pose.cpp
    src/native/materials.cpp src/native/material_references.cpp
    src/native/material_packet.cpp
    src/native/cod_program_inputs.cpp
    src/native/cod_scope_optical.cpp
    src/native/cod_programs.cpp
    src/native/cod_material_system.cpp
    src/native/cod_program_selection.cpp
    src/native/material_source.cpp src/native/material_preview.cpp
    src/native/cod_program_parameters.cpp
    src/native/material_parameters.cpp
    src/native/cod_program_images.cpp
    src/native/material_bindings.cpp
    src/native/material_demand.cpp
    src/native/material_numeric.cpp
    src/native/material_words.cpp
    src/native/material_coordinates.cpp
    src/native/material_geometry.cpp
    src/native/material_images.cpp
    src/native/material_layers.cpp
    src/native/material_passes.cpp
    src/native/material_outputs.cpp
    src/native/material_operands.cpp
    src/native/material_preparation.cpp
    src/native/material_vertex.cpp
    src/native/material_model_source.cpp
    src/native/material_world_source.cpp
    src/native/material_packed_card.cpp
    src/native/material_instance.cpp
    src/native/shaders.cpp
    src/catalog/content_cache.cpp
    src/catalog/source.cpp src/catalog/geometry_preview.cpp src/catalog/model_physics.cpp
    src/native/fastfile/transport.cpp
    src/native/fastfile/patch.cpp)

target_sources(qcodex_asset_readers_ff25 PRIVATE
    src/native/fastfile/source_input.cpp
    src/native/fastfile/asset_directory.cpp
    src/native/fastfile/input_stamp.cpp
    src/native/fastfile/source_visibility.cpp
    src/native/fastfile/package.cpp)
target_sources(qcodex_asset_readers_ff25 PRIVATE
    src/native/fastfile/zone/context.cpp
    src/native/fastfile/zone/names.cpp
    src/native/fastfile/zone/readers.cpp
    src/native/fastfile/zone/structured.cpp
    src/native/fastfile/zone/graphics.cpp
    src/native/fastfile/zone/streaming.cpp
    src/native/fastfile/zone/surfaces.cpp
    src/native/fastfile/zone/models.cpp
    src/native/fastfile/zone/bones.cpp
    src/native/fastfile/zone/effects.cpp
    src/native/fastfile/zone/vector_field.cpp
    src/native/fastfile/zone/animation.cpp
    src/native/fastfile/zone/animation_fields.cpp
    src/native/fastfile/zone/registry_structures.cpp
    src/native/fastfile/zone/material_inputs.cpp
    src/native/fastfile/zone/provider_tail.cpp
    src/native/fastfile/zone/feature_settings.cpp
    src/native/fastfile/zone/simple_inputs.cpp
    src/native/fastfile/zone/character_inputs.cpp
    src/native/fastfile/zone/vehicle_inputs.cpp
    src/native/fastfile/zone/world_prerequisites.cpp
    src/native/fastfile/zone/final_prefix.cpp
    src/native/fastfile/zone/mayhem.cpp
    src/native/fastfile/zone/ai_inputs.cpp
    src/native/fastfile/zone/legacy_inputs.cpp
    src/native/fastfile/zone/vm_world.cpp
    src/native/fastfile/zone/environment_inputs.cpp
    src/native/fastfile/zone/map_inputs.cpp
    src/native/fastfile/zone/variant_inputs.cpp
    src/native/fastfile/zone/world_inputs.cpp
    src/native/fastfile/zone/world_water.cpp
    src/native/fastfile/zone/terrain.cpp
    src/native/fastfile/zone/glass.cpp
    src/native/fastfile/zone/misc_inputs.cpp
    src/native/fastfile/zone/auxiliary.cpp
    src/native/fastfile/zone/auxiliary_core.cpp
    src/native/fastfile/zone/weapons_core.cpp
    src/native/fastfile/zone/weapons_helpers.cpp
    src/native/fastfile/zone/weapons_bodies.cpp
    src/native/fastfile/zone/weapons_inline_metadata.cpp
    src/native/fastfile/zone/weapons_compact_attachment.cpp
    src/native/fastfile/zone/weapons_compact_union.cpp
    src/native/fastfile/zone/weapons_union.cpp
    src/native/fastfile/zone/particles.cpp
    src/native/fastfile/zone/scriptables.cpp
    src/native/fastfile/zone/registry.cpp
    src/native/fastfile/zone/defaults.cpp
    src/native/fastfile/zone/session.cpp)
target_sources(qcodex_asset_readers_ff25 PRIVATE src/native/fastfile/localization.cpp)
add_library(QCoDex::AssetReadersFf25 ALIAS qcodex_asset_readers_ff25)
target_include_directories(qcodex_asset_readers_ff25 PUBLIC include)
target_link_libraries(qcodex_asset_readers_ff25 PUBLIC QCoDex::CacheContracts QCoDex::SourceContracts)
target_link_libraries(qcodex_asset_readers_ff25 PUBLIC QCoDex::ExportContracts)
target_link_libraries(qcodex_asset_readers_ff25 PUBLIC QCoDex::AssetContracts)
target_link_libraries(qcodex_asset_readers_ff25 PUBLIC QCoDex::CompositionContracts PRIVATE QCoDex::Catalog QCoDex::Animation QCoDex::Assets)
target_link_libraries(qcodex_asset_readers_ff25 PRIVATE QCoDex::Audio)
target_link_libraries(qcodex_asset_readers_ff25 PRIVATE QCoDex::Crypto QCoDex::DiagnosticContracts QCoDex::Io QCoDex::HttpRequest QCoDex::Toml QCoDex::Image QCoDex::MaterialPrograms QCoDex::MaterialGeometry)
target_link_libraries(qcodex_asset_readers_ff25 PRIVATE qcodex_iw_fastfile QCoDex::Compression QCoDex::XxHash)
target_link_libraries(qcodex_asset_readers_ff25 PUBLIC QCoDex::MaterialContracts)
include("${PROJECT_SOURCE_DIR}/cmake/EmbedText.cmake")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
qcodex_embed_text("${CMAKE_CURRENT_BINARY_DIR}/generated/material_global_sources.inc" "${CMAKE_CURRENT_SOURCE_DIR}/resources/material-inputs" DECLARATIONS_ONLY)
target_include_directories(qcodex_asset_readers_ff25 PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")

target_sources(qcodex_asset_readers_ff25 PRIVATE src/native/native_export.cpp src/native/native_export_shaders.cpp src/native/fastfile/zone/native_provenance.cpp)

target_sources(qcodex_asset_readers_ff25 PRIVATE src/catalog/record.cpp src/catalog/data_record.cpp src/catalog/record_fields.cpp src/catalog/record_streaming.cpp)


target_link_libraries(qcodex_asset_readers_ff25 PUBLIC QCoDex::PreviewContracts)

target_link_libraries(qcodex_asset_readers_ff25 PRIVATE QCoDex::AssetMaterialDeclarations QCoDex::MaterialPrograms)

target_link_libraries(qcodex_asset_readers_ff25 PRIVATE QCoDex::Localization)

target_link_libraries(qcodex_asset_readers_ff25 PRIVATE QCoDex::Diagnostics)

target_link_libraries(qcodex_asset_readers_ff25 PRIVATE QCoDex::Measurement)

target_link_libraries(qcodex_asset_readers_ff25 PRIVATE QCoDex::Serialization)

target_link_libraries(qcodex_asset_readers_ff25 PUBLIC QCoDex::CatalogContracts)

target_link_libraries(qcodex_asset_readers_ff25 PRIVATE QCoDex::Sources)

target_link_libraries(qcodex_asset_readers_ff25 PRIVATE qcodex_iw_model)
