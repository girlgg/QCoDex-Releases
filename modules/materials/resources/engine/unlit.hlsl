struct UnlitAttributes { float3 color; float opacity; };
typedef UnlitAttributes MaterialAttributes;
UnlitAttributes unlit_defaults(Surface s) { UnlitAttributes a; a.color = 1.0; a.opacity = 1.0; return a; }
float engine_opacity(UnlitAttributes a) { return a.opacity; }
float3 engine_debug(Surface s, UnlitAttributes a, float mode) {
    if (mode == 1.0) return a.color;
    if (mode == 2.0) return s.world_normal * 0.5 + 0.5;
    if (mode == 3.0 || mode == 5.0) return 1.0;
    if (mode == 4.0) return 0.0;
    return a.color;
}
float3 engine_shade(Surface s, UnlitAttributes a, bool scene) { return a.color; }
uint engine_coverage(float opacity, float opacity_ddx, float opacity_ddy, float cutoff) { return opacity >= cutoff ? 0xffffffffu : 0u; }

MaterialSurfaceResponse engine_response(Surface s,UnlitAttributes a){
    MaterialSurfaceResponse r=(MaterialSurfaceResponse)0;r.model=1;r.normal=s.world_normal;r.roughness=1.0;r.emission=a.color;r.opacity=a.opacity;r.occlusion=1.0;return r;
}

bool engine_deferred_compatible(Surface s,UnlitAttributes a){return true;}
