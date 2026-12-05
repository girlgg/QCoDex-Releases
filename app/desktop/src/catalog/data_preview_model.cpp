#include "data_preview_model.hpp"
#include <QClipboard>
#include <qcodex/localization/message.hpp>
#include <array>
#include <QGuiApplication>
#include <QStringList>
#include <algorithm>
#include <limits>
#include <utility>

namespace qcodex::desktop {
    namespace {
        enum Role { depth_role = Qt::UserRole + 1, action_role };
        using asset::DataValue;

        bool expandable(const DataValue &value) {
            const auto *object = std::get_if<DataValue::Object>(&value.value);
            return object && !object->empty() && !value.navigation_field;
        }

        QString offset_text(const asset::DataEncoding *encoding) {
            return encoding && encoding->offset ? QStringLiteral("+0x") + QString::number(*encoding->offset, 16)
                                                : QString{};
        }

        QString raw_prefix(const asset::DataEncoding *encoding) {
            if (!encoding || encoding->bytes.empty()) {
                return {};
            }
            constexpr std::size_t visible = 12;
            QStringList words;
            for (const auto byte : std::span(encoding->bytes).first(std::min(visible, encoding->bytes.size()))) {
                words.push_back(QString::number(byte, 16).toUpper().rightJustified(2, u'0'));
            }
            auto result = words.join(u' ');
            if (encoding->bytes.size() > visible) {
                result += QStringLiteral(" ...");
            }
            return result;
        }

        QString field_state(asset::DataFieldState state) {
            using enum asset::DataFieldState;
            switch (state) {
            case unknown_use:
                return qtTrId("ui.DataPreview.unknown_use");
            case unknown_bytes:
                return qtTrId("ui.DataPreview.unknown_bytes");
            case empty_reference:
                return qtTrId("ui.DataPreview.empty_reference");
            case unbound_reference:
                return qtTrId("ui.DataPreview.unbound_reference");
            case read_failed:
                return qtTrId("ui.DataPreview.read_failed");
            case boundary_stop:
                return qtTrId("ui.DataPreview.boundary_stop");
            case padding:
                return qtTrId("ui.DataPreview.padding_bytes");
            case reserved:
                return qtTrId("ui.DataPreview.reserved_bytes");
            case initialization:
                return qtTrId("ui.DataPreview.initialization_bytes");
            case decoded:
                return {};
            }
            return {};
        }

        QString column_title(const asset::DataColumn &column) {
            return column.label_id.empty() ? QString::fromStdString(column.name) : qtTrId(column.label_id.c_str());
        }

        /// @brief 取得提供方声明的结构或数组入口，保留当前字段的源值。
        const DataValue *navigation_target(const DataValue &value) {
            if (!value.navigation_field) {
                return nullptr;
            }
            const auto *fields = std::get_if<DataValue::Object>(&value.value);
            if (!fields || *value.navigation_field >= fields->size()) {
                return nullptr;
            }
            return &(*fields)[*value.navigation_field].data;
        }

        const std::vector<asset::DataLocalTarget> *link_targets(const DataValue *owner) {
            if (owner) {
                if (owner->local_targets && !owner->local_targets->empty()) {
                    return owner->local_targets.get();
                }
                const auto *table = std::get_if<std::shared_ptr<const asset::DataTable>>(&owner->value);
                if (table && *table && !(*table)->local_targets.empty()) {
                    return &(*table)->local_targets;
                }
            }
            return nullptr;
        }

