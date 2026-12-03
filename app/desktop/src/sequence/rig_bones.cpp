#include "rig_bones.hpp"
#include <algorithm>
#include <set>
#include <unordered_map>

namespace qcodex::desktop {
    QHash<int, QByteArray> RigBones::roleNames() const {
        return {
            {Identifier, "boneIdentifier"}, {Label, "boneName"}, {Selected, "boneSelected"}, {Usable, "boneUsable"}};
    }
    QString RigBones::label(const Row &row) const {
        const auto &bone = this->scene->skeleton.bones[row.bone];
        const auto found = labels.find(row.source);
        if (found != labels.end()) {
            if (const auto *label = found->second->find({asset::LabelKind::bone, row.source_bone})) {
                return label->value.value_or(QString::fromStdString(bone.identifier));
            }
        }
        return QString::fromStdString(bone.name.value_or(bone.identifier));
    }
    QVariant RigBones::data(const QModelIndex &index, int role) const {
        if (!index.isValid() || index.row() < 0 || index.row() >= rowCount()) {
            return {};
        }
        const auto &row = this->rows[visible[index.row()]];
        switch (role) {
        case Qt::DisplayRole:
        case Label:
            return label(row);
        case Identifier:
            return QString::fromStdString(this->scene->skeleton.bones[row.bone].identifier);
        case Selected:
            return row.selected;
        case Usable:
            return row.usable;
        default:
            return {};
        }
    }
    void RigBones::resolve_names() {
        labels.clear();
        if (!this->names || !this->names->source ||
            this->names->sources.size() != this->names->source->sources.size()) {
            return;
        }
        for (const auto &row : this->rows) {
            if (!row.source || labels.contains(row.source)) {
                continue;
            }
            for (std::size_t n = 0; n < this->names->sources.size(); ++n) {
                const auto &source = this->names->source->sources[n];
                if (source.asset == row.source->asset && source.lod == row.source->model.selected_lod) {
                    labels.emplace(row.source, &this->names->sources[n]);
                    break;
                }
            }
        }
    }
    std::vector<std::size_t> RigBones::filtered() const {
        std::vector<std::size_t> out;
        for (std::size_t n = 0; n < this->rows.size(); ++n) {
            if (search_text.isEmpty() || label(this->rows[n]).contains(search_text, Qt::CaseInsensitive) ||
                QString::fromStdString(this->scene->skeleton.bones[this->rows[n].bone].identifier)
                    .contains(search_text)) {
                out.push_back(n);
            }
        }
        return out;
    }
    void RigBones::publish(std::shared_ptr<const sequence::Scene> scene,
        std::uint64_t object,
        std::string_view scope_id,
        bool mask,
        const std::optional<std::vector<std::string>> &mask_ids,
        const std::optional<sequence::Mount> &mount,
        bool whole_object) {
        std::vector<Row> rows;
        if (scene) {
            std::set<std::string> seen;
            const bool whole_scene = mask && !object;
            for (const auto &item : scene->objects) {
                if (!whole_scene && item.id != object) {
                    continue;
                }
                const auto *rig = &item;
                const auto scope = scope_id.empty()
                    ? rig->scopes.begin()
                    : std::ranges::find(rig->scopes, scope_id, &composition::AnimationScope::id);
                if (whole_scene || whole_object || scope != rig->scopes.end()) {
                    const auto &bones = whole_scene || whole_object ? rig->bone_map : scope->bones;
                    const auto &model = *scene->sources[rig->source].model;
                    struct Address {
                        const asset::SourceModel *source = nullptr;
                        std::uint32_t bone = 0;
                    };
                    std::vector<Address> local(rig->bone_map.size());
                    // A merged document's first declared part owning a bone supplies
                    // its native label. The verified maps, never raw ordinal guesses,
                    // connect native bone -> document bone -> assembled scene bone.
                    for (const auto &part : model.parts) {
                        for (std::size_t b = 0; b < part.bone_map.size(); ++b) {
                            const auto mapped = part.bone_map[b];
                            if (mapped < local.size() && !local[mapped].source && part.source &&
                                part.source->model.skeleton && b < part.source->model.skeleton->bones.size()) {
                                local[mapped] = {part.source.get(), static_cast<std::uint32_t>(b)};
                            }
                        }
                    }
                    std::unordered_map<std::uint32_t, Address> addresses;
                    for (std::size_t b = 0; b < rig->bone_map.size(); ++b) {
                        addresses.emplace(rig->bone_map[b], local[b]);
                    }
                    std::map<std::string, std::size_t> counts;
                    for (const auto b : bones) {
                        ++counts[scene->skeleton.bones.at(b).identifier];
                    }
                    for (const auto b : bones) {
                        const auto &bone = scene->skeleton.bones.at(b);
                        if (mask && !seen.insert(bone.identifier).second) {
                            continue;
                        }
                        const auto found = addresses.find(b);
                        const auto address = found == addresses.end() ? Address{} : found->second;
                        const bool selected = mask
                            ? (!mask_ids || std::ranges::find(*mask_ids, bone.identifier) != mask_ids->end())
                            : (mount && mount->parent == object && mount->scope == scope->id &&
                                  mount->bone == bone.identifier);
                        rows.push_back(
                            {b, address.bone, address.source, selected, mask || counts[bone.identifier] == 1});
                    }
                }
            }
        }
        const bool same = this->scene == scene && this->rows.size() == rows.size() &&
            std::ranges::equal(this->rows, rows, [](const auto &a, const auto &b) {
            return a.bone == b.bone && a.source == b.source && a.source_bone == b.source_bone && a.usable == b.usable;
        });
        if (same) {
            bool selected = false;
            for (std::size_t n = 0; n < rows.size(); ++n) {
                selected |= this->rows[n].selected != rows[n].selected;
                this->rows[n].selected = rows[n].selected;
            }
            if (selected && rowCount()) {
                emit dataChanged(index(0), index(rowCount() - 1), {Selected});
            }
            return;
        }
        beginResetModel();
        this->scene = std::move(scene);
        this->rows = std::move(rows);
        resolve_names();
        visible = filtered();
        endResetModel();
        emit changed();
    }
    void RigBones::publish_names(std::shared_ptr<const PreviewNames> names) {
        if (this->names == names) {
            return;
        }
        this->names = std::move(names);
        resolve_names();
        const auto next = filtered();
        if (next != visible) {
            beginResetModel();
            visible = next;
            endResetModel();
            emit changed();
        } else if (rowCount()) {
            emit dataChanged(index(0), index(rowCount() - 1), {Qt::DisplayRole, Label});
        }
    }
    void RigBones::search(const QString &value) {
        if (search_text == value) {
            return;
        }
        search_text = value;
        const auto next = filtered();
        if (next == visible) {
            return;
        }
        beginResetModel();
        visible = next;
        endResetModel();
        emit changed();
    }
    bool RigBones::contains(std::string_view identifier, bool require_usable) const {
        return this->scene && std::ranges::any_of(this->rows, [&](const auto &row) {
            return (!require_usable || row.usable) && this->scene->skeleton.bones[row.bone].identifier == identifier;
        });
    }
    std::vector<std::string> RigBones::identifiers() const {
        std::vector<std::string> out;
        if (this->scene) {
            for (const auto &row : this->rows) {
                out.push_back(this->scene->skeleton.bones[row.bone].identifier);
            }
        }
        return out;
    }
}
