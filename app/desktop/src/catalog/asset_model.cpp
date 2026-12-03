#include "localization/message.hpp"
#include <qcodex/asset/display_name.hpp>
#include "asset_model.hpp"
#include <algorithm>

namespace qcodex::desktop {
    int AssetModel::rowCount(const QModelIndex &parent) const {
        return parent.isValid() ? 0 : static_cast<int>(this->rows.size());
    }
    const catalog::CatalogEntry *AssetModel::entry(int row) const {
        return row >= 0 && static_cast<std::size_t>(row) < this->rows.size() ? &this->rows[row] : nullptr;
    }
    QVariant AssetModel::data(const QModelIndex &index, int role) const {
        const auto *e = entry(index.row());
        if (!index.isValid() || index.column() != 0 || !e) {
            return {};
        }
        switch (role) {
        case Qt::DisplayRole:
        case Name:
            return QString::fromStdString(asset::display_name(e->name));
        case TypeName:
            return type_label(*e);
        case SourceName:
            return QString::fromStdString(e->source_name);
        case State:
            return QString::fromStdString(e->state);
        case AssetId:
            return QString::fromStdString(e->ref.asset_id);
        case NativeKey:
            return e->ref.native_key ? QString::fromStdString(*e->ref.native_key) : QString{};
        case TextAvailable:
            return e->text_available;
        case Checked:
            return this->checked.contains(e->ref.asset_id);
        case InternalName:
            return e->display_names ? QString::fromStdString(e->display_names->internal_name)
                                    : QString::fromStdString(e->name);
        case ChineseName:
            return e->display_names && e->display_names->chinese
                ? QString::fromStdString(e->display_names->chinese->text)
                : QString{};
        case EnglishName:
            return e->display_names && e->display_names->english
                ? QString::fromStdString(e->display_names->english->text)
                : QString{};
        case ChineseNameError:
        case EnglishNameError:
            if (e->display_names) {
                const auto &error =
                    role == ChineseNameError ? e->display_names->chinese_error : e->display_names->english_error;
                if (error) {
                    return ui_text(error->code + ": " + error->message);
                }
            }
            return QString{};
        default:
            return {};
        }
    }
    QHash<int, QByteArray> AssetModel::roleNames() const {
        return {{Name, "assetName"},
            {TypeName, "typeName"},
            {SourceName, "sourceName"},
            {State, "assetState"},
            {AssetId, "assetId"},
            {NativeKey, "nativeKey"},
            {TextAvailable, "textAvailable"},
            {Checked, "assetChecked"},
            {InternalName, "internalName"},
            {ChineseName, "chineseName"},
            {EnglishName, "englishName"},
            {ChineseNameError, "chineseNameError"},
            {EnglishNameError, "englishNameError"}};
    }
    UiText AssetModel::type_label(const catalog::CatalogEntry &entry) const {
        const auto found = type_labels.find(entry.ref.type_id);
        return found == type_labels.end() ? QString::fromStdString(entry.type_name) : found->second;
    }
    void AssetModel::set_type_labels(std::map<std::string, UiText> labels) {
        if (type_labels == labels) {
            return;
        }
        type_labels = std::move(labels);
        if (rowCount()) {
            emit dataChanged(index(0), index(rowCount() - 1), {TypeName});
        }
    }
    void AssetModel::append(std::vector<catalog::CatalogEntry> rows) {
        if (rows.empty()) {
            return;
        }
        const auto first = rowCount();
        beginInsertRows({}, first, first + static_cast<int>(rows.size()) - 1);
        for (auto &row : rows) {
            this->rows.push_back(std::move(row));
        }
        endInsertRows();
    }
    void AssetModel::set_checked(int row, bool checked) {
        const auto *value = entry(row);
        if (!value) {
            return;
        }
        if (checked) {
            this->checked.insert(value->ref.asset_id);
        } else {
            this->checked.erase(value->ref.asset_id);
        }
        emit dataChanged(index(row), index(row), {Checked});
        emit checksChanged();
    }
    void AssetModel::check_page() {
        for (const auto &row : this->rows) {
            this->checked.insert(row.ref.asset_id);
        }
        if (rowCount()) {
            emit dataChanged(index(0), index(rowCount() - 1), {Checked});
        }
        emit checksChanged();
    }
    void AssetModel::clear_checks() {
        if (this->checked.empty()) {
            return;
        }
        this->checked.clear();
        if (rowCount()) {
            emit dataChanged(index(0), index(rowCount() - 1), {Checked});
        }
        emit checksChanged();
    }
    bool AssetModel::is_checked(int row) const {
        const auto *value = entry(row);
        return value && this->checked.contains(value->ref.asset_id);
    }
    bool AssetModel::page_checked() const {
        return !this->rows.empty() && std::ranges::all_of(this->rows, [this](const auto &row) {
            return this->checked.contains(row.ref.asset_id);
        });
    }
    void AssetModel::select_rows(int row, int anchor, bool range, bool toggle, bool context) {
        const auto *value = entry(row);
        if (!value || context && is_checked(row)) {
            return;
        }
        if (context || !toggle) {
            this->checked.clear();
        }
        if (range && entry(anchor)) {
            for (int i = (std::min)(row, anchor); i <= (std::max)(row, anchor); ++i) {
                this->checked.insert(this->rows[i].ref.asset_id);
            }
        } else if (toggle && !context) {
            if (!this->checked.erase(value->ref.asset_id)) {
                this->checked.insert(value->ref.asset_id);
            }
        } else {
            this->checked.insert(value->ref.asset_id);
        }
        if (rowCount()) {
            emit dataChanged(index(0), index(rowCount() - 1), {Checked});
        }
        emit checksChanged();
    }
    void AssetModel::replace(std::vector<catalog::CatalogEntry> rows) {
        beginResetModel();
        this->rows = std::move(rows);
        endResetModel();
    }
}
