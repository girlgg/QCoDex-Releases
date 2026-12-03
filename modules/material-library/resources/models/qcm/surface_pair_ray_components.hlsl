#define QCODEX_PATH_COMPONENTS_AVAILABLE 1
bool engine_path_components_valid(MaterialAttributes a) {
    return a.material_valid;
}

void engine_path_brdf_components(Surface s, MaterialAttributes a, MaterialSurfaceResponse response,
    float3 normal, float3 view, float3 incoming, out float3 coefficient, out float3 non_diffuse) {
    qcm_pair_brdf_components(a,view,incoming,surface_lit_roughness(a.first),
        surface_lit_roughness(a.second),coefficient,non_diffuse);
}
