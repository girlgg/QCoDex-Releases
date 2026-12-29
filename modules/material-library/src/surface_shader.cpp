#include <qcodex/material/surface_shader.hpp>
#include <qcodex/material/bundle.hpp>
namespace qcodex::material {
    namespace {
        const auto &surface_shaders() {
            static const auto sources = [] {
                Bundle bundle;
#include "surface_shaders.inc"
                return bundle.files;
            }();
            return sources;
        }
    }

    std::string_view ltc_source() {
        return surface_shaders().at("ltc.hlsl");
    }

    std::string_view surface_input_source() {
        return surface_shaders().at("surface_input.hlsl");
    }

    std::string_view surface_response_source() {
        return surface_shaders().at("surface_response.hlsl");
    }

    std::string_view receiver_normal_overlay_source() {
        return surface_shaders().at("receiver_normal_overlay.hlsl");
    }
    std::string_view quad_surface_source() {
        return surface_shaders().at("quad_surface.hlsl");
    }
}
