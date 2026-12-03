#pragma once
#include "localization/message.hpp"
#include <qcodex/diagnostics/failure.hpp>
#include <qcodex/asset/references.hpp>
#include <QAbstractListModel>
#include <QString>

namespace qcodex::desktop {
    struct ReferenceRow {
        QString id, name, kind;
        UiText details;
        double x = 0, y = 0;
        std::size_t source = 0;
        bool unresolved = false, has_asset = false;
    };
    struct ReferenceView {
        asset::ReferenceGraph graph;
        std::vector<ReferenceRow> rows;
        QString title, path;
        UiText status;
        double width = 0, height = 0, root_x = 0, root_y = 0;
        int root_row = -1;
    };
    bool prepare_references(asset::ReferenceGraph,
        std::shared_ptr<const ReferenceView> &operation_output,
        diagnostics::Failure &operation_failure,
        std::stop_token);
    class ReferenceNodes final : public QAbstractListModel {
        Q_OBJECT
    public:
        enum Role {
            Id = Qt::UserRole + 1,
            Name,
            Kind,
            X,
            Y,
            Unresolved,
            HasAsset
        };
        explicit ReferenceNodes(QObject *parent = nullptr) : QAbstractListModel(parent) {}
        int rowCount(const QModelIndex &parent = {}) const override;
        QVariant data(const QModelIndex &, int) const override;
        QHash<int, QByteArray> roleNames() const override;
        void replace(std::shared_ptr<const ReferenceView>);

    private:
        std::shared_ptr<const ReferenceView> view;
    };
} // namespace qcodex::desktop
