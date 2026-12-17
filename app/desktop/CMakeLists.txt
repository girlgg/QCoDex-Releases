include(NativeDependencies.cmake)

add_library(qcodex_desktop STATIC src/entry.cpp src/shell/legacy_dock.cpp src/shell/legacy_dock.hpp
    src/shell/panel_types.hpp)
add_library(QCoDex::Desktop ALIAS qcodex_desktop)
target_include_directories(qcodex_desktop PUBLIC include PRIVATE src)
target_link_libraries(qcodex_desktop
    PUBLIC QCoDex::Sources QCoDex::Jobs QCoDex::Settings QCoDex::Catalog
    PRIVATE QCoDex::ApplicationOperations QCoDex::CatalogContracts QCoDex::Diagnostics QCoDex::Export
        QCoDex::Io QCoDex::Instance QCoDex::HttpRequest QCoDex::Localization QCoDex::MeasurementSession
        QCoDex::NameDictionary QCoDex::Preview QCoDex::Render QCoDex::RenderDoc QCoDex::Audio
        QCoDex::PortableUpdate QCoDex::Serialization QCoDex::Sequences QCoDex::Image QCoDex::Automation
        QCoDex::Python dwmapi gdiplus gdi32 ole32 shell32 user32)
target_sources(qcodex_desktop PRIVATE
    src/native/lui_tab.cpp src/native/lui_animation.cpp src/native/lui_tab.hpp src/native/lui_canvas.cpp src/native/lui_text.cpp src/native/lui_text.hpp
    src/native/session.cpp src/native/session.hpp
    src/native/assembly_pane.cpp src/native/assembly_pane.hpp
    src/native/catalog_pane.cpp src/native/catalog_pane.hpp src/native/catalog_lua.cpp
    src/native/asset_type_filters.cpp src/native/asset_type_filters.hpp
    src/native/dictionary_pane.cpp src/native/dictionary_pane.hpp
    src/native/about_pane.cpp src/native/about_pane.hpp
    src/native/update_pane.cpp src/native/update_pane.hpp
    src/native/tool_window.cpp src/native/tool_window.hpp
    src/native/export_pane.cpp src/native/export_pane.hpp
    src/native/export_form.hpp src/native/model_export_form.cpp
    src/native/notification_popup.cpp src/native/notification_popup.hpp
    src/native/folder_dialog.cpp src/native/folder_dialog.hpp
    src/native/gpu_capture.cpp src/native/gpu_capture.hpp
    src/native/image_capture.cpp src/native/image_capture.hpp
    src/native/inspection.cpp src/native/inspection.hpp
    src/native/record_inspection.cpp src/native/record_inspection.hpp
    src/native/original_asset_view.cpp src/native/original_asset_view.hpp
    src/native/display_texture.cpp src/native/display_texture.hpp
    src/native/material_details.cpp src/native/material_details.hpp
    src/native/model_materials.cpp src/native/model_materials.hpp
    src/native/model_configuration.cpp src/native/model_configuration.hpp
    src/native/offscreen_canvas.cpp src/native/offscreen_canvas.hpp
    src/native/render_pane.cpp src/native/render_pane.hpp
    src/native/script_transport.cpp src/native/script_transport.hpp
    src/native/script_input.cpp src/native/script_input.hpp
    src/native/python_console.cpp src/native/python_console.hpp
    src/native/settings_pane.cpp src/native/settings_pane.hpp
    src/native/theme.cpp src/native/theme.hpp
    src/native/widgets.cpp src/native/widgets.hpp
    src/native/media_pane.cpp src/native/media_pane.hpp
    src/native/texture_pane.cpp src/native/texture_pane.hpp
    src/native/scene_view.cpp src/native/scene_view.hpp
    src/native/preview_tab.cpp src/native/preview_tab.hpp
    src/native/workspace.cpp src/native/workspace.hpp
    src/native/native_desktop.cpp src/native/native_desktop.hpp
    src/native/window_presentation.cpp src/native/window_presentation.hpp)
target_link_libraries(qcodex_desktop PRIVATE qcodex_imgui)
set_target_properties(qcodex_desktop PROPERTIES
    QCODEX_IMGUI_NOTICE "${qcodex_imgui_notice}"
    QCODEX_SDL_NOTICE "${qcodex_sdl_notice}")
