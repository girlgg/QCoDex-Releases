// Ray transport adapter for the explicit local surface contracts. Native
// reflectance, roughness and BRDF remain owned by surface_lit.hlsl.
#define QCODEX_PATH_TRANSMISSION 1
float engine_path_coverage(MaterialAttributes a) {
    return a.coverage;
}
float3 engine_path_transmission(Surface s, MaterialAttributes a) {
    if (a.coverage >= 1.0 && all(a.transmittance <= 0.0)) return 0.0;
    float3 f0 = surface_lit_f0(a);
    float energy = surface_lit_transmission_energy(a, dot(normalize(a.normal),s.view_dir),
        surface_lit_roughness(a), f0);
    return surface_lit_transmission(a, dot(normalize(a.normal), s.view_dir), energy);
}
float3 engine_path_transmission_direction(Surface s, MaterialAttributes a) {
    float3 direction = refract(-s.view_dir, normalize(a.normal), 1.0 / surface_lit_ior(a));
    return dot(direction, direction) > 0.0 ? direction : -s.view_dir;
}
MaterialSurfaceResponse engine_path_response(Surface s, MaterialAttributes a) {
    MaterialSurfaceResponse r = (MaterialSurfaceResponse)0;
    r.normal = a.normal;
    r.diffuse = surface_lit_diffuse(a);
    r.f0 = surface_lit_f0(a);
    r.roughness = surface_lit_roughness(a);
    r.occlusion = a.occlusion;
    r.emission = a.emissive;
    return r;
}
float3 engine_path_brdf(Surface s, MaterialAttributes a, MaterialSurfaceResponse r, float3 n, float3 v, float3 l) {
    float3 result = 0.0;
    surface_lit_accumulate_direct(result, a, n, v, l, r.diffuse, r.roughness, r.f0, 1.0, 1.0);
    // The same covered local response used by forward shading; transmission
    // is a separate delta event, never a baked background RGB or a BRDF lobe.
    return result * a.coverage;
}
float3 engine_path_debug(Surface s, MaterialAttributes a, float mode) {
    if (mode == 1.0) return a.albedo;
    if (mode == 2.0) return normalize(a.normal) * 0.5 + 0.5;
    if (mode == 3.0) return surface_lit_roughness(a);
    if (mode == 4.0) return surface_lit_f0(a);
    if (mode == 5.0) return a.occlusion;
    return a.emissive;
}
float engine_path_back_probability(MaterialAttributes a) {
    return any(a.thin_back_transmission > 0.0) || any(a.direct_back_transmission > 0.0) ||
        any(a.scatter_transmittance > 0.0) ? 0.5 : 0.0;
}
