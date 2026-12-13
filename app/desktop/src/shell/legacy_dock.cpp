#include "legacy_dock.hpp"
#include <algorithm>
#include <tuple>

namespace qcodex::desktop::legacy_dock {
    int panel_index(std::string_view id) {
        const auto found = std::ranges::find(panels, id, &PanelType::id);
        if (found == panels.end()) {
            return -1;
        }
        return static_cast<int>(found - panels.begin());
    }

    bool validate(const settings::DockOptions &value, diagnostics::Failure &failure) {
        const auto stored_panels = value.panels.size();
        if ((stored_panels != panel_count && stored_panels != panel_count - 1) ||
            value.floating.size() != stored_panels || value.active.size() != area_count) {
            failure = {"invalid_configuration", "Dock layout does not match desktop panel/area counts"};
            return false;
        }
        for (int active : value.active) {
            if (active < -1 || active >= static_cast<int>(stored_panels)) {
                failure = {"invalid_configuration", "Invalid dock active panel"};
                return false;
            }
        }
        return true;
    }
    settings::DockOptions defaults() {
        settings::DockOptions value;
        value.panels.resize(panel_count);
        value.floating.assign(panel_count, {360, 100, 680, 600});
        value.left = 300;
        value.right = 440;
        value.bottom = 300;
        value.focused = 1;
        value.active.assign(area_count, -1);
        value.active[0] = 0;
        value.active[3] = 1;
        for (int id = 0; id < panel_count; ++id) {
            value.panels[id] = {id == 0 ? 0 : 3, id, id <= 1};
        }
        return value;
    }

    settings::DockOptions restore(const std::optional<settings::DockOptions> &stored) {
        auto layout = stored ? *stored : defaults();
        if (layout.panels.size() == panel_count - 1) {
            const auto initial = defaults();
            layout.panels.push_back(initial.panels.back());
            layout.floating.push_back(initial.floating.back());
        }
        if (layout.panels[4].visible || layout.panels[7].visible) {
            const auto preferred = canonical_panel(layout.focused) != layout.focused ? layout.focused : 1;
            if (preferred != 1) {
                layout.panels[1] = layout.panels[preferred];
                layout.floating[1] = layout.floating[preferred];
            }
            layout.panels[1].visible = true;
        }
        layout.panels[4].visible = false;
        layout.panels[7].visible = false;
        layout.focused = canonical_panel(layout.focused);
        for (auto &active : layout.active) {
            active = canonical_panel(active);
        }
        for (int area = 0; area < area_count; ++area) {
            normalize(layout, area);
        }
        return layout;
    }

    void normalize(settings::DockOptions &layout, int a) {
        std::vector<int> ids;
        for (int id = 0; id < panel_count; ++id) {
            if (layout.panels[id].area == a) {
                ids.push_back(id);
            }
        }
        std::ranges::sort(ids, [&layout](int left, int right) {
            return std::tie(layout.panels[left].order, left) < std::tie(layout.panels[right].order, right);
        });
        for (std::size_t i = 0; i < ids.size(); ++i) {
            layout.panels[ids[i]].order = static_cast<int>(i);
        }
        const int active = layout.active[a];
        if (active < 0 || active >= panel_count || !layout.panels[active].visible || layout.panels[active].area != a) {
            layout.active[a] = -1;
            for (auto id : ids) {
                if (layout.panels[id].visible) {
                    layout.active[a] = id;
                    break;
                }
            }
        }
    }
}
