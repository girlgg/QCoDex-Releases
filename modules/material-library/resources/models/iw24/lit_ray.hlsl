// FF24 packed surface transport reuses the declared workbench raster BRDF.
// This adapter does not restore the original game's BRDF, SH or scene inputs.
#define QCODEX_PATH_TRANSMISSION 1

float engine_path_coverage(MaterialAttributes a) {
    return a.transmission_enabled > 0.5 || a.premultiplied_coverage > 0.5
        ? saturate(a.opacity) : 1.0;
}

float3 engine_path_transmission(Surface s, MaterialAttributes a) {
    if (a.transmission_enabled > 0.5) {
        float coverage = saturate(a.opacity);
        return 1.0 - coverage * coverage * (1.0 - iw24_transmitted_energy(s, a));
    }
    return a.premultiplied_coverage > 0.5 ? saturate(1.0 - a.output_opacity) : 0.0;
}

float3 engine_path_transmission_direction(Surface s, MaterialAttributes a) {
    // The raster contract composes an unshifted background. Its ray counterpart
    // is a straight delta event; no native refraction or volume is invented.
    return -s.view_dir;
}

MaterialSurfaceResponse engine_path_response(Surface s, MaterialAttributes a) {
    MaterialSurfaceResponse response = (MaterialSurfaceResponse)0;
    response.normal = a.normal;
    response.diffuse = saturate((1.0 - iw24_metal(a)) * a.albedo);
    response.f0 = iw24_f0(a);
    response.roughness = iw24_roughness(a);
    response.occlusion = 1.0;
    response.emission = a.emission * engine_path_coverage(a);
    return response;
}

float3 engine_path_brdf(Surface s, MaterialAttributes a, MaterialSurfaceResponse response,
    float3 normal, float3 view, float3 incoming) {
    // iw24_brdf already includes the incident cosine, exactly as forward does.
    return iw24_brdf(normal, view, incoming, response.diffuse, response.roughness, response.f0)
        * engine_path_coverage(a);
}

float3 engine_path_debug(Surface s, MaterialAttributes a, float mode) {
    return engine_debug(s, a, mode);
}

float engine_path_back_probability(MaterialAttributes a) {
    return 0.0;
}
