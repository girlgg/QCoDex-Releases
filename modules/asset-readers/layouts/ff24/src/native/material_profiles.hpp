#pragma once
#include <string_view>
#include <utility>
namespace qcodex::asset_readers::ff24::native::rules {
    struct SurfaceProgram {
        std::string_view pixel;
        std::size_t constants, textures;
        bool face_oriented;
    };
    struct TransparentProgram {
        std::string_view pixel, vertex;
        std::size_t constants, textures;
        bool face_oriented, premultiplied;
    };
#include "material_profiles.inc"
}
