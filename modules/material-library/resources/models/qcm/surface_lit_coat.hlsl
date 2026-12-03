// Engine shading model `surface_lit_coat`: `surface_lit` plus a second, coverage-weighted
// lobe, as PS ef517628 hands its two layer loops to lighting
// (docs/contracts/mw4_beta/material-layered-coat.md).
//
// Material facts (ef517628 text 0517f6c2): both lobes use the native split per channel,
//   m = sat(S - 0.1)/0.9, diffuse = sat((1 - m)·albedo), F0 = sat(m·albedo + min(S, 0.1))
//   (lobe 0 B8732-8752, lobe 1 B8818-8838); occlusion = lerp(o0, o1, w) and (1 - G) =
//   lerp(1 - G0, 1 - G1, w) for the ambient terms (B9246-9255); lobe-1 emissive enters as
//   w·E1 (B12507-12509); per light the PS adds w·(lobe-1 term) and scales the lobe-0 term
//   by 1 + (X - 1)·w, X from the flags-bit13 colour and a light term (B18740-18755).
// Preview approximations: per-light lobe terms use the surface_lit GGX BRDF; X is the
// material's coat_transmittance; the exact light-loop X and coat Fresnel are not
// transcribed. The light loop and environment are preview lighting.

struct SurfaceLitCoatAttributes {
    float3 albedo;
    float reflectance;
    float smoothness;
    float3 normal;
    float occlusion;
    float3 emissive;
    float opacity;
    // Lobe coverage 1;w in [0, 1] (0 = no coat), its own surface values.
    float coat_weight;
    float3 coat_albedo;
    float coat_reflectance;
    float coat_smoothness;
    float3 coat_normal;
    float coat_occlusion;
    // X of the lobe-0 attenuation 1 + (X − 1)·w; 1 = the coat does not dim the base.
    float3 coat_transmittance;
};
SurfaceLitCoatAttributes SurfaceLitCoatAttributes_make(float3 albedo, float reflectance, float smoothness, float3 normal, float occlusion, float3 emissive, float opacity, float coat_weight, float3 coat_albedo, float coat_reflectance, float coat_smoothness, float3 coat_normal, float coat_occlusion, float3 coat_transmittance) { SurfaceLitCoatAttributes result_struct = {albedo, reflectance, smoothness, normal, occlusion, emissive, opacity, coat_weight, coat_albedo, coat_reflectance, coat_smoothness, coat_normal, coat_occlusion, coat_transmittance}; return result_struct; }

typedef SurfaceLitCoatAttributes MaterialAttributes;

static const float IW_LIT_COAT_ROUGHNESS_FLOOR = 0.03;

SurfaceLitCoatAttributes surface_lit_coat_defaults(Surface s) {
    return SurfaceLitCoatAttributes_make(((float3)(1.0)), 0.04, 0.5, s.world_normal, 1.0, ((float3)(0.0)), 1.0,
        0.0, ((float3)(0.0)), 0.035614367574453354, 0.35, s.world_normal, 1.0, ((float3)(1.0)));
}

float surface_lit_coat_metal(float s_value) {
    return saturate(s_value - 0.1) / 0.9;
}

// Per-channel split (B8732-8752; F4390-4413).
float3 surface_lit_coat_diffuse(float3 albedo, float s_value) {
    return saturate(saturate(1.0 - surface_lit_coat_metal(s_value)) * albedo);
}

float3 surface_lit_coat_f0(float3 albedo, float s_value) {
    return saturate(surface_lit_coat_metal(s_value) * albedo + ((float3)(min(s_value, 0.1))));
}

float surface_lit_coat_roughness(float g) {
    return max(1.0 - saturate(g), IW_LIT_COAT_ROUGHNESS_FLOOR);
}

float3 surface_lit_coat_brdf(float3 n, float3 v, float3 l, float3 diffuse, float roughness, float3 f0) {
    precise float ndl = max(dot(n, l), 0.0);
    precise float ndv = max(dot(n, v), 0.0001);
    if (ndl <= 0.0) { return ((float3)(0.0)); }
    precise float3 h = normalize(v + l);
    precise float ndh = max(dot(n, h), 0.0);
    precise float vdh = max(dot(v, h), 0.0);
    precise float alpha = roughness * roughness;
    precise float a2 = alpha * alpha;
    precise float d = a2 / (PI * pow(ndh * ndh * (a2 - 1.0) + 1.0, 2.0));
    precise float k = pow(roughness + 1.0, 2.0) / 8.0;
    precise float g = (ndl / (ndl * (1.0 - k) + k)) * (ndv / (ndv * (1.0 - k) + k));
    precise float3 f = f0 + (((float3)(1.0)) - f0) * pow(1.0 - vdh, 5.0);
    return ((((float3)(1.0)) - f) * diffuse / PI + d * g * f / max(4.0 * ndl * ndv, 0.0001)) * ndl;
}

