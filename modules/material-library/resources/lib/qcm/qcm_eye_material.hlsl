// requires: mat_core, qcm_eye_types, qcm_eye_optics
// File-local eye evaluation; the caller supplies its explicitly qualified basis.
float3 qcm_eye_unit(float3 value, float3 fallback) {
    precise float magnitude = length(value);
    return select(magnitude > 1e-6, value / max(magnitude, 1e-6), fallback);
}

// The FF25 provider freezes the fresh ordinary-model request and supplies
// interpreted A/B/C and source length/pupil values. There is no UV-cap fallback.
qcm_EyeBasis qcm_eye_source_basis(Surface s) {
    // The explicit VS (also called by ray hits) has applied the actual frame+placement transform.
    precise float3 w0 = s.material_values[0].xyz;
    precise float3 w1 = s.material_values[1].xyz;
    precise float3 w2 = s.material_values[2].xyz;
    precise float divisor = length(w2);
    return qcm_EyeBasis_make(w0 / divisor, w1 / divisor, w2 / divisor,
        s.material_values[3].x, s.material_values[3].y);
}

// This family proves all three components (PS 1166-1196/1232-1261).
float3 qcm_eye_normal_ga(float4 sampled) {
    precise float2 uv = params.normal_strength * (sampled.ga * 2.0 - ((float2)(1.0)));
    precise float2 xy = float2(uv.x + uv.y, uv.x - uv.y) * 0.5;
    return normalize(float3(xy, 1.0 - abs(xy.x) - abs(xy.y)));
}

float3 qcm_eye_radiance_tint(uint word) {
    return float3(float2(f16tof32(((word << 4u) & 0x7ff0u) & 65535u), f16tof32(((word << 4u) & 0x7ff0u) >> 16u)).x, float2(f16tof32(((word >> 7u) & 0x7ff0u) & 65535u), f16tof32(((word >> 7u) & 0x7ff0u) >> 16u)).x, float2(f16tof32(((word >> 22u) << 5u) & 65535u), f16tof32(((word >> 22u) << 5u) >> 16u)).x);
}

// Alpha fade (1401-1524): saturate(1 - saturate((b0 * a + b1) / 255 - 0.1) / 0.9).
float qcm_eye_fade(float alpha) {
    precise float s = saturate((params.fade_scale * alpha + params.fade_bias) * 0.00392156839 - 0.1);
    return saturate(1.0 - s * 1.11111116);
}

