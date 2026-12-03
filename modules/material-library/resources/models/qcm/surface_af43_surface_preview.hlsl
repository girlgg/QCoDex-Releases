// Engine shading model `surface_lit`: native-style encoded reflectance and smoothness.
//
// Formulas from docs/contracts/mw4_beta/material-00874-single-layer.md
// (PS 00874 lines 3788-3802 and 5806-5808):
//   m          = saturate(S - 0.1) / 0.9
//   diffuse    = saturate(saturate(1 - m) * albedo)
//   F0         = saturate(m * albedo.g + min(S, 0.1)), a scalar replicated to RGB
//   roughness  = max(1 - saturate(G), 0.03), GGX alpha = roughness^2
// S is `reflectance`, G is `smoothness`. The split is proven for PS 00874
// only. S = 0.04 is a dielectric with F0 = 0.04; a UE-style Specular
// parameter maps to S through `mat_ue_specular_to_f0`. The screen-derivative
// roughness filter (lines 5842-5849) and scene-dependent modifications are
// not reproduced. The light loop and environment terms are preview lighting,
// not contract formulas.

struct SurfaceLitAttributes {
    float3 albedo;
    // Encoded reflectance S. S <= 0.1 is dielectric F0 = S.
    float reflectance;
    // Smoothness G in [0, 1].
    float smoothness;
    // World-space shading normal.
    float3 normal;
    // Private material validity; consumed after primary opacity derivatives.
    bool material_valid;
    float occlusion;
    float3 emissive;
    float opacity;
    // Thin-surface transmission of the db35d68c family (docs/contracts/mw4_beta/
    // material-layered-transmission.md; db35d68c 11787-12161). The colour pass
    // writes coverage·lit + trans·scene(refract V), trans = 1 + (Tv·E − 1)·coverage,
    // Tv = T^(1 / max(N·V, 0.001)) (Beer-Lambert), E the energy the specular lobes
    // leave. T = 0 with coverage = 1 is the opaque surface every master defaults to.
    float3 transmittance;
    // Coverage alpha that scales the lit surface in the composite; not `opacity`,
    // which is the prepass cutout.
    float coverage;
    // Own source material values; lighting remains the existing generic preview.
    bool af43_surface;
    float3 af43_diffuse;
    float3 af43_f0;
    float af43_filtered_g;
    // Both original output payloads are computed before this display projection.
    bool af43_original_light;
    float3 af43_target0;
    float3 af43_target1;
    uint af43_target;
};
SurfaceLitAttributes SurfaceLitAttributes_make(float3 albedo, float reflectance, float smoothness, float3 normal, bool material_valid, float occlusion, float3 emissive, float opacity, float3 transmittance, float coverage, bool af43_surface, float3 af43_diffuse, float3 af43_f0, float af43_filtered_g, bool af43_original_light, float3 af43_target0, float3 af43_target1, uint af43_target) { SurfaceLitAttributes result_struct = {albedo, reflectance, smoothness, normal, material_valid, occlusion, emissive, opacity, transmittance, coverage, af43_surface, af43_diffuse, af43_f0, af43_filtered_g, af43_original_light, af43_target0, af43_target1, af43_target}; return result_struct; }

typedef SurfaceLitAttributes MaterialAttributes;

static const float IW_LIT_ROUGHNESS_FLOOR = 0.03;
float3 surface_lit_f0(SurfaceLitAttributes a);
float2 engine_sample_offset(uint count,uint i);

SurfaceLitAttributes surface_lit_defaults(Surface s) {
    return SurfaceLitAttributes_make(((float3)(1.0)), 0.04, 0.5, s.world_normal, true, 1.0, ((float3)(0.0)), 1.0,
        ((float3)(0.0)), 1.0, false, ((float3)(0.0)), ((float3)(0.0)), 0.0,
        false, ((float3)(0.0)), ((float3)(0.0)), 0u);
}

// max(exp2(e·log2 x), 0): x = 0 gives 0 for every e >= 0 (db35d68c 11796-11807).
float3 surface_lit_pow0(float3 x, float e) {
    return select(x <= ((float3)(0.0)), ((float3)(0.0)), exp2(e * log2(max(x, ((float3)(1e-30))))));
}

