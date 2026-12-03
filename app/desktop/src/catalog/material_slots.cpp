#include <qcodex/asset/display_name.hpp>
#include <qcodex/materials/image_uploads.hpp>
#include "material_slots.hpp"
#include <algorithm>
#include <tuple>

namespace qcodex::desktop {
    QVariant MaterialSlots::data(const QModelIndex &index, int role) const {
        if (!index.isValid() || index.row() < 0 || std::size_t(index.row()) >= this->rows.size()) {
            return {};
        }
        const auto &row = this->rows[index.row()];
        const auto &state = states.at(row.slot);
        switch (role) {
        case Slot:
            return row.slot;
        case Name:
            return row.name;
        case Description:
            return row.description;
        case SupportLevel:
            return row.support_level;
        case IssueCount:
            return row.issue_count;
        case Visible:
            return state.visible;
        case Highlighted:
            return state.highlighted;
        case Isolated:
            return state.isolated;
        default:
            return {};
        }
    }
    QHash<int, QByteArray> MaterialSlots::roleNames() const {
        return {{Slot, "slot"},
            {Name, "name"},
            {Description, "description"},
            {Visible, "slotVisible"},
            {Highlighted, "highlighted"},
            {Isolated, "isolated"},
            {SupportLevel, "supportLevel"},
            {IssueCount, "issueCount"}};
    }
    void MaterialSlots::publish(QString asset, std::vector<MaterialSlotRow> rows) {
        beginResetModel();
        if (this->asset != asset) {
            states.clear();
            this->asset = std::move(asset);
        }
        this->rows = std::move(rows);
        baseline_names.clear();
        baseline_descriptions.clear();
        for (const auto &row : this->rows) {
            states.try_emplace(row.slot);
            baseline_names.push_back(row.name);
            baseline_descriptions.push_back(row.ordinary_description.value_or(row.description));
        }
        endResetModel();
        emit countChanged();
        emit viewChanged();
    }
    void MaterialSlots::publish_material_diagnostics(
        const materials::PreparedMaterials &materials, const materials::PreparedImageUploads &images) {
        for (std::size_t n = 0; n < rows.size(); ++n) {
            const auto &row = rows[n];
            if (row.mesh >= materials.meshes.size()) {
                continue;
            }
            const auto &mesh = materials.meshes[row.mesh];
            const auto level = mesh.support.checked ? static_cast<int>(mesh.support.level) : -1;
            const auto issues = static_cast<std::uint32_t>(mesh.support.issues.size());
            if (rows[n].support_level != level || rows[n].issue_count != issues) {
                rows[n].support_level = level;
                rows[n].issue_count = issues;
                emit dataChanged(index(static_cast<int>(n)), index(static_cast<int>(n)), {SupportLevel, IssueCount});
            }
            auto detail = baseline_descriptions[n];
            if (mesh.diagnostic) {
                detail = ui_text(mesh.diagnostic->code + ": " + mesh.diagnostic->message);
            } else if (const auto *image = images.failure(mesh)) {
                detail = UiText("image " + std::to_string(image->image) + ": ") +
                    ui_text(image->diagnostic.code + ": " + image->diagnostic.message);
            }
            if (rows[n].description != detail) {
                rows[n].description = std::move(detail);
                emit dataChanged(index(static_cast<int>(n)), index(static_cast<int>(n)), {Description});
            }
        }
    }
    void MaterialSlots::publish_names(const PreviewNames &names) {
        std::map<std::tuple<QString, std::optional<std::uint32_t>, std::uint32_t>, QString> labels;
        for (std::size_t n = 0; n < names.sources.size(); ++n) {
            const auto asset = QString::fromStdString(names.source->sources[n].asset.asset_id);
            for (const auto &label : names.sources[n].labels) {
                if (label.target.kind == asset::LabelKind::material && label.value) {
                    labels.emplace(std::tuple{asset, names.source->sources[n].lod, label.target.index}, *label.value);
                }
            }
        }
        for (std::size_t n = 0; n < this->rows.size(); ++n) {
            auto name = baseline_names[n];
            const auto &row = this->rows[n];
            if (row.label_material) {
                const auto found = labels.find({row.label_asset, row.label_lod, *row.label_material});
                if (found != labels.end()) {
                    name = found->second;
                }
            }
            if (this->rows[n].name == name) {
                continue;
            }
            this->rows[n].name = name;
            emit dataChanged(index(static_cast<int>(n)), index(static_cast<int>(n)), {Name});
        }
    }
    bool MaterialSlots::contains_slot(std::uint32_t slot) const {
        return std::ranges::any_of(rows, [slot](const auto &row) {
            return row.slot == slot;
        });
    }
    void MaterialSlots::setState(int slot, int field, bool value) {
        if (slot < 0 || field < 0 || field > 2 || !contains_slot(static_cast<std::uint32_t>(slot))) {
            return;
        }
        auto &state = states.at(static_cast<std::uint32_t>(slot));
        auto &selected = field == 0 ? state.visible : field == 1 ? state.highlighted : state.isolated;
        if (selected == value) {
            return;
        }
        selected = value;
        const int role = field == 0 ? Visible : field == 1 ? Highlighted : Isolated;
        for (std::size_t n = 0; n < this->rows.size(); ++n) {
            if (this->rows[n].slot == std::uint32_t(slot)) {
                emit dataChanged(index(static_cast<int>(n)), index(static_cast<int>(n)), {role});
            }
        }
        emit viewChanged();
    }
    std::vector<render::MeshViewState> MaterialSlots::mesh_states() const {
        std::vector<render::MeshViewState> out;
        const bool isolate = std::ranges::any_of(this->rows, [&](const auto &row) {
            return states.at(row.slot).isolated;
        });
        for (const auto &row : this->rows) {
            const auto &state = states.at(row.slot);
            if (out.size() <= row.mesh) {
                out.resize(std::size_t(row.mesh) + 1);
            }
            out[row.mesh] = {state.visible && (!isolate || state.isolated), state.highlighted};
        }
        return out;
    }
    void MaterialSlots::resetStates() {
        bool changed = false;
        for (auto &[slot, state] : states) {
            if (!state.visible || state.highlighted || state.isolated) {
                state = {};
                changed = true;
            }
        }
        if (!changed) {
            return;
        }
        if (!this->rows.empty()) {
            emit dataChanged(
                index(0), index(static_cast<int>(this->rows.size() - 1)), {Visible, Highlighted, Isolated});
        }
        emit viewChanged();
    }
}
