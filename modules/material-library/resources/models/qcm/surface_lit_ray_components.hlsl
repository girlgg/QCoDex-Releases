// Same native local BRDF as surface_lit_ray; no screen-space BSSRDF is
// invented at secondary intersections. The camera-first-hit adapter alone
// publishes and diffuses the two transported primary components.
#define QCODEX_PATH_COMPONENTS_AVAILABLE 1
bool engine_path_components_valid(MaterialAttributes a) { return a.material_valid; }
/** @brief 按原有 cosine 加权 BSDF 给出 K 与 N，使本命中局部响应为 K*C+N；不恢复离屏扩散。 */
void engine_path_brdf_components(Surface s, MaterialAttributes a, MaterialSurfaceResponse r,
    float3 n, float3 v, float3 l, out float3 coefficient, out float3 non_diffuse) {
    float3 result=0.0;
    coefficient=0.0; non_diffuse=0.0;
    surface_lit_accumulate_direct_components(result,a,n,v,l,r.diffuse,r.roughness,r.f0,1.0,1.0,
        coefficient,non_diffuse);
    coefficient*=a.coverage;
    non_diffuse*=a.coverage;
}
