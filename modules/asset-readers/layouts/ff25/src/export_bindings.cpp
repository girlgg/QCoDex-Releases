#include <qcodex/localization/message.hpp>
#include <qcodex/asset_readers/ff25/exports.hpp>
#include "formats/ff25.hpp"
#include "catalog/source_types.hpp"
#include "native/native_export.hpp"
#include <format>
namespace qcodex::asset_readers::ff25 {
    std::vector<exporting::Binding> export_bindings() {
        const auto identity = formats::format_descriptor().identity;
        std::vector<exporting::Binding> result = {
            {identity,
                "ff25.material",
                qcodex::localization::message("message.catalog-controller.material"),
                {"native:25:d2e4d060"},
                "builtin.material.json",
                {"builtin.material.json"},
                "qcodex.material",
                1},
            {identity,
                "ff25.image",
                qcodex::localization::message("message.material-inspector.image"),
                {"native:25:b35135fa"},
                "builtin.image.png",
                {"builtin.image.png", "builtin.image.dds"},
                "qcodex.image",
                1},
            {identity,
                "ff25.model",
                qcodex::localization::message("ui.AssemblyPane.model"),
                {"native:25:ddc67364"},
                "builtin.model.cast",
                {"builtin.model.cast",
                    "builtin.model.fbx",
                    "builtin.model.gltf",
                    "builtin.model.blender",
                    "builtin.model.unreal"},
                "qcodex.model",
                1},
            {identity,
                "ff25.animation",
                qcodex::localization::message("ui.Main.animation"),
                {"native:25:622d3ebe"},
                "builtin.animation.cast",
                {"builtin.animation.cast", "builtin.animation.fbx", "builtin.animation.gltf"},
                "qcodex.animation",
                1},
            {identity,
                "ff25.audio",
                qcodex::localization::message("ui.AudioPane.audio"),
                {"native:25:91df41b0"},
                "builtin.audio.wav",
                {"builtin.audio.wav", "builtin.audio.flac"},
                "qcodex.audio",
                1}};
        for (const auto &type : source_types) {
            if (native::native_export_type(type.hash)) {
                if (type.hash == 0x02dbd7a1u) {
                    result.push_back({identity,
                        "ff25.scene",
                        "Map",
                        {"native:25:02dbd7a1"},
                        "builtin.scene.package",
                        {"builtin.scene.package", "builtin.scene.original"},
                        "qcodex.scene",
                        1});
                    continue;
                }
                if (type.hash == 0x3d578c37u || type.hash == 0x766d0767u || type.hash == 0x335a9d59u ||
                    type.hash == 0xca4dca9fu) {
                    const auto type_id = std::format("native:25:{:08x}", type.hash);
                    std::vector<std::string> formats{"builtin.file.decoded", "builtin.file.json"};
                    if (type.hash == 0x766d0767u || type.hash == 0x335a9d59u) {
                        formats.emplace_back("builtin.file.listing");
                    }
                    formats.emplace_back("builtin.native.original");
                    result.push_back({identity,
                        std::format("ff25.native.{:08x}", type.hash),
                        localization::Text{std::string(type.name)},
                        {type_id},
                        "builtin.file.decoded",
                        std::move(formats),
                        "qcodex.native",
                        1});
                    continue;
                }
                result.push_back({identity,
                    std::format("ff25.native.{:08x}", type.hash),
                    type.hash == 0xc8f5d7e2u ? localization::Text{"ScriptBundle"}
                        : type.hash == 0x0121073cu
                        ? localization::Text{"StringTable"}
                        : qcodex::localization::message(
                              "message.export-bindings.native_extraction", {std::string(type.name)}),
                    {std::format("native:25:{:08x}", type.hash)},
                    type.hash == 0xc8f5d7e2u       ? "builtin.scriptbundle.json"
                        : type.hash == 0x0121073cu ? "builtin.stringtable.csv"
                                                   : "builtin.native.original",
                    type.hash == 0xc8f5d7e2u
                        ? std::vector<std::string>{"builtin.scriptbundle.json", "builtin.native.original"}
                        : type.hash == 0x0121073cu ? std::vector<std::string>{"builtin.stringtable.csv",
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
