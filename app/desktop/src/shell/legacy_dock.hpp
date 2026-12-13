#pragma once
#include "panel_types.hpp"
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/settings/options.hpp>
#include <array>

namespace qcodex::desktop::legacy_dock {
    inline constexpr int area_count = 14;

    /** @brief 布局旧版本与数字脚本入口用的固定面板顺序。 */
    inline constexpr std::array panels{panel_types::assets,
        panel_types::render,
        panel_types::material,
        panel_types::image,
        PanelType{"animation", "ui.Main.animation"},
        panel_types::material_programs,
        panel_types::settings,
        PanelType{"map", "ui.AssetPane.map"},
        panel_types::audio,
        panel_types::preview_settings,
        panel_types::original_asset};
    inline constexpr int panel_count = static_cast<int>(panels.size());

    /** @brief 旧动画和地图面板现在使用同一个预览面板。 */
    constexpr int canonical_panel(int id) {
        return id == 4 || id == 7 ? 1 : id;
    }

    /** @brief 查找旧格式的面板索引；未知类型返回 -1。 */
    int panel_index(std::string_view id);

    /** @brief 核验旧格式的面板数量与活动面板索引。 */
    bool validate(const settings::DockOptions &, diagnostics::Failure &);

    /** @brief 生成旧工作台的布局默认值。 */
    settings::DockOptions defaults();

    /** @brief 补齐旧版缺少的面板，保留布局信息并折叠已退役的预览面板。 */
    settings::DockOptions restore(const std::optional<settings::DockOptions> &);

    /** @brief 重排区域次序，并选择有效的活动标签。area 必须属于布局区域。 */
    void normalize(settings::DockOptions &, int area);
}
