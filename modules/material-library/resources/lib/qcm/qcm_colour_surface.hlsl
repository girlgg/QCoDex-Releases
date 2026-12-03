// requires: mat_core, qcm_normal, qcm_layered, qcm_map_layers
// RGB/GA/E preview surface. Native S/G/AO and lighting remain independent.
SurfaceLitAttributes qcm_colour_surface(Surface s, uint4 words, float4 color, float4 normal,
    float4 mask_sample, float4 emission, float4 factor, float3 tint,
    float3 reference, float3 slope, float normal_strength, float3 emission_gain) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    a.albedo = factor.rgb;
    if (qcm_map_layer_bit(words.x, 7u)) {
        float4 sampled = color * factor;
        float mask = qcm_map_layer_bit(words.x, 12u) ? mask_sample.r : 1.0;
        if (qcm_map_layer_bit(words.x, 29u)) {
            float3 tinted = qcm_layer_tint(sampled.rgb, tint, reference, slope, 1u);
            a.albedo = lerp(sampled.rgb, tinted, mask);
        } else if (qcm_map_layer_bit(words.x, 31u)) {
            // Preserve the full-mask operation sequence rather than its algebraic reduction.
            if (mask == 1.0) a.albedo = qcm_layer_tint(sampled.rgb, tint, reference, slope, 2u);
            else {
                precise float3 q = 0.5 + (sqrt(tint) - 0.5) * mask;
                precise float3 x = sqrt(sampled.rgb);
                precise float3 y = ((1.0 - 2.0 * q) * x + 2.0 * q) * x;
                a.albedo = y * y;
            }
        } else {
            float3 tinted = qcm_layer_tint(sampled.rgb, tint, reference, slope, 0u);
            a.albedo = lerp(sampled.rgb, tinted, mask);
        }
        a.opacity = sampled.a;
    }
    float3 local_normal = float3(0.0, 0.0, 1.0);
    if (qcm_map_layer_bit(words.x, 8u)) local_normal = qcm_normal_ga(normal, normal_strength);
    a.normal = mat_apply_normal(s, local_normal, 1.0);
    if (qcm_map_layer_bit(words.x, 9u)) a.emissive = emission.rgb * emission_gain;
    return a;
}
