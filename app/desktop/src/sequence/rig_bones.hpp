#pragma once
#include "preview/name_updater.hpp"
#include <qcodex/sequence/scene.hpp>
#include <QAbstractListModel>
#include <map>

namespace qcodex::desktop {
    class RigBones final : public QAbstractListModel {
        Q_OBJECT
        Q_PROPERTY(int count READ count NOTIFY changed)
    public:
        enum Role {
            Identifier = Qt::UserRole + 1,
            Label,
            Selected,
            Usable
        };
        explicit RigBones(QObject *parent = nullptr) : QAbstractListModel(parent) {}
        int rowCount(const QModelIndex &parent = {}) const override {
            return parent.isValid() ? 0 : static_cast<int>(visible.size());
        }
        int count() const {
            return rowCount();
        }
        QVariant data(const QModelIndex &, int) const override;
        QHash<int, QByteArray> roleNames() const override;
        void publish(std::shared_ptr<const sequence::Scene>,
            std::uint64_t object,
            std::string_view scope,
            bool mask,
            const std::optional<std::vector<std::string>> &mask_ids = {},
            const std::optional<sequence::Mount> &mount = {},
            bool whole_object = false);
        void publish_names(std::shared_ptr<const PreviewNames>);
        bool contains(std::string_view identifier, bool require_usable = true) const;
        std::vector<std::string> identifiers() const;
        Q_INVOKABLE void search(const QString &);
    signals:
        void changed();

    private:
        struct Row {
            std::uint32_t bone = 0, source_bone = 0;
            const asset::SourceModel *source = nullptr;
            bool selected = false, usable = true;
        };
        QString label(const Row &) const;
        void resolve_names();
        std::vector<std::size_t> filtered() const;
        std::shared_ptr<const sequence::Scene> scene;
        std::shared_ptr<const PreviewNames> names;
        std::vector<Row> rows;
        std::vector<std::size_t> visible;
        std::map<const asset::SourceModel *, const PreviewLabelSource *> labels;
        QString search_text;
    };
}
