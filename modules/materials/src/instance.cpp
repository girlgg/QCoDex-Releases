#include <qcodex/materials/binding_layout.hpp>
#include <qcodex/localization/message.hpp>
#include "internal.hpp"
#include <qcodex/materials/instance.hpp>
#include <algorithm>
#include <cmath>

namespace qcodex::materials {
    using namespace material;
    bool ray_material_supported(const Instance &instance, bool path_tracing, diagnostics::Failure &failure) {
        const auto &program = *instance.program;
        std::string reason;
        if (program.execution.deforms_vertices) {
            reason = "Material vertex deformation has no ray geometry stage; skeletal skinning is supported";
        } else if (instance.state.alpha != AlphaMode::opaque &&
            !(instance.state.alpha == AlphaMode::cutout && program.ray_coverage) &&
            !((instance.state.alpha == AlphaMode::blended || instance.state.alpha == AlphaMode::scene_composite) &&
                program.ray_transmission)) {
            switch (instance.state.alpha) {
            case AlphaMode::cutout:
                reason = "Cutout coverage requires a ray candidate contract for this program";
                break;
            case AlphaMode::blended:
                reason = "Blended material has no ray transmittance contract";
                break;
            case AlphaMode::scene_composite:
                reason = "Scene-composite sampling has no ray transport contract";
                break;
            case AlphaMode::accumulation:
                reason = "Local accumulation and resolve stages have no ray transport contract";
                break;
            case AlphaMode::opaque:
                break;
            }
        } else if (path_tracing && !program.ray_surface) {
            reason = program.ray_support_reason.empty() ? "The selected program has no ray-hit surface contract"
                                                        : program.ray_support_reason;
        } else if (path_tracing && program.instance_schema.accumulation_mode &&
            !(program.instance_schema.accumulation_mode == AccumulationMode::opaque_processing &&
                program.execution.accumulation && program.execution.accumulation->path_screen &&
                program.ray_components)) {
            reason = "Accumulation inputs have no ray transport contract";
        }
        if (reason.empty()) {
            return true;
        }
        failure = diagnostics::Failure{"ray_material_unsupported", std::move(reason)};
        return false;
    }
    namespace {
        std::string subject(const InstanceDesc &desc) {
            return desc.label + " (" + desc.algorithm + ")";
        }
        InstanceError invalid(const InstanceDesc &desc, localization::Text detail) {
            return {InstanceErrorKind::config_invalid, subject(desc), std::move(detail)};
        }
        bool validate_depth(const DepthStencilState &state, diagnostics::Failure &operation_failure) {
            if (!state.depth_test && state.depth_write) {
                operation_failure = diagnostics::Failure{
                    "config_invalid", localization::message("message.instance.depth_writes_require_depth_testing")};
                return false;
            }
            if (state.stencil && (state.stencil->read_mask > 255 || state.stencil->write_mask > 255)) {
                operation_failure = diagnostics::Failure{
                    "config_invalid", localization::message("message.instance.stencil_masks_must_fit_eight_bits")};
                return false;
            }
            return true;
        }