        /// @brief 按真实类型呈现，整数和原生键直接格式化为 QString。
        QString format(const DataValue *value) {
            if (!value) {
                return {};
            }
            if (std::holds_alternative<asset::DataRawRange>(value->value)) {
                return {};
            }
            if (value->deferred_array) {
                return qtTrId("ui.DataPreview.items").arg(value->deferred_array->count);
            }
            if (const auto *array = std::get_if<DataValue::Array>(&value->value)) {
                return qtTrId("ui.DataPreview.items").arg(array->size());
            }
            if (const auto *symbol = std::get_if<asset::DataSymbol>(&value->summary)) {
                return QStringLiteral("0x") + QString::number(symbol->number, 16);
            }
            if (const auto *range = std::get_if<asset::DataRawRange>(&value->summary)) {
                return qtTrId("ui.DataPreview.byte_count").arg(range->length);
            }
            if (const auto *target = navigation_target(*value)) {
                const auto *table = std::get_if<std::shared_ptr<const asset::DataTable>>(&target->value);
                if (table && *table) {
                    return qtTrId("ui.DataPreview.items").arg((*table)->rows);
                }
            }
            auto text = std::visit([](const auto &item) -> QString {
                using T = std::decay_t<decltype(item)>;
                if constexpr (std::is_same_v<T, std::monostate>) {
                    return QStringLiteral("null");
                } else if constexpr (std::is_same_v<T, bool>) {
                    return item ? QStringLiteral("true") : QStringLiteral("false");
                } else if constexpr (std::is_same_v<T, std::int64_t> || std::is_same_v<T, std::uint64_t>) {
                    return QString::number(item);
                } else if constexpr (std::is_same_v<T, double>) {
                    return QString::number(item, 'g', 17);
                } else if constexpr (std::is_same_v<T, std::string>) {
                    return QString::fromStdString(item);
                } else if constexpr (std::is_same_v<T, asset::DataSymbol>) {
                    const auto number = QStringLiteral("0x") + QString::number(item.number, 16);
                    return item.name.empty() ? number : QString::fromStdString(item.name) + QStringLiteral(" · ") + number;
                } else if constexpr (std::is_same_v<T, asset::DataLocalLink>) {
                    if (item.native_value) {
                        return QStringLiteral("0x") + QString::number(*item.native_value, 16);
                    }
                    return QString::number(item.index) + QStringLiteral(" · ") + QString::fromStdString(item.name);
                } else if constexpr (std::is_same_v<T, std::shared_ptr<const asset::AssetRef>>) {
                    return item ? QString::fromStdString(item->native_key.value_or(item->asset_id)) : QStringLiteral("null");
                } else if constexpr (std::is_same_v<T, DataValue::Object> || std::is_same_v<T, DataValue::Array>) {
                    return qtTrId("ui.DataPreview.items").arg(item.size());
                } else {
                    if constexpr (std::is_same_v<T, std::shared_ptr<const asset::DataTable>>) {
                        return item ? qtTrId("ui.DataPreview.rows").arg(item->rows) : QString{};
                    }
                    return {};
                }
            }, value->value);
            const auto state = field_state(value->state);
            if (!state.isEmpty() && value->state != asset::DataFieldState::padding) {
                text += QStringLiteral(" · ") + state;
            }
            return text;
        }

        QString table_value(const DataValue *value) {
            if (value && std::holds_alternative<asset::DataRawRange>(value->value)) {
                return raw_prefix(value->encoding.get());
            }
            return format(value);
        }
    }

    DataPreviewModel::DataPreviewModel(QObject *parent) : QAbstractTableModel(parent) {}

    void DataPreviewModel::show(std::shared_ptr<const asset::SourceRecord> input, QString title) {
        beginResetModel();
        source = std::move(input);
        asset_title = std::move(title);
        table_title.clear();
        current_path = source && !source->record.type_name.empty() ? QString::fromStdString(source->record.type_name)
                                                                   : QStringLiteral("$");
        expanded.clear();
        navigation.clear();
        record_fields = {};
        current = source ? source->data.get() : nullptr;
        if (!current && source && !source->record.fields.empty() && !source->record.native_rejected) {
            DataValue::Object entries;
            for (const auto &field : source->record.fields) {
                entries.push_back({field.role,
                    {{field.value},
                        std::make_shared<const asset::DataEncoding>(asset::DataEncoding{field.offset, {}, {}})}});
            }
            record_fields.value = std::move(entries);
            current = &record_fields;
        }
        select_initial_presentation();
        rebuild();
        endResetModel();
        emit sourceChanged();
        emit viewChanged();
    }

    QString DataPreviewModel::title() const {
        return table_title.isEmpty() ? asset_title : asset_title + QStringLiteral(" / ") + table_title;
    }

    QVariantList DataPreviewModel::breadcrumbs() const {
        QVariantList result;
        if (asset_title.isEmpty()) {
            return result;
        }
        const auto add = [&](const QString &label, int level, int anchor_row) {
            result.push_back(QVariantMap{{QStringLiteral("label"), label},
                {QStringLiteral("level"), level},
                {QStringLiteral("anchorRow"), anchor_row}});
        };
        add(asset_title, 0, -1);
        for (int level = 0; level < static_cast<int>(navigation.size()); ++level) {
            const auto &entry = navigation[level];
            for (const auto &[label, row] : entry.inline_nodes) {
                add(label, level, row);
            }
            add(entry.destination, level + 1, -1);
        }
        return result;
    }

