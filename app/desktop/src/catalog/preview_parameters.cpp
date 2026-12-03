#include "catalog_controller.hpp"

namespace qcodex::desktop {
    void CatalogController::readConfiguredPreview(int maxEdge) {
        if (closing || !current_installation || !selected_ref || !parameters.valid()) {
            return;
        }
        if (selected_index.value(QStringLiteral("animationAvailable")).toBool()) {
            read_original_asset(*selected_ref, selected_index.value(QStringLiteral("name")).toString());
            return;
        }
        const auto id = parameters.previewer_id();
        const auto configuration = parameters.configuration();
        if (id == "builtin.preview.model") {
            readModel(configuration.values.at("lod").as<int>(), maxEdge);
        } else if (id == "builtin.preview.scene") {
            readScene(maxEdge);
        } else if (id == "builtin.preview.shape" || id == "builtin.preview.surface_set") {
            open_media(MediaDocument::Kind::shape, 0);
        } else if (id == "builtin.preview.image") {
            const auto &mip = configuration.values.at("mip");
            readImage(mip.is_null() ? -1 : mip.as<int>(), maxEdge);
        } else if (id == "builtin.preview.material") {
            readMaterialPreview(maxEdge);
        } else if (id == "builtin.preview.audio") {
            audio_controller.open(*current_installation,
                *selected_ref,
                selected_index.value(QStringLiteral("name")).toString(),
                true,
                configuration);
        } else if (id == "builtin.preview.record") {
            readRecord();
        } else if (id == "builtin.preview.data") {
            begin_record_preview(true);
        }
    }
}