        bool valid_processing(BlendMode blend, std::optional<AccumulationMode> mode) {
            if (!mode) {
                return blend != BlendMode::accumulation;
            }
            if (*mode == AccumulationMode::additive) {
                return blend == BlendMode::accumulation;
            }
            return blend == BlendMode::opaque || blend == BlendMode::masked;
        }
        template<class T>
        T enumeration(const Declaration &j, std::initializer_list<std::pair<std::string_view, T>> values) {
            const auto text = j.get_string();
            for (const auto &[name, value] : values) {
                if (name == text) {
                    return value;
                }
            }
            diagnostics::fatal(localization::render(
                qcodex::localization::message("message.instance.invalid_material_state_value", {text})));
        }
        Address address(const Declaration &j) {
            return enumeration<Address>(j,
                {{"clamp", Address::clamp},
                    {"repeat", Address::repeat},
                    {"mirror", Address::mirror},
                    {"border_white", Address::border_white}});
        }
        Filter filter(const Declaration &j) {
            return enumeration<Filter>(j, {{"nearest", Filter::nearest}, {"linear", Filter::linear}});
        }
        Compare comparison(const Declaration &j) {
            return enumeration<Compare>(j,
                {{"never", Compare::never},
                    {"less", Compare::less},
                    {"equal", Compare::equal},
                    {"less_equal", Compare::less_equal},
                    {"greater", Compare::greater},
                    {"not_equal", Compare::not_equal},
                    {"greater_equal", Compare::greater_equal},
                    {"always", Compare::always}});
        }
        StencilOp stencil_op(const Declaration &j) {
            return enumeration<StencilOp>(j,
                {{"keep", StencilOp::keep},
                    {"zero", StencilOp::zero},
                    {"replace", StencilOp::replace},
                    {"increment_clamp", StencilOp::increment_clamp},
                    {"decrement_clamp", StencilOp::decrement_clamp},
                    {"invert", StencilOp::invert},
                    {"increment_wrap", StencilOp::increment_wrap},
                    {"decrement_wrap", StencilOp::decrement_wrap}});
        }
        StencilFace stencil_face(const Declaration &j) {
            detail::keys(j, "compare fail_op depth_fail_op pass_op", "stencil face");
            return {comparison(j.at("compare")),
                stencil_op(j.at("fail_op")),
                stencil_op(j.at("depth_fail_op")),
                stencil_op(j.at("pass_op"))};
        }
        DepthStencilState depth_stencil(const Declaration &j) {
            detail::keys(j, "depth_test depth_write depth_compare stencil", "depth/stencil state");
            DepthStencilState state{declarations::builtin<bool>(j.at("depth_test")),
                declarations::builtin<bool>(j.at("depth_write")),
                comparison(j.at("depth_compare")),
                {}};
            if (j.contains("stencil")) {
                const auto &s = j["stencil"];
                detail::keys(s, "read_mask write_mask front back", "stencil state");
                state.stencil = StencilState{declarations::builtin<std::uint32_t>(s.at("read_mask")),
                    declarations::builtin<std::uint32_t>(s.at("write_mask")),
                    stencil_face(s.at("front")),
                    stencil_face(s.at("back"))};
            }
            if (diagnostics::Failure valid_failure; !validate_depth(state, valid_failure)) {
                diagnostics::fatal(localization::render(valid_failure.message));
            }
            return state;
        }
        RenderState render_state(BlendMode blend, std::optional<float> cutoff, bool two_sided) {
            RenderState state;
            state.two_sided = two_sided;
            state.cutoff = cutoff;
            switch (blend) {
            case BlendMode::opaque:
                break;
            case BlendMode::masked:
                state.alpha = AlphaMode::cutout;
                break;
            case BlendMode::translucent:
                state.alpha = AlphaMode::blended;
                state.blend = BlendEquation::alpha;
                state.depth = DepthMode::read_only;
                break;
            case BlendMode::premultiplied:
                state.alpha = AlphaMode::blended;
                state.blend = BlendEquation::premultiplied_alpha;
                state.depth = DepthMode::read_only;
                break;
            case BlendMode::additive:
                state.alpha = AlphaMode::blended;
                state.blend = BlendEquation::additive;
                state.depth = DepthMode::read_only;
                break;
            case BlendMode::scene_composite:
                state.alpha = AlphaMode::scene_composite;
                break;
            case BlendMode::accumulation:
                state.alpha = AlphaMode::accumulation;
                state.blend = BlendEquation::additive;
                state.depth = DepthMode::read_only;
                break;
            }
            return state;
        }
    } // namespace
    InstanceError::InstanceError(
        InstanceErrorKind kind, std::string subject, localization::Text detail, std::string input)
        : instance_kind(kind), subject_label(std::move(subject)), detail_text(std::move(detail)),
          input_path(std::move(input)) {}
    std::string_view InstanceError::code() const {
        return instance_kind == InstanceErrorKind::config_invalid ? "config_invalid" : "required_input_missing";
    }
    localization::Text InstanceError::message() const {
        return instance_kind == InstanceErrorKind::required_input_missing
            ? localization::message("message.instance.required_input_is_missing", {subject_label, input_path})
            : subject_label + ": " + detail_text;
    }
    diagnostics::Failure instance_failure(const InstanceFailure &error) {
        if (const auto *failure = std::get_if<diagnostics::Failure>(&error)) {
            return *failure;
        }
        const auto &issue = std::get<InstanceError>(error);
        return {std::string(issue.code()), issue.message()};
    }

