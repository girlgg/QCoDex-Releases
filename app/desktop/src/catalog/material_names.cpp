#include "localization/message.hpp"
#include "material_inspector.hpp"
#include <algorithm>

namespace qcodex::desktop {
    void MaterialInspectionRows::publish_names(const asset::AppearanceData &appearance,
        const std::function<std::optional<QString>(asset::LabelKind, std::uint32_t)> &label) {
        for (auto &row : rows) {
            if (row.link == MaterialInspectionRow::Link::material && row.target < appearance.materials.size()) {
                row.name = label(asset::LabelKind::material, row.target)
                               .value_or(QString::fromStdString(appearance.materials[row.target].logical_key));
            }
            if (row.link == MaterialInspectionRow::Link::texture) {
                row.resolved_name = label(asset::LabelKind::image, row.target).value_or(QString{});
            }
        }
        const auto previous = visible;
        filter();
        const auto current = visible;
        visible = previous;
        if (previous != current) {
            beginResetModel();
            visible = current;
            endResetModel();
        } else if (!visible.empty()) {
            emit dataChanged(index(0), index(static_cast<int>(visible.size() - 1)), {Name, ResolvedName});
        }
    }
    std::optional<QString> MaterialInspector::Document::label(asset::LabelKind kind, std::uint32_t index) const {
        if (!names) {
            return {};
        }
        if (composition_source) {
            std::size_t part = 0;
            std::uint32_t local = index;
            if (kind == asset::LabelKind::material) {
                if (index >= composition_materials.size()) {
                    return {};
                }
                std::tie(part, local) = composition_materials[index];
            } else if (kind == asset::LabelKind::image) {
                bool found = false;
                for (std::size_t i = 0; i < composition_parts.size(); ++i) {
                    const auto count = composition_parts[i].materials->appearance
                        ? composition_parts[i].materials->appearance->images.size()
                        : 0;
                    if (local < count) {
                        part = i;
                        found = true;
                        break;
                    }
                    local -= static_cast<std::uint32_t>(count);
                }
                if (!found) {
                    return {};
                }
            } else {
                return {};
            }
            const auto &owner = composition_source->parts[part];
            for (std::size_t n = 0; n < names->source->sources.size(); ++n) {
                if (names->source->sources[n].asset == owner.asset_ref() &&
                    names->source->sources[n].lod == owner.lod()) {
                    const auto *value = names->sources[n].find({kind, local});
                    return value ? value->value : std::optional<QString>{};
                }
            }
            return {};
        }
        if (kind == asset::LabelKind::material && material_source && material_source->material == index) {
            return name;
        }
        const auto *ref = model_source ? &model_source->asset
            : scene_source             ? &scene_source->asset
            : material_source          ? &material_source->asset
                                       : nullptr;
        if (!ref) {
            return {};
        }
        for (std::size_t n = 0; n < names->source->sources.size(); ++n) {
            if (names->source->sources[n].asset == *ref &&
                (!model_source || names->source->sources[n].lod == model_source->model.selected_lod)) {
                const auto found = std::ranges::find_if(names->sources[n].labels, [&](const auto &label) {
                    return label.target == asset::LabelTarget{kind, index};
                });
                return found == names->sources[n].labels.end() ? std::nullopt : found->value;
            }
        }
        return {};
    }
    void MaterialInspector::publish_names(int document, std::shared_ptr<const PreviewNames> names) {
        auto &doc = document == 0 ? geometry : this->material;
        if (!names || !doc.source) {
            return;
        }
        const auto *ref = doc.model_source ? &doc.model_source->asset
            : doc.scene_source             ? &doc.scene_source->asset
            : doc.material_source          ? &doc.material_source->asset
                                           : nullptr;
        if (doc.composition_source) {
            if (diagnostics::Failure verified_failure; !doc.verify(verified_failure)) {
                names_error = ui_text(verified_failure.message);
                emit changed();
                return;
            }
            doc.names = std::move(names);
            apply_names(document);
            return;
        }
        if (!ref) {
            return;
        }
        for (std::size_t n = 0; n < names->source->sources.size(); ++n) {
            if (names->source->sources[n].asset == *ref &&
                (!doc.model_source || names->source->sources[n].lod == doc.model_source->model.selected_lod)) {
                if (diagnostics::Failure verified_failure; !doc.verify(verified_failure)) {
                    names_error = ui_text(verified_failure.message);
                    emit changed();
                    return;
                }
                doc.name = names->sources[n].name;
                doc.names = std::move(names);
                apply_names(document);
                return;
            }
        }
    }
    void MaterialInspector::apply_names(int document) {
        if (!is_open || this->document != document) {
            return;
        }
        const auto &doc = document == 0 ? geometry : this->material;
        if (!doc.names || !doc.appearance) {
            return;
        }
        std::map<asset::LabelTarget, std::optional<QString>> labels;
        const auto *ref = doc.model_source ? &doc.model_source->asset
            : doc.scene_source             ? &doc.scene_source->asset
            : doc.material_source          ? &doc.material_source->asset
                                           : nullptr;
        if (ref) {
            for (std::size_t n = 0; n < doc.names->source->sources.size(); ++n) {
                if (doc.names->source->sources[n].asset == *ref &&
                    (!doc.model_source || doc.names->source->sources[n].lod == doc.model_source->model.selected_lod)) {
                    for (const auto &label : doc.names->sources[n].labels) {
                        labels.emplace(label.target, label.value);
                    }
                }
            }
        }
        if (doc.material_source) {
            labels[{asset::LabelKind::material, doc.material_source->material}] = doc.name;
        }
        row_data.publish_names(*doc.appearance, [&](asset::LabelKind kind, std::uint32_t index) {
            if (doc.composition_source) {
                return doc.label(kind, index);
            }
            const auto found = labels.find({kind, index});
            return found == labels.end() ? std::optional<QString>{} : found->second;
        });
        texture_rows.publish_names(*doc.appearance, [&](asset::LabelKind kind, std::uint32_t index) {
            if (doc.composition_source) {
                return doc.label(kind, index);
            }
            const auto found = labels.find({kind, index});
            return found == labels.end() ? std::optional<QString>{} : found->second;
        });
        if (page.kind == Page::root) {
            title_text = doc.name;
        } else if (page.kind == Page::texture && page.index < doc.appearance->images.size()) {
            title_text =
                doc.label(asset::LabelKind::image, page.index)
                    .value_or(QString::fromStdString(doc.appearance->images[page.index].description.logical_key));
        } else {
            auto material = page.kind == Page::instance ? std::optional(page.index) : std::nullopt;
            if (page.kind == Page::slot) {
                const auto found =
                    std::ranges::find(doc.appearance->model_slots, page.index, &asset::ModelMaterialBinding::slot);
                if (found != doc.appearance->model_slots.end()) {
                    material = found->material;
                }
            }
            if (material && *material < doc.appearance->materials.size()) {
                title_text = doc.label(asset::LabelKind::material, *material)
                                 .value_or(QString::fromStdString(doc.appearance->materials[*material].logical_key));
            }
        }
        emit changed();
    }
}
