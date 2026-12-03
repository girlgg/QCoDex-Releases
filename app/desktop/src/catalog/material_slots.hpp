#pragma once
#include "localization/message.hpp"
#include <qcodex/render/spatial.hpp>
#include <QAbstractListModel>
#include <QString>
#include <map>
#include "preview/name_updater.hpp"

namespace qcodex::materials {
    struct PreparedMaterials;
    struct PreparedImageUploads;
}

namespace qcodex::desktop {
    struct MaterialSlotRow {
        std::uint32_t slot = 0, mesh = 0;
        UiText name, description;
        QString label_asset;
        std::optional<std::uint32_t> label_material, label_lod;
        /// @brief 材质诊断解除后恢复的普通槽描述。
        std::optional<UiText> ordinary_description;
        /// @brief -1 表示未检查；其余值直接对应公共材质支持枚举。
        int support_level = -1;
        std::uint32_t issue_count = 0;
    };
    class MaterialSlots final : public QAbstractListModel {
        Q_OBJECT
        Q_PROPERTY(int count READ count NOTIFY countChanged)
    public:
        enum Role {
            Slot = Qt::UserRole + 1,
            Name,
            Description,
            Visible,
            Highlighted,
            Isolated,
            SupportLevel,
            IssueCount
        };
        explicit MaterialSlots(QObject *parent = nullptr) : QAbstractListModel(parent) {}
        int rowCount(const QModelIndex &parent = {}) const override {
            return parent.isValid() ? 0 : static_cast<int>(rows.size());
        }
        /** @brief 返回独立文档所需的槽位身份和当前诊断，不共享可变可见性。 */
        std::vector<MaterialSlotRow> snapshot() const {
            return rows;
        }
        int count() const {
            return rowCount();
        }
        QVariant data(const QModelIndex &, int role) const override;
        QHash<int, QByteArray> roleNames() const override;
        void publish(QString asset, std::vector<MaterialSlotRow>);
        void publish_names(const PreviewNames &);
        /// @brief 原位更新槽的输入或图像失败详情，保留名称、显示状态及 GPU 文档。
        void publish_material_diagnostics(
            const materials::PreparedMaterials &, const materials::PreparedImageUploads &);
        /** @brief 检查当前模型快照中是否包含这个材质槽。 */
        bool contains_slot(std::uint32_t slot) const;
        std::vector<render::MeshViewState> mesh_states() const;
        Q_INVOKABLE void setState(int slot, int field, bool value);
        Q_INVOKABLE void resetStates();
    signals:
        void countChanged();
        void viewChanged();

    private:
        struct State {
            bool visible = true, highlighted = false, isolated = false;
        };
        QString asset;
        std::vector<MaterialSlotRow> rows;
        std::vector<UiText> baseline_names;
        std::vector<UiText> baseline_descriptions;
        std::map<std::uint32_t, State> states;
    };
}
