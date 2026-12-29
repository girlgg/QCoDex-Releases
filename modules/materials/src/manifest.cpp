#include <qcodex/localization/message.hpp>
#include "internal.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>

namespace qcodex::materials::detail {
    namespace {
        localization::Text display_text(const Declaration &value) {
            localization::Text text;
            diagnostics::Failure failure;
            if (!declaration_text(value, text, failure)) {
                diagnostics::fatal("Invalid built-in material display text");
            }
            return text;
        }
        bool identifier(std::string_view s, bool id = false) {
            return !s.empty() && s.front() >= 'a' && s.front() <= 'z' && s.find("__") == s.npos &&
                std::all_of(s.begin(), s.end(), [id](char c) {
                return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || (id && (c == '.' || c == '-'));
            });
        }
        void name(const Declaration &j, std::set<std::string> &names) {
            const auto n = j.at("name").get_string();
            if (!identifier(n) || n.starts_with("engine_") || !names.insert(n).second) {
                diagnostics::fatal(localization::render(
                    qcodex::localization::message("message.manifest.invalid_or_duplicate_material_field", {n})));
            }
        }
        void phase(const Declaration &j, bool compute) {
            keys(j,
                compute ? "source entry libs bindings workgroup_size"
                        : "source vertex_entry fragment_entry bindings target sample_frequency",
                "material phase");
            sibling("programs/x.json", j.at("source").get_string());
            for (const auto &b : declaration_array(j, "bindings")) {
                keys(b, "binding resource access", "phase binding");
            }
            if (compute) {
                const auto g = declarations::builtin<std::vector<std::uint32_t>>(j.at("workgroup_size"));
                if (g.size() != 3 || !g[0] || !g[1] || g[2] != 1) {
                    diagnostics::fatal(localization::render(
                        qcodex::localization::message("message.manifest.invalid_material_compute_workgroup")));
                }
            }
        }
        void preparation(const Declaration &j, bool input) {
            keys(j,
                input
                    ? "grid_scale required_sample_count libs params resources compute class_fullscreen main_bindings"
                    : "texture_view_metadata grid_scale libs params resources geometry clear buffer_clears image_clears prefix background accumulation_bindings surface_bindings surface_inputs resolve_bindings resolve_compute",
                "preparation");
            const auto scale = declarations::builtin<std::vector<std::uint32_t>>(j.at("grid_scale"));
            if (scale.size() != 2 || !scale[0] || !scale[1]) {
                diagnostics::fatal(localization::render(
                    qcodex::localization::message("message.manifest.invalid_material_grid_scale")));
            }
            std::set<std::string> resources;
            for (const auto &r : j.at("resources").get_array()) {
                keys(r, "id shape", "preparation resource");
                const auto id = r.at("id").get_string();
                if (!identifier(id) || !resources.insert(id).second) {
                    diagnostics::fatal(localization::render(
                        qcodex::localization::message("message.manifest.invalid_preparation_resource_id")));
                }
                const auto &s = r.at("shape");
                const auto kind = s.at("kind").get_string();
                if (kind == "buffer") {
                    keys(s, "kind bytes_per_grid_pixel", id);
                    const auto size = declarations::builtin<std::int64_t>(s.at("bytes_per_grid_pixel"));
                    if (size <= 0 || size % 4) {
                        diagnostics::fatal(localization::render(
                            qcodex::localization::message("message.manifest.invalid_preparation_buffer_size")));
                    }
                } else if (kind == "sampler") {
                    keys(s, "kind address_u address_v address_w min_filter mag_filter mip_filter", id);
                } else {
                    keys(s, "kind format depth layers", id);
                    if (kind != "texture2d" && kind != "texture2d_array" && kind != "texture3d" &&
                        kind != "texture2d_multisampled") {
                        diagnostics::fatal(localization::render(
                            qcodex::localization::message("message.manifest.invalid_preparation_shape")));
                    }
                    if (declarations::builtin_optional(s, "depth", 1ll) <= 0 ||
                        declarations::builtin_optional(s, "layers", 1ll) <= 0) {
                        diagnostics::fatal(localization::render(
                            qcodex::localization::message("message.manifest.empty_preparation_texture")));
                    }
                }
            }
            auto check = [&](const Declaration &bs) {
                std::set<std::uint32_t> slots;
                std::set<std::string> used;
                for (const auto &b : bs.get_array()) {
                    keys(b, "binding resource access", "preparation binding");
                    auto slot = declarations::builtin<std::int64_t>(b.at("binding"));
                    auto id = b.at("resource").get_string();
                    if (slot < 2 || slot > 4294967295ll || !slots.insert(static_cast<std::uint32_t>(slot)).second ||
                        !resources.contains(id) || !used.insert(id).second) {
                        diagnostics::fatal(localization::render(
                            qcodex::localization::message("message.manifest.invalid_preparation_binding")));
                    }
                }
            };
            for (const auto kind : {"buffer_clears", "image_clears"}) {
                std::set<std::string> cleared;
                for (const auto &clear : declaration_array(j, kind)) {
                    keys(clear, "resource value", "preparation clear");
                    const auto id = clear.at("resource").get_string();
                    if (!resources.contains(id) || !cleared.insert(id).second) {
                        diagnostics::fatal(localization::render(
                            qcodex::localization::message("message.manifest.invalid_preparation_binding")));
                    }
                    const auto resource = std::ranges::find_if(j.at("resources").get_array(), [&](const auto &r) {
                        return r.at("id").get_string() == id;
                    });
                    const auto shape = resource->at("shape").at("kind").get_string();
                    if (std::string_view(kind) == "buffer_clears"
                            ? shape != "buffer"
                            : (shape != "texture2d" && shape != "texture2d_array" && shape != "texture3d")) {
                        diagnostics::fatal(localization::render(
                            qcodex::localization::message("message.manifest.invalid_preparation_binding")));
                    }
                    if (std::string_view(kind) == "buffer_clears") {
                        const auto value = declarations::builtin<std::int64_t>(clear.at("value"));
                        if (value < 0 || value > UINT32_MAX) {
                            diagnostics::fatal(localization::render(
                                qcodex::localization::message("message.manifest.invalid_preparation_binding")));
                        }
                    } else {
                        const auto values = declarations::builtin<std::array<float, 4>>(clear.at("value"));
                        if (std::ranges::any_of(values, [](float v) {
                            return !std::isfinite(v);
                        })) {
                            diagnostics::fatal(localization::render(
                                qcodex::localization::message("message.manifest.invalid_preparation_binding")));
                        }
                    }
                }
            }
            for (auto key : {"main_bindings", "accumulation_bindings", "surface_bindings", "resolve_bindings"}) {
                check(declaration_array(j, key));
            }
            for (auto key : {"compute", "clear", "prefix", "surface_inputs", "resolve_compute"}) {
                if (j.contains(key)) {
                    phase(j[key], true);
                    check(j[key].at("bindings"));
                }
            }
            for (auto key : {"background", "class_fullscreen"}) {
                if (j.contains(key)) {
                    phase(j[key], false);
                    check(j[key].at("bindings"));
                }
            }
            if (j.contains("geometry")) {
                keys(j["geometry"],
                    "fragment_entry bindings depth sample_frequency raster_extent",
                    "preparation geometry");
                check(j["geometry"].at("bindings"));
            }
        }
    }
    const Declaration::array_t &declaration_array(const Declaration &node, std::string_view key) {
        static const Declaration::array_t empty;
        if (!node.contains(key)) {
            return empty;
        }
        if (!node.at(key).is_array()) {
            diagnostics::fatal(
                localization::render(localization::message("message.manifest.expected_array", {std::string(key)})));
        }
        return node.at(key).get_array();
    }
    void keys(const Declaration &j, std::string_view allowed, std::string_view origin) {
        if (!j.is_object()) {
            diagnostics::fatal(localization::render(
                qcodex::localization::message("message.manifest.expected_table", {std::string(origin)})));
        }
        std::istringstream stream{std::string(allowed)};
        std::set<std::string> names;
        std::string s;
        while (stream >> s) {
            names.insert(s);
        }
        for (const auto &[key, value] : j.get_object()) {
            (void)value;
            if (!names.contains(key)) {
                diagnostics::fatal(localization::render(
                    qcodex::localization::message("message.manifest.unknown_key", {std::string(origin), key})));
            }
        }
    }
    std::string sibling(std::string_view origin, std::string_view file) {
        if (file.size() <= 5 || !file.ends_with(".hlsl") || file == "..hlsl" ||
            !std::all_of(file.begin(), file.end(), [](char c) {
            return std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_' || c == '-';
        })) {
            diagnostics::fatal(localization::render(
                qcodex::localization::message("message.manifest.material_source_must_be_an_hlsl_sibling_filename")));
        }
        const auto end = origin.find_last_of('/');
        return (end == origin.npos ? std::string{} : std::string(origin.substr(0, end + 1))) + std::string(file);
    }
    ParameterType parameter_type(const Declaration &j) {
        std::string s;
        ParameterType t;
        if (j.is_object()) {
            if (j.size() != 1) {
                diagnostics::fatal(localization::render(
                    qcodex::localization::message("message.manifest.invalid_material_array_type")));
            }
            s = j.get_object().begin()->first;
            const auto n = declarations::builtin<std::int64_t>(j.get_object().begin()->second);
            if (n <= 0 || n > 4096) {
                diagnostics::fatal(localization::render(
                    qcodex::localization::message("message.manifest.invalid_material_array_count")));
            }
            t.array_count = static_cast<std::uint32_t>(n);
            if (!s.ends_with("_array")) {
                diagnostics::fatal(localization::render(
                    qcodex::localization::message("message.manifest.invalid_material_array_type")));
            }
            s.resize(s.size() - 6);
        } else {
            s = j.get_string();
        }
        if (s == "f32" || s == "u32" || s == "i32") {
            if (t.array_count) {
                diagnostics::fatal(localization::render(
                    qcodex::localization::message("message.manifest.only_vec4_arrays_are_supported")));
            }
            t.scalar = s == "f32" ? shader::Scalar::f32 : s == "u32" ? shader::Scalar::u32 : shader::Scalar::i32;
        } else if (s.size() == 5 && s.starts_with("vec") && s[3] >= '2' && s[3] <= '4' &&
            (s[4] == 'f' || s[4] == 'u' || s[4] == 'i')) {
            t.lanes = static_cast<std::uint32_t>(s[3] - '0');
            t.scalar = s[4] == 'f' ? shader::Scalar::f32 : s[4] == 'u' ? shader::Scalar::u32 : shader::Scalar::i32;
            if (t.array_count && t.lanes != 4) {
                diagnostics::fatal(localization::render(
                    qcodex::localization::message("message.manifest.only_vec4_arrays_are_supported")));
            }
        } else {
            diagnostics::fatal(localization::render(
                qcodex::localization::message("message.manifest.invalid_material_parameter_type", {s})));
        }
        return t;
    }
    std::vector<Parameter> parameters(const Declaration &m) {
        std::vector<Parameter> out;
        for (const auto &j : declaration_array(m, "param")) {
            keys(j, "name type default required label ui min max editable", "parameter");
            Parameter p;
            p.name = j.at("name").get_string();
            p.type = parameter_type(j.at("type"));
            p.required = declarations::builtin_optional(j, "required", false);
            p.editable = declarations::builtin_optional(j, "editable", false);
            if (j.contains("min")) {
                p.minimum = declarations::builtin<double>(j.at("min"));
            }
            if (j.contains("max")) {
                p.maximum = declarations::builtin<double>(j.at("max"));
            }
            auto v = j.at("default");
            const bool scalar_default = !v.is_array();
            if (scalar_default) {
                v = Declaration::array_t{v};
            }
            if (p.type.array_count && scalar_default) {
                v = Declaration(std::vector<Declaration>(p.type.components(), v.get_array()[0]));
            }
            if (v.size() != p.type.components()) {
                diagnostics::fatal(localization::render(
                    qcodex::localization::message("message.manifest.default_component_count_differs", {p.name})));
            }
            std::vector<float> f;
            std::vector<std::uint32_t> u;
            std::vector<std::int32_t> i;
            for (const auto &x : v.get_array()) {
                const auto d = declarations::builtin<double>(x);
                if (!std::isfinite(d)) {
                    diagnostics::fatal(localization::render(
                        qcodex::localization::message("message.manifest.non_finite_material_default", {p.name})));
                }
                if (p.type.scalar == shader::Scalar::f32) {
                    if (!std::isfinite(static_cast<float>(d))) {
                        diagnostics::fatal(localization::render(
                            qcodex::localization::message("message.manifest.default_overflows_f32")));
                    }
                    f.push_back(static_cast<float>(d));
                } else if (p.type.scalar == shader::Scalar::u32) {
                    if (d < 0 || d > 4294967295. || d != std::trunc(d)) {
                        diagnostics::fatal(localization::render(
                            qcodex::localization::message("message.manifest.invalid_u32_default")));
                    }
                    u.push_back(static_cast<std::uint32_t>(d));
                } else {
                    if (d < -2147483648. || d > 2147483647. || d != std::trunc(d)) {
                        diagnostics::fatal(localization::render(
                            qcodex::localization::message("message.manifest.invalid_i32_default")));
                    }
                    i.push_back(static_cast<std::int32_t>(d));
                }
            }
            p.label = j.contains("label") ? display_text(j.at("label")) : localization::Text{};
            const auto ui = declarations::builtin_optional(j, "ui", std::string("number"));
            p.ui = ui == "color" ? ParameterUi::color : ui == "toggle" ? ParameterUi::toggle : ParameterUi::number;
            if (ui != "number" && ui != "color" && ui != "toggle") {
                diagnostics::fatal(localization::render(
                    qcodex::localization::message("message.manifest.invalid_material_parameter_ui")));
            }
            if (ui == "color" &&
                (p.type.scalar != shader::Scalar::f32 || p.type.array_count ||
                    (p.type.lanes != 3 && p.type.lanes != 4))) {
                diagnostics::fatal(localization::render(
                    qcodex::localization::message("message.manifest.color_parameter_must_be_vec3f_or_vec4f")));
            }
            if (p.type.scalar == shader::Scalar::f32) {
                p.default_value = std::move(f);
            } else if (p.type.scalar == shader::Scalar::u32) {
                p.default_value = std::move(u);
            } else {
                p.default_value = std::move(i);
            }
            out.push_back(std::move(p));
        }
        return out;
    }
    void validate(const Declaration &m, bool engine) {
        std::vector<material::PreviewBasisInput> preview_inputs;
        if (diagnostics::Failure preview_inputs_failure;
            !preview_geometry_inputs(m, preview_inputs, preview_inputs_failure)) {
            diagnostics::fatal(localization::render(preview_inputs_failure.message));
        }
        keys(m,
            "id ray_surface ray_coverage ray_transmission ray_camera_only camera_composition ray_source ray_components_source preview_geometry version name description shading_model blend depth_stencil stencil_reference sample_frequency dual_sample_inputs flat_normal_transform_signs coverage_source fragment_depth_output depth_only two_sided alpha_cutoff coverage vertex_entry deferred_surface fragment_entry wire_fragment_entry material_vertex_channels material_instance_channels deforms_vertices mesh_source_buffer textures_require_primary_uv prepared_positions map_surface_lightmap map_baked_volume_sky map_vertex_sky_irradiance map_reflection_probes map_static_decals map_surface_weather map_surface_rain map_surface_wind map_classified_weather map_regional_rain source assembly program_variants input_preparation libs texture_availability texture param accumulation accumulation_contribution receiver_overlay",
            "material");
        const auto id = m.at("id").get_string();
        if (!identifier(id, true) || (!engine && id.starts_with("engine.")) ||
            declarations::builtin<std::int64_t>(m.at("version")) <= 0) {
            diagnostics::fatal(
                localization::render(qcodex::localization::message("message.manifest.invalid_material_identity")));
        }
        (void)display_text(m.at("name"));
        (void)m.at("shading_model").get_string();
        if (m.contains("map_surface_weather")) {
            const auto &response = m.at("map_surface_weather").get_string();
            if (std::ranges::none_of(declaration_array(m, "param"), [&](const auto &parameter) {
                return parameter.at("name").get_string() == response && parameter.at("type").get_string() == "vec2f";
            })) {
                diagnostics::fatal("Map surface weather requires a declared vec2f response parameter");
            }
        }
        if (m.contains("map_surface_rain")) {
            const auto &slot = m.at("map_surface_rain").get_string();
            if (!slot.empty() &&
                (!m.contains("map_surface_weather") ||
                    !declarations::builtin_optional(m, "texture_availability", false) ||
                    std::ranges::none_of(declaration_array(m, "texture"), [&](const auto &texture) {
                return texture.at("name").get_string() == slot &&
                    declarations::builtin_optional(texture, "dimension", std::string("d2")) == "d2" &&
                    !declarations::builtin_optional(texture, "load_only", false);
            }))) {
                diagnostics::fatal(
                    "Map surface rain requires a declared sampled 2D texture with source mip availability");
            }
        }
        sibling("programs/x.json", m.at("source").get_string());
        if (m.contains("ray_source")) {
            sibling("programs/x.json", m.at("ray_source").get_string());
        }
        if (m.contains("ray_components_source")) {
            sibling("programs/x.json", m.at("ray_components_source").get_string());
        }
        const auto blend = m.at("blend").get_string();
        if (blend != "opaque" && blend != "masked" && blend != "translucent" && blend != "premultiplied" &&
            blend != "scene_composite" && blend != "additive" && blend != "accumulation") {
            diagnostics::fatal(localization::render(
                qcodex::localization::message("message.manifest.invalid_material_blend", {blend})));
        }
        const auto frequency = declarations::builtin_optional(m, "sample_frequency", std::string("pixel"));
        if (m.contains("depth_only")) {
            const auto &depth = m.at("depth_only");
            keys(depth, "bias_constant bias_slope", "depth-only pass");
            const auto constant = declarations::builtin<float>(depth.at("bias_constant"));
            const auto slope = declarations::builtin<float>(depth.at("bias_slope"));
            if (blend != "opaque" || frequency != "pixel" || m.contains("receiver_overlay") ||
                m.contains("accumulation") || m.contains("accumulation_contribution") || !std::isfinite(constant) ||
                !std::isfinite(slope)) {
                diagnostics::fatal("A depth-only pass requires opaque depth state and finite raster biases");
            }
        }
        if (frequency != "pixel" && frequency != "sample") {
            diagnostics::fatal(
                localization::render(qcodex::localization::message("message.manifest.invalid_sample_frequency")));
        }
        if (m.contains("receiver_overlay")) {
            const auto &overlay = m.at("receiver_overlay");
            keys(overlay,
                "depth_bias_constant depth_bias_slope writes_color split_smoothness_fragment",
                "receiver overlay");
            const auto constant = declarations::builtin<float>(overlay.at("depth_bias_constant"));
            const auto slope = declarations::builtin<float>(overlay.at("depth_bias_slope"));
            const bool writes_color = declarations::builtin<bool>(overlay.at("writes_color"));
            const auto split = declarations::builtin_optional(overlay, "split_smoothness_fragment", std::string{});
            if (blend != "premultiplied" || frequency != "pixel" || !m.contains("fragment_entry") ||
                m.contains("depth_stencil") || m.contains("accumulation") || m.contains("accumulation_contribution") ||
                !std::isfinite(constant) || !std::isfinite(slope) || writes_color != split.empty()) {
                diagnostics::fatal(
                    "Receiver overlay requires a premultiplied, read-only raster contribution and matching outputs");
            }
        }
        if ((declarations::builtin_optional(m, "dual_sample_inputs", false) ||
                declarations::builtin_optional(m, "fragment_depth_output", false)) &&
            frequency != "sample") {
            diagnostics::fatal(localization::render(
                qcodex::localization::message("message.manifest.dual_depth_material_requires_sample_frequency")));
        }
        std::set<std::string> names;
        std::map<std::string, Declaration> earlier;
        unsigned base_colors = 0;
        for (const auto &t : declaration_array(m, "texture")) {
            keys(t,
                "name required label view dimension default sampler sampler_share_with load_only sample_bias base_color inspection",
                "texture");
            name(t, names);
            if (t.contains("inspection")) {
                const auto &inspection = t.at("inspection");
                keys(inspection, "codec coefficients component", "texture inspection");
                if (inspection.at("codec").get_string() != "cod_nog") {
                    diagnostics::fatal("Unknown texture inspection codec");
                }
                const auto &coefficients = inspection.at("coefficients").get_string();
                const auto &parameters = declaration_array(m, "param");
                if (std::ranges::none_of(parameters, [&](const auto &parameter) {
                    if (parameter.at("name").get_string() != coefficients) {
                        return false;
                    }
                    const auto type = parameter_type(parameter.at("type"));
                    const auto component = declarations::builtin_optional(inspection, "component", 0u);
                    return type.scalar == shader::Scalar::u32 && component < type.components();
                })) {
                    diagnostics::fatal("COD NOG inspection requires a declared u32 coefficient component");
                }
            }
            const auto d = declarations::builtin_optional(t, "dimension", std::string("d2"));
            if (d != "d2" && d != "d2_array" && d != "d3" && d != "cube") {
                diagnostics::fatal(
                    localization::render(qcodex::localization::message("message.manifest.invalid_texture_dimension")));
            }
            const auto view = t.at("view").get_string();
            if (view != "linear" && view != "srgb" && view != "native") {
                diagnostics::fatal(
                    localization::render(qcodex::localization::message("message.manifest.invalid_texture_view")));
            }
            const auto values = declarations::builtin<std::vector<double>>(t.at("default"));
            if (values.size() != 4 || std::any_of(values.begin(), values.end(), [](double v) {
                return !std::isfinite(v) || v < 0 || v > 1;
            })) {
                diagnostics::fatal(
                    localization::render(qcodex::localization::message("message.manifest.invalid_texture_default")));
            }
            if (declarations::builtin_optional(t, "base_color", false) && ++base_colors > 1) {
                diagnostics::fatal(localization::render(
                    qcodex::localization::message("message.manifest.multiple_base_color_textures")));
            }
            const auto load_only = declarations::builtin_optional(t, "load_only", false);
            if (d == "cube" && load_only) {
                diagnostics::fatal(localization::render(
                    qcodex::localization::message("message.manifest.cube_texture_has_no_load_form")));
            }
            if (declarations::builtin_optional(t, "sample_bias", false) && load_only) {
                diagnostics::fatal("A load-only texture cannot request biased sampling");
            }
            Declaration sampler = {
                {"address_u", "repeat"}, {"address_v", "repeat"}, {"address_w", "repeat"}, {"filter", "linear"}};
            if (t.contains("sampler")) {
                keys(t["sampler"],
                    "address_u address_v address_w filter min_filter mag_filter mip_filter max_anisotropy",
                    "sampler");
                for (const auto &[key, value] : t["sampler"].get_object()) {
                    sampler[key] = value;
                }
            }
            for (auto key : {"address_u", "address_v", "address_w"}) {
                const auto v = sampler[key].get_string();
                if (v != "repeat" && v != "clamp" && v != "mirror" && v != "border_white") {
                    diagnostics::fatal(localization::render(
                        qcodex::localization::message("message.manifest.invalid_sampler_address")));
                }
            }
            const auto common_filter = sampler["filter"].get_string();
            if (common_filter != "nearest" && common_filter != "linear") {
                diagnostics::fatal(
                    localization::render(qcodex::localization::message("message.manifest.invalid_sampler_filter")));
            }
            for (const auto key : {"min_filter", "mag_filter", "mip_filter"}) {
                if (!sampler.contains(key)) {
                    sampler[key] = common_filter;
                }
                const auto value = sampler[key].get_string();
                if (value != "nearest" && value != "linear") {
                    diagnostics::fatal(
                        localization::render(qcodex::localization::message("message.manifest.invalid_sampler_filter")));
                }
            }
            const auto anisotropy = declarations::builtin_optional(sampler, "max_anisotropy", 1u);
            if (anisotropy < 1 || anisotropy > 16) {
                diagnostics::fatal("Sampler max_anisotropy must be in [1,16]");
            }
            sampler["max_anisotropy"] = anisotropy;
            sampler.get_object().erase("filter");
            if (t.contains("sampler_share_with")) {
                auto i = earlier.find(t["sampler_share_with"].get_string());
                if (load_only || i == earlier.end() || !serialization::equal_values(i->second, sampler)) {
                    diagnostics::fatal(
                        localization::render(qcodex::localization::message("message.manifest.invalid_shared_sampler")));
                }
            }
            if (!load_only) {
                earlier[t["name"].get_string()] = sampler;
            }
        }
        for (const auto &p : declaration_array(m, "param")) {
            name(p, names);
        }
        const auto params = parameters(m);
        if (m.contains("input_preparation")) {
            preparation(m["input_preparation"], true);
        }
        if (m.contains("accumulation")) {
            const auto &a = m["accumulation"];
            keys(a,
                "mode enabled_param group targets required_sample_count sample_counts initialization source_depth_stencil_format fragment_entry resolve_source resolve_vertex_entry resolve_fragment_entry resolve_sample_frequency resolve_frame_sample_count resolve_target_format resolve_libs resolve_params resolve_textures resolve_texture_availability resolve_frame_bindings preparation path_screen",
                "accumulation");
            if (a.contains("path_screen")) {
                const auto &path = a["path_screen"];
                keys(path, "source primary_source vertex_entry fragment_entry resolved", "path screen");
                if (a.at("mode").get_string() != "opaque_processing" || !a.contains("preparation") ||
                    path.at("source").get_string().empty() || path.at("primary_source").get_string().empty() ||
                    !identifier(path.at("vertex_entry").get_string()) ||
                    !identifier(path.at("fragment_entry").get_string()) ||
                    !identifier(path.at("resolved").get_string())) {
                    diagnostics::fatal("Invalid camera-first-hit path screen contract");
                }
            }
            const auto resolve_frequency =
                declarations::builtin_optional(a, "resolve_sample_frequency", std::string("pixel"));
            if (resolve_frequency != "pixel" && resolve_frequency != "sample") {
                diagnostics::fatal("Invalid resolve sample frequency");
            }
            const auto samples = declarations::builtin_optional(a, "required_sample_count", 0u);
            const auto sample_counts = declarations::builtin_optional(a, "sample_counts", std::vector<std::uint32_t>{});
            std::set<std::uint32_t> unique_sample_counts;
            for (const auto count : sample_counts) {
                if (count == 0 || count > 64 || (count & (count - 1)) != 0 ||
                    !unique_sample_counts.insert(count).second) {
                    diagnostics::fatal("Invalid accumulation sample count domain");
                }
            }
            if (samples && !sample_counts.empty() && !unique_sample_counts.contains(samples)) {
                diagnostics::fatal("Required accumulation sample count is outside its declared domain");
            }
            const auto initialization = declarations::builtin_optional(a, "initialization", std::string("zero"));
            if (a.contains("source_depth_stencil_format") &&
                (initialization != "source" ||
                    a.at("source_depth_stencil_format").get_string() != "d32_float_s8_uint")) {
                diagnostics::fatal("Invalid source depth/stencil format contract");
            }
            if ((samples != 0 && samples != 1 && samples != 2 && samples != 4 && samples != 8 && samples != 16 &&
                    samples != 32 && samples != 64) ||
                (initialization != "zero" && initialization != "source")) {
                diagnostics::fatal("Invalid accumulation sample count or initialization contract");
            }
            std::set<std::uint32_t> frame_slots;
            for (const auto &binding : declaration_array(a, "resolve_frame_bindings")) {
                keys(binding, "binding resource access", "resolve frame binding");
                const auto slot = declarations::builtin<std::uint32_t>(binding.at("binding"));
                const auto access = binding.at("access").get_string();
                if (!frame_slots.insert(slot).second || !identifier(binding.at("resource").get_string()) ||
                    (access != "sampled_texture2d" && access != "sampled_texture2d_multisampled" &&
                        access != "sampler" && access != "non_filtering_sampler")) {
                    diagnostics::fatal("Invalid resolve frame resource binding");
                }
            }
            if (!frame_slots.empty() && a.contains("preparation")) {
                diagnostics::fatal("Resolve frame resources cannot alias preparation bindings");
            }
            std::set<std::string> seen;
            for (const auto &n : declaration_array(a, "resolve_params")) {
                if (!seen.insert(n.get_string()).second ||
                    !std::any_of(params.begin(), params.end(), [&](const auto &p) {
                    return p.name == n.get_string();
                })) {
                    diagnostics::fatal(localization::render(
                        qcodex::localization::message("message.manifest.invalid_accumulation_parameter")));
                }
            }
            if (a.contains("preparation")) {
                preparation(a["preparation"], false);
            }
        }
        if (m.contains("accumulation_contribution")) {
            const auto &a = m["accumulation_contribution"];
            keys(a,
                "group targets output_locations fragment_entry dual_sample_inputs grid_scale buffers uniform_params libs",
                "contribution");
            for (const auto &p : declaration_array(a, "uniform_params")) {
                keys(p, "name type", "contribution uniform");
                parameter_type(p.at("type"));
            }
            for (const auto &b : declaration_array(a, "buffers")) {
                keys(b, "binding resource bytes_per_grid_pixel access", "contribution buffer");
            }
        }
        std::set<std::string> variants;
        for (const auto &v : declaration_array(m, "program_variants")) {
            keys(v,
                "key source libs when_u32 sample_frequency dual_sample_inputs fragment_depth_output input_preparation accumulation ray_surface map_surface_lightmap map_baked_volume_sky map_reflection_probes flat_normal_transform_signs map_static_decals map_classified_weather vertex_entry deforms_vertices mesh_source_buffer",
                "variant");
            const auto key = v.at("key").get_string();
            if (!identifier(key, true) || !variants.insert(key).second) {
                diagnostics::fatal(
                    localization::render(qcodex::localization::message("message.manifest.invalid_variant_key")));
            }
            if (!v.contains("when_u32") || v["when_u32"].empty()) {
                diagnostics::fatal(
                    localization::render(qcodex::localization::message("message.manifest.variant_needs_a_selector")));
            }
            for (const auto &[n, value] : v.at("when_u32").get_object()) {
                const auto p = std::find_if(params.begin(), params.end(), [&](const auto &p) {
                    return p.name == n;
                });
                if (p == params.end() || p->type.scalar != shader::Scalar::u32 || p->type.components() != 1) {
                    diagnostics::fatal(localization::render(
                        qcodex::localization::message("message.manifest.variant_requires_scalar_u32")));
                }
                const auto x = declarations::builtin<std::int64_t>(value);
                if (x < 0 || x > 4294967295ll) {
                    diagnostics::fatal(localization::render(
                        qcodex::localization::message("message.manifest.invalid_variant_selector")));
                }
            }
            auto child = m;
            child.get_object().erase("program_variants");
            for (const auto &[k, value] : v.get_object()) {
                if (k != "key" && k != "when_u32") {
                    child[k] = value;
                }
            }
            validate(child, engine);
        }
    }
    MaterialDefinition parse_program(const ProgramDeclaration &entry, std::string_view origin, bool engine) {
        const auto &specification = entry.manifest;
        validate(specification, engine);
        MaterialDefinition definition;
        definition.description = {{specification.at("id").get_string(), entry.program, ""},
            display_text(specification.at("name")),
            specification.at("source").get_string(),
            parameters(specification)};
        definition.manifest = &specification;
        definition.manifest_path = origin;
        return definition;
    }
}