    QString DataPreviewModel::source_label() const {
        if (!source) {
            return {};
        }
        const auto &identity = source->asset.identity;
        const auto format = QString::fromStdString(identity.format_version);
        QStringList parts{identity.family_id == "fastfile" ? QStringLiteral("FF") + format : format,
            QString::fromStdString(source->record.type_name),
            QString::fromStdWString(source->asset.source_path.filename().wstring())};
        if (source->data_body_range) {
            const auto &range = *source->data_body_range;
            parts.push_back(QStringLiteral("BODY [0x%1, 0x%2)").arg(range.begin, 0, 16).arg(range.end, 0, 16));
        }
        return parts.join(QStringLiteral(" · "));
    }

    bool DataPreviewModel::available() const {
        return current != nullptr;
    }

    bool DataPreviewModel::can_back() const {
        return !navigation.empty();
    }

    bool DataPreviewModel::direct_navigation() const {
        return source && source->asset.identity.family_id == "fastfile" &&
            ((source->asset.identity.format_version == "24" && source->record.type_name == "physicslibrary") ||
                source->record.type_name == "physicssfxeventasset" ||
                source->record.type_name == "physicsvfxeventasset");
    }

    bool DataPreviewModel::native_structure() const {
        return source && source->data && source->asset.identity.family_id == "fastfile";
    }

    bool DataPreviewModel::shown_in(const asset::DataField &field, Presentation presentation) const {
        if (!native_structure()) {
            return true;
        }
        const auto role = field.native_role();
        switch (presentation) {
        case members:
            return role == asset::DataFieldRole::member;
        case bytes:
            return role != asset::DataFieldRole::view;
        case related:
            return role == asset::DataFieldRole::view;
        }
        return false;
    }

    QVariantList DataPreviewModel::presentations() const {
        QVariantList options;
        const auto *object = current ? std::get_if<DataValue::Object>(&current->value) : nullptr;
        if (!native_structure() || !object) {
            return options;
        }
        const auto *linked = direct_navigation() ? navigation_target(*current) : nullptr;
        const auto add = [&](Presentation option, const char *label) {
            if (std::ranges::any_of(*object, [&](const auto &field) {
                return &field.data != linked && shown_in(field, option);
            })) {
                options.push_back(
                    QVariantMap{{QStringLiteral("value"), int(option)}, {QStringLiteral("label"), qtTrId(label)}});
            }
        };
        add(members, QT_TRID_NOOP("ui.DataPreview.native_members"));
        add(bytes, QT_TRID_NOOP("ui.DataPreview.byte_layout"));
        add(related, QT_TRID_NOOP("ui.DataPreview.related_views"));
        return options;
    }

    int DataPreviewModel::presentation() const {
        return current_presentation;
    }

    void DataPreviewModel::select_initial_presentation() {
        const auto options = presentations();
        current_presentation = options.isEmpty()
            ? members
            : static_cast<Presentation>(options.front().toMap().value(QStringLiteral("value")).toInt());
    }

    void DataPreviewModel::selectPresentation(int selection) {
        if (selection == current_presentation) {
            return;
        }
        const auto options = presentations();
        if (std::ranges::none_of(options, [selection](const auto &option) {
            return option.toMap().value(QStringLiteral("value")).toInt() == selection;
        })) {
            return;
        }
        beginResetModel();
        current_presentation = static_cast<Presentation>(selection);
        rebuild();
        endResetModel();
        emit viewChanged();
    }

    const asset::DataTable *DataPreviewModel::table() const {
        const auto *value = current ? std::get_if<std::shared_ptr<const asset::DataTable>>(&current->value) : nullptr;
        return value ? value->get() : nullptr;
    }

    const DataValue::Array *DataPreviewModel::array() const {
        return current ? std::get_if<DataValue::Array>(&current->value) : nullptr;
    }

    const asset::DataValue *DataPreviewModel::local_link_owner(int row) const {
        if (!tabular()) {
            for (auto at = row; at >= 0; at = fields[at].parent_row) {
                if (link_targets(fields[at].value)) {
                    return fields[at].value;
                }
            }
        }
        if (link_targets(current)) {
            return current;
        }
        return navigation.empty() ? nullptr : navigation.back().link_owner;
    }

    int DataPreviewModel::rowCount(const QModelIndex &parent) const {
        if (parent.isValid() || !current) {
            return 0;
        }
        const auto *data = table();
        const auto *entries = array();
        return static_cast<int>(data ? data->rows : entries ? entries->size() : fields.size());
    }

