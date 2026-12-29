#include <qcodex/materials/binding_layout.hpp>
#include <qcodex/localization/message.hpp>
#include <qcodex/diagnostics/crash.hpp>
#include "internal.hpp"
#include <algorithm>
#include <format>

namespace qcodex::materials::detail {
    namespace {
        template<class T>
        T enumeration(const Declaration &value, std::initializer_list<std::pair<std::string_view, T>> entries) {
            const auto text = value.get_string();
            for (const auto &[name, item] : entries) {
                if (name == text) {
                    return item;
                }
            }
            diagnostics::fatal(localization::render(
                qcodex::localization::message("message.execution.unknown_material_execution_value", {text})));
        }
        Frequency frequency(const Declaration &v) {
            return enumeration<Frequency>(v, {{"pixel", Frequency::pixel}, {"sample", Frequency::sample}});
        }
        material::Address address(const Declaration &v) {
            return enumeration<material::Address>(v,
                {{"clamp", material::Address::clamp},
                    {"repeat", material::Address::repeat},
                    {"mirror", material::Address::mirror},
                    {"border_white", material::Address::border_white}});
        }
        material::Filter filter(const Declaration &v) {
            return enumeration<material::Filter>(
                v, {{"nearest", material::Filter::nearest}, {"linear", material::Filter::linear}});
        }
        PreparationAccess access(const Declaration &v) {
            return enumeration<PreparationAccess>(v,
                {{"read_write_storage_buffer", PreparationAccess::storage_buffer_readwrite},
                    {"read_only_storage_buffer", PreparationAccess::storage_buffer_readonly},
                    {"write_storage_texture", PreparationAccess::storage_texture_write},
                    {"sampled_texture2d", PreparationAccess::texture2d},
                    {"sampled_texture2d_array", PreparationAccess::texture2d_array},
                    {"sampled_texture3d", PreparationAccess::texture3d},
                    {"sampled_texture2d_multisampled", PreparationAccess::texture2d_multisampled},
                    {"sampler", PreparationAccess::sampler},
                    {"non_filtering_sampler", PreparationAccess::nonfiltering_sampler}});
        }
        std::vector<PreparationBinding> phase_bindings(const Declaration &values) {
            std::vector<PreparationBinding> out;
            for (const auto &v : values.get_array()) {
                out.push_back({declarations::builtin<std::uint32_t>(v.at("binding")),
                    v.at("resource").get_string(),
                    access(v.at("access"))});
            }
            return out;
        }
        std::vector<PreparationResource> resources(const Declaration &values) {
            std::vector<PreparationResource> out;
            for (const auto &v : values.get_array()) {
                PreparationResource r;
                r.id = v.at("id").get_string();
                const auto &s = v.at("shape");
                r.kind = enumeration<PreparationKind>(s.at("kind"),
                    {{"buffer", PreparationKind::buffer},
                        {"texture2d", PreparationKind::texture2d},
                        {"texture2d_multisampled", PreparationKind::texture2d_multisampled},
                        {"texture2d_array", PreparationKind::texture2d_array},
                        {"texture3d", PreparationKind::texture3d},
                        {"sampler", PreparationKind::sampler}});
                if (r.kind == PreparationKind::buffer) {
                    r.bytes_per_grid_pixel = declarations::builtin<std::uint64_t>(s.at("bytes_per_grid_pixel"));
                } else if (r.kind == PreparationKind::sampler) {
                    r.sampler = {address(s.at("address_u")),
                        address(s.at("address_v")),
                        address(s.at("address_w")),
                        filter(s.at("min_filter")),
                        filter(s.at("mag_filter")),
                        filter(s.at("mip_filter"))};
                } else {
                    r.format = enumeration<PreparationFormat>(s.at("format"),
                        {{"rgba8_unorm", PreparationFormat::rgba8_unorm},
                            {"r32_float", PreparationFormat::r32_float},
                            {"rgba32_float", PreparationFormat::rgba32_float}});
                    r.depth = declarations::builtin_optional(s, "depth", 1u);
                    r.layers = declarations::builtin_optional(s, "layers", 1u);
                }
                out.push_back(std::move(r));
            }
            return out;
        }
        ComputePhase compute(const Declaration &p, std::string phase) {
            return {std::move(phase),
                p.at("entry").get_string(),
                phase_bindings(declaration_array(p, "bindings")),
                declarations::builtin<std::array<std::uint32_t, 3>>(p.at("workgroup_size"))};
        }
        FullscreenPhase fullscreen(const Declaration &p, std::string phase) {
            return {std::move(phase),
                p.at("vertex_entry").get_string(),
                p.at("fragment_entry").get_string(),
                phase_bindings(declaration_array(p, "bindings"))};
        }
        MaterialResourceKind texture_kind(material::TextureDimension d) {
            switch (d) {
            case material::TextureDimension::d2:
                return MaterialResourceKind::texture2d;
            case material::TextureDimension::d2_array:
                return MaterialResourceKind::texture2d_array;
            case material::TextureDimension::d3:
                return MaterialResourceKind::texture3d;
            case material::TextureDimension::cube:
                return MaterialResourceKind::texture_cube;
            }
            diagnostics::fatal(localization::render(
                qcodex::localization::message("message.execution.unknown_material_texture_topology")));
        }
        std::optional<std::uint64_t> uniform(const MaterialProgram &p, const char *name) {
            const auto i = p.layouts.find(name);
            return i == p.layouts.end() ? std::nullopt : std::optional<std::uint64_t>(i->second.size);
        }
        AccumulationFormat accumulation_format(const Declaration &value) {
            return enumeration<AccumulationFormat>(value,
                {{"rg11b10_ufloat", AccumulationFormat::rg11b10_ufloat},
                    {"rgba16_float", AccumulationFormat::rgba16_float},
                    {"rgba8_unorm", AccumulationFormat::rgba8_unorm},
                    {"rg8_unorm", AccumulationFormat::rg8_unorm}});
        }
        std::vector<AccumulationFormat> formats(const Declaration &values) {
            std::vector<AccumulationFormat> out;
            for (const auto &v : values.get_array()) {
                out.push_back(accumulation_format(v));
            }
            return out;
        }
    }
    ExecutionSchema execution_schema(const Declaration &m, const MaterialProgram &program) {
        ExecutionSchema out;
        const auto &key = program.description.key;
        out.id = std::format("{}@{}", key.algorithm, declarations::builtin<std::uint32_t>(m.at("version")));
        if (!key.program.empty()) {
            out.id += "-program-" + key.program;
        }
        if (!key.variant.empty()) {
            out.id += "-variant-" + key.variant;
        }
        out.dual_sample_inputs = declarations::builtin_optional(m, "dual_sample_inputs", false);
        out.frequency = frequency(declarations::builtin_optional(m, "sample_frequency", Declaration("pixel")));
        out.fragment_depth_output = declarations::builtin_optional(m, "fragment_depth_output", false);
        if (m.contains("depth_only")) {
            const auto &depth = m.at("depth_only");
            out.depth_only = material::CameraDepthBias{declarations::builtin<float>(depth.at("bias_constant")),
                declarations::builtin<float>(depth.at("bias_slope"))};
        }
        out.camera_composition = declarations::builtin_optional(m, "camera_composition", false);
        out.deforms_vertices = declarations::builtin_optional(m, "deforms_vertices", false);
        out.map_surface_lightmap = declarations::builtin_optional(m, "map_surface_lightmap", false);
        out.textures_require_primary_uv = declarations::builtin_optional(m, "textures_require_primary_uv", true);
        out.mesh_source_buffer = declarations::builtin_optional(m, "mesh_source_buffer", false);
        out.prepared_positions = declarations::builtin_optional(m, "prepared_positions", false);
        out.material_vertex_channels = declarations::builtin_optional(m, "material_vertex_channels", 0u);
        out.material_instance_channels = declarations::builtin_optional(m, "material_instance_channels", 0u);
        out.vertex = declarations::builtin_optional(
            m, "vertex_entry", std::string(out.dual_sample_inputs ? "vs_main_dual" : "vs_main"));
        out.fragment = declarations::builtin_optional(m, "fragment_entry", std::string("fs_main"));
        out.wire_fragment = declarations::builtin_optional(m, "wire_fragment_entry", std::string("fs_wire"));
        if (m.contains("receiver_overlay")) {
            const auto &overlay = m.at("receiver_overlay");
            out.receiver_overlay = ReceiverOverlay{declarations::builtin<float>(overlay.at("depth_bias_constant")),
                declarations::builtin<float>(overlay.at("depth_bias_slope")),
                declarations::builtin<bool>(overlay.at("writes_color")),
                declarations::builtin_optional(overlay, "split_smoothness_fragment", std::string{})};
        }
        if (const auto size = program.layouts.at("MaterialParams").size) {
            out.resources.push_back({BindingLayout::parameters, MaterialResourceKind::uniform, size, {}, {}});
        }
        const auto &textures = program.instance_schema.textures;
        for (std::size_t i = 0; i < textures.size(); ++i) {
            out.resources.push_back({material_bindings.texture(i), texture_kind(textures[i].dimension), 0, {}, {}});
            if (!textures[i].load_only && textures[i].sampler_owner == i) {
                out.resources.push_back({material_bindings.sampler(i), MaterialResourceKind::sampler, 0, {}, {}});
            }
        }
        const auto metric = material_bindings.metrics(textures.size());
        if (!textures.empty()) {
            MaterialResource r{metric, MaterialResourceKind::texture_metrics, 0, {}, {}};
            for (std::size_t i = 0; i < textures.size(); ++i) {
                r.pairs.push_back({material_bindings.texture(i),
                    textures[i].load_only
                        ? std::nullopt
                        : std::optional<std::uint32_t>(material_bindings.sampler(textures[i].sampler_owner))});
            }
            out.resources.push_back(std::move(r));
        }
        MaterialResource arrays{
            material_bindings.views(textures.size()), MaterialResourceKind::texture_view_metadata, 0, {}, {}};
        for (std::size_t i = 0; i < textures.size(); ++i) {
            if (textures[i].dimension == material::TextureDimension::d2_array) {
                arrays.textures.push_back(material_bindings.texture(i));
            }
        }
        const bool array_views = !arrays.textures.empty();
        if (array_views) {
            out.resources.push_back(std::move(arrays));
        }
        if (declarations::builtin_optional(m, "texture_availability", false)) {
            MaterialResource r{material_bindings.availability(textures.size(), array_views),
                MaterialResourceKind::texture_availability,
                0,
                {},
                {}};
            for (std::size_t i = 0; i < textures.size(); ++i) {
                r.textures.push_back(material_bindings.texture(i));
            }
            out.resources.push_back(std::move(r));
        }
        if (m.contains("input_preparation")) {
            const auto &p = m["input_preparation"];
            InputPreparationProgram i;
            i.grid_scale = declarations::builtin<std::array<std::uint32_t, 2>>(p.at("grid_scale"));
            i.required_samples = declarations::builtin<std::uint32_t>(p.at("required_sample_count"));
            i.resources = resources(p.at("resources"));
            i.uniform_size = uniform(program, "PreparationParams");
            i.compute = compute(p.at("compute"), "input_preparation");
            i.main_bindings = phase_bindings(declaration_array(p, "main_bindings"));
            if (p.contains("class_fullscreen")) {
                const auto &pass = p["class_fullscreen"];
                i.classification = InputPreparationProgram::ClassPhase{fullscreen(pass, "class_fullscreen"),
                    pass.at("target").get_string(),
                    frequency(pass.at("sample_frequency"))};
            }
            out.input_preparation = std::move(i);
        }
        if (m.contains("accumulation")) {
            const auto &a = m["accumulation"];
            AccumulationProgram descriptor;
            descriptor.group = a.at("group").get_string();
            descriptor.fragment = a.at("fragment_entry").get_string();
            descriptor.targets = formats(a.at("targets"));
            descriptor.required_samples = declarations::builtin_optional(a, "required_sample_count", 0u);
            descriptor.sample_counts = declarations::builtin_optional(a, "sample_counts", std::vector<std::uint32_t>{});
            descriptor.source_initialization =
                declarations::builtin_optional(a, "initialization", std::string("zero")) == "source";
            if (a.contains("source_depth_stencil_format")) {
                descriptor.source_depth_stencil_format =
                    enumeration<AccumulationDepthFormat>(a.at("source_depth_stencil_format"),
                        {{"d32_float_s8_uint", AccumulationDepthFormat::d32_float_s8_uint}});
            }
            descriptor.resolve.pass = {
                "resolve", a.at("resolve_vertex_entry").get_string(), a.at("resolve_fragment_entry").get_string(), {}};
            descriptor.resolve.uniform_size = uniform(program, "ResolveParams");
            descriptor.resolve.frequency =
                frequency(declarations::builtin_optional(a, "resolve_sample_frequency", Declaration("pixel")));
            if (a.contains("path_screen")) {
                const auto &path = a["path_screen"];
                descriptor.path_screen = AccumulationProgram::PathScreen{path.at("source").get_string(),
                    path.at("primary_source").get_string(),
                    path.at("vertex_entry").get_string(),
                    path.at("fragment_entry").get_string(),
                    path.at("resolved").get_string()};
            }
            descriptor.resolve.frame_sampled_targets =
                declarations::builtin_optional(a, "resolve_frame_sample_count", false);
            if (a.contains("resolve_target_format")) {
                descriptor.resolve.target_format = accumulation_format(a.at("resolve_target_format"));
            }
            descriptor.resolve.frame_bindings = phase_bindings(declaration_array(a, "resolve_frame_bindings"));
            const auto &names = declaration_array(a, "resolve_textures");
            const auto resolve_bindings =
                BindingLayout::resolve(descriptor.targets.size(), descriptor.resolve.uniform_size.has_value());
            std::set<std::size_t> samplers;
            for (std::size_t i = 0; i < names.size(); ++i) {
                const auto name = names[i].get_string();
                const auto t = std::find_if(textures.begin(), textures.end(), [&](const auto &slot) {
                    return slot.name == name;
                });
                if (t == textures.end()) {
                    diagnostics::fatal(localization::render(
                        qcodex::localization::message("message.execution.missing_resolve_texture_slot")));
                }
                const auto slot = static_cast<std::size_t>(t - textures.begin());
                const auto binding = resolve_bindings.texture(i);
                descriptor.resolve.resources.push_back(
                    {{binding, texture_kind(t->dimension), 0, {}, {}}, material_bindings.texture(slot), {}});
                if (!t->load_only && samplers.insert(t->sampler_owner).second) {
                    descriptor.resolve.resources.push_back(
                        {{resolve_bindings.sampler(i), MaterialResourceKind::sampler, 0, {}, {}},
                            material_bindings.sampler(t->sampler_owner),
                            {}});
                }
            }
            if (declarations::builtin_optional(a, "resolve_texture_availability", false)) {
                ResolveResource r{
                    {resolve_bindings.metrics(names.size()), MaterialResourceKind::uniform, 16 * names.size(), {}, {}},
                    {},
                    {}};
                for (const auto &name : names) {
                    const auto t = std::find_if(textures.begin(), textures.end(), [&](const auto &slot) {
                        return slot.name == name.get_string();
                    });
                    if (t == textures.end()) {
                        diagnostics::fatal(localization::render(
                            qcodex::localization::message("message.execution.missing_resolve_availability_slot")));
                    }
                    r.texture_availability.push_back(material_bindings.texture((t - textures.begin())));
                }
                descriptor.resolve.resources.push_back(std::move(r));
            }
            if (a.contains("preparation")) {
                const auto &p = a["preparation"];
                PreparationProgram prep;
                prep.grid_scale = declarations::builtin<std::array<std::uint32_t, 2>>(p.at("grid_scale"));
                prep.resources = resources(p.at("resources"));
                prep.texture_view_metadata = declarations::builtin_optional(p, "texture_view_metadata", false);
                if (prep.texture_view_metadata) {
                    for (std::size_t i = 0; i < names.size(); ++i) {
                        prep.resolve_view_bindings.push_back(resolve_bindings.texture(i));
                    }
                }
                const auto &g = p.at("geometry");
                prep.geometry = {g.at("fragment_entry").get_string(),
                    phase_bindings(declaration_array(g, "bindings")),
                    enumeration<PreparationDepth>(g.at("depth"),
                        {{"disabled", PreparationDepth::disabled},
                            {"opaque_read_only", PreparationDepth::opaque_readonly}}),
                    frequency(g.at("sample_frequency")),
                    enumeration<RasterExtent>(
                        g.at("raster_extent"), {{"viewport", RasterExtent::viewport}, {"grid", RasterExtent::grid}})};
                if (p.contains("clear")) {
                    prep.clear = compute(p.at("clear"), "clear");
                }
                prep.prefix = compute(p.at("prefix"), "prefix");
                for (const auto &fill : declaration_array(p, "buffer_clears")) {
                    prep.buffer_clears.push_back(
                        {fill.at("resource").get_string(), declarations::builtin<std::uint32_t>(fill.at("value"))});
                }
                for (const auto &clear : declaration_array(p, "image_clears")) {
                    prep.image_clears.push_back({clear.at("resource").get_string(),
                        declarations::builtin<std::array<float, 4>>(clear.at("value"))});
                }
                if (p.contains("background")) {
                    prep.background = fullscreen(p["background"], "background");
                }
                prep.accumulation_bindings = phase_bindings(declaration_array(p, "accumulation_bindings"));
                prep.surface_bindings = phase_bindings(declaration_array(p, "surface_bindings"));
                prep.resolve_bindings = phase_bindings(declaration_array(p, "resolve_bindings"));
                prep.uniform_size = uniform(program, "PreparationParams");
                if (p.contains("surface_inputs")) {
                    prep.surface_inputs = compute(p["surface_inputs"], "surface_inputs");
                }
                if (p.contains("resolve_compute")) {
                    prep.resolve_compute = compute(p["resolve_compute"], "resolve_compute");
                }
                descriptor.preparation = std::move(prep);
            }
            out.accumulation = std::move(descriptor);
        }
        if (m.contains("accumulation_contribution")) {
            const auto &c = m["accumulation_contribution"];
            ContributionProgram contribution;
            contribution.group = c.at("group").get_string();
            contribution.vertex =
                declarations::builtin_optional(c, "dual_sample_inputs", false) ? "vs_main_dual" : out.vertex;
            contribution.fragment = c.at("fragment_entry").get_string();
            contribution.targets = formats(c.at("targets"));
            contribution.output_locations = declarations::builtin<std::vector<std::uint32_t>>(c.at("output_locations"));
            contribution.grid_scale = declarations::builtin<std::array<std::uint32_t, 2>>(c.at("grid_scale"));
            for (const auto &b : declaration_array(c, "buffers")) {
                contribution.buffers.push_back({{declarations::builtin<std::uint32_t>(b.at("binding")),
                                                    b.at("resource").get_string(),
                                                    access(b.at("access"))},
                    declarations::builtin<std::uint32_t>(b.at("bytes_per_grid_pixel"))});
            }
            out.contribution = std::move(contribution);
        }
        if (out.camera_composition) {
            const auto &a = out.accumulation;
            if (!a || program.instance_schema.accumulation_mode != AccumulationMode::additive ||
                a->source_initialization || a->path_screen || !a->preparation || program.ray_surface ||
                (a->required_samples && a->required_samples != 4u) ||
                (!a->sample_counts.empty() && std::ranges::find(a->sample_counts, 4u) == a->sample_counts.end())) {
                diagnostics::fatal("Camera composition requires a four-sample local additive accumulation contract");
            }
        }
        return out;
    }
}
