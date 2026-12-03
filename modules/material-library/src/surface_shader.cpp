#include <qcodex/material/surface_shader.hpp>
#include <qcodex/material/bundle.hpp>
namespace qcodex::material {
    std::string_view surface_response_source() {
        static const auto sources = [] {
            Bundle bundle;
#include "surface_shaders.inc"
            return bundle.files;
        }();
        return sources.at("surface_response.hlsl");
    }
}