    namespace detail {
        InstanceSchema instance_schema(const Declaration &m) {
            InstanceSchema schema;
            schema.blend = enumeration<BlendMode>(m.at("blend"),
                {{"opaque", BlendMode::opaque},
                    {"masked", BlendMode::masked},
                    {"translucent", BlendMode::translucent},
                    {"premultiplied", BlendMode::premultiplied},
                    {"additive", BlendMode::additive},
                    {"scene_composite", BlendMode::scene_composite},
                    {"accumulation", BlendMode::accumulation}});
            schema.coverage =
                enumeration<Coverage>(declarations::builtin_optional(m, "coverage_source", Declaration("opacity")),
                    {{"opacity", Coverage::opacity},
                        {"material_mask", Coverage::material_mask},
                        {"material_mask_when_masked", Coverage::material_mask_when_masked}});
            schema.two_sided = declarations::builtin_optional(m, "two_sided", false);
            if (m.contains("alpha_cutoff")) {
                schema.alpha_cutoff = declarations::builtin<float>(m["alpha_cutoff"]);
            }
            if (m.contains("depth_stencil")) {
                schema.depth_stencil = depth_stencil(m["depth_stencil"]);
            }
            schema.stencil_reference = declarations::builtin_optional(m, "stencil_reference", 0u);
            if (m.contains("accumulation")) {
                const auto &a = m["accumulation"];
                schema.accumulation_mode =
                    enumeration<AccumulationMode>(declarations::builtin_optional(a, "mode", Declaration("additive")),
                        {{"additive", AccumulationMode::additive},
                            {"opaque_processing", AccumulationMode::opaque_processing},
                            {"additive_surface", AccumulationMode::additive_surface}});
                if (a.contains("enabled_param")) {
                    schema.enabled_param = a["enabled_param"].get_string();
                }
            }
            for (const auto &t : declaration_array(m, "texture")) {
                TextureSlot slot;
                slot.name = t.at("name").get_string();
                slot.required = declarations::builtin_optional(t, "required", false);
                slot.load_only = declarations::builtin_optional(t, "load_only", false);
                slot.base_color = declarations::builtin_optional(t, "base_color", false);
                if (t.contains("inspection")) {
                    slot.nog_coefficients = t.at("inspection").at("coefficients").get_string();
                    slot.nog_component = declarations::builtin_optional(t.at("inspection"), "component", 0u);
                }
                slot.view = enumeration<TextureView>(t.at("view"),
                    {{"native", TextureView::native}, {"srgb", TextureView::srgb}, {"linear", TextureView::linear}});
                slot.dimension =
                    enumeration<TextureDimension>(declarations::builtin_optional(t, "dimension", Declaration("d2")),
                        {{"d2", TextureDimension::d2},
                            {"d2_array", TextureDimension::d2_array},
                            {"d3", TextureDimension::d3},
                            {"cube", TextureDimension::cube}});
                for (std::size_t c = 0; c < 4; ++c) {
                    slot.fallback[c] =
                        static_cast<std::uint8_t>(std::round(declarations::builtin<float>(t.at("default")[c]) * 255.f));
                }
                if (t.contains("sampler")) {
                    const auto &s = t["sampler"];
                    if (s.contains("address_u")) {
                        slot.sampler.address_u = address(s["address_u"]);
                    }
                    if (s.contains("address_v")) {
                        slot.sampler.address_v = address(s["address_v"]);
                    }
                    if (s.contains("address_w")) {
                        slot.sampler.address_w = address(s["address_w"]);
                    }
                    const auto common = s.contains("filter") ? filter(s["filter"]) : material::Filter::linear;
                    slot.sampler.min_filter = s.contains("min_filter") ? filter(s["min_filter"]) : common;
                    slot.sampler.mag_filter = s.contains("mag_filter") ? filter(s["mag_filter"]) : common;
                    slot.sampler.mip_filter = s.contains("mip_filter") ? filter(s["mip_filter"]) : common;
                    slot.sampler.max_anisotropy = declarations::builtin_optional(s, "max_anisotropy", 1u);
                }
                slot.sampler_owner = schema.textures.size();
                if (t.contains("sampler_share_with")) {
                    const auto owner = t["sampler_share_with"].get_string();
                    const auto i = std::find_if(schema.textures.begin(), schema.textures.end(), [&](const auto &s) {
                        return s.name == owner;
                    });
                    if (i == schema.textures.end()) {
                        diagnostics::fatal(localization::render(
                            qcodex::localization::message("message.instance.shared_sampler_owner_is_missing")));
                    }
                    slot.sampler_owner = i->sampler_owner;
                }
                schema.textures.push_back(std::move(slot));
            }
            return schema;
        }
        bool instantiate(std::shared_ptr<const MaterialProgram> program,
            const InstanceDesc &desc,
            const TextureResolver &resolve,
            Instance &operation_output,
            InstanceFailure &operation_failure) {
            const auto &schema = program->instance_schema;
            const auto &parameters = program->description.parameters;
            if (desc.source_record) {
                const auto &r = *desc.source_record;
                const auto &id = r.identity;
                if (id.format.provider_id.empty() || id.format.family_id.empty() || id.format.format_version.empty() ||
                    id.adapter_revision.empty() || r.format.empty() || !r.version ||
                    (r.status == SourceStatus::unavailable && r.reason.empty())) {
                    operation_failure = invalid(desc,
                        qcodex::localization::message(
                            "message.instance.source_record_validation_has_no_versioned_provider_format_or_unavailable_reason"));
                    return false;
                }
            }
            for (const auto &[name, value] : desc.textures) {
                (void)value;
                if (std::none_of(schema.textures.begin(), schema.textures.end(), [&](const auto &slot) {
                    return slot.name == name;
                })) {
                    operation_failure =
                        invalid(desc, qcodex::localization::message("message.instance.unknown_texture_slot", {name}));
                    return false;
                }
            }
            for (const auto &[name, value] : desc.params) {
                (void)value;
                if (std::none_of(parameters.begin(), parameters.end(), [&](const auto &param) {
                    return param.name == name;
                })) {
                    operation_failure =
                        invalid(desc, qcodex::localization::message("message.instance.unknown_param", {name}));
                    return false;
                }
            }
            const auto required = [&](const std::string &name) {
                return InstanceError(InstanceErrorKind::required_input_missing, subject(desc), {}, name);
            };
            for (const auto &p : parameters) {
                if (p.required && !desc.params.contains(p.name)) {
                    operation_failure = required(p.name);
                    return false;
                }
            }
            for (const auto &s : schema.textures) {
                if (s.required && !desc.textures.contains(s.name)) {
                    operation_failure = required(s.name);
                    return false;
                }
            }
            if (desc.state.depth && desc.state.depth_stencil) {
                operation_failure = invalid(desc,
                    qcodex::localization::message(
                        "message.instance.legacy_depth_and_explicit_depth_stencil_overrides_are_exclusive"));
                return false;
            }
            const auto blend = desc.state.blend.value_or(schema.blend);
            if (schema.coverage == Coverage::material_mask && blend != BlendMode::masked) {
                operation_failure = invalid(desc,
                    qcodex::localization::message(
                        "message.instance.material_mask_coverage_requires_masked_instance_blend"));
                return false;
            }
            if (schema.coverage == Coverage::material_mask_when_masked && blend != BlendMode::opaque &&
                blend != BlendMode::masked) {
                operation_failure = invalid(desc,
                    qcodex::localization::message(
                        "message.instance.conditional_material_coverage_requires_opaque_masked_instance_blend"));
                return false;
            }
            if (!valid_processing(blend, schema.accumulation_mode)) {
                operation_failure = invalid(desc,
                    qcodex::localization::message(
                        "message.instance.material_blend_and_master_mrt_processing_mode_disagree"));
                return false;
            }
            std::optional<float> cutoff;
            if (blend == BlendMode::masked) {
                cutoff = desc.state.alpha_cutoff.value_or(schema.alpha_cutoff.value_or(.5f));
                if (!(*cutoff >= 0 && *cutoff <= 1)) {
                    operation_failure =
                        invalid(desc, qcodex::localization::message("message.instance.alpha_cutoff_is_outside_0_1"));
                    return false;
                }
            } else if (desc.state.alpha_cutoff) {
                operation_failure = invalid(desc,
                    qcodex::localization::message("message.instance.alpha_cutoff_requires_the_masked_blend_mode"));
                return false;
            }
            auto values = program->defaults;
            for (const auto &[name, value] : desc.params) {
                values[name] = value;
            }
            values["engine_alpha_cutoff"] = std::vector<float>{cutoff.value_or(-1.f)};
            const auto flags = static_cast<std::uint32_t>(blend == BlendMode::translucent ||
                                   blend == BlendMode::premultiplied || blend == BlendMode::additive) |
                (static_cast<std::uint32_t>(blend == BlendMode::premultiplied) << 3) |
                (static_cast<std::uint32_t>(blend == BlendMode::scene_composite) << 1) |
                (static_cast<std::uint32_t>(desc.source_record && desc.source_record->status == SourceStatus::validated)
                    << 2);
            values["engine_material_flags"] = std::vector<std::uint32_t>{flags};
            Instance instance;
            instance.description = desc;
            instance.program = std::move(program);
            const auto pack = [&](const Layout &layout,
                                  std::vector<std::byte> &packed_output,
                                  InstanceFailure &packed_failure) -> bool {
                std::vector<std::byte> value_value;
                if (diagnostics::Failure value_failure; !layout.pack(values, value_value, value_failure)) {
                    packed_failure = invalid(desc, value_failure.message);
                    return false;
                }
                packed_output = std::move(value_value);
                return true;
            };
            const auto parameters_layout = instance.program->layouts.find("MaterialParams");
            if (parameters_layout == instance.program->layouts.end()) {
                diagnostics::fatal("Composed material has no parameter layout");
            }
            if (parameters_layout->second.size) {
                std::vector<std::byte> packed;
                if (!pack(parameters_layout->second, packed, operation_failure)) {
                    return false;
                }
                instance.bindings.push_back({BindingLayout::parameters, std::move(packed)});
            }
            if (const auto i = instance.program->layouts.find("ResolveParams"); i != instance.program->layouts.end()) {
                std::vector<std::byte> packed;
                if (!pack(i->second, packed, operation_failure)) {
                    return false;
                }
                instance.resolve_uniform = std::move(packed);
            }
            if (const auto i = instance.program->layouts.find("PreparationParams");
                i != instance.program->layouts.end()) {
                std::vector<std::byte> packed;
                if (!pack(i->second, packed, operation_failure)) {
                    return false;
                }
                instance.preparation_uniform = std::move(packed);
            }
            if (schema.enabled_param) {
                const auto i = values.find(*schema.enabled_param);
                const auto *words = i == values.end() ? nullptr : std::get_if<std::vector<std::uint32_t>>(&i->second);
                if (!words || words->size() != 1 || (*words)[0] > 1) {
                    operation_failure = invalid(desc,
                        qcodex::localization::message(
                            "message.instance.accumulation_enabled_param_requires_a_scalar_u32_value_of_0_or_1",
                            {*schema.enabled_param}));
                    return false;
                }
                instance.accumulation_enabled = (*words)[0] != 0;
            }
            std::vector<std::optional<SamplerState>> samplers(schema.textures.size());
            // 共享采样器由实际提供的贴图一致选定，缺省贴图沿用该组状态。
            for (const auto &slot : schema.textures) {
                if (slot.load_only) {
                    continue;
                }
                const auto reference = desc.textures.find(slot.name);
                if (reference == desc.textures.end()) {
                    continue;
                }
                const auto state = slot.resolve_sampler(reference->second.sampler);
                auto &shared = samplers[slot.sampler_owner];
                if (shared && *shared != state) {
                    operation_failure = invalid(desc,
                        qcodex::localization::message(
                            "message.instance.texture_sampler_conflicts_with_explicit_owner_after_instance_overrides",
                            {slot.name, schema.textures[slot.sampler_owner].name}));
                    return false;
                }
                shared = state;
            }
            for (std::size_t i = 0; i < schema.textures.size(); ++i) {
                const auto &s = schema.textures[i];
                const auto reference = desc.textures.find(s.name);
                const auto *r = reference == desc.textures.end() ? nullptr : &reference->second;
                TextureInput texture{r && resolve ? resolve(r->image) : std::nullopt,
                    r ? r->view.value_or(s.view) : s.view,
                    s.dimension,
                    s.fallback};
                instance.bindings.push_back({material_bindings.texture(i), texture});
                if (!s.load_only && s.sampler_owner == i) {
                    instance.bindings.push_back({material_bindings.sampler(i), samplers[i].value_or(s.sampler)});
                }
            }
            auto state = render_state(blend, cutoff, desc.state.two_sided.value_or(schema.two_sided));
            auto explicit_state = desc.state.depth_stencil ? desc.state.depth_stencil : schema.depth_stencil;
            if (desc.state.depth) {
                state.depth = *desc.state.depth;
                if (explicit_state) {
                    explicit_state->depth_test = state.depth != DepthMode::disabled;
                    explicit_state->depth_write = state.depth == DepthMode::read_write;
                }
            }
            if (explicit_state) {
                if (diagnostics::Failure valid_failure; !validate_depth(*explicit_state, valid_failure)) {
                    operation_failure = invalid(desc, valid_failure.message);
                    return false;
                }
                state.depth_stencil = explicit_state;
            }
            state.stencil_reference = desc.state.stencil_reference.value_or(schema.stencil_reference);
            if (state.stencil_reference > 255 ||
                (state.stencil_reference && (!state.depth_stencil || !state.depth_stencil->stencil))) {
                operation_failure =
                    invalid(desc, qcodex::localization::message("message.instance.invalid_stencil_reference"));
                return false;
            }
            instance.state = state;
            operation_output = std::move(instance);
            return true;
        }
        bool apply_overrides(const std::vector<Parameter> &parameters,
            const InstanceDesc &desc,
            const Values &overrides,
            InstanceDesc &operation_output,
            InstanceFailure &operation_failure) {
            auto edited = desc;
            for (const auto &[name, value] : overrides) {
                const auto p = std::find_if(parameters.begin(), parameters.end(), [&](const auto &p) {
                    return p.name == name && p.editable;
                });
                if (p == parameters.end()) {
                    operation_failure =
                        invalid(desc, qcodex::localization::message("message.instance.param_is_not_editable", {name}));
                    return false;
                }
                const bool valid = std::visit([&](const auto &data) {
                    using T = typename std::decay_t<decltype(data)>::value_type;
                    constexpr auto scalar = std::is_same_v<T, float> ? shader::Scalar::f32
                        : std::is_same_v<T, std::uint32_t>           ? shader::Scalar::u32
                                                                     : shader::Scalar::i32;
                    if (p->type.scalar != scalar || data.size() != p->type.components()) {
                        return false;
                    }
                    return std::all_of(data.begin(), data.end(), [&](T v) {
                        if constexpr (std::is_same_v<T, float>) {
                            return std::isfinite(v) && (!p->minimum || v >= static_cast<float>(*p->minimum)) &&
                                (!p->maximum || v <= static_cast<float>(*p->maximum));
                        } else {
                            return (!p->minimum || static_cast<double>(v) >= *p->minimum) &&
                                (!p->maximum || static_cast<double>(v) <= *p->maximum);
                        }
                    });
                }, value);
                if (!valid) {
                    operation_failure = invalid(desc,
                        qcodex::localization::message(
                            "message.instance.override_does_not_match_components_and_range", {name}));
                    return false;
                }
                edited.params[name] = value;
            }
            operation_output = std::move(edited);
            return true;
        }
    } // namespace detail
} // namespace qcodex::materials
