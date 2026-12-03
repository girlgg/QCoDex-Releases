#include "localization/message.hpp"
// Environment resources are owned separately by the viewport background task.
#include "viewport_lighting.hpp"
#include <algorithm>
#include <cmath>

namespace qcodex::desktop {
    ViewportLighting::Rig ViewportLighting::make_rig(int preset) {
        return preview::default_lighting().rigs.at(preset);
    }

    ViewportLighting::ViewportLighting(QObject *parent) : QAbstractListModel(parent) {
        for (int n = 0; n < 7; ++n) {
            this->rigs[n] = make_rig(n);
        }
    }
    QVariant ViewportLighting::data(const QModelIndex &index, int role) const {
        if (!index.isValid() || index.row() < 0 || index.row() >= rowCount() || role != Qt::UserRole + 1) {
            return {};
        }
        return QString::fromStdString(this->rigs[selected_preset].lights[index.row()].name);
    }
    QVariantMap ViewportLighting::selected() const {
        const auto &lights = this->rigs[selected_preset].lights;
        if (selected_light < 0 || std::size_t(selected_light) >= lights.size()) {
            return {};
        }
        const auto &l = lights[selected_light];
        return {{"name", QString::fromStdString(l.name)},
            {"enabled", l.enabled},
            {"area", l.area},
            {"azimuth", l.azimuth},
            {"elevation", l.elevation},
            {"intensity", l.intensity},
            {"color", QColor::fromRgbF(l.color[0], l.color[1], l.color[2])},
            {"distance", l.distance},
            {"width", l.width},
            {"height", l.height}};
    }
    QVariantMap ViewportLighting::environment() const {
        const auto &r = this->rigs[selected_preset];
        return {{"enabled", r.environment}, {"angle", r.angle}, {"strength", r.strength}, {"background", r.background}};
    }
    void ViewportLighting::editEnvironment(const QString &field, const QVariant &value) {
        auto &r = this->rigs[selected_preset];
        if (field == "enabled") {
            r.environment = value.toBool();
        } else if (field == "background") {
            r.background = value.toBool();
        } else {
            bool ok = false;
            const auto v = value.toFloat(&ok);
            if (!ok || !std::isfinite(v)) {
                return;
            }
            if (field == "angle") {
                r.angle = std::clamp(v, -180.f, 180.f);
            } else if (field == "strength") {
                r.strength = std::clamp(v, 0.f, 10.f);
            } else {
                return;
            }
        }
        emit changed();
    }
    void ViewportLighting::set_preset(int value) {
        if (value < 0 || value >= 7 || selected_preset == value) {
            return;
        }
        beginResetModel();
        selected_preset = value;
        selected_light = 0;
        endResetModel();
        emit changed();
    }
    void ViewportLighting::set_selected_index(int value) {
        if (value < 0 || value >= rowCount() || selected_light == value) {
            return;
        }
        selected_light = value;
        emit changed();
    }
    void ViewportLighting::set_exposure(float value) {
        if (!std::isfinite(value)) {
            return;
        }
        value = std::clamp(value, -5.f, 5.f);
        if (this->rigs[selected_preset].exposure == value) {
            return;
        }
        this->rigs[selected_preset].exposure = value;
        emit changed();
    }
    void ViewportLighting::addLight(bool area) {
        auto &lights = this->rigs[selected_preset].lights;
        if (lights.size() >= preview::max_stored_lights || std::ranges::count_if(lights, [](const auto &light) {
            return light.enabled;
        }) >= render::max_scene_lights) {
            return;
        }
        const auto n = static_cast<int>(lights.size());
        beginInsertRows({}, n, n);
        Light light;
        light.area = area;
        light.name =
            localization::render(ui_message(area ? "light.softbox_number" : "light.sun_number", {n + 1}).value(), "en");
        lights.push_back(light);
        selected_light = n;
        endInsertRows();
        emit changed();
    }
    void ViewportLighting::removeLight() {
        auto &lights = this->rigs[selected_preset].lights;
        if (selected_light < 0 || std::size_t(selected_light) >= lights.size()) {
            return;
        }
        beginRemoveRows({}, selected_light, selected_light);
        lights.erase(lights.begin() + selected_light);
        selected_light = lights.empty() ? 0 : std::min(selected_light, static_cast<int>(lights.size() - 1));
        endRemoveRows();
        emit changed();
    }
    void ViewportLighting::resetPreset() {
        beginResetModel();
        this->rigs[selected_preset] = make_rig(selected_preset);
        selected_light = 0;
        endResetModel();
        emit changed();
    }
    void ViewportLighting::editLight(const QString &field, const QVariant &value) {
        auto &lights = this->rigs[selected_preset].lights;
        if (selected_light < 0 || std::size_t(selected_light) >= lights.size()) {
            return;
        }
        auto &l = lights[selected_light];
        if (field == "name") {
            auto text = value.toString();
            const auto points = text.toUcs4();
            if (points.size() > 80) {
                text = QString::fromUcs4(points.constData(), 80);
            }
            l.name = text.toStdString();
            emit dataChanged(index(selected_light), index(selected_light));
        } else if (field == "enabled") {
            if (value.toBool() && !l.enabled && std::ranges::count_if(lights, [](const auto &light) {
                return light.enabled;
            }) >= render::max_scene_lights) {
                return;
            }
            l.enabled = value.toBool();
        } else if (field == "area") {
            l.area = value.toBool();
        } else if (field == "color") {
            auto color = value.value<QColor>();
            if (!color.isValid()) {
                color = QColor(value.toString());
            }
            if (!color.isValid()) {
                return;
            }
            color = color.toRgb();
            l.color = {float(color.redF()), float(color.greenF()), float(color.blueF())};
        } else {
            bool ok = false;
            const auto number = value.toFloat(&ok);
            if (!ok || !std::isfinite(number)) {
                return;
            }
            if (field == "azimuth") {
                l.azimuth = std::clamp(number, -180.f, 180.f);
            } else if (field == "elevation") {
                l.elevation = std::clamp(number, -90.f, 90.f);
            } else if (field == "intensity") {
                l.intensity = std::clamp(number, 0.f, 30.f);
            } else if (field == "distance") {
                l.distance = std::clamp(number, 1.2f, 10.f);
            } else if (field == "width") {
                l.width = std::clamp(number, .1f, 10.f);
            } else if (field == "height") {
                l.height = std::clamp(number, .1f, 10.f);
            } else {
                return;
            }
        }
        emit changed();
    }
    render::SceneLighting ViewportLighting::snapshot(bool y_up) const {
        render::SceneLighting out;
        diagnostics::Failure failure;
        if (!preview::prepare_lighting(rigs[selected_preset], y_up, out, failure)) {
            qFatal("Invalid viewport lighting");
        }
        return out;
    }
    preview::LightingOptions ViewportLighting::settings() const {
        return {rigs, selected_preset};
    }
    void ViewportLighting::restore_settings(const preview::LightingOptions &value) {
        beginResetModel();
        rigs = value.rigs;
        selected_preset = value.preset;
        selected_light = 0;
        endResetModel();
        emit changed();
    }
}
