#pragma once

#include <qcodex/sources/reader_registry.hpp>
#include <QAbstractListModel>
#include <QVariantMap>

namespace qcodex::desktop {

    class ProviderModel final : public QAbstractListModel {
        Q_OBJECT
    public:
        enum Role {
            IdRole = Qt::UserRole + 1,
            TitleRole,
            StatusRole,
            DetailRole,
            FormatCountRole,
        };
        ProviderModel(const sources::ReaderRegistry &registry, QObject *parent = nullptr);

        int rowCount(const QModelIndex &parent = {}) const override;
        QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
        QHash<int, QByteArray> roleNames() const override;
        Q_INVOKABLE QVariantMap details(int row) const;
        [[nodiscard]] const source::ProviderDescriptor *descriptor(int row) const;

    private:
        const sources::ReaderRegistry &registry;
    };

} // namespace qcodex::desktop
