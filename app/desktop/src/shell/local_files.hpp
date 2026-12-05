#pragma once
#include <QDir>
#include <QFileInfo>
#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

namespace qcodex::desktop {
    // Read-only path adaptation for the shared, in-scene file picker.
    class LocalFiles : public QObject {
        Q_OBJECT
        QML_NAMED_ELEMENT(LocalFiles)
        QML_SINGLETON
    public:
        using QObject::QObject;
        Q_INVOKABLE QStringList driveRoots() const {
            QStringList roots;
            for (const auto &entry : QDir::drives()) {
                const auto path = QDir::fromNativeSeparators(entry.absoluteFilePath());
                if (path.size() == 3 && path[1] == u':' && path[2] == u'/') {
                    roots.push_back(QDir::toNativeSeparators(path));
                }
            }
            return roots;
        }
        Q_INVOKABLE QUrl url(const QString &path, const QUrl &folder) const {
            if (path.isEmpty()) {
                return {};
            }
            if (path.startsWith(QStringLiteral("file:"))) {
                return QUrl(path);
            }
            const auto normalized = QDir::fromNativeSeparators(path);
            return QUrl::fromLocalFile(QDir::isAbsolutePath(normalized)
                    ? normalized
                    : QDir(folder.toLocalFile()).absoluteFilePath(normalized));
        }
        Q_INVOKABLE QString path(const QUrl &value) const {
            return QDir::toNativeSeparators(value.toLocalFile());
        }
        Q_INVOKABLE QVariantMap information(const QUrl &value) const {
            if (!value.isLocalFile()) {
                return {{"exists", false}, {"file", false}, {"directory", false}, {"parentExists", false}};
            }
            const QFileInfo info(value.toLocalFile());
            return {{"exists", info.exists()},
                {"file", info.isFile()},
                {"directory", info.isDir()},
                {"parentExists", info.dir().exists()},
                {"parent", QUrl::fromLocalFile(info.absolutePath())}};
        }
    };
}
