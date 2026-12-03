#pragma once
#include "localization/message.hpp"
#include <qcodex/catalog/contracts.hpp>
#include <QAbstractListModel>
#include <map>
#include <set>

namespace qcodex::desktop {
    class AssetModel final : public QAbstractListModel {
        Q_OBJECT
    public:
        enum Role {
            Name = Qt::UserRole + 1,
            TypeName,
            SourceName,
            State,
            AssetId,
            NativeKey,
            TextAvailable,
            Checked,
            InternalName,
            ChineseName,
            EnglishName,
            ChineseNameError,
            EnglishNameError
        };
        explicit AssetModel(QObject *parent = nullptr) : QAbstractListModel(parent) {}
        int rowCount(const QModelIndex &parent = {}) const override;
        QVariant data(const QModelIndex &, int role) const override;
        QHash<int, QByteArray> roleNames() const override;
        void set_type_labels(std::map<std::string, UiText>);
        UiText type_label(const catalog::CatalogEntry &) const;
        void replace(std::vector<catalog::CatalogEntry>);
        const catalog::CatalogEntry *entry(int) const;
        void append(std::vector<catalog::CatalogEntry>);
        void set_checked(int, bool);
        void check_page();
        void clear_checks();
        bool is_checked(int row) const;
        bool page_checked() const;
        void select_rows(int row, int anchor, bool range, bool toggle, bool context);
        const auto &checked_ids() const {
            return checked;
        }
    signals:
        void checksChanged();

    private:
        std::vector<catalog::CatalogEntry> rows;
        std::map<std::string, UiText> type_labels;
        std::set<std::string> checked;
    };
}
