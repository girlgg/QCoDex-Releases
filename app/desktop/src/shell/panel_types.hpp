#pragma once
#include <string_view>

namespace qcodex::desktop {
    /** @brief 跨布局与前端适配复用的面板类型；标题是可翻译的消息 ID。 */
    struct PanelType {
        std::string_view id;
        std::string_view title;
    };

    namespace panel_types {
        inline constexpr PanelType assets{"assets", "ui.Main.asset_browser"};
        inline constexpr PanelType render{"render", "message.dock-controller.render_preview"};
        inline constexpr PanelType material{"material", "ui.Main.material_preview"};
        inline constexpr PanelType image{"image", "ui.Main.texture_preview"};
        inline constexpr PanelType material_programs{"material-programs", "ui.Main.material_programs"};
        inline constexpr PanelType material_shader{"material-shader", "ui.MaterialDetails.open_program"};
        inline constexpr PanelType settings{"settings", "ui.Main.settings_2"};
        inline constexpr PanelType audio{"audio", "ui.AudioPane.audio"};
        inline constexpr PanelType preview_settings{
            "preview-settings", "message.dock-controller.preview_settings_content"};
        inline constexpr PanelType lui{"lui", "ui.Lui.title"};
        inline constexpr PanelType original_asset{"original-asset", "ui.DataPreview.original_title"};
        inline constexpr PanelType timeline{"timeline", "ui.Main.animation"};
        inline constexpr PanelType sequence_view{"sequence-view", "ui.SequencePane.scene_playback"};
        inline constexpr PanelType export_assets{"export", "ui.ExportDialog.export_assets"};
        inline constexpr PanelType dictionary{"dictionary", "ui.Main.name_dictionary"};
        inline constexpr PanelType assembly{"assembly", "ui.AssemblyPane.assembly"};
        inline constexpr PanelType model_configuration{"model-configuration", "ui.Workspace.model_configuration"};
        inline constexpr PanelType render_jobs{"render-jobs", "ui.Workspace.offline_render"};
        inline constexpr PanelType python_console{"python-console", "ui.Python.console"};
    }
}
