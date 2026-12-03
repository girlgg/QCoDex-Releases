#include "localization/message.hpp"
#include "provider_model.hpp"
#include <algorithm>

namespace qcodex::desktop {

    ProviderModel::ProviderModel(const sources::ReaderRegistry &registry, QObject *parent)
        : QAbstractListModel(parent), registry(registry) {}

    int ProviderModel::rowCount(const QModelIndex &parent) const {
        return parent.isValid() ? 0 : static_cast<int>(this->registry.descriptors().size());
    }

    const source::ProviderDescriptor *ProviderModel::descriptor(int row) const {
        const auto descriptors = this->registry.descriptors();
        if (row < 0 || static_cast<std::size_t>(row) >= descriptors.size()) {
            return nullptr;
        }
        return &descriptors[static_cast<std::size_t>(row)];
    }

    QVariant ProviderModel::data(const QModelIndex &index, int role) const {
        const auto *provider = index.isValid() && index.column() == 0 ? descriptor(index.row()) : nullptr;
        if (!provider) {
            return {};
        }
        switch (role) {
        case Qt::DisplayRole:
        case TitleRole:
            return ui_text(provider->display_name);
        case IdRole:
            return QString::fromStdString(provider->id);
        case StatusRole:
            if (provider->status != source::ProviderStatus::ready) {
                return qcodex::desktop::ui_message("message.provider-model.migration_pending");
            }
            if (std::ranges::any_of(provider->formats, [](const auto &build) {
                return std::ranges::find(build.capabilities, "source.probe") != build.capabilities.end();
            })) {
                return qcodex::desktop::ui_message("message.provider-model.recognizable");
            }
            return qcodex::desktop::ui_message("message.provider-model.ready");
        case Qt::ToolTipRole:
        case DetailRole:
            return ui_text(provider->status_detail);
        case FormatCountRole:
            return static_cast<qulonglong>(provider->formats.size());
        default:
            return {};
        }
    }

    QHash<int, QByteArray> ProviderModel::roleNames() const {
        return {{IdRole, "providerId"},
            {TitleRole, "title"},
            {StatusRole, "status"},
            {DetailRole, "detail"},
            {FormatCountRole, "formatCount"}};
    }

    QVariantMap ProviderModel::details(int row) const {
        const auto model_index = index(row, 0);
        if (!model_index.isValid()) {
            return {};
        }
        QVariantMap result;
        const auto roles = roleNames();
        for (auto iterator = roles.cbegin(); iterator != roles.cend(); ++iterator) {
            result.insert(QString::fromUtf8(iterator.value()), data(model_index, iterator.key()));
        }
        return result;
    }

} // namespace qcodex::desktop
