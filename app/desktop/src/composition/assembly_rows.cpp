#include "assembly_rows.hpp"
namespace qcodex::desktop {
    int AssemblyRows::indexOf(const QString &id) const {
        for (int i = 0; i < row_data.size(); ++i) {
            if (idAt(i) == id) {
                return i;
            }
        }
        return -1;
    }
    void AssemblyRows::set_rows(QVariantList next) {
        if (row_data == next) {
            return;
        }
        emit updating();
        for (int i = 0; i < next.size(); ++i) {
            const auto id = next[i].toMap().value("id").toString();
            if (i >= row_data.size() || idAt(i) != id) {
                int found = -1;
                for (int n = i + 1; n < row_data.size(); ++n) {
                    if (idAt(n) == id) {
                        found = n;
                        break;
                    }
                }
                if (found >= 0) {
                    beginRemoveRows({}, i, found - 1);
                    row_data.remove(i, found - i);
                    endRemoveRows();
                } else {
                    beginInsertRows({}, i, i);
                    row_data.insert(i, next[i]);
                    endInsertRows();
                }
            }
            if (row_data[i] != next[i]) {
                row_data[i] = next[i];
                emit dataChanged(index(i), index(i), {Qt::UserRole + 1, Qt::DisplayRole});
            }
        }
        if (row_data.size() > next.size()) {
            beginRemoveRows({}, next.size(), row_data.size() - 1);
            row_data.remove(next.size(), row_data.size() - next.size());
            endRemoveRows();
        }
        emit rowsChanged();
        emit updated();
    }
}
