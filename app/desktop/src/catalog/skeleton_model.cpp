#include "localization/message.hpp"
#include "skeleton_model.hpp"
#include <qcodex/sequence/scene.hpp>

namespace qcodex::desktop {
    int SkeletonModel::rowCount(const QModelIndex &parent) const {
        return parent.isValid() ? 0 : static_cast<int>(visible.size());
    }
    const PreviewLabel *SkeletonModel::label(std::uint32_t index) const {
        if (this->labels) {
            return this->labels->find({asset::LabelKind::bone, index});
        }
        const auto at = composition_labels.find(index);
        return at == composition_labels.end() ? nullptr : &at->second;
    }
    bool SkeletonModel::named(std::uint32_t index) const {
        if (const auto *value = label(index)) {
            return value->value.has_value();
        }
        return this->skeleton->bones[index].name.has_value();
    }
    void SkeletonModel::count_names() {
        named_bones = 0;
        for (std::size_t i = 0; skeleton && i < skeleton->bones.size(); ++i) {
            named_bones += named(static_cast<std::uint32_t>(i));
        }
    }
    QVariant SkeletonModel::data(const QModelIndex &index, int role) const {
        if (!index.isValid() || index.column() != 0 || index.row() < 0 || index.row() >= rowCount()) {
            return {};
        }
        const auto [row, depth] = visible[index.row()];
        const auto &bone = this->skeleton->bones[row];
        switch (role) {
        case BoneIndex:
            return row;
        case Qt::DisplayRole:
        case BoneName:
            if (const auto *value = label(row)) {
                return value->value.value_or(QString::fromStdString(bone.identifier));
            }
            return QString::fromStdString(bone.name.value_or(bone.identifier));
        case Identifier:
            return QString::fromStdString(bone.identifier);
        case ParentIndex: {
            const auto parent = scene_parents.empty() ? bone.parent : scene_parents[row];
            return parent ? QString::number(*parent)
                               : qcodex::desktop::ui_message("message.skeleton-model.root");
        }
        case NameResolved:
            return named(row);
        case TreeDepth:
            return depth;
        case HasChildren:
            return !children[row].empty();
        case Expanded:
            return expanded_bones.contains(row);
        default:
            return {};
        }
    }
    QHash<int, QByteArray> SkeletonModel::roleNames() const {
        return {{BoneIndex, "boneIndex"},
            {BoneName, "boneName"},
            {Identifier, "boneIdentifier"},
            {ParentIndex, "parentIndex"},
            {NameResolved, "nameResolved"},
            {TreeDepth, "treeDepth"},
            {HasChildren, "hasChildren"},
            {Expanded, "expanded"}};
    }
    UiText SkeletonModel::summary() const {
        return this->skeleton
            ? qcodex::desktop::ui_message("message.skeleton-model.skeleton_bones_names_resolved_reference_pose",
                  {skeleton->bones.size(), named_bones})
            : qcodex::desktop::ui_message("message.skeleton-model.skeleton_unavailable");
    }
    UiText SkeletonModel::diagnostic() const {
        if (!this->source || !this->source->model.skeleton_diagnostic) {
            return {};
        }
        return (this->source->model.skeleton
                       ? qcodex::desktop::ui_message("message.skeleton-model.bind_pose_not_verified")
                       : qcodex::desktop::ui_message("message.skeleton-model.skeleton_unavailable_2")) +
            ui_text(this->source->model.skeleton_diagnostic->message);
    }
    void SkeletonModel::replace(std::shared_ptr<const asset::SourceModel> source) {
        beginResetModel();
        scene_parents.clear();
        this->labels = nullptr;
        this->names.reset();
        this->source = std::move(source);
        preview.reset();
        this->composition.reset();
        composition_labels.clear();
        this->skeleton = this->source && this->source->model.skeleton
            ? std::shared_ptr<const asset::SkeletonData>(this->source, &*this->source->model.skeleton)
            : nullptr;
        rebuild_hierarchy();
        count_names();
        endResetModel();
        emit hierarchyReplaced();
        emit changed();
    }
    void SkeletonModel::replace(std::shared_ptr<const composition::ModelDocument> source) {
        beginResetModel();
        scene_parents.clear();
        this->source.reset();
        preview.reset();
        this->labels = nullptr;
        this->names.reset();
        composition_labels.clear();
        this->composition = std::move(source);
        this->skeleton = this->composition && this->composition->skeleton
            ? std::shared_ptr<const asset::SkeletonData>(this->composition, &*this->composition->skeleton)
            : nullptr;
        rebuild_hierarchy();
        count_names();
        endResetModel();
        emit hierarchyReplaced();
        emit changed();
    }
    void SkeletonModel::replace(std::shared_ptr<const asset::SourceGeometryPreview> source) {
        beginResetModel();
        scene_parents.clear();
        this->source.reset();
        this->composition.reset();
        composition_labels.clear();
        this->labels = nullptr;
        this->names.reset();
        preview = std::move(source);
        this->skeleton = preview && preview->skeleton
            ? std::shared_ptr<const asset::SkeletonData>(preview, &*preview->skeleton)
            : nullptr;
        rebuild_hierarchy();
        count_names();
        endResetModel();
        emit hierarchyReplaced();
        emit changed();
    }
    void SkeletonModel::replace(std::shared_ptr<const sequence::Scene> scene) {
        if (!scene || skeleton.get() == &scene->skeleton) {
            return;
        }
        beginResetModel();
        source.reset();
        preview.reset();
        composition.reset();
        names.reset();
        labels = nullptr;
        composition_labels.clear();
        skeleton = std::shared_ptr<const asset::SkeletonData>(scene, &scene->skeleton);
        scene_parents = scene->bone_parents;
        rebuild_hierarchy();
        count_names();
        endResetModel();
        emit hierarchyReplaced();
        emit changed();
    }
    void SkeletonModel::rebuild_hierarchy() {
        children.clear();
        roots.clear();
        expanded_bones.clear();
        if (skeleton) {
            children.resize(skeleton->bones.size());
            for (std::uint32_t n = 0; n < skeleton->bones.size(); ++n) {
                const auto parent = scene_parents.empty() ? skeleton->bones[n].parent : scene_parents[n];
                if (parent && *parent < children.size() && *parent != n) {
                    children[*parent].push_back(n);
                } else {
                    roots.push_back(n);
                    expanded_bones.insert(n);
                }
            }
        }
        rebuild_visible();
    }
    void SkeletonModel::rebuild_visible() {
        visible.clear();
        std::vector<std::pair<std::uint32_t, int>> pending;
        for (auto it = roots.rbegin(); it != roots.rend(); ++it) {
            pending.emplace_back(*it, 0);
        }
        std::set<std::uint32_t> visited;
        while (!pending.empty()) {
            const auto [bone, depth] = pending.back();
            pending.pop_back();
            if (!visited.insert(bone).second) {
                continue;
            }
            visible.emplace_back(bone, depth);
            if (expanded_bones.contains(bone)) {
                for (auto it = children[bone].rbegin(); it != children[bone].rend(); ++it) {
                    pending.emplace_back(*it, depth + 1);
                }
            }
        }
    }
    void SkeletonModel::setExpanded(int bone, bool expanded) {
        if (bone < 0 || std::size_t(bone) >= children.size() || children[bone].empty() ||
            expanded_bones.contains(bone) == expanded) {
            return;
        }
        beginResetModel();
        if (expanded) {
            expanded_bones.insert(bone);
        } else {
            expanded_bones.erase(bone);
        }
        rebuild_visible();
        endResetModel();
    }
    int SkeletonModel::rowForBone(int bone) const {
        for (std::size_t n = 0; n < visible.size(); ++n) {
            if (visible[n].first == bone) {
                return static_cast<int>(n);
            }
        }
        return -1;
    }
    void SkeletonModel::publish_names(std::shared_ptr<const PreviewNames> names) {
        if (!names || names->sources.size() != names->source->sources.size()) {
            return;
        }
        if (this->composition) {
            composition_labels.clear();
            for (const auto &part : this->composition->parts) {
                for (std::size_t n = 0; n < names->sources.size(); ++n) {
                    if (names->source->sources[n].asset == part.asset_ref() &&
                        names->source->sources[n].lod == part.lod()) {
                        for (const auto &label : names->sources[n].labels) {
                            if (label.target.kind == asset::LabelKind::bone &&
                                label.target.index < part.bone_map.size()) {
                                composition_labels[part.bone_map[label.target.index]] = label;
                            }
                        }
                    }
                }
            }
            this->names = std::move(names);
            count_names();
            if (rowCount()) {
                emit dataChanged(index(0), index(rowCount() - 1), {Qt::DisplayRole, BoneName, NameResolved});
            }
            emit changed();
            return;
        }
        if (!this->source && !preview) {
            return;
        }
        for (std::size_t n = 0; n < names->sources.size(); ++n) {
            const auto &identity = names->source->sources[n];
            if (identity.asset != (this->source ? this->source->asset : preview->asset) ||
                identity.lod !=
                    (this->source ? std::optional{this->source->model.selected_lod} : preview->selected_lod)) {
                continue;
            }
            this->names = std::move(names);
            this->labels = &this->names->sources[n];
            count_names();
            if (rowCount()) {
                emit dataChanged(index(0), index(rowCount() - 1), {Qt::DisplayRole, BoneName, NameResolved});
            }
            emit changed();
            return;
        }
    }
}
