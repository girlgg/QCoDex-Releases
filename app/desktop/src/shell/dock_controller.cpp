#include "localization/message.hpp"
#include <qcodex/localization/message.hpp>
#include "dock_controller.hpp"
#include <algorithm>
#include <cmath>
#include <climits>
#include <numeric>
#include <tuple>

namespace qcodex::desktop {
    namespace {
        const std::array<UiText, DockController::panel_count> titles = {
            qcodex::desktop::ui_message("ui.Main.asset_browser"),
            qcodex::desktop::ui_message("message.dock-controller.render_preview"),
            qcodex::desktop::ui_message("ui.Main.material_preview"),
            qcodex::desktop::ui_message("ui.Main.texture_preview"),
            qcodex::desktop::ui_message("ui.Main.animation"),
            qcodex::desktop::ui_message("ui.Main.material_programs"),
            qcodex::desktop::ui_message("ui.Main.settings_2"),
            qcodex::desktop::ui_message("ui.AssetPane.map"),
            qcodex::desktop::ui_message("ui.AudioPane.audio"),
            qcodex::desktop::ui_message("message.dock-controller.preview_settings_content"),
            qcodex::desktop::ui_message("ui.DataPreview.original_title")};
        int canonical(int id) {
            return id == 4 || id == 7 ? 1 : id;
        }
        bool panel(int id) {
            return id >= 0 && id < DockController::panel_count;
        }
        bool area(int id) {
            return id >= 0 && id < DockController::area_count;
        }
        QVariantMap rect(const QRectF &r) {
            return {{"x", r.x()}, {"y", r.y()}, {"width", r.width()}, {"height", r.height()}};
        }

    }
    bool DockController::validate(const settings::DockOptions &value, diagnostics::Failure &failure) {
        const auto stored_panels = value.panels.size();
        if ((stored_panels != panel_count && stored_panels != panel_count - 1) ||
            value.floating.size() != stored_panels ||
            value.active.size() != area_count) {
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
    DockController::Layout DockController::defaults() {
        Layout value;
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
    DockController::DockController(settings::Repository &repository, jobs::Executor &executor, QObject *parent)
        : QObject(parent), layout(defaults()), persistence(repository, executor, [this] {
              return snapshot();
          }) {
        std::iota(this->layers.begin(), this->layers.end(), 4);
        if (repository.initial().dock) {
            this->layout = *repository.initial().dock;
            if (layout.panels.size() == panel_count - 1) {
                const auto initial = defaults();
                layout.panels.push_back(initial.panels.back());
                layout.floating.push_back(initial.floating.back());
            }
        }
        // Keep stored panel IDs and unrelated geometry. Retired render panels are
        // aliases of the one viewport; their documents have independent owners.
        if (this->layout.panels[4].visible || this->layout.panels[7].visible) {
            const auto preferred = this->layout.focused == 4 || this->layout.focused == 7 ? this->layout.focused : 1;
            if (preferred != 1) {
                this->layout.panels[1] = this->layout.panels[preferred];
                this->layout.floating[1] = this->layout.floating[preferred];
            }
            this->layout.panels[1].visible = true;
        }
        this->layout.panels[4].visible = this->layout.panels[7].visible = false;
        this->layout.focused = canonical(this->layout.focused);
        for (auto &active : this->layout.active) {
            if (active == 4 || active == 7) {
                active = 1;
            }
        }
        for (int a = 0; a < area_count; ++a) {
            normalize(a);
        }
        connect(&persistence, &ConfigurationSave::stateChanged, this, [this] {
            error_text = persistence.error();
            emit saveChanged();
        });
    }
    DockController::~DockController() {
        flush();
    }
    int DockController::count(int a) const {
        return static_cast<int>(std::ranges::count_if(this->layout.panels, [a](const auto &p) {
            return p.visible && p.area == a;
        }));
    }
    void DockController::normalize(int a) {
        std::vector<int> ids;
        for (int id = 0; id < panel_count; ++id) {
            if (this->layout.panels[id].area == a) {
                ids.push_back(id);
            }
        }
        std::ranges::sort(ids, [this](int left, int right) {
            return std::tie(this->layout.panels[left].order, left) < std::tie(this->layout.panels[right].order, right);
        });
        for (std::size_t i = 0; i < ids.size(); ++i) {
            this->layout.panels[ids[i]].order = static_cast<int>(i);
        }
        const int active = this->layout.active[a];
        if (!panel(active) || !this->layout.panels[active].visible || this->layout.panels[active].area != a) {
            this->layout.active[a] = -1;
            for (auto id : ids) {
                if (this->layout.panels[id].visible) {
                    this->layout.active[a] = id;
                    break;
                }
            }
        }
    }
    QVariantMap DockController::state() const {
        QVariantList panels, active, counts, floating, layers;
        for (int id = 0; id < panel_count; ++id) {
            const auto &p = this->layout.panels[id];
            panels.push_back(QVariantMap{{"id", id},
                {"title", id == 7 && !map_title.isEmpty() ? map_title : titles[id]},
                {"area", p.area},
                {"order", p.order},
                {"visible", p.visible}});
            const auto &g = this->layout.floating[id];
            floating.push_back(rect({g.x, g.y, g.width, g.height}));
        }
        for (int a = 0; a < area_count; ++a) {
            active.push_back(this->layout.active[a]);
            counts.push_back(count(a));
        }
        for (int a : this->layers) {
            layers.push_back(a);
        }
        return {{"panels", panels},
            {"active", active},
            {"counts", counts},
            {"floating", floating},
            {"layers", layers},
            {"left", this->layout.left},
            {"right", this->layout.right},
            {"bottom", this->layout.bottom},
            {"focused", this->layout.focused}};
    }
    void DockController::set_map_title(QString value) {
        if (map_title == value) {
            return;
        }
        map_title = std::move(value);
        emit changed();
    }
    bool DockController::focus(int id) {
        bool changed = this->layout.focused != id;
        this->layout.focused = id;
        const auto a = this->layout.panels[id].area;
        if (a >= 4 && this->layers.back() != a) {
            const auto found = std::ranges::find(this->layers, a);
            std::rotate(found, found + 1, this->layers.end());
            changed = true;
        }
        return changed;
    }
    void DockController::mark(bool save) {
        persistence.changed(save);
        emit changed();
    }
    void DockController::showPanel(int id) {
        if (!panel(id)) {
            return;
        }
        const auto requested = id;
        id = canonical(id);
        auto &p = this->layout.panels[id];
        const bool changed = !p.visible || this->layout.active[p.area] != id;
        p.visible = true;
        this->layout.active[p.area] = id;
        const bool focused = focus(id);
        if (changed || focused) {
            mark();
        }
        if (requested != id) {
            emit renderRequested(requested);
        }
    }
    void DockController::focusPanel(int id) {
        id = canonical(id);
        if (panel(id) && this->layout.panels[id].visible && focus(id)) {
            mark();
        }
    }
    void DockController::hidePanel(int id) {
        id = canonical(id);
        if (!panel(id) || !this->layout.panels[id].visible) {
            return;
        }
        auto &p = this->layout.panels[id];
        const auto a = p.area;
        p.visible = false;
        if (this->layout.active[a] == id && panel(this->layout.focused)) {
            const auto &preferred = this->layout.panels[this->layout.focused];
            if (preferred.visible && preferred.area == a) {
                this->layout.active[a] = this->layout.focused;
            }
        }
        normalize(a);
        if (this->layout.focused == id) {
            if (this->layout.active[a] >= 0) {
                focus(this->layout.active[a]);
            } else {
                this->layout.focused = 1;
            }
        }
        mark();
    }
    void DockController::movePanel(int id, int a, int order) {
        id = canonical(id);
        if (!panel(id) || !area(a)) {
            return;
        }
        const auto before = snapshot();
        const auto old = this->layout.panels[id].area;
        std::vector<int> ids;
        for (int i = 0; i < panel_count; ++i) {
            if (i != id && this->layout.panels[i].area == a) {
                ids.push_back(i);
            }
        }
        std::ranges::sort(ids, [this](int left, int right) {
            return std::tie(this->layout.panels[left].order, left) < std::tie(this->layout.panels[right].order, right);
        });
        auto at = ids.end();
        int visible = 0;
        for (auto it = ids.begin(); it != ids.end(); ++it) {
            if (this->layout.panels[*it].visible && visible++ == std::max(0, order)) {
                at = it;
                break;
            }
        }
        ids.insert(at, id);
        this->layout.panels[id].area = a;
        this->layout.panels[id].visible = true;
        for (std::size_t i = 0; i < ids.size(); ++i) {
            this->layout.panels[ids[i]].order = static_cast<int>(i);
        }
        this->layout.active[a] = id;
        normalize(old);
        normalize(a);
        const bool raised = focus(id);
        if (before != snapshot() || raised) {
            mark();
        }
    }
    void DockController::floatPanel(int id) {
        id = canonical(id);
        if (panel(id)) {
            movePanel(id, 4 + id, count(4 + id));
        }
    }
    void DockController::reset() {
        cancelDrag();
        this->layout = defaults();
        std::iota(this->layers.begin(), this->layers.end(), 4);
        for (int a = 0; a < area_count; ++a) {
            normalize(a);
        }
        mark();
    }
    QRectF DockController::rectangle(int a, double width, double height) const {
        width = std::max(0., width);
        height = std::max(0., height);
        if (a >= 4 && area(a)) {
            const auto &g = this->layout.floating[a - 4];
            const double w = std::min(g.width, std::max(320., width)), h = std::min(g.height, std::max(300., height));
            return {std::clamp(g.x, 0., std::max(0., width - w)), std::clamp(g.y, 0., std::max(0., height - h)), w, h};
        }
        const double left = count(0) ? std::min(this->layout.left, std::max(240., width * .32)) + 5 : 0,
                     right = count(1) ? std::min(this->layout.right, std::max(320., (width - left) * .5)) + 5 : 0,
                     bottom = count(2) ? std::clamp(this->layout.bottom, 220., std::max(220., height * .5)) + 5 : 0;
        if (a == 0) {
            return {0, 0, std::max(0., left - 5), height};
        }
        if (a == 1) {
            return {width - right + 5, 0, std::max(0., right - 5), height};
        }
        if (a == 2) {
            return {left, height - bottom + 5, std::max(0., width - left - right), std::max(0., bottom - 5)};
        }
        if (a == 3) {
            return {left, 0, std::max(0., width - left - right), std::max(0., height - bottom)};
        }
        return {};
    }
    QVariantMap DockController::bounds(int a, double width, double height) const {
        return rect(rectangle(a, width, height));
    }
    void DockController::resizeSplit(int a, double size, bool commit) {
        if (!std::isfinite(size) || a < 0 || a > 2) {
            return;
        }
        auto &value = a == 0 ? this->layout.left : a == 1 ? this->layout.right : this->layout.bottom;
        size = std::clamp(size, a == 0 ? 240. : a == 1 ? 320. : 220., 4096.);
        if (value != size) {
            value = size;
            mark(commit);
        } else if (commit) {
            save();
        }
    }
    void DockController::setFloating(int a, double x, double y, double width, double height, bool commit) {
        if (a < 4 || !area(a) || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(width) ||
            !std::isfinite(height)) {
            return;
        }
        Geometry g{std::clamp(x, 0., 8192.),
            std::clamp(y, 0., 8192.),
            std::clamp(width, 320., 4096.),
            std::clamp(height, 300., 4096.)};
        auto &old = this->layout.floating[a - 4];
        if (std::tie(g.x, g.y, g.width, g.height) != std::tie(old.x, old.y, old.width, old.height)) {
            old = g;
            mark(commit);
        } else if (commit) {
            save();
        }
    }
    void DockController::drag(int id, double x, double y, double width, double height) {
        id = canonical(id);
        if (!panel(id) || !this->layout.panels[id].visible || !std::isfinite(x) || !std::isfinite(y)) {
            return;
        }
        dragged_panel_id = id;
        drop_area = -1;
        drop_order = 0;
        if (x >= 0 && y >= 0 && x <= width && y <= height) {
            for (auto it = this->layers.rbegin(); it != this->layers.rend(); ++it) {
                const auto a = *it;
                if (!count(a) || (this->layout.active[a] == id && count(a) == 1)) {
                    continue;
                }
                if (rectangle(a, width, height).contains(x, y)) {
                    drop_area = a;
                    break;
                }
            }
            if (drop_area < 0) {
                const auto left = count(0) ? rectangle(0, width, height).width() + 5 : 100.,
                           right = count(1) ? rectangle(1, width, height).width() + 5 : 100.,
                           bottom = count(2) ? rectangle(2, width, height).height() + 5 : 100.;
                drop_area = x < left ? 0 : x > width - right ? 1 : y > height - bottom ? 2 : 3;
            }
            drop_order = count(drop_area);
            const auto g = rectangle(drop_area, width, height);
            if (count(drop_area) && y <= g.y() + 32) {
                const double tab =
                    std::max(1., std::min(150., (g.width() - (drop_area >= 4 ? 62 : 28)) / count(drop_area)));
                drop_order = std::clamp(static_cast<int>(std::floor((x - g.x()) / tab)), 0, count(drop_area));
            }
        }
        emit dragChanged();
    }
    void DockController::finishDrag() {
        const auto id = dragged_panel_id, a = drop_area, order = drop_order;
        cancelDrag();
        if (panel(id) && area(a)) {
            movePanel(id, a, order);
        }
    }
    void DockController::cancelDrag() {
        if (dragged_panel_id == -1 && drop_area == -1) {
            return;
        }
        dragged_panel_id = drop_area = -1;
        drop_order = 0;
        emit dragChanged();
    }
    void DockController::save() {
        persistence.schedule();
    }
    void DockController::retry() {
        persistence.retry();
    }
    bool DockController::flush() {
        cancelDrag();
        return persistence.flush();
    }
}
