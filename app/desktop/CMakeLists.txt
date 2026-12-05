set_source_files_properties(qml/Theme.qml qml/ViewportStyle.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(qcodex_desktop
    STATIC
    NO_LINT
    URI QCoDex.Workbench
    VERSION 1.0
    CLASS_NAME QCoDexWorkbenchPlugin
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/QCoDex/Workbench
    RESOURCE_PREFIX /qt/qml
    QML_FILES qml/MaterialRegistryView.qml qml/PreviewNumberEditor.qml qml/SkeletonTree.qml qml/RenderingSettingsPane.qml qml/MaterialPreviewPane.qml qml/ViewportDetailsPane.qml qml/LoadingState.qml qml/LoadingSpinner.qml qml/LoadingFeedback.qml qml/LoadingStatus.qml qml/RenderOutputButton.qml qml/RenderTechniqueSelector.qml qml/GeometryCoverageStatus.qml qml/ViewportStyle.qml qml/ViewportToolButton.qml qml/ViewportDetailsSection.qml qml/ViewportAxes.qml qml/RenderViewport.qml qml/ViewportMaterialSlots.qml qml/ViewportAssetDetails.qml qml/ViewportCollisionDetails.qml qml/ViewportAnimationDetails.qml qml/AnimationPane.qml qml/AnimationEventDetails.qml qml/AnimationTracks.qml qml/AnimationConfigurationDetails.qml qml/RenderWorkspace.qml qml/UiComboBox.qml qml/UiSpinBox.qml qml/UiCheckBox.qml qml/UiMenu.qml qml/UiMenuItem.qml qml/UiDialog.qml qml/UiFileDialog.qml qml/UiFolderDialog.qml qml/UiIcon.qml qml/UiButton.qml qml/UiToolButton.qml qml/UiTabButton.qml qml/UiTextField.qml qml/Main.qml qml/DockWorkspace.qml qml/DockArea.qml qml/PreviewPane.qml qml/MaterialInspectorView.qml qml/Theme.qml qml/ProviderPane.qml qml/InspectorPane.qml qml/GameProbePane.qml qml/AssetPane.qml qml/MediaPane.qml qml/PreviewParametersPane.qml qml/PreviewConfigurationDialog.qml qml/ReferenceDialog.qml qml/SkeletonDialog.qml qml/ExportDialog.qml qml/ExportFieldsPane.qml qml/AnimationExportPage.qml qml/ExportConfigurationDialog.qml qml/AudioPane.qml qml/AssetDropSurface.qml qml/RigBonesPane.qml qml/CharactersPane.qml qml/WeaponsPane.qml qml/MaterialSlotsPane.qml qml/LightingPane.qml qml/DownloadSettingsPane.qml  qml/TransferTasksPane.qml qml/GameLibraryPane.qml qml/NameDictionaryPane.qml
    SOURCES
        src/rendering/render_controller.hpp src/rendering/render_controller.cpp
        src/localization/localization.hpp
        src/localization/localization.cpp
        src/shell/local_files.hpp
        src/shell/workbench_host.cpp
        src/shell/workbench_host.hpp
        src/shell/ui_operations.cpp
        src/shell/ui_operations.hpp
        src/composition/weapons_controller.cpp
        src/composition/model_configuration.cpp src/composition/model_configuration.hpp
        src/composition/weapons_controller.hpp
        src/composition/assembly_rows.cpp src/composition/assembly_rows.hpp src/composition/characters_controller.cpp
        src/composition/characters_controller.hpp
        src/export/controller.cpp
        src/export/controller.hpp
        src/export/parameters.cpp
        src/export/parameters.hpp
        src/entry.cpp
        src/sequence/rig_bones.hpp
        src/sequence/rig_bones.cpp
        src/sequence/editor_rig.cpp
        src/sequence/additions.cpp
        src/sequence/source_references.cpp
        src/sequence/sequence_controller.cpp
        src/sequence/sequence_controller.hpp
        src/sequence/playback_controller.cpp
        src/sequence/playback_controller.hpp
        src/sequence/sequence_worker.cpp
        src/sequence/sequence_worker.hpp
        src/sequence/scene_preview.cpp
        src/sequence/scene_preview.hpp
        src/animation/animation_controller.cpp
        src/animation/animation_presentation.cpp
        src/animation/animation_controller.hpp
        src/animation/pose_worker.cpp
        src/animation/pose_worker.hpp
        src/audio/audio_controller.cpp
        src/audio/audio_controller.hpp
        src/audio/waveform_item.cpp
        src/audio/waveform_item.hpp
        src/names/dictionary_controller.cpp
        src/names/dictionary_controller.hpp
        src/names/saluki_package.cpp
        src/names/saluki_package.hpp
        src/names/file_names_controller.cpp
        src/names/file_names_controller.hpp
        src/tasks/transfer_tasks.cpp
        src/tasks/transfer_tasks.hpp
        src/catalog/reference_graph.cpp
        src/catalog/reference_graph.hpp
        src/catalog/reference_controller.cpp
        src/catalog/reference_controller.hpp
        src/catalog/asset_model.cpp
        src/catalog/asset_model.hpp
        src/catalog/catalog_controller.cpp
        src/catalog/record_session.cpp
        src/catalog/data_preview_model.cpp
        src/preview/asset_loader.cpp
        src/preview/asset_loader.hpp
        src/preview/media_document.cpp
        src/preview/media_document.hpp
        src/preview/preferences.cpp
        src/preview/preferences.hpp
        src/preview/parameters.cpp
        src/preview/parameters_json.cpp
        src/preview/name_updater.cpp
        src/preview/name_updater.hpp
        src/preview/parameters.hpp
        src/catalog/preview_parameters.cpp
        src/catalog/catalog_controller.hpp
        src/catalog/image_provider.cpp
        src/catalog/image_provider.hpp
        src/catalog/image_upgrade.cpp
        src/catalog/image_upgrade.hpp
        src/catalog/material_image_upgrade.cpp
        src/catalog/material_primitive.cpp
        src/catalog/material_preview.cpp
        src/catalog/material_inspector.cpp
        src/catalog/material_names.cpp
        src/catalog/material_inspector.hpp
        src/catalog/material_slots.cpp
        src/catalog/material_slots.hpp
        src/catalog/geometry_preview.cpp
        src/catalog/geometry_names.cpp
        src/catalog/skeleton_model.cpp
        src/catalog/skeleton_model.hpp
        src/catalog/geometry_preview.hpp
        src/catalog/scene_preview.cpp
        src/rendering/vulkan_bridge.cpp
        src/rendering/vulkan_bridge.hpp
        src/rendering/viewport_item.cpp
        src/rendering/viewport_item.hpp
        src/rendering/viewport_camera.cpp
        src/rendering/viewport_camera.hpp
        src/rendering/viewport_settings.cpp
        src/rendering/viewport_environment.cpp
        src/rendering/viewport_lighting.cpp
        src/rendering/viewport_lighting.hpp
        src/rendering/material_preparation.hpp
        src/rendering/material_scene.hpp
        src/games/probe_controller.cpp
        src/games/probe_controller.hpp
        src/games/library_controller.cpp
        src/games/library_controller.hpp
        src/shell/source_navigation.hpp
        src/shell/source_navigation.cpp
        src/shell/dock_controller.cpp
        src/shell/dock_controller.hpp
        src/shell/workbench.cpp
        src/shell/workbench.hpp
        src/shell/instance_activation.cpp
        src/shell/instance_activation.hpp
        src/shell/viewport_preferences.cpp
        src/shell/viewport_preferences.hpp
        src/shell/download_preferences.cpp
        src/shell/download_preferences.hpp
        src/shell/preferences.cpp
        src/shell/preferences.hpp
        src/providers/provider_model.cpp
        src/providers/provider_model.hpp)
add_library(QCoDex::Desktop ALIAS qcodex_desktop)
target_sources(qcodex_desktop PRIVATE src/shell/about_information.cpp src/shell/about_information.hpp)
target_sources(qcodex_desktop PRIVATE src/shell/update_controller.cpp src/shell/update_controller.hpp)
target_link_libraries(qcodex_desktop PRIVATE QCoDex::PortableUpdate)
qt_target_qml_sources(qcodex_desktop QML_FILES qml/UpdateDialog.qml)
qt_target_qml_sources(qcodex_desktop QML_FILES qml/AboutDialog.qml)
qt_target_qml_sources(qcodex_desktop QML_FILES qml/DataPreviewPane.qml)
qt_target_qml_sources(qcodex_desktop QML_FILES qml/LanguageSettingsPane.qml)
target_link_libraries(qcodex_desktop PRIVATE QCoDex::Localization QCoDex::Diagnostics)
qt_target_qml_sources(qcodex_desktop QML_FILES qml/AssemblyPane.qml )
qt_target_qml_sources(qcodex_desktop QML_FILES qml/ModelConfigurationPane.qml)
target_include_directories(qcodex_desktop PUBLIC include PRIVATE src src/catalog src/composition src/rendering src/audio src/shell src/localization)
target_link_libraries(qcodex_desktop PUBLIC QCoDex::Sources QCoDex::Sources QCoDex::Jobs QCoDex::Settings QCoDex::Catalog
    PRIVATE QCoDex::Crypto QCoDex::Preview QCoDex::Io QCoDex::Instance QCoDex::TaskContracts QCoDex::HttpRequest QCoDex::NameDictionary QCoDex::Materials QCoDex::Render QCoDex::Audio QCoDex::Animation QCoDex::Export QCoDex::Sequences QCoDex::CompositionContracts Qt6::Quick Qt6::QuickControls2 user32)


target_sources(qcodex_desktop PRIVATE src/shell/script_actions.cpp src/shell/script_session.cpp)
target_link_libraries(qcodex_desktop PRIVATE QCoDex::MeasurementSession QCoDex::RenderDoc QCoDex::Serialization)

target_link_libraries(qcodex_desktop PRIVATE QCoDex::ApplicationOperations)
target_link_libraries(qcodex_desktop PRIVATE QCoDex::Composition QCoDex::Compression)

target_sources(qcodex_desktop PRIVATE src/export/format_pages.cpp)

target_link_libraries(qcodex_desktop PUBLIC QCoDex::CatalogContracts)

target_sources(qcodex_desktop PRIVATE src/shell/configuration_save.cpp src/shell/configuration_save.hpp)
