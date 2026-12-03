// Candidate inspection model; actual c1 radiance is fs_accumulation only.
struct SurfaceEyelashC1Attributes {
    qcm_EyelashStatus status;
    qcm_EyelashC1Record record;
    qcm_EyelashFileLayer layer;
    qcm_EyelashNormalFrame normal;
};
typedef SurfaceEyelashC1Attributes MaterialAttributes;

float engine_opacity(SurfaceEyelashC1Attributes a) {
    return a.layer.raw_tw_p2758; // local inspection only; not ordinary/main alpha
}
float3 engine_debug(Surface s, SurfaceEyelashC1Attributes a, float mode) {
    if (!a.status.supported) { discard; }
    if (mode == 2.0) { return a.normal.world_normal * 0.5 + ((float3)(0.5)); }
    if (mode == 3.0) { return ((float3)(a.layer.g_source_p2231)); }
    if (mode == 4.0) { return ((float3)(a.layer.raw_tw_p2758)); }
    if (mode == 5.0) { return ((float3)(a.layer.micro_shadow_p2234)); }
    return a.layer.color_p2141_rgb;
}
float3 engine_shade(Surface s, SurfaceEyelashC1Attributes a, bool scene) {
    if (!a.status.supported) { discard; }
    return a.layer.color_p2141_rgb; // explicitly local inspection, never lit route
}
uint engine_coverage(float opacity, float dx, float dy, float cutoff) {
    // Generic model interface, unused by the accumulation blend. No c1 cutout.
    return 0xffffffffu;
}