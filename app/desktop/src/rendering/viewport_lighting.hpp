#pragma once
#include "localization/message.hpp"
#include <qcodex/render/scene_data.hpp>
#include <QAbstractListModel>
#include <QColor>
#include <QVariantMap>
#include <qcodex/preview/lighting.hpp>

namespace qcodex::desktop {
    /// @brief Preview 照明值的 Qt 展示与编辑适配，不拥有独立灯光公式或默认预设。
    class ViewportLighting final : public QAbstractListModel {
        Q_OBJECT
        Q_PROPERTY(QVariantList presets READ presets CONSTANT)
        Q_PROPERTY(int preset READ preset WRITE set_preset NOTIFY changed)
        Q_PROPERTY(int selectedIndex READ selected_index WRITE set_selected_index NOTIFY changed)
        Q_PROPERTY(QVariantMap selected READ selected NOTIFY changed)
        Q_PROPERTY(float exposure READ exposure WRITE set_exposure NOTIFY changed)
        Q_PROPERTY(QVariantMap environment READ environment NOTIFY changed)
    public:
        explicit ViewportLighting(QObject *parent = nullptr);
        int rowCount(const QModelIndex &parent = {}) const override {
            return parent.isValid() ? 0 : static_cast<int>(rigs[selected_preset].lights.size());
        }
        QVariant data(const QModelIndex &, int role) const override;
        QHash<int, QByteArray> roleNames() const override {
            return {{Qt::UserRole + 1, "name"}};
        }
        UiTextList presets() const {
            return {ui_message("light.sun"),
                ui_message("light.studio"),
                ui_message("light.softbox"),
                ui_message("light.rim_preset"),
                ui_message("light.outdoor"),
                ui_message("light.neutral"),
                ui_message("light.hdri")};
        }
        int preset() const {
            return selected_preset;
        }
        int selected_index() const {
            return selected_light;
        }
        QVariantMap selected() const;
        QVariantMap environment() const;
        bool environment_enabled() const {
            return rigs[selected_preset].environment;
        }
        float exposure() const {
            return rigs[selected_preset].exposure;
        }
        void set_preset(int);
        void set_selected_index(int);
        void set_exposure(float);
        /// @brief 从已校验且受编辑容量约束的当前 rig 生成帧灯光；共享 Preview 数学转换。
        render::SceneLighting snapshot(bool y_up) const;
        preview::LightingOptions settings() const;
        /// @brief 恢复已由 Preview::validate_lighting 校验的完整值，不量化存储颜色。
        void restore_settings(const preview::LightingOptions &);
        Q_INVOKABLE void addLight(bool area);
        Q_INVOKABLE void removeLight();
        Q_INVOKABLE void editLight(const QString &field, const QVariant &value);
        Q_INVOKABLE void resetPreset();
        Q_INVOKABLE void editEnvironment(const QString &, const QVariant &);
    signals:
        void changed();

    private:
        using Light = preview::LightOptions;
        using Rig = preview::RigOptions;
        static Rig make_rig(int);
        std::array<Rig, 7> rigs;
        int selected_preset = 0, selected_light = 0;
    };
}
