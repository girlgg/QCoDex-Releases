#pragma once
#include <QImage>
#include <QQuickImageProvider>
#include <QQuickItem>
#include <QUrl>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include <memory>
#include <mutex>

namespace qcodex::desktop {
    /** @brief 原始格式明确声明的可读名称与 RGBA 通道位；未知格式不推测通道。 */
    QVariantMap image_display_info(std::uint32_t format);

    /**
     * @brief 保留内存显示图像的纹理节点；通道切换只重建显示副本，平移缩放只更新节点矩形。
     * @note GUI 线程设置属性，纹理创建与销毁在 Qt 场景图拥有线程；不读取原始资产。
     */
    class PreviewImageItem : public QQuickItem {
        Q_OBJECT
        QML_NAMED_ELEMENT(PreviewImage)
        Q_PROPERTY(QUrl source READ source WRITE set_source NOTIFY sourceChanged)
        Q_PROPERTY(int channels READ channels WRITE set_channels NOTIFY channelsChanged)
        Q_PROPERTY(QSize pixelSize READ pixel_size NOTIFY sourceChanged)
    public:
        explicit PreviewImageItem(QQuickItem *parent = nullptr);
        QUrl source() const {
            return image_source;
        }
        void set_source(const QUrl &);
        int channels() const {
            return channel_mask;
        }
        void set_channels(int);
        QSize pixel_size() const {
            return original.size();
        }
    signals:
        void sourceChanged();
        void channelsChanged();

    protected:
        QSGNode *updatePaintNode(QSGNode *, UpdatePaintNodeData *) override;

    private:
        void prepare_display();
        QUrl image_source;
        QImage original, display;
        int channel_mask = 15;
        bool texture_dirty = true;
    };
    class ImageStore final {
    public:
        QString publish(QImage);
        void clear();
        QImage image(const QString &) const;

    private:
        mutable std::mutex mutex;
        QImage stored_image;
        quint64 revision = 0;
    };
    class AssetImageProvider final : public QQuickImageProvider {
    public:
        explicit AssetImageProvider(std::shared_ptr<ImageStore> store)
            : QQuickImageProvider(Image), store(std::move(store)) {}
        QImage requestImage(const QString &, QSize *, const QSize &) override;

    private:
        std::shared_ptr<ImageStore> store;
    };
}