    int DataPreviewModel::columnCount(const QModelIndex &parent) const {
        if (parent.isValid() || !current) {
            return 0;
        }
        const auto *data = table();
        if (data) {
            return static_cast<int>(data->columns.size());
        }
        if (!array()) {
            return 6;
        }
        return array_columns.empty() ? 1 : static_cast<int>(array_columns.size()) + int(native_structure());
    }

    QVariant DataPreviewModel::headerData(int section, Qt::Orientation orientation, int role) const {
        if (role != Qt::DisplayRole || section < 0) {
            return {};
        }
        if (orientation == Qt::Vertical) {
            return section + 1;
        }
        if (const auto *data = table(); data && section < columnCount()) {
            return column_title(data->columns[section]);
        }
        if (array() && section < columnCount()) {
            if (native_structure() && !array_columns.empty()) {
                return section == 0 ? qtTrId("ui.DataPreview.array_element") : array_columns[section - 1];
            }
            return array_columns.empty() ? qtTrId("ui.DataPreview.value") : array_columns[section];
        }
        static constexpr const char *labels[] = {QT_TRID_NOOP("ui.DataPreview.field"),
            QT_TRID_NOOP("ui.DataPreview.value"),
            QT_TRID_NOOP("ui.DataPreview.offset"),
            QT_TRID_NOOP("ui.DataPreview.length"),
            QT_TRID_NOOP("ui.DataPreview.format"),
            QT_TRID_NOOP("ui.DataPreview.raw_bytes")};
        if (current_presentation == bytes) {
            if (section == 0) {
                return qtTrId("ui.DataPreview.byte_range");
            }
            if (section == 1) {
                return qtTrId("ui.DataPreview.byte_state");
            }
        }
        if (section == 0 && current_presentation == related) {
            return qtTrId("ui.DataPreview.view");
        }
        return std::cmp_less(section, std::size(labels)) ? qtTrId(labels[section]) : QVariant{};
    }

    const asset::DataValue *DataPreviewModel::value_at(int row, int column) const {
        if (row < 0 || row >= rowCount() || column < 0 || column >= columnCount()) {
            return nullptr;
        }
        if (const auto *data = table()) {
            return data->cell(row, column);
        }
        if (const auto *entries = array()) {
            const auto &element = (*entries)[row];
            if (array_columns.empty() || (native_structure() && column == 0)) {
                return &element;
            }
            return &std::get<DataValue::Object>(element.value)[column - int(native_structure())].data;
        }
        return fields[row].value;
    }

    QVariant DataPreviewModel::data(const QModelIndex &index, int role) const {
        const auto *item = value_at(index.row(), index.column());
        if (!index.isValid() || !current || (!item && !tabular())) {
            return {};
        }
        const auto *field = tabular() ? nullptr : &fields[index.row()];
        const bool name = field && index.column() == 0;
        if (role == Qt::DisplayRole) {
            if (!field) {
                if (array() && native_structure() && !array_columns.empty() && index.column() == 0) {
                    return QString::number(index.row());
                }
                return table_value(item);
            }
            switch (index.column()) {
            case 0:
                return field->name;
            case 1:
                if (current_presentation == bytes) {
                    const auto state = field_state(item->state);
                    return state.isEmpty() ? qtTrId("ui.DataPreview.decoded_bytes") : state;
                }
                return format(item);
            case 2:
                return offset_text(item->encoding.get());
            case 3:
                if (const auto *range = std::get_if<asset::DataRawRange>(&item->value)) {
                    return qtTrId("ui.DataPreview.byte_count").arg(range->length);
                }
                return item->encoding && item->encoding->size()
                    ? qtTrId("ui.DataPreview.byte_count").arg(item->encoding->size())
                    : QString{};
            case 4:
                return item->encoding ? QString::fromStdString(item->encoding->format) : QString{};
            case 5:
                return raw_prefix(item->encoding.get());
            default:
                return {};
            }
        }
        if (role == depth_role) {
            return name ? field->depth : 0;
        }
        if (role == action_role && item) {
            if (current_presentation == bytes) {
                return {};
            }
            if (name && !native_structure() && expandable(*item)) {
                return expanded.contains(item) ? QStringLiteral("collapse") : QStringLiteral("expand");
            }
            if (field && index.column() > 1) {
                return {};
            }
            if (std::holds_alternative<asset::DataLocalLink>(item->value) && !name) {
                return QStringLiteral("local_link");
            }
            if (const auto *ref = std::get_if<std::shared_ptr<const asset::AssetRef>>(&item->value);
                !name && ref && *ref && !(*ref)->asset_id.empty()) {
                return QStringLiteral("asset_link");
            }
            if (const auto *target = navigation_target(*item)) {
                return std::holds_alternative<std::shared_ptr<const asset::DataTable>>(target->value)
                    ? QStringLiteral("table")
                    : QStringLiteral("object");
            }
            if (std::holds_alternative<std::shared_ptr<const asset::DataTable>>(item->value)) {
                return QStringLiteral("table");
            }
            if (item->deferred_array || std::holds_alternative<DataValue::Array>(item->value) ||
                ((tabular() || native_structure()) && expandable(*item))) {
                return QStringLiteral("object");
            }
        }
        return {};
    }

