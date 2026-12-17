#include <qcodex/material_library/bundle.hpp>
namespace qcodex::material_library {
    const material::Bundle &material_bundle() {
        static const auto value = [] {
            material::Bundle bundle;
            bundle.id = "builtin.materials";
            bundle.revision = "independent-programs-1";
#include "material_bundle_data.inc"
            bundle.models.push_back({"standard", "MaterialSurfaceResponse", "models/common/standard.hlsl", {}, true});
            bundle.models.push_back({"terrain_ordinary_raster",
                "TerrainRasterAttributes",
                "models/common/terrain_ordinary_raster.hlsl",
                {},
                true});
            bundle.models.push_back({"native_scope_colour",
                "NativeScopeColourAttributes",
                "models/iw24/native_scope_colour.hlsl",
                {"iw24_scope_primary"}});
            return bundle;
        }();
        return value;
    }
}
