// Shared values and binding-dependent kernels are assembled as an explicit model source.
typedef SurfaceLitAttributes MaterialAttributes;

float engine_opacity(SurfaceLitAttributes a) { return a.opacity; }
float3 engine_debug(Surface s, SurfaceLitAttributes a, float mode) {
    if (!a.material_valid) discard;
    if (mode == 1.0) return a.albedo;
    if (mode == 2.0) return normalize(a.normal) * 0.5 + 0.5;
    if (mode == 3.0) return surface_lit_raster_roughness(a);
    if (mode == 4.0) return surface_lit_f0(a);
    if (mode == 5.0) return a.occlusion;
    return a.emissive;
}
float3 engine_shade(Surface s, SurfaceLitAttributes a, bool scene) {
    return surface_lit_lighting_components(s,a,scene).combined;
}
