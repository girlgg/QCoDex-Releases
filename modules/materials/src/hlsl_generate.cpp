#include <qcodex/materials/binding_layout.hpp>
#include <qcodex/localization/message.hpp>
#include "internal.hpp"
#include <algorithm>
#include <cmath>
#include <charconv>
#include <format>

namespace qcodex::materials::detail {
    std::string float_literal(float f) {
        char buffer[64];
        const auto [end, error] = std::to_chars(buffer, buffer + 64, f);
        if (error != std::errc{}) {
            diagnostics::fatal(localization::render(
                qcodex::localization::message("message.hlsl-generate.hlsl_float_formatting_failed")));
        }
        std::string out(buffer, end);
        if (out.find_first_of(".eE") == out.npos) {
            out += ".0";
        }
        return out;
    }
    namespace {
        void replace(std::string &text, std::string_view from, std::string_view to) {
            std::size_t at = 0;
            while ((at = text.find(from, at)) != text.npos) {
                text.replace(at, from.size(), to);
                at += to.size();
            }
        }
        void uniform_array(
            std::string &out, std::string_view type, std::string_view name, std::size_t count, std::size_t binding) {
            out += std::format(
                "struct {}_block {{ {} values[{}]; }};\n[[vk::binding({}, 1)]] ConstantBuffer<{}_block> {};\n",
                name,
                type,
                count,
                binding,
                name,
                name);
        }
        void uniform(std::string &out,
            std::string_view type,
            std::string_view name,
            const std::vector<std::pair<std::string, ParameterType>> &fields,
            std::uint32_t group,
            std::size_t binding) {
            out += std::format("struct {} {{\n", type);
            for (const auto &f : layout(fields).fields) {
                out += std::format("    [[vk::offset({})]] {} {}{};\n",
                    f.offset,
                    f.type.hlsl(),
                    f.name,
                    f.type.array_count ? std::format("[{}]", f.type.array_count) : "");
            }
            out += std::format("}};\n[[vk::binding({}, {})]] ConstantBuffer<{}> {};\n", binding, group, type, name);
        }
        std::size_t sampler_owner(const Declaration::array_t &textures, std::size_t index) {
            while (textures[index].contains("sampler_share_with")) {
                const auto owner = textures[index].at("sampler_share_with").get_string();
                const auto found = std::find_if(textures.begin(), textures.begin() + index, [&](const auto &v) {
                    return v.at("name").get_string() == owner;
                });
                if (found == textures.begin() + index) {
                    diagnostics::fatal(localization::render(
                        qcodex::localization::message("message.hlsl-generate.missing_hlsl_sampler_owner")));
                }
                index = static_cast<std::size_t>(found - textures.begin());
            }
            return index;
        }
        void availability(std::string &out, std::string_view name, std::string_view source) {
            out += std::format("bool {}_is_resident() {{ return {}.x != 0u; }}\n", name, source);
            out += std::format(
                "bool {}_has_source_mip(uint mip) {{ return {}.x != 0u && {}.y == mip; }}\n", name, source, source);
            out += std::format(
                "bool {}_has_source_mip_chain() {{ uint4 source = {}; return source.x != 0u && source.y != 4294967295u && source.w != 0u && source.y < source.w && source.z == source.w - source.y; }}\n",
                name,
                source);
        }
        void resource_bindings(std::string &out, const Declaration &resources, const Declaration &bindings) {
            for (const auto &b : bindings.get_array()) {
                const auto id = b.at("resource").get_string();
                const auto resource =
                    std::find_if(resources.get_array().begin(), resources.get_array().end(), [&](const auto &r) {
                    return r.at("id").get_string() == id;
                });
                if (resource == resources.get_array().end()) {
                    diagnostics::fatal(localization::render(qcodex::localization::message(
                        "message.hlsl-generate.missing_hlsl_preparation_resource", {id})));
                }
                const auto access = b.at("access").get_string();
                std::string type, attributes;
                if (access == "read_write_storage_buffer") {
                    type = "RWStructuredBuffer<uint>";
                } else if (access == "read_only_storage_buffer") {
                    type = "StructuredBuffer<uint>";
                } else if (access == "sampler" || access == "non_filtering_sampler") {
                    type = "SamplerState";
                } else if (access == "write_storage_texture") {
                    const auto &shape = resource->at("shape");
                    const auto kind = shape.at("kind").get_string(), format = shape.at("format").get_string();
                    const auto dimension = kind == "texture2d" ? "2D"
                        : kind == "texture2d_array"            ? "2DArray"
                        : kind == "texture3d"                  ? "3D"
                                                               : nullptr;
                    const auto image_format = format == "rgba8_unorm" ? "rgba8"
                        : format == "r32_float"                       ? "r32f"
                        : format == "rgba32_float"                    ? "rgba32f"
                                                                      : nullptr;
                    if (!dimension || !image_format) {
                        diagnostics::fatal(localization::render(qcodex::localization::message(
                            "message.hlsl-generate.invalid_hlsl_preparation_storage_texture_shape")));
                    }
                    type = std::format("RWTexture{}<{}>", dimension, format == "r32_float" ? "float" : "float4");
                    // NonReadable (25) preserves the write-only resource contract.
                    attributes = std::format("[[vk::ext_decorate(25)]] [[vk::image_format(\"{}\")]] ", image_format);
                } else {
                    const auto dimension = access == "sampled_texture2d" ? "2D"
                        : access == "sampled_texture2d_array"            ? "2DArray"
                        : access == "sampled_texture3d"                  ? "3D"
                        : access == "sampled_texture2d_multisampled"     ? "2DMS"
                                                                         : nullptr;
                    if (!dimension) {
                        diagnostics::fatal(localization::render(qcodex::localization::message(
                            "message.hlsl-generate.invalid_hlsl_preparation_access", {access})));
                    }
                    type = std::format("Texture{}<float4>", dimension);
                }
                out += std::format("{}[[vk::binding({}, 3)]] {} engine_preparation_{};\n",
                    attributes,
                    declarations::builtin<std::uint32_t>(b.at("binding")),
                    type,
                    id);
            }
        }
    }
    std::string hlsl_bindings(const Declaration &m, bool ray) {
        std::string out = "// Generated from the algorithm declaration.\n";
        if (ray) {
            out += R"hlsl(#define QCODEX_MATERIAL_RAY_STAGE 1
float engine_screen_normal_variance(float3 normal) { return 0.0; }
float engine_uv_footprint(float2 uv) { return 0.0; }
)hlsl";
        } else {
            out += R"hlsl(float engine_screen_normal_variance(float3 normal) {
    float3 dx = ddx_fine(normal);
    float3 dy = ddy_fine(normal);
    return dot(dx, dx) + dot(dy, dy);
}
float engine_uv_footprint(float2 uv) {
    return max(length(ddx_fine(uv)), length(ddy_fine(uv)));
}
)hlsl";
        }
        const auto shading = declarations::builtin_optional(m, "shading_model", std::string("standard"));
        if (shading == "packed_native077") {
            if (ray) {
                out += R"hlsl(float4 engine_projected_weather_constants(uint row) { return 0.0; }
uint2 engine_projected_weather_extent() { return uint2(1, 1); }
float engine_projected_weather_depth(int2 at) { return 0.0; }
float4 engine_projected_weather_rain(float2 uv) { return 0.0; }
)hlsl";
            } else {
                out += R"hlsl(#define QCODEX_MAP_PROJECTED_WEATHER 1
[[vk::binding(43, 0)]] Texture2D<float> engine_weather_depth;
[[vk::binding(44, 0)]] Texture2D<float4> engine_weather_rain;
[[vk::binding(45, 0)]] SamplerState engine_weather_sampler;
[[vk::binding(46, 0)]] cbuffer WeatherProjection {
    float4 engine_weather_rows[4];
};
float4 engine_projected_weather_constants(uint row) { return engine_weather_rows[row]; }
uint2 engine_projected_weather_extent() {
    uint width, height;
    engine_weather_depth.GetDimensions(width, height);
    return uint2(width, height);
}
float engine_projected_weather_depth(int2 at) { return engine_weather_depth.Load(int3(at, 0)); }
float4 engine_projected_weather_rain(float2 uv) { return engine_weather_rain.SampleLevel(engine_weather_sampler, uv, 0.0); }
)hlsl";
            }
        }
        if (!ray && declarations::builtin_optional(m, "map_static_decals", false)) {
            out += R"hlsl(float3 engine_map_decal_albedo(Surface s, float3 albedo) {
    float3 normal = s.world_normal;
    float reflectance = 0.0, smoothness = 0.0, occlusion = 1.0;
    scene_project_static_decals(s.world_position, s.world_normal, false, albedo, normal, reflectance, smoothness, occlusion);
    return albedo;
}
void engine_map_decal_surface(Surface s, inout float3 albedo, inout float3 normal, inout float reflectance,
    inout float smoothness, inout float occlusion) {
    scene_project_static_decals(s.world_position, s.world_normal, true, albedo, normal, reflectance, smoothness, occlusion);
}
)hlsl";
        } else {
            out += "float3 engine_map_decal_albedo(Surface s, float3 albedo) { return albedo; }\n";
            out += "void engine_map_decal_surface(Surface s, inout float3 albedo, inout float3 normal, "
                   "inout float reflectance, inout float smoothness, inout float occlusion) {}\n";
        }
        if (m.at("id").get_string() == "engine.geometry") {
            if (!ray && declarations::builtin_optional(m, "map_surface_lightmap", false)) {
                out += R"hlsl(float3 engine_inspection_baked_lighting(Surface s) {
    const float3 n = normalize(s.world_normal);
    return scene_baked_irradiance(s.baked_sample, s.world_position, n) +
        scene_surface_lightmap_irradiance(s.baked_sample, s.lightmap_uv, n, n, s.world_tangent);
}
)hlsl";
            } else {
                out += "float3 engine_inspection_baked_lighting(Surface s) { return 0.0; }\n";
            }
        }
        if (declarations::builtin_optional(m, "mesh_source_buffer", false)) {
            out += "[[vk::binding(2, 2)]] ByteAddressBuffer engine_mesh_source_buffer;\n";
        }
        std::vector<std::pair<std::string, ParameterType>> ps = {
            {"engine_alpha_cutoff", {}}, {"engine_material_flags", {shader::Scalar::u32}}};
        for (const auto &p : declaration_array(m, "param")) {
            ps.emplace_back(p.at("name").get_string(), parameter_type(p.at("type")));
        }
        uniform(out, "MaterialParams", "params", ps, 1, BindingLayout::parameters);
        if (!ray && m.contains("map_surface_weather")) {
            out += std::format(
                "float3 engine_map_surface_weather() {{ return float3(params.{}, frame.map_weather.x); }}\n",
                m.at("map_surface_weather").get_string());
        } else {
            out += "float3 engine_map_surface_weather() { return 0.0; }\n";
        }
        out += "bool engine_source_record_validated() { return (params.engine_material_flags & 4u) != 0u; }\n";
        const auto &textures = declaration_array(m, "texture");
        const auto count = textures.size();
        const auto metric = material_bindings.metrics(count);
        if (count) {
            uniform_array(out, "float4", "engine_texture_metrics", count, metric);
            out += R"hlsl(float2 engine_physical_uv(float2 uv, float4 metrics) {
    if (all(metrics.xy == 1.0)) return uv;
    float2 logical = uv;
    for (uint axis = 0u; axis < 2u; ++axis) {
        uint mode = uint(metrics[axis + 2u]);
        if (mode == 0u) logical[axis] = clamp(logical[axis], 0.0, 1.0);
        else if (mode == 1u) logical[axis] = frac(logical[axis]);
        else if (mode == 2u) {
            float segment = floor(logical[axis]), fraction = logical[axis] - segment;
            logical[axis] = (int(segment) & 1) != 0 ? 1.0 - fraction : fraction;
        }
    }
    return logical * metrics.xy;
}
)hlsl";
        }
        std::vector<std::string> arrays;
        for (const auto &t : textures) {
            if (declarations::builtin_optional(t, "dimension", std::string("d2")) == "d2_array") {
                arrays.push_back(t.at("name").get_string());
            }
        }
        if (!arrays.empty()) {
            uniform_array(
                out, "uint4", "engine_texture_views", arrays.size(), material_bindings.views(textures.size()));
            for (std::size_t i = 0; i < arrays.size(); ++i) {
                out += std::format(
                    "uint4 engine_{}_view_info() {{ return engine_texture_views.values[{}]; }}\n", arrays[i], i);
            }
        }
        if (declarations::builtin_optional(m, "texture_availability", false)) {
            uniform_array(out,
                "uint4",
                "engine_texture_availability",
                count,
                material_bindings.availability(count, !arrays.empty()));
            for (std::size_t i = 0; i < count; ++i) {
                const auto n = textures[i].at("name").get_string(),
                           source = std::format("engine_texture_availability.values[{}]", i);
                availability(out, "engine_" + n, source);
            }
        }
        for (std::size_t i = 0; i < count; ++i) {
            const auto &t = textures[i];
            const auto n = t.at("name").get_string(),
                       d = declarations::builtin_optional(t, "dimension", std::string("d2"));
            out += std::format("#define QCODEX_TEXTURE_{} 1\n", n);
            const auto sampler_index = sampler_owner(textures, i);
            const auto sn = textures[sampler_index].at("name").get_string(),
                       metric_expr = std::format("engine_texture_metrics.values[{}]", i);
            out += std::format("float4 engine_{}_metrics() {{ return {}; }}\n", n, metric_expr);
            const auto type = d == "d2" ? "Texture2D"
                : d == "d2_array"       ? "Texture2DArray"
                : d == "d3"             ? "Texture3D"
                                        : "TextureCube";
            out +=
                std::format("[[vk::binding({}, 1)]] {}<float4> {}_texture;\n", material_bindings.texture(i), type, n);
            const auto load_args = d == "d2" ? "int2 pixel, int level"
                : d == "d2_array"            ? "int2 pixel, int layer, int level"
                                             : "int3 pixel, int level";
            if (declarations::builtin_optional(t, "load_only", false) || d == "d2_array") {
                // Texture fetches are not covered by the buffer robustness pass.
                // Query mip count before mip extent; clamp every consumed lane.
                const auto query = d == "d2" ? "width, height, levels"
                    : d == "d2_array"        ? "width, height, layers, levels"
                                             : "width, height, depth, levels";
                out += std::format(
                    "float4 load_{}({}) {{ uint width, height, depth, layers, levels; {}_texture.GetDimensions(0u, {}); uint mip = min(uint(level), levels - 1u); {}_texture.GetDimensions(mip, {}); ",
                    n,
                    load_args,
                    n,
                    query,
                    n,
                    query);
                const auto coords = d == "d2" ? "int3(clamp(pixel, int2(0, 0), int2(width, height) - 1), mip)"
                    : d == "d2_array"
                    ? "int4(clamp(pixel, int2(0, 0), int2(width, height) - 1), clamp(layer, 0, int(layers) - 1), mip)"
                    : "int4(clamp(pixel, int3(0, 0, 0), int3(width, height, depth) - 1), mip)";
                out += std::format("return {}_texture.Load({}); }}\n", n, coords);
            }
            if (declarations::builtin_optional(t, "load_only", false)) {
                continue;
            }
            if (sampler_index == i) {
                out +=
                    std::format("[[vk::binding({}, 1)]] SamplerState {}_sampler;\n", material_bindings.sampler(i), n);
            }
            std::string fallback = "float4(";
            for (std::size_t j = 0; j < 4; ++j) {
                if (j) {
                    fallback += ", ";
                }
                const auto code =
                    static_cast<std::uint8_t>(std::round(declarations::builtin<float>(t.at("default")[j]) * 255.f));
                fallback += float_literal(static_cast<float>(code) / 255.f);
            }
            fallback += ")";
            const bool planar = d == "d2" || d == "d2_array";
            const std::string uv = d == "d3" ? "uvw" : "uv", uvtype = planar ? "float2" : "float3",
                              layer = d == "d2_array" ? ", int layer" : "";
            std::string coord = planar ? std::format("engine_physical_uv(uv, {})", metric_expr) : uv;
            if (d == "d2_array") {
                coord = "float3(" + coord + ", float(layer))";
            }
            const auto scale = planar ? " * " + metric_expr + ".xy" : "";
            for (const auto mode : {"", "_level", "_grad", "_bias"}) {
                const std::string_view mode_view(mode);
                const bool bias = mode_view == "_bias";
                if (bias && !declarations::builtin_optional(t, "sample_bias", false)) {
                    continue;
                }
                const std::string extra = mode_view == "_level" ? ", float level"
                    : mode_view == "_grad" ? ", " + uvtype + " gradient_x, " + uvtype + " gradient_y"
                    : bias                 ? ", float bias"
                                           : "";
                // 无隐式导数的光线阶段沿用显式零级基准，再施加所声明的偏置。
                const std::string method = mode_view == "_level" || (ray && (mode_view.empty() || bias)) ? "SampleLevel"
                    : mode_view == "_grad"                                                               ? "SampleGrad"
                    : bias                                                                               ? "SampleBias"
                                                                                                         : "Sample";
                const std::string operands = mode_view == "_level" ? ", level"
                    : ray && mode_view.empty()                     ? ", 0.0"
                    : mode_view == "_grad"                         ? ", gradient_x" + scale + ", gradient_y" + scale
                    : bias                                         ? ", bias"
                                                                   : "";
                out += std::format(
                    "float4 sample_{}{}({} {}{}{}) {{ float4 sampled = {}_texture.{}({}_sampler, {}{}); return frame.light_count.y != 0u ? sampled : {}; }}\n",
                    n,
                    mode,
                    uvtype,
                    uv,
                    layer,
                    extra,
                    n,
                    method,
                    sn,
                    coord,
                    operands,
                    fallback);
            }
        }
        if (!ray && declarations::builtin_optional(m, "map_surface_wind", false)) {
            out += R"hlsl([[vk::binding(36, 0)]] Texture2D<float2> engine_wind_velocity;
[[vk::binding(37, 0)]] Texture2D<float2> engine_wind_ripple;
[[vk::binding(38, 0)]] SamplerState engine_wind_sampler;
bool engine_map_wind_present() {
    return frame.map_weather.w > 0.0;
}
float2 engine_map_wind_load(int2 cell) {
    return engine_wind_velocity.Load(int3(clamp(cell, 0, 7), 0));
}
float2 engine_map_wind_ripple_sample(float2 uv) {
    return engine_wind_ripple.SampleLevel(engine_wind_sampler, uv, 0.0);
}
)hlsl";
        } else {
            out += "bool engine_map_wind_present() { return false; }\n"
                   "float2 engine_map_wind_load(int2 cell) { return 0.0; }\n"
                   "float2 engine_map_wind_ripple_sample(float2 uv) { return 0.0; }\n";
        }
        out += R"hlsl(struct EngineClassifiedWeatherVolume {
    float4 center, x, y, z, transform, projection, second_transform, second_projection;
    uint4 mask, second_mask;
    float4 puddle;
    uint4 puddle_mask;
    float4 wetness_projection;
    uint4 wetness_mask;
    float4 precipitation_transform, precipitation_projection;
    uint4 precipitation_mask;
};
)hlsl";
        if (!ray && (declarations::builtin_optional(m, "map_classified_weather", false) ||
                     declarations::builtin_optional(m, "map_regional_rain", false))) {
            out += R"hlsl([[vk::binding(82, 0)]] cbuffer EngineClassifiedWeather {
    float4 engine_classified_weather_rows[24];
};
[[vk::binding(83, 0)]] Texture2D<float4> engine_classified_weather_colour;
[[vk::binding(84, 0)]] Texture2D<float4> engine_classified_weather_normal;
[[vk::binding(85, 0)]] Texture2D<float4> engine_classified_weather_coverage;
[[vk::binding(86, 0)]] Texture2D<float4> engine_classified_weather_emission;
[[vk::binding(87, 0)]] Texture2DArray<float> engine_classified_weather_noise;
[[vk::binding(88, 0)]] SamplerState engine_classified_weather_sampler;
[[vk::binding(89, 0)]] StructuredBuffer<EngineClassifiedWeatherVolume> engine_classified_weather_volumes;
[[vk::binding(90, 0)]] ByteAddressBuffer engine_classified_weather_masks;
[[vk::binding(91, 0)]] Texture2DArray<float> engine_classified_weather_depth;
[[vk::binding(93, 0)]] ByteAddressBuffer engine_classified_weather_sparse;
[[vk::binding(92, 0)]] cbuffer EngineClassifiedWeatherRegions {
    float4 engine_classified_depth_mapping;
    uint4 engine_classified_counts;
    float4 engine_classified_depth_cascade_steps;
    uint4 engine_spatial_weather_channels;
};
float4 engine_map_classified_weather_row(uint row) { return engine_classified_weather_rows[row]; }
float engine_map_classified_weather_noise(uint2 pixel) {
    return engine_classified_weather_noise.Load(int4(pixel & 127u, frame.frame_sequence.x & 63u, 0));
}
float3 engine_map_classified_weather_dx(float3 position) { return ddx_coarse(position); }
float3 engine_map_classified_weather_dy(float3 position) { return ddy_coarse(position); }
EngineClassifiedWeatherVolume engine_map_classified_volume(uint index) { return engine_classified_weather_volumes[index]; }
uint engine_map_classified_mask_word(uint address) { return engine_classified_weather_masks.Load(address); }
float engine_map_classified_depth_load(int2 xy, uint cascade) {
    return engine_classified_weather_depth.Load(int4(xy, cascade, 0));
}
float4 engine_map_classified_depth_mapping() { return engine_classified_depth_mapping; }
float4 engine_map_classified_depth_cascade_steps() { return engine_classified_depth_cascade_steps; }
uint4 engine_map_classified_counts() { return engine_classified_counts; }
uint engine_map_spatial_puddle_count() { return engine_spatial_weather_channels.x; }
uint engine_map_nearest_puddle_projection_count() { return engine_spatial_weather_channels.y; }
uint engine_map_nearest_wetness_projection_count() { return engine_spatial_weather_channels.z; }
uint engine_map_nearest_rain_projection_count() { return engine_spatial_weather_channels.w; }
bool engine_map_classified_secondary_projection() { return engine_classified_counts.z != 0u; }
uint engine_map_classified_sparse_word(uint address) { return engine_classified_weather_sparse.Load(address); }
uint4 engine_map_classified_sparse_record(uint address) { return engine_classified_weather_sparse.Load4(address); }