// The composite weight of the scene behind the surface (db35d68c 11787-11825).
float3 surface_lit_transmission(SurfaceLitAttributes a, float ndv, float energy) {
    precise float3 t = surface_lit_pow0(a.transmittance, 1.0 / max(saturate(ndv), 0.001));
    return ((float3)(1.0)) + (t * energy - ((float3)(1.0))) * a.coverage;
}

// IOR fit the refraction uses (db35d68c 11826-11828): n = 7.2365·F0.g + 1.1968.
float surface_lit_ior(SurfaceLitAttributes a) {
    return 7.236539840698242 * surface_lit_f0(a).g + 1.1968400478363037;
}

float surface_lit_metal_weight(SurfaceLitAttributes a) {
    return saturate(a.reflectance - 0.1) / 0.9;
}

float3 surface_lit_diffuse(SurfaceLitAttributes a) {
    return saturate(saturate(1.0 - surface_lit_metal_weight(a)) * a.albedo);
}

float3 surface_lit_f0(SurfaceLitAttributes a) {
    return ((float3)(saturate(surface_lit_metal_weight(a) * a.albedo.g + min(a.reflectance, 0.1))));
}

float surface_lit_roughness(SurfaceLitAttributes a) {
    return max(1.0 - saturate(a.smoothness), IW_LIT_ROUGHNESS_FLOOR);
}

float3 surface_lit_brdf(float3 n, float3 v, float3 l, float3 diffuse, float roughness, float3 f0) {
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

float engine_opacity(SurfaceLitAttributes a) {
    return a.opacity;
}

float3 af43_legacy_debug(Surface s, SurfaceLitAttributes a, float mode) {
    if (!a.material_valid) { discard; }
    if (mode == 1.0) { return a.albedo; }
    if (mode == 2.0) { return normalize(a.normal) * 0.5 + 0.5; }
    if (mode == 3.0) { return ((float3)(surface_lit_roughness(a))); }
    if (mode == 4.0) { return surface_lit_f0(a); }
    if (mode == 5.0) { return ((float3)(a.occlusion)); }
    return a.emissive;
}

// `scene`: the instance is SceneComposite, so `scene_color` holds the opaque
// scene behind the surface and the composite reads it.
float3 af43_legacy_shade(Surface s, SurfaceLitAttributes a, bool scene) {
    if (!a.material_valid) { discard; }
    precise float3 n = normalize(a.normal);
    precise float3 v = s.view_dir;
    precise float3 diffuse = surface_lit_diffuse(a);
    precise float3 f0 = surface_lit_f0(a);
    precise float roughness = surface_lit_roughness(a);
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
        lit += surface_lit_brdf(n, v, l, diffuse, roughness, f0) * light.radiance.xyz * attenuation;
    }
    if (frame.environment.y > 0.0) {
        precise float3 reflection = reflect(-v, n);
        uint environment_width,environment_height,environment_levels;
        environment_specular.GetDimensions(0u,environment_width,environment_height,environment_levels);
        precise float level_count = float(environment_levels);
        precise float3 env_specular = environment_specular.SampleLevel(environment_sampler, latlong(reflection), roughness * max(level_count - 1.0, 0.0)).rgb;
        lit += (sh_irradiance(n) * diffuse * a.occlusion + env_specular * f0) * frame.environment.y;
    }
    if (a.coverage >= 1.0 && all(a.transmittance <= ((float3)(0.0)))) {
        return lit + a.emissive;
    }
    // Transmission composite: coverage·lit + trans·(scene behind). E is
    // 1 − max(F0) (preview lighting). A SceneComposite instance reads the
    // opaque scene colour (black clear or HDRI background plus opaque models);
    // otherwise the environment along the refracted ray stands in.
    precise float energy = 1.0 - max(f0.r, max(f0.g, f0.b));
    precise float3 trans = surface_lit_transmission(a, dot(n, v), energy);
    precise float3 background = ((float3)(0.0));
    if (scene) {
        background = scene_sample(scene_uv(s.world_position));
    } else if (frame.environment.y > 0.0) {
        precise float3 k = refract(-v, n, 1.0 / surface_lit_ior(a));
        precise float3 dir = select(dot(k, k) > 0.0, k, -v);
        uint environment_width,environment_height,environment_levels;
        environment_specular.GetDimensions(0u,environment_width,environment_height,environment_levels);
        precise float level_count = float(environment_levels);
        background = environment_specular.SampleLevel(environment_sampler, latlong(dir), roughness * max(level_count - 1.0, 0.0)).rgb * frame.environment.y;
    }
    return lit * a.coverage + background * trans + a.emissive;
}

