#pragma once
#include "localization/message.hpp"
#include <qcodex/settings/repository.hpp>
#include <qcodex/jobs/executor.hpp>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include "configuration_save.hpp"
#include <QVariantMap>
#include <array>
#include <vector>

namespace qcodex::desktop {
    /// @brief 桌面面板身份、默认布局、交互与几何所有者；布局变化不重建文档或 GPU 资源。
    class DockController final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QVariantMap state READ state NOTIFY changed)
        Q_PROPERTY(QVariant error READ error NOTIFY saveChanged)
        Q_PROPERTY(int dragId READ drag_id NOTIFY dragChanged)
        Q_PROPERTY(int targetArea READ target_area NOTIFY dragChanged)
        Q_PROPERTY(int targetOrder READ target_order NOTIFY dragChanged)
    public:
        static constexpr int panel_count = 11, area_count = 14;
        /// @brief 核验当前桌面拥有的面板与区域身份；须在构造控制器前调用。
        static bool validate(const settings::DockOptions &, diagnostics::Failure &);
        DockController(settings::Repository &, jobs::Executor &, QObject *parent = nullptr);
        ~DockController() override;
        QVariantMap state() const;
        UiText error() const {
            return error_text;
        }
        int drag_id() const {
            return dragged_panel_id;
        }
        int target_area() const {
            return drop_area;
        }
        int target_order() const {
            return drop_order;
        }
        void set_map_title(QString);
        Q_INVOKABLE void showPanel(int);
        Q_INVOKABLE void hidePanel(int);
        Q_INVOKABLE void focusPanel(int);
        Q_INVOKABLE void movePanel(int id, int area, int order);
        Q_INVOKABLE void floatPanel(int);
        Q_INVOKABLE void reset();
        Q_INVOKABLE QVariantMap bounds(int area, double width, double height) const;
        Q_INVOKABLE void resizeSplit(int area, double size, bool commit = false);
        Q_INVOKABLE void setFloating(int area, double x, double y, double width, double height, bool commit = false);
        Q_INVOKABLE void save();
        Q_INVOKABLE void retry();
        Q_INVOKABLE bool flush();
        Q_INVOKABLE void drag(int id, double x, double y, double width, double height);
        Q_INVOKABLE void finishDrag();
        Q_INVOKABLE void cancelDrag();
    signals:
        void changed();
        void saveChanged();
        void dragChanged();
        void renderRequested(int previousPanel);

    private:
        using Panel = settings::DockPanel;
        using Geometry = settings::DockGeometry;
        using Layout = settings::DockOptions;
        static Layout defaults();
        Layout snapshot() const {
            return layout;
        }
        QRectF rectangle(int, double, double) const;
        int count(int) const;
        void normalize(int);
        bool focus(int);
        void mark(bool save = true);
        Layout layout;
        std::array<int, panel_count> layers{};
        QString map_title;
        UiText error_text;
        ConfigurationSave persistence;
        int dragged_panel_id = -1, drop_area = -1, drop_order = 0;
    };
}
