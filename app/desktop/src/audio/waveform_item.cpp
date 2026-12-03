#include "waveform_item.hpp"
#include <QSGFlatColorMaterial>
#include <QSGGeometryNode>
#include <cmath>

namespace qcodex::desktop {
    AudioWaveformItem::AudioWaveformItem(QQuickItem *parent) : QQuickItem(parent) {
        setFlag(ItemHasContents, true);
    }
    void AudioWaveformItem::set_controller(QObject *value) {
        auto *next = qobject_cast<AudioController *>(value);
        if (audio_controller == next) {
            return;
        }
        if (audio_controller) {
            disconnect(audio_controller, nullptr, this, nullptr);
        }
        audio_controller = next;
        if (next) {
            connect(next, &AudioController::waveformChanged, this, &AudioWaveformItem::rebuild);
            connect(next, &QObject::destroyed, this, [this] {
                audio_controller = nullptr;
                rebuild();
            });
        }
        rebuild();
        emit controllerChanged();
    }
    void AudioWaveformItem::set_channel(int value) {
        if (value == selected_channel) {
            return;
        }
        selected_channel = value;
        rebuild();
        emit channelChanged();
    }
    void AudioWaveformItem::set_overview(bool value) {
        if (value == show_overview) {
            return;
        }
        show_overview = value;
        rebuild();
        emit overviewChanged();
    }
    void AudioWaveformItem::set_color(QColor value) {
        if (value == waveform_color) {
            return;
        }
        waveform_color = std::move(value);
        update();
        emit colorChanged();
    }
    void AudioWaveformItem::rebuild() {
        columns = audio_controller
            ? audio_controller->peaks(
                  selected_channel, show_overview, static_cast<std::size_t>((std::max)(0., std::ceil(width()))))
            : std::nullopt;
        update();
    }
    void AudioWaveformItem::geometryChange(const QRectF &next, const QRectF &previous) {
        QQuickItem::geometryChange(next, previous);
        if (next.size() != previous.size()) {
            rebuild();
        }
    }
    QSGNode *AudioWaveformItem::updatePaintNode(QSGNode *previous, UpdatePaintNodeData *) {
        if (!columns || columns->empty() || width() <= 0 || height() <= 0) {
            delete previous;
            return nullptr;
        }
        auto *node = static_cast<QSGGeometryNode *>(previous);
        const auto count = columns->size();
        if (!node) {
            node = new QSGGeometryNode;
            auto *geometry = new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), static_cast<int>(count * 6));
            geometry->setDrawingMode(QSGGeometry::DrawTriangles);
            node->setGeometry(geometry);
            node->setFlag(QSGNode::OwnsGeometry);
            node->setMaterial(new QSGFlatColorMaterial);
            node->setFlag(QSGNode::OwnsMaterial);
        }
        if (node->geometry()->vertexCount() != static_cast<int>(count * 6)) {
            node->geometry()->allocate(static_cast<int>(count * 6));
        }
        auto *points = node->geometry()->vertexDataAsPoint2D();
        const auto step = width() / count, half = (std::max)(step, .75) / 2;
        for (std::size_t n = 0; n < count; ++n) {
            const auto center = (n + .5) * step, left = center - half, right = center + half,
                       top = height() * (.5 - double((*columns)[n][1]) * .45),
                       bottom = (std::max)(top + .75, height() * (.5 - double((*columns)[n][0]) * .45));
            const float a = static_cast<float>(left), b = static_cast<float>(right), c = static_cast<float>(top),
                        d = static_cast<float>(bottom);
            auto *p = points + n * 6;
            p[0].set(a, c);
            p[1].set(b, c);
            p[2].set(a, d);
            p[3].set(a, d);
            p[4].set(b, c);
            p[5].set(b, d);
        }
        static_cast<QSGFlatColorMaterial *>(node->material())->setColor(waveform_color);
        node->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);
        return node;
    }
} // namespace qcodex::desktop
