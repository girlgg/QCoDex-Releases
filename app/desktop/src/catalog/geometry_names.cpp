#include "geometry_preview.hpp"
#include <algorithm>

namespace qcodex::desktop {
    void GeometryPreview::publish_composition_names(const QVariantMap &labels) {
        if (!value.composition_source) {
            return;
        }
        bool changed = false;
        for (auto it = labels.cbegin(); it != labels.cend(); ++it) {
            if (value.info.value(it.key()) != it.value()) {
                value.info[it.key()] = it.value();
                changed = true;
            }
        }
        if (changed) {
            emit infoChanged();
        }
    }
    bool GeometryPreview::publish_names(
        std::shared_ptr<const PreviewNames> names, diagnostics::Failure &operation_failure) {
        const auto *ref = value.model_source ? &value.model_source->asset
            : value.scene_source             ? &value.scene_source->asset
            : value.preview_source           ? &value.preview_source->asset
                                             : nullptr;
        if (!names || names->sources.size() != names->source->sources.size()) {
            return true;
        }
        if (!ref) {
            this->names = std::move(names);
            material_slot_rows.publish_names(*this->names);
            skeleton.publish_names(this->names);
            emit namesChanged();
            return true;
        }
        for (std::size_t n = 0; n < names->sources.size(); ++n) {
            if (names->source->sources[n].asset != *ref) {
                continue;
            }
            if (value.model_source && names->source->sources[n].lod != value.model_source->model.selected_lod) {
                continue;
            }
            if (value.preview_source && names->source->sources[n].lod != value.preview_source->selected_lod) {
                continue;
            }
            if (value.source && value.source->lease) {
                if (!value.source->lease->verify(operation_failure)) {
                    return false;
                }
            }
            value.info[QStringLiteral("name")] = names->sources[n].name;
            for (const auto *key : {"internalName", "chineseName", "englishName"}) {
                value.info[key] = names->sources[n].display_names.value(key);
            }
            this->names = std::move(names);
            material_slot_rows.publish_names(*this->names);
            skeleton.publish_names(this->names);
            emit infoChanged();
            emit namesChanged();
            return true;
        }

        return true;
    }
} // namespace qcodex::desktop
