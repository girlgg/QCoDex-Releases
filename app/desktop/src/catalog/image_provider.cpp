#include "image_provider.hpp"
#include <stdexcept>
#include <QQuickWindow>
#include <QQmlEngine>
#include <QSGSimpleTextureNode>
#include <bit>
namespace qcodex::desktop {
    QVariantMap image_display_info(std::uint32_t format) {
        struct Format {
            std::uint32_t id;
            const char *name;
            int channels;
        };
        // DXGI_FORMAT 的分量声明，和像素解码保持原始格式身份。
        static constexpr Format formats[] = {{2, "RGBA32 Float", 15},
            {3, "RGBA32 UInt", 15},
            {4, "RGBA32 SInt", 15},
            {6, "RGB32 Float", 7},
            {7, "RGB32 UInt", 7},
            {8, "RGB32 SInt", 7},
            {10, "RGBA16 Float", 15},
            {11, "RGBA16 UNorm", 15},
            {12, "RGBA16 UInt", 15},
            {13, "RGBA16 SNorm", 15},
            {14, "RGBA16 SInt", 15},
            {16, "RG32 Float", 3},
            {17, "RG32 UInt", 3},
            {18, "RG32 SInt", 3},
            {24, "RGB10 A2 UNorm", 15},
            {25, "RGB10 A2 UInt", 15},
            {26, "RGB11 Float", 7},
            {28, "RGBA8 UNorm", 15},
            {29, "RGBA8 sRGB", 15},
            {30, "RGBA8 UInt", 15},
            {31, "RGBA8 SNorm", 15},
            {32, "RGBA8 SInt", 15},
            {34, "RG16 Float", 3},
            {35, "RG16 UNorm", 3},
            {36, "RG16 UInt", 3},
            {37, "RG16 SNorm", 3},
            {38, "RG16 SInt", 3},
            {41, "R32 Float", 1},
            {42, "R32 UInt", 1},
            {43, "R32 SInt", 1},
            {49, "RG8 UNorm", 3},
            {50, "RG8 UInt", 3},
            {51, "RG8 SNorm", 3},
            {52, "RG8 SInt", 3},
            {54, "R16 Float", 1},
            {56, "R16 UNorm", 1},
            {57, "R16 UInt", 1},
            {58, "R16 SNorm", 1},
            {59, "R16 SInt", 1},
            {61, "R8 UNorm", 1},
            {62, "R8 UInt", 1},
            {63, "R8 SNorm", 1},
            {64, "R8 SInt", 1},
            {65, "A8 UNorm", 8},
            {67, "RGB9 Shared exponent", 7},
            {71, "BC1 UNorm", 15},
            {72, "BC1 sRGB", 15},
            {74, "BC2 UNorm", 15},
            {75, "BC2 sRGB", 15},
            {77, "BC3 UNorm", 15},
            {78, "BC3 sRGB", 15},
            {80, "BC4 UNorm", 1},
            {81, "BC4 SNorm", 1},
            {83, "BC5 UNorm", 3},
            {84, "BC5 SNorm", 3},
            {85, "BGR565 UNorm", 7},
            {86, "BGRA5551 UNorm", 15},
            {87, "BGRA8 UNorm", 15},
            {88, "BGRX8 UNorm", 7},
            {91, "BGRA8 sRGB", 15},
            {93, "BGRX8 sRGB", 7},
            {95, "BC6H UFloat", 7},
            {96, "BC6H SFloat", 7},
            {98, "BC7 UNorm", 15},
            {99, "BC7 sRGB", 15},
            {115, "BGRA4444 UNorm", 15}};
        for (const auto &value : formats) {
            if (value.id == format) {
                return {{"formatName", value.name}, {"channels", value.channels}};
            }
        }
        return {{"formatName", QString{}}, {"channels", 0}};
    }
    PreviewImageItem::PreviewImageItem(QQuickItem *parent) : QQuickItem(parent) {
        setFlag(ItemHasContents, true);
    }
    void PreviewImageItem::set_source(const QUrl &source) {
        if (image_source == source) {
            return;
        }
        QImage next;
        if (source.scheme() == "data") {
            const auto encoded = source.toString().toLatin1();
            next.loadFromData(QByteArray::fromBase64(encoded.mid(encoded.indexOf(',') + 1)), "PNG");
        } else if (source.scheme() == "image") {
            if (auto *engine = qmlEngine(this)) {
                auto *provider = dynamic_cast<QQuickImageProvider *>(engine->imageProvider(source.host()));
                if (provider) {
                    next = provider->requestImage(source.path().mid(1), nullptr, {});
                }
            }
        }
        if (!source.isEmpty() && next.isNull()) {
            return;
        }
        image_source = source;
        original = std::move(next);
        prepare_display();
        emit sourceChanged();
    }
    void PreviewImageItem::set_channels(int value) {
        value &= 15;
        if (channel_mask == value) {
            return;
        }
        channel_mask = value;
        prepare_display();
        emit channelsChanged();
    }
    void PreviewImageItem::prepare_display() {
        display = original.convertToFormat(QImage::Format_RGBA8888);
        const auto colors = channel_mask & 7;
        const bool single = std::popcount(static_cast<unsigned>(colors)) == 1;
        for (int y = 0; y < display.height(); ++y) {
            auto *pixels = display.scanLine(y);
            for (int x = 0; x < display.width(); ++x) {
                auto *pixel = pixels + x * 4;
                if (!colors && (channel_mask & 8)) {
                    pixel[0] = pixel[1] = pixel[2] = pixel[3];
                    pixel[3] = 255;
                } else if (single) {
                    const auto value = pixel[colors == 1 ? 0 : colors == 2 ? 1 : 2];
                    pixel[0] = pixel[1] = pixel[2] = value;
                    pixel[3] = 255;
                } else {
                    for (int n = 0; n < 3; ++n) {
                        if (!(channel_mask & (1 << n))) {
                            pixel[n] = 0;
                        }
                    }
                    if (!(channel_mask & 8)) {
                        pixel[3] = 255;
                    }
                }
            }
        }
        texture_dirty = true;
        update();
    }
    QSGNode *PreviewImageItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *) {
        auto *node = static_cast<QSGSimpleTextureNode *>(old);
        if (display.isNull() || channel_mask == 0) {
            delete node;
            return nullptr;
        }
        if (!node) {
            node = new QSGSimpleTextureNode;
            node->setOwnsTexture(true);
            texture_dirty = true;
        }
        if (texture_dirty) {
            auto *texture = window()->createTextureFromImage(display);
            node->setTexture(texture);
            texture_dirty = false;
        }
        node->setFiltering(QSGTexture::Linear);
        node->setRect(boundingRect());
        return node;
    }

    QString ImageStore::publish(QImage image) {
        const std::lock_guard lock(mutex);
        stored_image = std::move(image);
        return QStringLiteral("image://asset-preview/%1").arg(++revision);
    }
    void ImageStore::clear() {
        const std::lock_guard lock(mutex);
        stored_image = {};
        ++revision;
    }
    QImage ImageStore::image(const QString &id) const {
        const std::lock_guard lock(mutex);
        return id == QString::number(revision) ? stored_image : QImage{};
    }
    QImage AssetImageProvider::requestImage(const QString &id, QSize *size, const QSize &requested) {
        auto image = store->image(id);
        if (size) {
            *size = image.size();
        }
        if (!image.isNull() && requested.isValid() &&
            (requested.width() < image.width() || requested.height() < image.height())) {
            image = image.scaled(requested, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        return image;
    }
}