float engine_opacity(SurfaceLitCoatAttributes a) {
    return a.opacity;
}

float3 engine_debug(Surface s, SurfaceLitCoatAttributes a, float mode) {
    precise float w = a.coat_weight;
    if (mode == 1.0) { return a.albedo; }
    if (mode == 2.0) { return normalize(a.normal) * 0.5 + 0.5; }
    if (mode == 3.0) { return ((float3)(lerp(surface_lit_coat_roughness(a.smoothness), surface_lit_coat_roughness(a.coat_smoothness), w))); }
    if (mode == 4.0) { return lerp(surface_lit_coat_f0(a.albedo, a.reflectance), surface_lit_coat_f0(a.coat_albedo, a.coat_reflectance), w); }
    if (mode == 5.0) { return ((float3)(lerp(a.occlusion, a.coat_occlusion, w))); }
    return a.emissive;
}

float3 engine_shade(Surface s, SurfaceLitCoatAttributes a, bool scene) {
    precise float3 v = s.view_dir;
    precise float w = saturate(a.coat_weight);
    precise float3 n0 = normalize(a.normal);
    precise float3 n1 = normalize(a.coat_normal);
    precise float3 d0 = surface_lit_coat_diffuse(a.albedo, a.reflectance);
    precise float3 f0 = surface_lit_coat_f0(a.albedo, a.reflectance);
    precise float r0 = surface_lit_coat_roughness(a.smoothness);
    precise float3 d1 = surface_lit_coat_diffuse(a.coat_albedo, a.coat_reflectance);
    precise float3 f1 = surface_lit_coat_f0(a.coat_albedo, a.coat_reflectance);
    precise float r1 = surface_lit_coat_roughness(a.coat_smoothness);
    precise float3 base_scale = ((float3)(1.0)) + (a.coat_transmittance - ((float3)(1.0))) * w;
    precise float3 lit = ((float3)(0.0));
    for (uint i = 0u; i < frame.light_count.x; i += 1u) {
        LightGpu light = lights[i];
        precise float3 l = normalize(light.source.xyz);
        precise float attenuation = 1.0;
        if (light.source.w > 0.5) {
            precise float3 delta = light.source.xyz - s.world_position;
            precise float distance_squared = max(dot(delta, delta), 0.0001);
            l = delta * rsqrt(distance_squared);
            attenuation = max(length(cross(light.axis_u.xyz, light.axis_v.xyz)), 0.0001) / distance_squared;
        }
        precise float3 radiance = light.radiance.xyz * attenuation;
        lit += (surface_lit_coat_brdf(n0, v, l, d0, r0, f0) * base_scale + surface_lit_coat_brdf(n1, v, l, d1, r1, f1) * w) * radiance;
    }
    if (frame.environment.y > 0.0) {
        // Ambient: occlusion and (1 − G) lerped by w as the PS does (B9246-9255).
        precise float occlusion = lerp(a.occlusion, a.coat_occlusion, w);
        precise float roughness = lerp(r0, r1, w);
        precise float3 reflection = reflect(-v, lerp(n0, n1, w));
        uint environment_width, environment_height, environment_levels;
        environment_specular.GetDimensions(0u, environment_width, environment_height, environment_levels);
        precise float level_count = float(environment_levels);
        precise float3 env_specular = environment_specular.SampleLevel(environment_sampler, latlong(reflection), roughness * max(level_count - 1.0, 0.0)).rgb;
        precise float3 diffuse = d0 * base_scale + d1 * w;
        lit += (sh_irradiance(n0) * diffuse * occlusion + env_specular * lerp(f0, f1, w)) * frame.environment.y;
    }
    return lit + a.emissive;
}

float2 engine_sample_offset(uint count, uint i);
uint engine_coverage(float opacity, float opacity_ddx, float opacity_ddy, float cutoff) {
    uint count = max(frame.light_count.z, 1u);
    uint mask = 0u;
    for (uint i = 0u; i < min(count, 32u); i += 1u) {
        precise float2 o = engine_sample_offset(count, i);
        if (opacity + o.x * opacity_ddx + o.y * opacity_ddy >= cutoff) {
            mask |= 1u << i;
        }
    }
    return mask;
}

float2 engine_sample_offset(uint count, uint i) {
    if (count == 2u) {
        return select(i == 0u, float2(0.25, 0.25), float2(-0.25, -0.25));
    }
    if (count == 4u) {
        switch (i) {
            case 0u: { return float2(-0.125, -0.375); }
            case 1u: { return float2(0.375, -0.125); }
            case 2u: { return float2(-0.375, 0.125); }
            default: { return float2(0.125, 0.375); }
        }
    }
    return ((float2)(0.0));
}

