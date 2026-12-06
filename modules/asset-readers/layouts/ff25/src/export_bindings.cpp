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
                {"builtin.model.cast", "builtin.model.fbx", "builtin.model.gltf"},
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
                const bool soundbank = type.hash == 0x2d0f979au || type.hash == 0x58a04714u;
                result.push_back({identity,
                    std::format("{}{:08x}", soundbank ? "ff25.soundbank." : "ff25.native.", type.hash),
                    qcodex::localization::message(
                        "message.export-bindings.native_extraction", {std::string(type.name)}),
                    {std::format("native:25:{:08x}", type.hash)},
                    soundbank ? "builtin.soundbank.json" : "builtin.native.original",
                    soundbank ? std::vector<std::string>{"builtin.soundbank.json", "builtin.native.original"}
                              : std::vector<std::string>{"builtin.native.original"},
                    "qcodex.native",
                    1});
            }
        }
        return result;
    }
}
