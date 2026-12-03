// This model exposes native MRT values only. It has no surface-response/ray
// adapter: an optical accumulation product is not a BSDF or final colour.
struct SurfaceScopeOpticalAttributes {
    qcm_ScopeOpticalMrt mrt;
    bool ready;
};
typedef SurfaceScopeOpticalAttributes MaterialAttributes;
float engine_opacity(SurfaceScopeOpticalAttributes a) {
    return 0.0;
}
float3 engine_debug(Surface s, SurfaceScopeOpticalAttributes a, float mode) {
    if (!a.ready || a.mrt.discarded) { discard; }
    if (mode == 4.0) { return a.mrt.auxiliary; }
    if (mode == 5.0 && a.mrt.chroma_written) { return a.mrt.chroma; }
    return a.mrt.color.rgb;
}
float3 engine_shade(Surface s, SurfaceScopeOpticalAttributes a, bool scene) {
    // Ordinary RGB shading is not a consumer of the three native targets.
    discard;
    return ((float3)(0.0));
}
uint engine_coverage(float opacity, float dx, float dy, float cutoff) {
    return 0xffffffffu;
}
