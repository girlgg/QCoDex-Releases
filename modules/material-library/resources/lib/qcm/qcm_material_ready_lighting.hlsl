// Split diffuse/specular encoded Ready preview. These finite lighting services
// do not reconstruct original native scene-frame writers.
struct qcm_material_light_buckets { float3 diffuse; float3 specular; };
float qcm_material_front_visibility(float cosine, float ao) {
    float reciprocal = asfloat(2129859010 - asint(1.0 - ao));
    return saturate((cosine * cosine) * reciprocal);
}
float qcm_material_ready_back_shape(SurfaceLitAttributes a, float3 f0, float3 n, float3 v, float3 l, float roughness) {
    float back = max(-dot(n, l), 0.0), nv = max(dot(n, v), 0.0);
    if (back <= 0.0 || nv <= 0.0) return 0.0;
    // This light-shape operand comes from the MFP fold, independently of Side RGB.
    float luminance = dot(a.mfp_back_lobe.xyz, float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023));
    float native_shape = saturate(luminance + (1.0 - 1.0 * (1.0 - roughness))
        * (f0.g * 4.7037506103515625 + 0.427946001291275));
    float shape = max(native_shape, 0.03), square = shape * shape, fourth = square * square;
    float3 delta = l - reflect(-v, n);
    float length_squared = dot(delta, delta);
    if (length_squared <= 0.0) return 0.0;
    float3 h = delta * rsqrt(length_squared);
    float nh = dot(-n, h), denominator = nh * nh * (fourth - 1.0) + 1.0;
    float distribution = fourth / (PI * denominator * denominator);
    float k = ((shape + 1.0) * (shape + 1.0)) / 8.0;
    float visibility = (back / (back * (1.0 - k) + k)) * (nv / (nv * (1.0 - k) + k));
    return (((1.0 - f0.g) * back) * (distribution * visibility)) / max(4.0 * back * nv, 0.0001);
}
qcm_material_light_buckets qcm_material_ready_buckets(Surface s, SurfaceLitAttributes a) {
    float3 n = normalize(a.normal), v = normalize(s.view_dir), f0 = surface_lit_f0(a);
    float roughness = surface_lit_roughness(a), energy = 1.0 - max(f0.r, max(f0.g, f0.b));
    float3 diffuse = 0.0, specular = 0.0;
    for (uint i = 0u; i < frame.light_count.x; ++i) {
        LightGpu light = lights[i];
        float3 direction = normalize(light.source.xyz);
        float attenuation = 1.0;
        if (light.source.w > 0.5) {
            float3 delta = light.source.xyz - s.world_position;
            float squared = max(dot(delta, delta), 0.0001);
            direction = delta * rsqrt(squared);
            attenuation = max(length(cross(light.axis_u.xyz, light.axis_v.xyz)), 0.0001) / squared;
        }
        float cosine = dot(n, direction), front = max(cosine, 0.0);
        float3 half_sum = v + direction;
        float angular = 0.0;
        if (dot(half_sum, half_sum) > 0.0)
            angular = surface_lit_side_diffuse_direct(n, v, direction, normalize(half_sum), roughness, a.side.presence);
        float visibility = qcm_material_front_visibility(front, a.occlusion);
        float3 front_diffuse = energy * ((visibility * front) / PI) * angular;
        float3 front_specular = surface_lit_brdf(n, v, direction, float3(0, 0, 0), roughness, f0) * visibility;
        float3 transmission = surface_lit_ready_backlight_pow(a.thin_back_transmission, 1.0 / max(abs(cosine), 0.0010000000474974513));
        float3 back_diffuse = transmission * qcm_material_ready_back_shape(a, f0, n, v, direction, roughness);
        float3 radiance = light.radiance.xyz * attenuation;
        // Per-light D/S limits precede accumulation and final material colour.
        diffuse += min((front_diffuse + back_diffuse) * radiance, 32255.0);
        specular += min(front_specular * radiance, 32255.0);
    }
    if (frame.environment.y > 0.0) {
        float nv = saturate(dot(n, v));
        float3 reflection = reflect(-v, n);
        uint width, height, levels; environment_specular.GetDimensions(0u, width, height, levels);
        float3 environment = environment_specular.SampleLevel(environment_sampler,
            latlong(reflection), roughness * max(float(levels) - 1.0, 0.0)).rgb;
        float3 incoming_front = sh_irradiance(n), incoming_back = sh_irradiance(-n);
        float angular = surface_lit_side_diffuse_environment(nv, roughness, a.side.presence);
        float3 transmission = surface_lit_ready_backlight_pow(a.thin_back_transmission, 1.0 / max(nv, 0.0010000000474974513));
        diffuse += (incoming_front * (energy * angular)) * frame.environment.y;
        // Ready environment enters the specular bucket, without diffuse colour or AO.
        specular += (environment * f0 + transmission * energy * incoming_back) * frame.environment.y;
    }
    qcm_material_light_buckets output; output.diffuse = diffuse; output.specular = specular; return output;
}
float3 qcm_material_ready_shade(Surface s, SurfaceLitAttributes a) {
    qcm_material_light_buckets buckets = qcm_material_ready_buckets(s, a);
    float3 root = sqrt(surface_lit_diffuse(a)), first = buckets.diffuse * root;
    return min(first, 32255.0) * root + min(buckets.specular, 32255.0) + a.emissive;
}
