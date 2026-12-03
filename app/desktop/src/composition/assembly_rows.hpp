#pragma once
#include <QAbstractListModel>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>
namespace qcodex::desktop {
    class AssemblyRows : public QAbstractListModel {
        Q_OBJECT
        QML_ELEMENT
        Q_PROPERTY(QVariantList rows READ rows WRITE set_rows NOTIFY rowsChanged)
    public:
        explicit AssemblyRows(QObject *parent = nullptr) : QAbstractListModel(parent) {}
        int rowCount(const QModelIndex &parent = {}) const override {
            return parent.isValid() ? 0 : row_data.size();
        }
        QVariant data(const QModelIndex &index, int role) const override {
            return index.isValid() && index.row() >= 0 && index.row() < row_data.size() &&
                    (role == Qt::UserRole + 1 || role == Qt::DisplayRole)
                ? row_data[index.row()]
                : QVariant{};
        }
        QHash<int, QByteArray> roleNames() const override {
            return {{Qt::UserRole + 1, "modelData"}};
        }
        QVariantList rows() const {
            return row_data;
        }
        void set_rows(QVariantList);
        Q_INVOKABLE int indexOf(const QString &id) const;
        Q_INVOKABLE QString idAt(int row) const {
            return row >= 0 && row < row_data.size() ? row_data[row].toMap().value("id").toString() : QString{};
        }
    signals:
        void updating();
        void updated();
        void rowsChanged();

    private:
        QVariantList row_data;
    };
}
