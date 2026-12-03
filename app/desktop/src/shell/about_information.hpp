#pragma once
#include "localization/message.hpp"
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>
#include <vector>

namespace qcodex::desktop {
    // Presentation of the actual notices shipped alongside this executable.
    class AboutInformation : public QObject {
        Q_OBJECT
        QML_ELEMENT
        Q_PROPERTY(QVariantList components READ components CONSTANT)
    public:
        explicit AboutInformation(QObject *parent = nullptr);
        QVariantList components() const;
        Q_INVOKABLE QVariant notice(int component, int file) const;
        Q_INVOKABLE bool isDocument(int component, int file) const;
        Q_INVOKABLE void openFile(int component, int file) const;
        Q_INVOKABLE void openDirectory() const;
        Q_INVOKABLE void copyVersion() const;

    private:
        struct Component {
            UiText name;
            QString license;
            QStringList files;
        };
        QString filePath(int component, int file) const;
        QString directory;
        std::vector<Component> component_rows;
    };
}
