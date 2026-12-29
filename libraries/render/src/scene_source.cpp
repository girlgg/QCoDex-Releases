#include <qcodex/render/scene_source.hpp>
#include <qcodex/material/bundle.hpp>
#include <qcodex/material/surface_shader.hpp>
namespace qcodex::render {
    namespace {
        const auto &sources() {
            static const auto files = [] {
                material::Bundle bundle;
#include "scene_sources.inc"
                return bundle.files;
            }();
            return files;
        }
    }
    std::string_view decal_surface_source() {
        return sources().at("decal_surface.hlsl");
    }
    std::string_view scene_shader_source(bool dual) {
        static const auto normal = std::string(sources().at("common_scene.hlsl")) + "\n" +
            std::string(sources().at("scene_lights.hlsl")) + "\n" + std::string(decal_surface_source()) + "\n" +
            std::string(sources().at("scene_decals.hlsl"));

        return dual ? sources().at("common_scene_dual.hlsl") : std::string_view(normal);
    }
    std::shared_ptr<const std::string> scene_entry_source(
        const std::shared_ptr<const std::string> &source, std::string_view entry, shader::Stage stage) {
        if (stage == shader::Stage::fragment && source) {
            if (entry == "fs_wire" && source->contains(scene_shader_source(false))) {
                static const auto wire = std::make_shared<const std::string>(scene_shader_source(false));
                return wire;
            }
            if (entry == "fs_path_depth" &&
                (source->contains("void fs_path_depth(VertexOutput input) {}") ||
                    source->contains("void fs_path_depth(VertexOutput input){}"))) {
                static const auto depth = std::make_shared<const std::string>("void fs_path_depth() {}");
                return depth;
            }
        }
        return source;
    }
    std::string_view surface_lighting_source() {
        static const auto lighting =
            std::string(material::ltc_source()) + "\n" + std::string(sources().at("surface_lighting.hlsl"));
        return lighting;
    }
    std::string_view path_common_source() {
        return sources().at("path_common.hlsl");
    }
    std::string_view frame_shader_source(FrameShader shader) {
        if (shader == FrameShader::projected_sun) {
            return sources().at("projected_sun.hlsl");
        }
        if (shader == FrameShader::map_water) {
            static const auto text = std::string(sources().at("common_scene.hlsl")) + "\n" +
                std::string(sources().at("scene_lights.hlsl")) + "\n" +
                "#ifdef QCODEX_WATER_STATIC_SUN_DEPTH\n#define QCODEX_PROJECTED_SUN QCODEX_WATER_STATIC_SUN_DEPTH\n#endif\n" +
                std::string(sources().at("projected_sun.hlsl")) + "\n" +
                std::string(sources().at("map-water-sun-shadow.hlsl")) + "\n" +
                std::string(sources().at("map-water.hlsl"));
            return text;
        }
        if (shader == FrameShader::map_water_sun_moments) {
            static const auto text = std::string("#define QCODEX_WATER_STATIC_SUN_DEPTH 10\n") +
                std::string(sources().at("common_scene.hlsl")) + "\n" +
                "#ifdef QCODEX_WATER_STATIC_SUN_DEPTH\n#define QCODEX_PROJECTED_SUN QCODEX_WATER_STATIC_SUN_DEPTH\n#endif\n" +
                std::string(sources().at("projected_sun.hlsl")) + "\n" +
                std::string(sources().at("map-water-sun-shadow.hlsl")) + "\n" +
                std::string(sources().at("map-water-sun-moments.hlsl"));
            return text;
        }
        if (shader == FrameShader::map_water_depth) {
            return sources().at("map-water-depth.hlsl");
        }
        if (shader == FrameShader::map_veil) {
            return sources().at("map-veil.hlsl");
        }
        if (shader == FrameShader::map_local_exposure) {
            return sources().at("map-local-exposure.hlsl");
        }
        if (shader == FrameShader::map_wind) {
            static const auto text =
                std::string(sources().at("common_scene.hlsl")) + "\n" + std::string(sources().at("map-wind.hlsl"));
            return text;
        }
        if (shader == FrameShader::map_weather_depth) {
            static const auto text = std::string(sources().at("common_scene.hlsl")) + "\n" +
                std::string(sources().at("map-weather-depth.hlsl"));
            return text;
        }
        if (shader == FrameShader::camera_composition) {
            return sources().at("camera_composition.hlsl");
        }
        if (shader == FrameShader::path_screen_trace) {
            static const auto text = std::string("#define QCODEX_PATH_SCREEN 1\n") +
                std::string(scene_shader_source()) + "\n" + std::string(path_common_source()) + "\n" +
                std::string(sources().at("path_trace.hlsl"));
            return text;
        }
        if (shader == FrameShader::path_trace) {
            static const auto text = std::string(scene_shader_source()) + "\n" + std::string(path_common_source()) +
                "\n" + std::string(sources().at("path_trace.hlsl"));
            return text;
        }
        if (shader == FrameShader::deferred_lighting) {
            static const auto text = std::string(scene_shader_source()) + "\n" +
                std::string(material::surface_response_source()) + "\n" + std::string(surface_lighting_source()) +
                "\n" + std::string(material::receiver_normal_overlay_source()) + "\n" +
                std::string(sources().at("deferred_lighting.hlsl"));
            return text;
        }
        if (shader == FrameShader::ray_deform) {
            static const auto text =
                std::string(scene_shader_source()) + "\n" + std::string(sources().at("ray_deform.hlsl"));
            return text;
        }
        if (shader == FrameShader::skin_frame_deformation) {
            static const auto text =
                std::string(scene_shader_source()) + "\n" + std::string(sources().at("skin_frame_deformation.hlsl"));
            return text;
        }
        if (shader == FrameShader::display) {
            static const auto text =
                std::string(scene_shader_source()) + "\n" + std::string(sources().at("display.hlsl"));
            return text;
        }
        return sources().at(shader == FrameShader::depth ? "scene_depth.hlsl" : "composite.hlsl");
    }
}