    QHash<int, QByteArray> DataPreviewModel::roleNames() const {
        return {{Qt::DisplayRole, "display"}, {depth_role, "nesting"}, {action_role, "action"}};
    }

    void DataPreviewModel::rebuild() {
        fields.clear();
        array_columns.clear();
        if (const auto *entries = array()) {
            if (entries->empty()) {
                return;
            }
            const auto *first = std::get_if<DataValue::Object>(&entries->front().value);
            const auto members_match = [this, first](const DataValue &element) {
                const auto *members = std::get_if<DataValue::Object>(&element.value);
                return members && std::ranges::equal(*first, *members, [this](const auto &expected, const auto &item) {
                    return expected.name == item.name &&
                        (!native_structure() || expected.native_role() == item.native_role());
                });
            };
            if (first &&
                (!native_structure() ||
                    std::ranges::all_of(*first,
                        [](const auto &field) {
                return field.native_role() == asset::DataFieldRole::member;
            })) &&
                std::ranges::all_of(*entries, members_match)) {
                for (const auto &field : *first) {
                    array_columns.push_back(field.label_id.empty() ? QString::fromStdString(field.name)
                                                                  : qtTrId(field.label_id.c_str()));
                }
            }
            return;
        }
        if (!current || table()) {
            return;
        }
        if (std::holds_alternative<DataValue::Object>(current->value)) {
            append(*current, 0, -1);
            if (current_presentation == bytes) {
                std::ranges::stable_sort(fields, {}, [](const FieldRow &row) {
                    if (!row.value->encoding || !row.value->encoding->offset) {
                        return std::numeric_limits<std::size_t>::max();
                    }
                    return *row.value->encoding->offset;
                });
            }
        } else {
            const auto label = std::holds_alternative<asset::DataRawRange>(current->value)
                ? qtTrId("ui.DataPreview.original_byte_range")
                : qtTrId("ui.DataPreview.value");
            fields.push_back({label, current, 0});
        }
    }

    void DataPreviewModel::append(const DataValue &object, int depth, int parent_row) {
        const auto add = [&](QString name, const DataValue &value) {
            const auto row = static_cast<int>(fields.size());
            fields.push_back({std::move(name), &value, depth, parent_row});
            if (expanded.contains(&value)) {
                append(value, depth + 1, row);
            }
        };
        if (const auto *nodes = std::get_if<DataValue::Object>(&object.value)) {
            const auto *linked_elements = navigation_target(object);
            for (const auto &field : *nodes) {
                if ((&field.data == linked_elements && direct_navigation()) || !shown_in(field, current_presentation)) {
                    continue;
                }
                const auto *range = std::get_if<asset::DataRawRange>(&field.data.value);
                auto name = QString::fromStdString(field.name);
                if (!field.label_id.empty()) {
                    name = qtTrId(field.label_id.c_str());
                } else if (range && range->padding) {
                    name = qtTrId("ui.DataPreview.padding_bytes");
                }
                add(std::move(name), field.data);
            }
        }
    }