qcm_EyeAttributes qcm_eye_evaluate_with_basis(Surface s, float source_roughness, qcm_EyeBasis basis) {
    Surface surface = s;
    surface.world_normal *= select(s.front_facing, 1.0, -1.0);
    precise float3 n = surface.world_normal;
    precise float ir = params.iris_diameter * 0.5;
    precise float lw = params.limbus_width;
    precise float2 d = s.uv - ((float2)(0.5));
    precise float r = length(d);
    precise float2 dir = d / max(r, 9.99999975e-6);
    precise float q = (r - ir) / (0.5 - ir);
    precise float rt = select(q < 0.0, r / ir * 0.200000003, min(q, 0.99000001) * 0.300000012 + 0.200000003);
    precise float limbus = 0.167999998 - 0.100000001 * lw;
    precise float ws = saturate(1.00300097 / (1.0 + exp2(9.38243008 - 18.7648582 * (rt - limbus) / (0.200000003 * lw))) - 0.00150000001);
    // PS 959-1001, eta is original. Numeric guards bound missing/edited
    // degenerate axes; they are not substituted native transform records.
    precise float depth = 0.12700000405311584 * saturate(1.0 - 23.749998092651367 * rt * rt);
    precise float3 ray = refract(-s.view_dir, n, 0.7520999908447266);
    precise float denominator = dot(basis.c, ray);
    precise float guarded = select(denominator >= 0.0, 1.0, -1.0) * max(abs(denominator), 1e-5);
    precise float3 hit = ray * (depth / guarded);
    precise float2 offset = float2(dot(hit, basis.a), -dot(hit, basis.b))
        * (0.7418397068977356 / basis.native_length) * (1.0 - ws);
    precise float2 d2 = rt * dir + offset;
    precise float r2 = length(d2);
    // Missing original per-eye override is explicitly editable. Native gate
    // is strictly positive, selecting the .07 border instead of .04.
    bool pupil_override = basis.pupil_override > 0.0;
    precise float pupil = select(pupil_override, abs(basis.pupil_override), params.pupil_size);
    precise float border = select(pupil_override, 0.0700000003, 0.0399999991);
    precise float pr = max(pupil * 0.167999998, 1e-6);
    precise float q2 = (r2 - pr) / (0.200000003 - pr);
    precise float ri = select(q2 < 0.0, r2 / pr * border, min(q2, 0.99000001) * (0.200000003 - border) + border);
    precise float2 iris_uv = ri * d2 / max(r2, 9.99999975e-6) + ((float2)(0.5));
    precise float rs = max(rt + 0.0420000032 - saturate((rt - 0.200000003) * 3.33333325) * 0.0420000032, 0.210000008);
    precise float2 sclera_uv = rs * dir + ((float2)(0.5));
    precise float4 sclera_sample = sample_color(sclera_uv);
    precise float4 iris_sample = sample_color(iris_uv);
    precise float3 sc = saturate(qcm_eye_fade(sclera_sample.a) * sclera_sample.rgb) * params.sclera_brightness;
    // c44.z darkens G/B towards the outer edge, c44.y in low-blue areas.
    precise float k1 = saturate((saturate((0.0320000015 - ir + r) / (0.532000005 - ir)) + 1.0) * 0.5) * params.rim_darkening * -0.899999976;
    precise float2 gb = sc.gb + k1 * sc.gb;
    precise float k2 = params.low_blue_darkening * -0.899999976 * saturate(1.0 - 4.0 * sc.b);
    precise float3 sclera = float3(sc.r, gb + gb * k2);
    precise float3 iris = saturate(qcm_eye_fade(iris_sample.a) * iris_sample.rgb) * params.iris_brightness;
    precise float3 iris_local = qcm_eye_normal_ga(sample_normal(iris_uv));
    precise float3 iris_normal = qcm_eye_unit(iris_local.x * basis.a - iris_local.y * basis.b - iris_local.z * basis.c, n);
    precise float3 diffuse_normal = qcm_eye_unit(lerp(n, iris_normal, 1.0 - ws), n);
    precise float edge = saturate((r + 0.0320000015 - ir) / (0.532000005 - ir));
    precise float normal_weight = 0.23999999463558197 * smoothstep(0.0, 1.0, saturate(3.33333325 * edge));
    precise float3 sclera_local = qcm_eye_normal_ga(sample_normal(sclera_uv));
    precise float3 outer_local = normalize(float3(sclera_local.xy * normal_weight, 1.0 + normal_weight * (sclera_local.z - 1.0)));
    precise float3 outer_normal = normalize(mul(mat_tangent_frame(surface), outer_local));
    // Bit20 controls an extra scene scale; it is not an emissive enable bit.
    precise float conditional_scale = select((params.emissive_flags & (1u << 20u)) != 0u, params.radiance_exposure_scale, 1.0);
    precise float3 emissive = sample_emissive(iris_uv).rgb * qcm_eye_radiance_tint(params.emissive_tint)
        * params.radiance_scale * conditional_scale * (1.0 - ws);
    // PS1049-1064 uses c43.x/2 (iris radius), not pupil size/override.
    precise float edge_q = saturate(1.0 - (0.03200000151991844 - ir + r) * 9.090909004211426);
    precise float edge_v = saturate(pow(edge_q, 4.0));
    precise float edge_weight = edge_v * edge_v * (3.0 - 2.0 * edge_v);
    return qcm_EyeAttributes_make(iris + (sclera - iris) * ws, n, diffuse_normal, outer_normal,
        source_roughness, params.fresnel_fit, emissive,
        iris_normal, basis.a, basis.b, basis.c, iris_uv,
        0.7874999642372131 * (iris_uv + d2 - ((float2)(0.5))), ws, edge_weight);
}
