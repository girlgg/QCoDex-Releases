#pragma once
#include "audio_controller.hpp"
#include <QColor>
#include <QPointer>
#include <QQuickItem>
#include <QtQml/qqmlregistration.h>

namespace qcodex::desktop {
    class AudioWaveformItem : public QQuickItem {
        Q_OBJECT
        QML_NAMED_ELEMENT(AudioWaveform)
        Q_PROPERTY(QObject *controller READ controller WRITE set_controller NOTIFY controllerChanged)
        Q_PROPERTY(int channel READ channel WRITE set_channel NOTIFY channelChanged)
        Q_PROPERTY(bool overview READ overview WRITE set_overview NOTIFY overviewChanged)
        Q_PROPERTY(QColor color READ color WRITE set_color NOTIFY colorChanged)
    public:
        explicit AudioWaveformItem(QQuickItem *parent = nullptr);
        QObject *controller() const {
            return this->audio_controller;
        }
        void set_controller(QObject *);
        int channel() const {
            return selected_channel;
        }
        void set_channel(int);
        bool overview() const {
            return show_overview;
        }
        void set_overview(bool);
        QColor color() const {
            return waveform_color;
        }
        void set_color(QColor);
    signals:
        void controllerChanged();
        void channelChanged();
        void overviewChanged();
        void colorChanged();

    protected:
        QSGNode *updatePaintNode(QSGNode *, UpdatePaintNodeData *) override;
        void geometryChange(const QRectF &, const QRectF &) override;

    private:
        void rebuild();
        QPointer<AudioController> audio_controller;
        int selected_channel = -1;
        bool show_overview = false;
        QColor waveform_color{"#80baff"};
        std::optional<audio::Envelope::Columns> columns;
    };
}
