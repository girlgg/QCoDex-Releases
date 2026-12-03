// Own da2f material/direct transport. Source27 and source-local qualification
// belong to ff25. LightGpu/SH/environment below are explicit workbench services;
// native lamp width, representative-direction, SG and frame composition remain
// separately unimplemented. This model has no generic deferred or ray adapter.
/** @brief da2f 自身局部响应；工作台光源与尚未发布的原生帧输入分开解释。 */
struct SurfaceDa2fAttributes {
    qcm_Da2fLocal local;
    float3 normal;
    float roughness;
    bool material_valid;
};
typedef SurfaceDa2fAttributes MaterialAttributes;

float da2f_raster_roughness(Surface s, float smoothness) {
    precise float base_roughness = max(1.0 - saturate(smoothness) * asfloat(0x3f4ccccdu), asfloat(0x3cf5c28fu));
    if (params.source_geometric_normal_filter == 0u) {
        return base_roughness;
    }
    // The scale is an explicit workbench raster control, not a recovered cb2 value.
    precise float3 n = normalize(s.raw_world_normal) * (s.front_facing ? 1.0 : -1.0);
    precise float scale = params.preview_normal_derivative_scale * asfloat(0x3eb504f3u);
    precise float3 extent = abs(ddy_coarse(n)) + abs(ddx_coarse(n));
    precise float3 delta = extent * scale;
    precise float3 shifted = delta + n;
    precise float numerator = dot(n, delta) + 1.0;
    precise float length_squared = max(dot(shifted, shifted), asfloat(0x00800000u));
    precise float cosine = saturate(rsqrt(length_squared) * numerator);
    precise float variance = (1.0 - cosine) * asfloat(0x3c5e5bd8u);
    precise float square = base_roughness * base_roughness;
    return exp2(log2(max(variance + square * square, 0.0)) * 0.25);
}
float4 da2f_energy(float cosine, float smoothness) {
    precise float2 uv = float2(cosine, smoothness) * 0.984375 + 0.0078125;
    return native_brdf_energy_texture.SampleLevel(native_brdf_energy_sampler, uv, 0.0);
}
float da2f_energy_remainder(float4 sample_value, float3 f0) {
    precise float3 integrated = sample_value.b * f0 + sample_value.a;
    return 1.0 - max(integrated.r, max(integrated.g, integrated.b));
}
// Own 8506/8550..8566: the view remainder blends both integrated RGB
// energies before max; direct light13218..13256 uses only its first sample.
float da2f_view_remainder(float4 first_sample, float4 second_sample, float3 f0) {
    precise float3 first = first_sample.b * f0 + first_sample.a;
    precise float3 second = second_sample.b * f0 + second_sample.a;
    precise float3 integrated = (second - first) * asfloat(0x3e19999au) + first;
    return 1.0 - max(integrated.r, max(integrated.g, integrated.b));
}
float da2f_view_multiscatter(float4 sample_value) {
    if (params.source_native_view_energy_compensation == 0u) {
        return 0.0;
    }
    precise float mass = sample_value.b + sample_value.a;
    if (!(mass > 0.0) || !qcm_character_finite(mass)) {
        discard;
    }
    return 1.0 / mass - 1.0;
}
// Own PS13045..13090: keep the ordered fit, including divide-before-VH2
// and second + 0.38*r2 before the roughness blend. SurfaceLit's older preview
// fit has a different association and is deliberately unchanged.
float da2f_diffuse_fit(float nh_absolute, float vh, float nv_absolute, float raw_nl, float r) {
    precise float square = r * r;
    precise float upper = 1.25 - r * asfloat(0x3fcccccdu);
    precise float lower = asfloat(0x3f0ccccdu) - r * asfloat(0x3e4ccccdu);
    precise float fit = max(lower, upper);
    precise float sum = min(square * 4.0, 1.0) + nh_absolute;
    precise float ratio = (sum * fit) / (nh_absolute + asfloat(0x3ccccccdu));
    precise float first = (vh * vh) * ratio;
    precise float light_weight = qcm_native_pow5_bits(1.0 - raw_nl);
    precise float second = (1.0 - light_weight) * asfloat(0x3f866666u);
    precise float view_weight = qcm_native_pow5_bits(asfloat(0x3f7fff58u) - nv_absolute);
    precise float softened = second * (1.0 - view_weight);
    precise float delta = (first - softened) * r;
    precise float bias = square * asfloat(0x3ec28f5cu);
    return (softened + bias) + delta;
}
// The workbench selects the finite normal-DV branch for its delta-direction
// light samples. This does not assert a value for native cb3[758]/source7377.
float3 engine_shade(Surface s, SurfaceDa2fAttributes a, bool scene) {
    if (!a.material_valid) {
        discard;
    }
    float3 n = normalize(a.normal), v = s.view_dir;
    precise float nv = saturate(dot(n, v));
    float4 view_energy = da2f_energy(nv, 1.0 - a.roughness);
    float multiscatter = da2f_view_multiscatter(view_energy);
    precise float secondary_g = saturate(saturate(a.local.layer.smoothness_g) * asfloat(0x3fbae148u));
    qcm_Da2fLightResponse total = (qcm_Da2fLightResponse)0;
    total.valid = true;
    for (uint i = 0u; i < frame.light_count.x; ++i) {
        LightGpu light = lights[i];
        float3 l;
        float attenuation;
        scene_light_sample(light, s.world_position, l, attenuation);
        precise float raw_nl = dot(n, l), nl = saturate(raw_nl);
        precise float3 sum = v + l;
        precise float3 h = sum * rsqrt(max(dot(sum, sum), asfloat(0x00800000u)));
        precise float nh = dot(n, h), vh = dot(v, h);
        precise float first = qcm_native_distribution(a.roughness, nh * nh, nv, abs(raw_nl));
        precise float second = qcm_native_distribution(1.0 - secondary_g, nh * nh, nv, abs(raw_nl));
        precise float distribution = (second - first) * asfloat(0x3e19999au) + first;
        precise float fresnel_weight = qcm_native_pow5_bits(1.0 - abs(vh));
        precise float3 fresnel = fresnel_weight * (1.0 - a.local.f0) + a.local.f0;
        float diffuse_remainder = da2f_energy_remainder(da2f_energy(raw_nl, 1.0 - a.roughness), a.local.f0);
        // Own source-qualified side/retro leaves are disabled; their presence is
        // independent from the still-active transport B and its presence=1.
        float fit = da2f_diffuse_fit(abs(nh), vh, abs(dot(n, v)), raw_nl, a.roughness);
        precise float inverse_visibility = asfloat(2129859010 - asint(1.0 - a.local.layer.visibility_b));
        precise float directional = saturate((nl * nl) * inverse_visibility) * nl;
        qcm_Da2fTransportProjection projection = qcm_da2f_transport_project(a.local, nv, raw_nl, false, false);
        // Analytic light extent is deliberately outside this material kernel.
        // scene_light_sample supplies the actual workbench incident direction.
        qcm_Da2fLightResponse current = qcm_da2f_direct_current(a.local,
            projection,
            raw_nl,
            directional,
            fit.xxx,
            diffuse_remainder,
            0.0,
            float3(0.0, 0.0, 0.0),
            distribution,
            fresnel,
            multiscatter,
            light.radiance.xyz * attenuation,
            float3(1.0, 1.0, 1.0));
        if (!current.valid) {
            discard;
        }
        // Workbench cosine-weighted light measure adaptation, not a claim that
        // the original game light writer already divided its values by PI.
        total.diffuse_coefficient += current.diffuse_coefficient / PI;
        total.non_diffuse += current.non_diffuse / PI;
    }
    if (frame.environment.y > 0.0) {
        // Explicit workbench environment: forward irradiance and reflected F0,
        // plus the same recovered B view factor applied to opposite irradiance.
        // This is not the native SG/probe writer, sampler or frame scheduler.
        qcm_Da2fTransportProjection projection = qcm_da2f_transport_project(a.local, nv, 0.0, false, false);
        float3 back = qcm_da2f_view_transport_modulation(
            a.local, projection, 0.0, da2f_view_remainder(view_energy, da2f_energy(nv, secondary_g), a.local.f0));
        total.diffuse_coefficient +=
            (sh_irradiance(n) + sh_irradiance(-n) * back) * (a.local.layer.visibility_b * frame.environment.y);
        total.non_diffuse += scene_specular_environment(reflect(-v, n), a.roughness) * a.local.f0 * frame.environment.y;
    }
    // Unit gain is the workbench lighting measure. No native instance gain is
    // inferred; the provider requires the explicit source-local material policy.
    return qcm_da2f_primary_rgb(total, a.local.diffuse, 1.0);
}
float engine_opacity(SurfaceDa2fAttributes a) {
    return 1.0;
}
float3 engine_debug(Surface s, SurfaceDa2fAttributes a, float mode) {
    if (!a.material_valid) {
        discard;
    }
    if (mode == 1.0) {
        return a.local.layer.layer_rgb;
    }
    if (mode == 2.0) {
        return normalize(a.normal) * 0.5 + 0.5;
    }
    if (mode == 3.0) {
        return a.roughness;
    }
    if (mode == 4.0) {
        return a.local.f0;
    }
    if (mode == 5.0) {
        return a.local.layer.visibility_b;
    }
    return float3(0.0, 0.0, 0.0);
}
uint engine_coverage(float opacity, float opacity_ddx, float opacity_ddy, float cutoff) {
    return opacity >= cutoff ? 0xffffffffu : 0u;
}
