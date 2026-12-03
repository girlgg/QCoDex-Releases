// QCoDex scene adapter for the existing skin S/D and Burley diffusion core.
// These are preview camera/light/scale conventions, not recovered game globals.
// requires:
uint qcm_skin_preview_product_high(uint x, uint y) {
    uint x0 = x & 65535u, x1 = x >> 16u, y0 = y & 65535u, y1 = y >> 16u;
    uint carry = x1 * y0 + ((x0 * y0) >> 16u);
    uint middle = (carry & 65535u) + x0 * y1;
    return x1 * y1 + (carry >> 16u) + (middle >> 16u);
}
float qcm_skin_preview_units() {
    return 1.0 / length(engine_column4(frame.model, 0u).xyz);
}
bool qcm_skin_preview_same_depth(float stored, float replay) {
    // Separate fragment programs can round raster depth differently. Limit
    // replay qualification to two representable D32 values, then output the
    // actual completed depth for the fixed-function read-only comparison.
    if (!isfinite(stored) || !isfinite(replay) || stored <= 0.0 || stored > 1.0 || replay <= 0.0 || replay > 1.0) return false;
    uint a = asuint(stored), b = asuint(replay);
    return max(a, b) - min(a, b) <= 2u;
}
float3 qcm_skin_preview_unproject(float2 ndc, float depth) {
    float4 p = mul(frame.inverse_view_projection, float4(ndc, depth, 1.0));
    return p.xyz / p.w;
}
float2 qcm_skin_preview_span(float depth) {
    return float2(length(qcm_skin_preview_unproject(float2(1, 0), depth) - qcm_skin_preview_unproject(float2(-1, 0), depth)),
        length(qcm_skin_preview_unproject(float2(0, 1), depth) - qcm_skin_preview_unproject(float2(0, -1), depth)));
}
float qcm_skin_preview_far() {
    return engine_view_depth(qcm_skin_preview_unproject(float2(0, 0), 0.0));
}
struct qcm_SkinPreviewLight { float3 diffuse; float3 specular; };
qcm_SkinPreviewLight qcm_skin_preview_light(Surface s, float3 normal, float roughness, float3 f0, float occlusion, float3 back_response) {
    qcm_SkinPreviewLight result = (qcm_SkinPreviewLight)0;
    float3 n = normalize(normal), v = s.view_dir;
    float nv = max(dot(n, v), 0.0001);
    float r = max(roughness, 0.03), alpha = r * r, a2 = alpha * alpha;
    float k = (r + 1.0) * (r + 1.0) / 8.0;
    for (uint i = 0u; i < frame.light_count.x; ++i) {
        LightGpu light = lights[i];
        float3 l = normalize(light.source.xyz);
        float attenuation = 1.0;
        if (light.source.w > 0.5) {
            float3 delta = light.source.xyz - s.world_position;
            float squared = max(dot(delta, delta), 0.0001);
            l = delta * rsqrt(squared);
            attenuation = max(length(cross(light.axis_u.xyz, light.axis_v.xyz)), 0.0001) / squared;
        }
        float nl = max(dot(n, l), 0.0);
        float3 radiance = light.radiance.xyz * attenuation;
        result.diffuse += back_response * (max(-dot(n, l), 0.0) / PI) * radiance;
        float3 sum = v + l;
        if (nl <= 0.0 || dot(sum, sum) <= 0.0) continue;
        float3 h = normalize(sum);
        float nh = max(dot(n, h), 0.0), vh = saturate(dot(v, h));
        float denominator = nh * nh * (a2 - 1.0) + 1.0;
        float distribution = a2 / (PI * denominator * denominator);
        float visibility = (nl / (nl * (1.0 - k) + k)) * (nv / (nv * (1.0 - k) + k));
        float3 fresnel = f0 + (1.0 - f0) * pow(1.0 - vh, 5.0);
        result.diffuse += (1.0 - fresnel) * (nl / PI) * radiance;
        result.specular += distribution * visibility * fresnel * radiance / max(4.0 * nv, 0.0001);
    }
    if (frame.environment.y > 0.0) {
        uint width, height, levels;
        environment_specular.GetDimensions(0u, width, height, levels);
        float3 reflection = reflect(-v, n);
        float3 specular = environment_specular.SampleLevel(environment_sampler, latlong(reflection), r * max(float(levels) - 1.0, 0.0)).rgb;
        result.diffuse += sh_irradiance(n) * frame.environment.y * saturate(occlusion);
        result.diffuse += sh_irradiance(-n) * back_response * frame.environment.y * saturate(occlusion);
        result.specular += specular * f0 * frame.environment.y;
    }
    return result;
}