float4 engine_classified_weather_sample(Texture2D<float4> texture_source, float2 uv, float2 dx, float2 dy) {
    uint width, height;
    texture_source.GetDimensions(width, height);
    const float2 extent = float2(width, height);
    const float2 dx_texels = dx * extent;
    const float2 dy_texels = dy * extent;
    const float lod = 0.5 * log2(max(max(dot(dx_texels, dx_texels), dot(dy_texels, dy_texels)), 0.00006103515625));
    return texture_source.SampleLevel(engine_classified_weather_sampler, uv, lod);
}
float4 engine_map_classified_weather_sample(uint role, float2 uv, float2 dx, float2 dy) {
    switch (role) {
    case 0u: return engine_classified_weather_sample(engine_classified_weather_colour, uv, dx, dy);
    case 1u: return engine_classified_weather_sample(engine_classified_weather_normal, uv, dx, dy);
    case 2u: return engine_classified_weather_sample(engine_classified_weather_coverage, uv, dx, dy);
    default: return engine_classified_weather_sample(engine_classified_weather_emission, uv, dx, dy);
    }
}
)hlsl";
        } else {
            out += R"hlsl(float4 engine_map_classified_weather_row(uint row) { return 0.0; }
float engine_map_classified_weather_noise(uint2 pixel) { return 0.0; }
float3 engine_map_classified_weather_dx(float3 position) { return 0.0; }
float3 engine_map_classified_weather_dy(float3 position) { return 0.0; }
EngineClassifiedWeatherVolume engine_map_classified_volume(uint index) { return (EngineClassifiedWeatherVolume)0; }
uint engine_map_classified_mask_word(uint address) { return 0u; }
float engine_map_classified_depth_load(int2 xy, uint cascade) { return 0.0; }
float4 engine_map_classified_depth_mapping() { return 0.0; }
float4 engine_map_classified_depth_cascade_steps() { return 0.0; }
uint4 engine_map_classified_counts() { return 0u; }
uint engine_map_spatial_puddle_count() { return 0u; }
uint engine_map_nearest_puddle_projection_count() { return 0u; }
uint engine_map_nearest_wetness_projection_count() { return 0u; }
uint engine_map_nearest_rain_projection_count() { return 0u; }
bool engine_map_classified_secondary_projection() { return false; }
uint engine_map_classified_sparse_word(uint address) { return 0u; }
uint4 engine_map_classified_sparse_record(uint address) { return 0u; }
float4 engine_map_classified_weather_sample(uint role, float2 uv, float2 dx, float2 dy) { return 0.0; }
)hlsl";
        }
        if (declarations::builtin_optional(m, "map_regional_rain", false)) {
            out += R"hlsl(struct EngineRegionalRainVolume {
    float4 center_edge_puddle, axes, extents_moisture, rain;
};
)hlsl";
            if (!ray) {
                out += R"hlsl([[vk::binding(94, 0)]] StructuredBuffer<EngineRegionalRainVolume> engine_regional_rain;
uint engine_map_regional_rain_count() {
    uint count, stride;
    engine_regional_rain.GetDimensions(count, stride);
    return count;
}
EngineRegionalRainVolume engine_map_regional_rain_volume(uint index) {
    return engine_regional_rain[index];
}
)hlsl";
            } else {
                out += R"hlsl(uint engine_map_regional_rain_count() { return 0u; }
EngineRegionalRainVolume engine_map_regional_rain_volume(uint index) { return (EngineRegionalRainVolume)0; }
)hlsl";
            }
        }
        if (m.contains("map_surface_rain")) {
            const auto &slot = m.at("map_surface_rain").get_string();
            if (!ray && !slot.empty()) {
                out += std::format(
                    "bool engine_map_surface_rain_available() {{ return engine_{}_has_source_mip(0u); }}\n"
                    "float engine_map_surface_rain_strength() {{ return engine_map_surface_rain_available() ? frame.map_weather.y : 0.0; }}\n"
                    "float4 engine_map_surface_rain_sample(float2 uv) {{ return sample_{}_level(uv, 0.0); }}\n",
                    slot,
                    slot);
            } else {
                out += "bool engine_map_surface_rain_available() { return false; }\n"
                       "float engine_map_surface_rain_strength() { return 0.0; }\n"
                       "float4 engine_map_surface_rain_sample(float2 uv) { return 0.0; }\n";
            }
        }
        return out;
    }
    std::string hlsl_preparation_bindings(
        const Declaration &m, const Declaration &p, const Declaration &bindings, bool input) {
        std::string out = "struct EnginePreparationExtent { uint4 viewport; uint4 grid;";
        std::vector<std::string> textures;
        for (const auto &resource : p.at("resources").get_array()) {
            const auto kind = resource.at("shape").at("kind").get_string();
            if (input ? kind != "sampler" : kind == "texture2d" || kind == "texture2d_array" || kind == "texture3d") {
                textures.push_back(resource.at("id").get_string());
            }
        }
        const bool metadata = input || declarations::builtin_optional(p, "texture_view_metadata", false);
        if (metadata && !textures.empty()) {
            out += std::format(" uint4 resource_views[{}];", textures.size());
        }
        const auto &resolve = m.contains("accumulation") ? declaration_array(m["accumulation"], "resolve_textures")
                                                         : declaration_array(m, "__none");
        if (!input && metadata && !resolve.empty()) {
            out += std::format(" uint4 resolve_views[{}];", resolve.size());
        }
        out += " };\n[[vk::binding(0, 3)]] ConstantBuffer<EnginePreparationExtent> engine_preparation_extent;\n";
        if (metadata) {
            for (std::size_t i = 0; i < textures.size(); ++i) {
                out += std::format(
                    "uint4 engine_preparation_{}_view_info() {{ return engine_preparation_extent.resource_views[{}]; }}\n",
                    textures[i],
                    i);
            }
            if (!input) {
                for (std::size_t i = 0; i < resolve.size(); ++i) {
                    out += std::format(
                        "uint4 engine_resolve_{}_view_info() {{ return engine_preparation_extent.resolve_views[{}]; }}\n",
                        resolve[i].get_string(),
                        i);
                }
            }
        }
        const auto fields = selected_fields(m, declaration_array(p, "params"));
        if (!fields.empty()) {
            uniform(out, "PreparationParams", "preparation_params", fields, 3, 1);
        }
        resource_bindings(out, p.at("resources"), bindings);
        return out;
    }
    std::string hlsl_main_preparation_bindings(const Declaration &m) {
        if (m.contains("input_preparation")) {
            const auto &p = m["input_preparation"];
            return hlsl_preparation_bindings(m, p, declaration_array(p, "main_bindings"), true);
        }
        if (m.contains("accumulation_contribution")) {
            const auto &contribution = m["accumulation_contribution"];
            std::string out =
                "struct EnginePreparationExtent { uint4 viewport; uint4 grid; };\n[[vk::binding(0, 3)]] ConstantBuffer<EnginePreparationExtent> engine_preparation_extent;\n";
            std::vector<std::pair<std::string, ParameterType>> fields;
            for (const auto &p : declaration_array(contribution, "uniform_params")) {
                fields.emplace_back(p.at("name").get_string(), parameter_type(p.at("type")));
            }
            if (!fields.empty()) {
                uniform(out, "PreparationParams", "preparation_params", fields, 3, 1);
            }
            for (const auto &b : declaration_array(contribution, "buffers")) {
                out += std::format("[[vk::binding({}, 3)]] {}<uint> engine_preparation_{};\n",
                    declarations::builtin<std::uint32_t>(b.at("binding")),
                    b.at("access").get_string() == "read_write_storage_buffer" ? "RWStructuredBuffer"
                                                                               : "StructuredBuffer",
                    b.at("resource").get_string());
            }
            return out;
        }
        if (!m.contains("accumulation") || !m["accumulation"].contains("preparation")) {
            return {};
        }
        const auto &p = m["accumulation"]["preparation"];
        std::map<std::uint32_t, Declaration> merged;
        for (const auto key : {"geometry", "accumulation_bindings", "surface_bindings"}) {
            for (const auto &b : std::string_view(key) == "geometry" ? declaration_array(p["geometry"], "bindings")
                                                                     : declaration_array(p, key)) {
                merged[declarations::builtin<std::uint32_t>(b.at("binding"))] = b;
            }
        }
        Declaration ordered = Declaration::array_t{};
        for (const auto &[slot, b] : merged) {
            (void)slot;
            ordered.get_array().push_back(b);
        }
        return hlsl_preparation_bindings(m, p, ordered);
    }
    std::string hlsl_resolve_bindings(const Declaration &m) {
        const auto &a = m.at("accumulation");
        const auto count = a.at("targets").size();
        std::string out;
        const bool frame_samples = declarations::builtin_optional(a, "resolve_frame_sample_count", false);
        if (frame_samples) {
            out += "#ifndef QCODEX_ACCUMULATION_SAMPLES\n#define QCODEX_ACCUMULATION_SAMPLES 4\n#endif\n";
        }
        for (std::size_t i = 0; i < count; ++i) {
            if (frame_samples) {
                out += std::format("#if QCODEX_ACCUMULATION_SAMPLES == 1\n"
                                   "[[vk::binding({}, 1)]] Texture2D<float4> accumulation_target_{};\n"
                                   "float4 engine_load_accumulation_target_{}(uint2 pixel, uint sample) {{\n"
                                   "    return accumulation_target_{}.Load(int3(pixel, 0));\n}}\n"
                                   "uint3 engine_accumulation_target_{}_dimensions() {{\n"
                                   "    uint width, height;\n"
                                   "    accumulation_target_{}.GetDimensions(width, height);\n"
                                   "    return uint3(width, height, 1);\n}}\n#else\n",
                    BindingLayout::resolve_target(i),
                    i,
                    i,
                    i,
                    i,
                    i);
            }
            out += std::format("[[vk::binding({}, 1)]] Texture2DMS<float4> accumulation_target_{};\n",
                BindingLayout::resolve_target(i),
                i);
            if (frame_samples) {
                out += std::format("float4 engine_load_accumulation_target_{}(uint2 pixel, uint sample) {{\n"
                                   "    return accumulation_target_{}.Load(int2(pixel), sample);\n}}\n"
                                   "uint3 engine_accumulation_target_{}_dimensions() {{\n"
                                   "    uint width, height, samples;\n"
                                   "    accumulation_target_{}.GetDimensions(width, height, samples);\n"
                                   "    return uint3(width, height, samples);\n}}\n#endif\n",
                    i,
                    i,
                    i,
                    i);
            }
        }
        const auto fields = selected_fields(m, declaration_array(a, "resolve_params"));
        if (!fields.empty()) {
            uniform(out, "ResolveParams", "resolve_params", fields, 1, BindingLayout::resolve_parameters(count));
        }
        const auto resolve_bindings = BindingLayout::resolve(count, !fields.empty());
        const auto &textures = declaration_array(m, "texture");
        std::set<std::size_t> samplers;
        const auto &names = declaration_array(a, "resolve_textures");
        for (std::size_t i = 0; i < names.size(); ++i) {
            const auto name = names[i].get_string();
            const auto found = std::find_if(textures.begin(), textures.end(), [&](const auto &t) {
                return t.at("name").get_string() == name;
            });
            if (found == textures.end()) {
                diagnostics::fatal(localization::render(
                    qcodex::localization::message("message.hlsl-generate.missing_hlsl_resolve_texture", {name})));
            }
            const auto index = static_cast<std::size_t>(found - textures.begin()),
                       owner = sampler_owner(textures, index);
            const auto dimension = declarations::builtin_optional(*found, "dimension", std::string("d2"));
            if (dimension == "cube") {
                diagnostics::fatal(localization::render(
                    qcodex::localization::message("message.hlsl-generate.cube_resolve_texture_is_unsupported")));
            }
            out += std::format("[[vk::binding({}, 1)]] {}<float4> engine_resolve_{}_texture;\n",
                resolve_bindings.texture(i),
                dimension == "d2"             ? "Texture2D"
                    : dimension == "d2_array" ? "Texture2DArray"
                                              : "Texture3D",
                name);
            if (!declarations::builtin_optional(*found, "load_only", false) && samplers.insert(owner).second) {
                out += std::format("[[vk::binding({}, 1)]] SamplerState engine_resolve_{}_sampler;\n",
                    resolve_bindings.sampler(i),
                    textures[owner].at("name").get_string());
            }
        }
        if (declarations::builtin_optional(a, "resolve_texture_availability", false)) {
            uniform_array(out,
                "uint4",
                "engine_resolve_texture_availability",
                names.size(),
                resolve_bindings.metrics(names.size()));
            for (std::size_t i = 0; i < names.size(); ++i) {
                availability(out,
                    "engine_resolve_" + names[i].get_string(),
                    std::format("engine_resolve_texture_availability.values[{}]", i));
            }
        }
        return out;
    }
    bool hlsl_fragment_identity(const Declaration &m) {
        return !declarations::builtin_optional(m, "dual_sample_inputs", false) &&
            declarations::builtin_optional(m, "vertex_entry", std::string("vs_main")) == "vs_main" &&
            (m.contains("accumulation") || m.contains("accumulation_contribution"));
    }
    std::string hlsl_surface_template(std::string text, const Declaration &m) {
        if (hlsl_fragment_identity(m)) {
            replace(text,
                "VertexOutput input, bool front_facing : SV_IsFrontFace",
                "VertexOutput input, bool front_facing : SV_IsFrontFace, uint primitive_index : SV_PrimitiveID");
            replace(text,
                "output.surface_id = engine_material_visibility();",
                "output.surface_id = engine_fragment_visibility(input.instance_index, primitive_index);");
        }
        const auto coverage = declarations::builtin_optional(m, "coverage_source", std::string("opacity"));
        std::string clipping = "engine_coverage(opacity, opacity_ddx, opacity_ddy, params.engine_alpha_cutoff)";
        if (coverage == "material_mask" || coverage == "material_mask_when_masked") {
            const std::string code = coverage == "material_mask"
                ? "uint material_coverage = evaluate_coverage(s, a);"
                : "uint material_coverage = 0xffffffffu; if (params.engine_alpha_cutoff >= 0.0) material_coverage = evaluate_coverage(s, a);";
            replace(text, "float opacity_ddy = ddy(opacity);", "float opacity_ddy = ddy(opacity);\n    " + code);
            replace(text, clipping, "material_coverage");
            clipping = "material_coverage";
        } else if (m.contains("coverage")) {
            const auto expression = m.at("coverage").get_string() + "(s)";
            replace(text, clipping, expression);
            clipping = expression;
        }
        if (declarations::builtin_optional(m, "sample_frequency", std::string("pixel")) == "pixel") {
            return text;
        }
        const bool dual = declarations::builtin_optional(m, "dual_sample_inputs", false);
        replace(text,
            "VertexOutput input, bool front_facing : SV_IsFrontFace",
            std::string(dual ? "VertexOutputDual" : "VertexOutput") +
                " input, bool front_facing : SV_IsFrontFace, uint sample_index : SV_SampleIndex");
        replace(text,
            "engine_surface(input, front_facing)",
            dual ? "engine_surface_dual_at_sample(input, front_facing, sample_index)"
                 : "engine_surface_at_sample(input, front_facing, sample_index)");
        replace(text, "output.coverage = 0xffffffffu;", "output.coverage = 1u << sample_index;");
        replace(text, "output.coverage = " + clipping + ";", "output.coverage &= " + clipping + ";");
        if (declarations::builtin_optional(m, "fragment_depth_output", false)) {
            replace(text,
                "output.coverage = 1u << sample_index;",
                "output.coverage = 1u << sample_index;\n    output.depth = s.fragment_position.z;");
        }
        return text;
    }
}