    void DataPreviewModel::activate(int row, int column) {
        const auto *item = value_at(row, column);
        const auto action = data(index(row, column), action_role).toString();
        if (!item || action.isEmpty()) {
            return;
        }
        if (action == QStringLiteral("asset_link")) {
            diagnostics::Failure failure;
            if (!source->lease || !source->lease->verify(failure)) {
                emit fieldReadFailed(failure.code.empty()
                        ? qtTrId("ui.DataPreview.unavailable")
                        : QString::fromStdString(localization::render(failure.message, "en")));
                return;
            }
            const auto ref = std::get<std::shared_ptr<const asset::AssetRef>>(item->value);
            emit referencedAssetRequested(*ref);
            return;
        }
        if (action == QStringLiteral("expand") || action == QStringLiteral("collapse")) {
            beginResetModel();
            if (expanded.erase(item) == 0) {
                expanded.insert(item);
            }
            rebuild();
            endResetModel();
            return;
        }

        const auto *entry_target = navigation_target(*item);
        const auto *destination = entry_target ? entry_target : item;
        std::shared_ptr<DataValue> loaded;
        if (destination->deferred_array) {
            diagnostics::Failure failure;
            loaded = std::make_shared<DataValue>();
            if (!source->lease || !source->lease->verify(failure) ||
                !destination->deferred_array->read(*loaded, failure) || !source->lease->verify(failure)) {
                emit fieldReadFailed(failure.code.empty()
                        ? qtTrId("ui.DataPreview.unavailable")
                        : QString::fromStdString(localization::render(failure.message, "en")));
                return;
            }
            destination = loaded.get();
        }
        const auto *owner = local_link_owner(row);
        auto label = tabular() ? headerData(column, Qt::Horizontal, Qt::DisplayRole).toString() : fields[row].name;
        auto path = field_path(row, column);
        int linked_row = -1;
        if (const auto *link = std::get_if<asset::DataLocalLink>(&item->value)) {
            const auto *targets = link_targets(owner);
            if (!targets || link->index >= targets->size()) {
                return;
            }
            const auto &target = (*targets)[link->index];
            if (target.row) {
                destination = owner;
                linked_row = static_cast<int>(*target.row);
            } else if (!std::holds_alternative<std::monostate>(target.view.value)) {
                destination = &target.view;
            } else {
                return;
            }
            label = link->native_value ? QString::fromStdString(link->name) : QStringLiteral("TYPE ") + format(item);
            path += QStringLiteral(" / ") + label;
        }
        if (destination == current) {
            return;
        }
        NavigationEntry parent{current, table_title, current_path, label, {}, QPoint{column, row}};
        parent.link_owner = owner;
        parent.loaded = std::move(loaded);
        parent.presentation = current_presentation;
        if (tabular()) {
            parent.destination = QStringLiteral("[%1] %2").arg(row).arg(label);
        } else {
            for (int ancestor = fields[row].parent_row; ancestor >= 0; ancestor = fields[ancestor].parent_row) {
                parent.inline_nodes.emplace_back(fields[ancestor].name, ancestor);
            }
            std::ranges::reverse(parent.inline_nodes);
            if (entry_target) {
                parent.array_row = row;
            } else if (label == QStringLiteral("Elements")) {
                parent.array_row = fields[row].parent_row;
            }
        }
        emit viewAboutToEnter(static_cast<int>(navigation.size()));
        beginResetModel();
        navigation.push_back(std::move(parent));
        current = destination;
        table_title = label;
        current_path = std::move(path);
        select_initial_presentation();
        rebuild();
        endResetModel();
        emit viewChanged();
        if (linked_row >= 0) {
            emit linkedCellOpened(QPoint{0, linked_row});
        }
    }

    void DataPreviewModel::back() {
        if (!navigation.empty()) {
            goToAncestor(static_cast<int>(navigation.size()) - 1);
        }
    }

    void DataPreviewModel::goToAncestor(int level, int anchor_row) {
        if (level < 0 || level >= static_cast<int>(navigation.size())) {
            return;
        }
        beginResetModel();
        const auto &previous = navigation[level];
        current = previous.value;
        table_title = previous.title;
        current_path = previous.path;
        current_presentation = previous.presentation;
        const auto target_row = anchor_row >= 0 ? anchor_row : previous.array_row;
        const auto origin = previous.origin;
        navigation.resize(level);
        rebuild();
        const bool reveal = target_row >= 0 && target_row < rowCount();
        endResetModel();
        emit viewChanged();
        emit ancestorOpened(level, reveal ? QPoint{0, target_row} : origin, reveal);
    }

    void DataPreviewModel::copyValue(int row, int column) const {
        if (row >= 0 && row < rowCount() && column >= 0 && column < columnCount()) {
            copyDetailText(data(index(row, column), Qt::DisplayRole).toString());
        }
    }

    void DataPreviewModel::copyDetailText(const QString &text) const {
        QGuiApplication::clipboard()->setText(text);
    }

