// Complete own2e05 material/frame/wet/lighting value bridge.
// Source Cd/RGB F0 bypass the generic split; independent target0/1 remain distinct.
// Missing first/wet defaults retain their original error state. Other lighting,
// environment, refraction and roughness are the existing engine preview.
struct SurfaceLitAttributes {
    float3 albedo;
    float reflectance;
    float smoothness;
    float3 normal;
    bool material_valid;
    float occlusion;
    float3 emissive;
    float opacity;
    float3 transmittance;
    float coverage;
    float3 source_f0;
    bool source_surface;
    float3 source_mfp;
    float3 source_colour1832;
    float3 source_contribution2065;
    float3 source_prefix;
    float3 source_instance2942;
    uint source_class;
    uint2 source_field_words;
    float source_field_coverage;
    float3 source_position268;
    float3 source_world3144;
    float3 source_negative_view380;
    float4 source_noise335;
    float3 source_object_normal273;
    float3 source_object_bitangent285;
    float source_difference2962;
    float4 source_wet_aux;
    float3 source_world_n198;
    float3 source_world_t2083;
    float3 source_world_b2086;
    qcm_Character2e05First source_first;
    qcm_Character2e05Wet source_wet;
    float source_weight2952;
    bool source_lighting;
    float3 source_target0;
    float3 source_target1;
    uint source_output_select;
};
typedef SurfaceLitAttributes MaterialAttributes;
static const float IW_LIT_ROUGHNESS_FLOOR = 0.03;
float2 engine_sample_offset(uint count, uint i);
SurfaceLitAttributes surface_lit_defaults(Surface s) {
    SurfaceLitAttributes a = (SurfaceLitAttributes)0;
    a.albedo = 1.0; a.reflectance = 0.04; a.smoothness = 0.5; a.normal = s.world_normal;
    a.material_valid = true; a.occlusion = 1.0; a.opacity = 1.0; a.coverage = 1.0;
    a.source_first = qcm_character_2e05_first_failure(qcm_character_MISSING);
    a.source_wet = qcm_character_2e05_wet_failure(qcm_character_MISSING);
    return a;
}
float3 surface_lit_pow0(float3 x, float e) {
    return select(x <= 0.0, float3(0.0, 0.0, 0.0), exp2(e * log2(max(x, 1e-30))));
}
float3 surface_lit_transmission(SurfaceLitAttributes a, float ndv, float energy) {
    float3 t = surface_lit_pow0(a.transmittance, 1.0 / max(saturate(ndv), 0.001));
    return 1.0 + (t * energy - 1.0) * a.coverage;
}
float surface_lit_metal_weight(SurfaceLitAttributes a) { return saturate(a.reflectance - 0.1) / 0.9; }
float3 surface_lit_diffuse(SurfaceLitAttributes a) {
    if (a.source_surface) return a.albedo;
    return saturate(saturate(1.0 - surface_lit_metal_weight(a)) * a.albedo);
}
float3 surface_lit_f0(SurfaceLitAttributes a) {
    if (a.source_surface) return a.source_f0;
    return saturate(surface_lit_metal_weight(a) * a.albedo.g + min(a.reflectance, 0.1));
}
float surface_lit_ior(SurfaceLitAttributes a) { return 7.236539840698242 * surface_lit_f0(a).g + 1.1968400478363037; }
float surface_lit_roughness(SurfaceLitAttributes a) { return max(1.0 - saturate(a.smoothness), IW_LIT_ROUGHNESS_FLOOR); }
float3 surface_lit_brdf(float3 n, float3 v, float3 l, float3 diffuse, float roughness, float3 f0) {
    float ndl = max(dot(n, l), 0.0), ndv = max(dot(n, v), 0.0001);
    if (ndl <= 0.0) return 0.0;
    float3 h = normalize(v + l);
    float ndh = max(dot(n, h), 0.0), vdh = max(dot(v, h), 0.0);
    float alpha = roughness * roughness, a2 = alpha * alpha;
    float d = a2 / (PI * pow(ndh * ndh * (a2 - 1.0) + 1.0, 2.0));
    float k = pow(roughness + 1.0, 2.0) / 8.0;
    float g = (ndl / (ndl * (1.0 - k) + k)) * (ndv / (ndv * (1.0 - k) + k));
    float3 f = f0 + (1.0 - f0) * pow(1.0 - vdh, 5.0);
    return ((1.0 - f) * diffuse / PI + d * g * f / max(4.0 * ndl * ndv, 0.0001)) * ndl;
}
float engine_opacity(SurfaceLitAttributes a) { return a.opacity; }
float3 engine_debug(Surface s, SurfaceLitAttributes a, float mode) {
    if (!a.material_valid) discard;
    if (mode == 1.0) return a.albedo;
    if (mode == 2.0) return normalize(a.normal) * 0.5 + 0.5;
    if (mode == 3.0) return surface_lit_roughness(a);
    if (mode == 4.0) return surface_lit_f0(a);
    if (mode == 5.0) return a.occlusion;
    return a.emissive;
}
float3 engine_shade(Surface s, SurfaceLitAttributes a, bool scene) {
    if (!a.material_valid) discard;
    // Both targets already exist; select presentation without re-lighting or E.
    if (a.source_lighting) return select(a.source_output_select == 1u, a.source_target1, a.source_target0);
    float3 n = normalize(a.normal), v = s.view_dir, diffuse = surface_lit_diffuse(a), f0 = surface_lit_f0(a);
    float roughness = surface_lit_roughness(a);
    float3 lit = 0.0;
    for (uint i = 0u; i < frame.light_count.x; ++i) {
        LightGpu light = lights[i];
        float3 l = normalize(light.source.xyz);
        float attenuation = 1.0;
        if (light.source.w > 0.5) {
            float3 delta = light.source.xyz - s.world_position;
            float distance_squared = max(dot(delta, delta), 0.0001);
            l = delta * rsqrt(distance_squared);
            attenuation = max(length(cross(light.axis_u.xyz, light.axis_v.xyz)), 0.0001) / distance_squared;
        }
        lit += surface_lit_brdf(n, v, l, diffuse, roughness, f0) * light.radiance.xyz * attenuation;
    }
    if (frame.environment.y > 0.0) {
        float3 reflection = reflect(-v, n);
        uint width, height, levels; environment_specular.GetDimensions(0u, width, height, levels);
        float3 env_specular = environment_specular.SampleLevel(environment_sampler, latlong(reflection), roughness * max(float(levels) - 1.0, 0.0)).rgb;
        lit += (sh_irradiance(n) * diffuse * a.occlusion + env_specular * f0) * frame.environment.y;
    }
    if (a.coverage >= 1.0 && all(a.transmittance <= 0.0)) return lit + a.emissive;
    float energy = 1.0 - max(f0.r, max(f0.g, f0.b));
    float3 trans = surface_lit_transmission(a, dot(n, v), energy), background = 0.0;
    if (scene) background = scene_sample(scene_uv(s.world_position));
    else if (frame.environment.y > 0.0) {
        float3 k = refract(-v, n, 1.0 / surface_lit_ior(a));
        float3 direction = dot(k, k) > 0.0 ? k : -v;
        uint width, height, levels; environment_specular.GetDimensions(0u, width, height, levels);
        background = environment_specular.SampleLevel(environment_sampler, latlong(direction), roughness * max(float(levels) - 1.0, 0.0)).rgb * frame.environment.y;
    }
    return lit * a.coverage + background * trans + a.emissive;
}
uint engine_coverage(float opacity, float opacity_ddx, float opacity_ddy, float cutoff) {
    uint count = max(frame.light_count.z, 1u), mask = 0u;
    for (uint i = 0u; i < min(count, 32u); i += 1u) {
        float2 offset = engine_sample_offset(count, i);
        if (opacity + offset.x * opacity_ddx + offset.y * opacity_ddy >= cutoff) mask |= 1u << i;
    }
    return mask;
}
float2 engine_sample_offset(uint count, uint i) {
    if (count == 2u) return i == 0u ? float2(0.25, 0.25) : float2(-0.25, -0.25);
    if (count == 4u) {
        switch (i) {
        case 0u: return float2(-0.125, -0.375);
        case 1u: return float2(0.375, -0.125);
        case 2u: return float2(-0.375, 0.125);
        default: return float2(0.125, 0.375);
        }
    }
    return 0.0;
}
