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
                {"builtin.model.cast",
                    "builtin.model.fbx",
                    "builtin.model.gltf",
                    "builtin.model.blender",
                    "builtin.model.unreal",
                    "builtin.model.original"},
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
                if (kind == 50) {
                    result.push_back({identity,
                        "ff24.scene",
                        "Map",
                        {"native:24:00000032"},
                        "builtin.scene.package",
                        {"builtin.scene.package", "builtin.scene.original"},
                        "qcodex.scene",
                        1});
                    continue;
                }
                if (kind == 68 || kind == 76 || kind == 69 || kind == 70) {
                    const auto type_id = std::format("native:24:{:08x}", kind);
                    std::vector<std::string> formats{"builtin.file.decoded", "builtin.file.json"};
                    if (kind == 76 || kind == 69) {
                        formats.emplace_back("builtin.file.listing");
                    }
                    formats.emplace_back("builtin.native.original");
                    result.push_back({identity,
                        std::format("ff24.native.{:08x}", kind),
                        localization::Text{std::string(catalog_detail::types[kind].name)},
                        {type_id},
                        "builtin.file.decoded",
                        std::move(formats),
                        "qcodex.native",
                        1});
                    continue;
                }
                result.push_back({identity,
                    std::format("ff24.native.{:08x}", kind),
                    kind == 115      ? localization::Text{"ScriptBundle"}
                        : kind == 71 ? localization::Text{"StringTable"}
                                     : qcodex::localization::message("message.export-bindings.native_extraction",
                                           {std::string(catalog_detail::types[kind].name)}),
                    {std::format("native:24:{:08x}", kind)},
                    kind == 115      ? "builtin.scriptbundle.json"
                        : kind == 71 ? "builtin.stringtable.csv"
                                     : "builtin.native.original",
                    kind == 115      ? std::vector<std::string>{"builtin.scriptbundle.json", "builtin.native.original"}
                        : kind == 71 ? std::vector<std::string>{"builtin.stringtable.csv",
                                           "builtin.stringtable.json",
                                           "builtin.native.original"}
                                     : std::vector<std::string>{"builtin.native.original"},
                    "qcodex.native",
                    1});
            }
        }
        return result;
    }
}