    QString DataPreviewModel::field_path(int row, int column) const {
        const auto separator = QStringLiteral(" / ");
        if (tabular()) {
            return current_path + QStringLiteral(" / [%1]").arg(row) + separator +
                headerData(column, Qt::Horizontal, Qt::DisplayRole).toString();
        }
        QStringList segments;
        for (int ancestor = row; ancestor >= 0; ancestor = fields[ancestor].parent_row) {
            const auto &field = fields[ancestor];
            if (field.value->encoding && std::holds_alternative<asset::DataRawRange>(field.value->value)) {
                segments.prepend(field.name + QStringLiteral(" (%1)").arg(offset_text(field.value->encoding.get())));
            } else {
                segments.prepend(field.name);
            }
        }
        return current_path + separator + segments.join(separator);
    }

    QVariantMap DataPreviewModel::fieldLocation(int row, int column) const {
        if (row < 0 || row >= rowCount() || column < 0 || column >= columnCount()) {
            return {};
        }
        const auto name = tabular() ? headerData(column, Qt::Horizontal, Qt::DisplayRole).toString() : fields[row].name;
        QVariantMap details{{QStringLiteral("name"), name}, {QStringLiteral("path"), field_path(row, column)}};
        const auto *item = value_at(row, column);
        if (item && item->encoding) {
            const auto &encoding = *item->encoding;
            details.insert(QStringLiteral("offset"), offset_text(&encoding));
            details.insert(QStringLiteral("width"), static_cast<qulonglong>(encoding.size()));
            if (!encoding.format.empty()) {
                details.insert(QStringLiteral("format"), QString::fromStdString(encoding.format));
            }
            if (encoding.position) {
                const auto &at = *encoding.position;
                auto location = QStringLiteral("BODY 0x%1").arg(at.offset, 0, 16);
                if (at.stream) {
                    location = at.body_coordinate
                        ? location + QStringLiteral(" (stream %1)").arg(*at.stream)
                        : QStringLiteral("stream %1 +0x%2").arg(*at.stream).arg(at.offset, 0, 16);
                }
                details.insert(QStringLiteral("position"), location);
            }
        }
        if (item) {
            details.insert(QStringLiteral("byteRange"),
                current_presentation == bytes || std::holds_alternative<asset::DataRawRange>(item->value));
            details.insert(QStringLiteral("state"), field_state(item->state));
            if (item->diagnostic) {
                details.insert(QStringLiteral("diagnostic"),
                    QString::fromStdString(localization::render(item->diagnostic->message, "en")));
            }
            if (const auto *ref = std::get_if<std::shared_ptr<const asset::AssetRef>>(&item->value); ref && *ref) {
                details.insert(QStringLiteral("target"), QString::fromStdString((*ref)->asset_id));
                details.insert(QStringLiteral("sourceSlot"), raw_prefix(item->encoding.get()));
                details.insert(QStringLiteral("targetSource"), QString::fromStdWString((*ref)->source_path.wstring()));
            }
            if (item->read_rule) {
                const auto &rule = *item->read_rule;
                QStringList description;
                if (rule.count_offset && rule.stride) {
                    description.push_back(qtTrId("ui.DataPreview.read_extent")
                            .arg(rule.count)
                            .arg(rule.stride)
                            .arg(*rule.count_offset, 0, 16)
                            .arg(rule.count_width));
                } else if (rule.stride) {
                    description.push_back(qtTrId("ui.DataPreview.read_size").arg(rule.count).arg(rule.stride));
                } else if (rule.count_offset) {
                    description.push_back(qtTrId("ui.DataPreview.read_count_source")
                            .arg(*rule.count_offset, 0, 16)
                            .arg(rule.count_width));
                }
                if (rule.alignment) {
                    description.push_back(qtTrId("ui.DataPreview.read_alignment").arg(rule.alignment));
                }
                if (rule.stream) {
                    description.push_back(qtTrId("ui.DataPreview.read_stream").arg(*rule.stream));
                }
                for (const auto *text : {&rule.condition, &rule.branch, &rule.offset_base}) {
                    if (!text->empty()) {
                        description.push_back(QString::fromStdString(*text));
                    }
                }
                if (rule.target) {
                    const auto &at = *rule.target;
                    const auto begin = QString::number(at.offset, 16);
                    const auto end =
                        QString::number(at.offset + rule.target_size.value_or(rule.count * rule.stride), 16);
                    auto range = QStringLiteral("[0x%1, 0x%2)").arg(begin, end);
                    if (at.stream) {
                        range.prepend(qtTrId("ui.DataPreview.read_stream").arg(*at.stream) + u' ');
                    }
                    if (at.body_coordinate) {
                        range.prepend(QStringLiteral("BODY "));
                    }
                    description.push_back(std::move(range));
                }
                details.insert(QStringLiteral("rule"), description.join(QStringLiteral(" · ")));
            }
        }
        return details;
    }

