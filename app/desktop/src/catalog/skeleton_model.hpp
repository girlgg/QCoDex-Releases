#pragma once
#include "localization/message.hpp"
#include "preview/name_updater.hpp"
#include <qcodex/composition/model.hpp>
#include <map>
#include <set>
#include <QAbstractListModel>

namespace qcodex::sequence {
    struct Scene;
}

namespace qcodex::desktop {
    /** @brief 已保留参考骨架的可展开层级投影；不修改姿态或绑定。 */
    class SkeletonModel final : public QAbstractListModel {
        Q_OBJECT
        Q_PROPERTY(bool available READ available NOTIFY changed)
        Q_PROPERTY(QVariant summary READ summary NOTIFY changed)
        Q_PROPERTY(QVariant diagnostic READ diagnostic NOTIFY changed)
    public:
        enum Role {
            BoneIndex = Qt::UserRole + 1,
            BoneName,
            Identifier,
            ParentIndex,
            NameResolved,
            TreeDepth,
            HasChildren,
            Expanded
        };
        explicit SkeletonModel(QObject *parent = nullptr) : QAbstractListModel(parent) {}
        int rowCount(const QModelIndex &parent = {}) const override;
        QVariant data(const QModelIndex &, int role) const override;
        QHash<int, QByteArray> roleNames() const override;
        bool available() const {
            return bool(this->skeleton) || bool(source && source->model.skeleton_diagnostic);
        }
        UiText summary() const;
        UiText diagnostic() const;
        void replace(std::shared_ptr<const asset::SourceModel>);
        void replace(std::shared_ptr<const asset::SourceGeometryPreview>);
        void replace(std::shared_ptr<const composition::ModelDocument>);
        /** @brief 发布已组装骨架，保留共享场景所有权及实际父索引。 */
        void replace(std::shared_ptr<const sequence::Scene>);
        void publish_names(std::shared_ptr<const PreviewNames>);
        /// @brief 展开指定原始骨骼索引的子层级，仅重建行索引，不实例化 Qt 节点。
        Q_INVOKABLE void setExpanded(int bone, bool expanded);
        Q_INVOKABLE int rowForBone(int bone) const;
    signals:
        /// @brief 来源骨架已替换；名称更新与层级展开不触发，供视图清除旧选择。
        void hierarchyReplaced();
        void changed();

    private:
        const PreviewLabel *label(std::uint32_t) const;
        bool named(std::uint32_t) const;
        void count_names();
        void rebuild_hierarchy();
        void rebuild_visible();
        std::vector<std::optional<std::uint32_t>> scene_parents;
        std::vector<std::vector<std::uint32_t>> children;
        std::vector<std::uint32_t> roots;
        std::vector<std::pair<std::uint32_t, int>> visible;
        std::set<std::uint32_t> expanded_bones;
        std::shared_ptr<const asset::SourceModel> source;
        std::shared_ptr<const asset::SourceGeometryPreview> preview;
        std::shared_ptr<const asset::SkeletonData> skeleton;
        std::shared_ptr<const composition::ModelDocument> composition;
        std::map<std::uint32_t, PreviewLabel> composition_labels;
        std::shared_ptr<const PreviewNames> names;
        const PreviewLabelSource *labels = nullptr;
        std::size_t named_bones = 0;
    };
}
