#include <qcodex/measurement/scope.hpp>
#include <qcodex/asset_readers/material_declarations.hpp>
#include <qcodex/material_library/bundle.hpp>
#include <stdexcept>
namespace qcodex::asset_readers {
    const material::Bundle &material_declarations() {
        QCODEX_MEASURE_SCOPE(AssetReaders::MaterialDeclarations);
        static const auto value = [] {
            auto bundle = material_library::material_declarations();
            bundle.provider_id = "native";
#include "material_declarations.inc"
            return bundle;
        }();
        return value;
    }
}