    QPoint DataPreviewModel::findNext(const QString &text, int row, int column) const {
        const auto columns = columnCount();
        const auto count = std::int64_t(rowCount()) * columns;
        if (text.isEmpty() || !count) {
            return {-1, -1};
        }
        auto cell = row >= 0 && column >= 0 ? std::int64_t(row) * columns + column + 1 : 0;
        for (std::int64_t checked = 0; checked < count; ++checked, ++cell) {
            const auto selected = cell % count;
            const auto candidate = index(static_cast<int>(selected / columns), static_cast<int>(selected % columns));
            if (data(candidate, Qt::DisplayRole).toString().contains(text, Qt::CaseInsensitive)) {
                return {candidate.column(), candidate.row()};
            }
        }
        return {-1, -1};
    }

    QString DataPreviewModel::selectionText(int row, int column) const {
        if (row < 0 || row >= rowCount() || column < 0 || column >= columnCount()) {
            return {};
        }
        if (tabular()) {
            QStringList items;
            for (int i = 0; i < columnCount(); ++i) {
                items.push_back(headerData(i, Qt::Horizontal, Qt::DisplayRole).toString() + QStringLiteral("    ") +
                    table_value(value_at(row, i)));
            }
            return items.join(u'\n');
        }
        return data(index(row, column == 0 ? 1 : column), Qt::DisplayRole).toString();
    }

    QVariantMap DataPreviewModel::valueInBase(int row, int column, int radix, int page) const {
        const auto *value = value_at(row, column);
        if (!value || !value->encoding || !value->encoding->size() || (radix != 2 && radix != 10 && radix != 16)) {
            return {{QStringLiteral("text"), qtTrId("ui.DataPreview.base_unavailable")}, {QStringLiteral("pages"), 0}};
        }
        constexpr std::size_t page_size = 256;
        const auto &encoding = *value->encoding;
        const auto pages = (encoding.size() - 1) / page_size + 1;
        const auto offset = (std::min)(static_cast<std::size_t>((std::max)(page, 0)), pages - 1) * page_size;
        const auto count = (std::min)(page_size, encoding.size() - offset);
        std::array<std::uint8_t, page_size> storage;
        std::span<const std::uint8_t> bytes;
        if (encoding.read_page) {
            diagnostics::Failure failure;
            auto page_bytes = std::span(storage).first(count);
            if (!encoding.read_page(offset, page_bytes, failure)) {
                return {{QStringLiteral("text"), QString::fromStdString(localization::render(failure.message, "en"))},
                    {QStringLiteral("pages"), static_cast<qulonglong>(pages)}};
            }
            bytes = page_bytes;
        } else {
            bytes = std::span(encoding.bytes).subspan(offset, count);
        }
        const auto padding = radix == 16 ? 2 : radix == 2 ? 8 : 0;
        QStringList lines;
        QStringList line;
        for (std::size_t i = 0; i < count; ++i) {
            line.push_back(QString::number(bytes[i], radix).toUpper().rightJustified(padding, u'0'));
            if (line.size() == 16 || i + 1 == count) {
                lines.push_back(line.join(u' '));
                line.clear();
            }
        }
        return {{QStringLiteral("text"), lines.join(u'\n')}, {QStringLiteral("pages"), static_cast<qulonglong>(pages)}};
    }

    bool DataPreviewModel::canActivate(int row, int column) const {
        return !data(index(row, column), action_role).toString().isEmpty();
    }

    bool DataPreviewModel::canInspect(int row, int column) const {
        const auto *item = value_at(row, column);
        if (!item) {
            return false;
        }
        if (current_presentation == bytes) {
            return true;
        }
        if (!tabular() && column > 1 && !std::holds_alternative<asset::DataRawRange>(item->value)) {
            return false;
        }
        if (!direct_navigation() || (item->encoding && item->encoding->size())) {
            return true;
        }
        return !std::holds_alternative<DataValue::Object>(item->value) &&
            !std::holds_alternative<DataValue::Array>(item->value) &&
            !std::holds_alternative<std::shared_ptr<const asset::DataTable>>(item->value);
    }
}