uint engine_coverage(float opacity, float ddx, float ddy, float cutoff) {
    uint count = max(frame.light_count.z, 1u);
    uint mask = 0u;
    for (uint i = 0u; i < min(count, 32u); i += 1u) {
        precise float2 o = engine_sample_offset(count, i);
        if (opacity + o.x * ddx + o.y * ddy >= cutoff) {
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


// Actual own Cd/F0/G fields are consumed by the existing preview light loop.
// This does not restore original first_lobe, main-light accumulation, environment or RT0/1.
float3 af43_preview_shade(Surface s, SurfaceLitAttributes a, bool scene) {
    if (!a.material_valid) { discard; }
    precise float3 n = normalize(a.normal);
    precise float3 v = s.view_dir;
    precise float3 diffuse = a.af43_diffuse;
    precise float3 f0 = a.af43_f0;
    precise float roughness = 1.0 - a.af43_filtered_g;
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
        lit += surface_lit_brdf(n, v, l, diffuse, roughness, f0) * light.radiance.xyz * attenuation;
    }
    if (frame.environment.y > 0.0) {
        precise float3 reflection = reflect(-v, n);
        uint environment_width,environment_height,environment_levels;
        environment_specular.GetDimensions(0u,environment_width,environment_height,environment_levels);
        precise float level_count = float(environment_levels);
        precise float3 env_specular = environment_specular.SampleLevel(environment_sampler, latlong(reflection), roughness * max(level_count - 1.0, 0.0)).rgb;
        lit += (sh_irradiance(n) * diffuse * a.occlusion + env_specular * f0) * frame.environment.y;
    }
    if (a.coverage >= 1.0 && all(a.transmittance <= ((float3)(0.0)))) {
        return lit + a.emissive;
    }
    // Transmission composite: coverage·lit + trans·(scene behind). E is
    // 1 − max(F0) (preview lighting). A SceneComposite instance reads the
    // opaque scene colour (black clear or HDRI background plus opaque models);
    // otherwise the environment along the refracted ray stands in.
    precise float energy = 1.0 - max(f0.r, max(f0.g, f0.b));
    precise float3 trans = surface_lit_transmission(a, dot(n, v), energy);
    precise float3 background = ((float3)(0.0));
    if (scene) {
        background = scene_sample(scene_uv(s.world_position));
    } else if (frame.environment.y > 0.0) {
        precise float3 k = refract(-v, n, 1.0 / surface_lit_ior(a));
        precise float3 dir = select(dot(k, k) > 0.0, k, -v);
        uint environment_width,environment_height,environment_levels;
        environment_specular.GetDimensions(0u,environment_width,environment_height,environment_levels);
        precise float level_count = float(environment_levels);
        background = environment_specular.SampleLevel(environment_sampler, latlong(dir), roughness * max(level_count - 1.0, 0.0)).rgb * frame.environment.y;
    }
    return lit * a.coverage + background * trans + a.emissive;
}

float3 engine_debug(Surface s, SurfaceLitAttributes a, float mode) {
    if (!a.af43_surface) { return af43_legacy_debug(s,a,mode); }
    if (!a.material_valid) { discard; }
    if (mode==3.0) { return ((float3)(1.0-a.af43_filtered_g)); }
    if (mode==4.0) { return a.af43_f0; }
    return af43_legacy_debug(s,a,mode);
}
float3 engine_shade(Surface s, SurfaceLitAttributes a, bool scene) {
    if (!a.af43_surface) { return af43_legacy_shade(s,a,scene); }
    if (a.af43_original_light) {
        if (!a.material_valid) { discard; }
        // Select one already-computed payload for the existing colour display.
        // Native Target0/Target1 and u6/u7 commit are not claimed.
        return select(a.af43_target==1u, a.af43_target1, a.af43_target0);
    }
    return af43_preview_shade(s,a,scene);
}