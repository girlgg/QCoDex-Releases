#include <qcodex/localization/message.hpp>
#include <qcodex/asset_readers/ff24/exports.hpp>
#include "formats/ff24.hpp"
#include "catalog/types.hpp"
#include <format>
namespace qcodex::asset_readers::ff24 {
    std::vector<exporting::Binding> export_bindings() {
        const auto identity = formats::format_descriptor().identity;
        std::vector<exporting::Binding> result = {{identity,
                                                      "ff24.animation",
                                                      qcodex::localization::message("ui.Main.animation"),
                                                      {"native:24:00000007"},
                                                      "builtin.animation.cast",
                                                      {"builtin.animation.cast",
                                                          "builtin.animation.fbx",
                                                          "builtin.animation.gltf",
                                                          "builtin.animation.original"},
                                                      "qcodex.animation",
                                                      1},
            {identity,
                "ff24.material",
                qcodex::localization::message("message.catalog-controller.material"),
                {"native:24:0000000b"},
                "builtin.material.json",
                {"builtin.material.json"},
                "qcodex.material",
                1},
            {identity,
                "ff24.image",
                qcodex::localization::message("message.material-inspector.image"),
                {"native:24:00000015"},
                "builtin.image.png",
                {"builtin.image.png", "builtin.image.dds"},
                "qcodex.image",
                1},
            {identity,
                "ff24.model",
                qcodex::localization::message("ui.AssemblyPane.model"),
                {"native:24:00000009"},
                "builtin.model.cast",
                {"builtin.model.cast", "builtin.model.fbx", "builtin.model.gltf", "builtin.model.original"},
                "qcodex.model",
                1},
            {identity,
                "ff24.audio",
                localization::message("ui.AudioPane.audio"),
                {"native:24:000000c1"},
                "builtin.audio.wav",
                {"builtin.audio.wav", "builtin.audio.flac"},
                "qcodex.audio",
                1}};
        for (std::size_t kind = 0; kind < catalog_detail::types.size(); ++kind) {
            if (kind != 7 && kind != 9 && kind != 11 && kind != 21 && kind != 193) {
                result.push_back({identity,
                    std::format("ff24.native.{:08x}", kind),
                    qcodex::localization::message(
                        "message.export-bindings.native_extraction", {std::string(catalog_detail::types[kind].name)}),
                    {std::format("native:24:{:08x}", kind)},
                    "builtin.native.original",
                    {"builtin.native.original"},
                    "qcodex.native",
                    1});
            }
        }
        return result;
    }
}
