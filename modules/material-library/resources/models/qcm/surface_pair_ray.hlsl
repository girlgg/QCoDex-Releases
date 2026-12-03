float engine_path_coverage(MaterialAttributes a) {
    return 1.0;
}

MaterialSurfaceResponse engine_path_response(Surface s, MaterialAttributes a) {
    MaterialSurfaceResponse response = (MaterialSurfaceResponse)0;
    response.normal = a.first.normal;
    response.diffuse = surface_lit_diffuse(a.first);
    response.f0 = max(surface_lit_f0(a.first),surface_lit_f0(a.second));
    response.roughness = min(surface_lit_roughness(a.first),surface_lit_roughness(a.second));
    response.occlusion = a.first.occlusion;
    response.emission = a.first.emissive*a.first.coverage+a.second.emissive*a.second.coverage;
    return response;
}

float3 engine_path_brdf(Surface s, MaterialAttributes a, MaterialSurfaceResponse response,
    float3 normal, float3 view, float3 incoming) {
    float3 coefficient;
    float3 non_diffuse;
    return qcm_pair_brdf_components(a,view,incoming,surface_lit_roughness(a.first),
        surface_lit_roughness(a.second),coefficient,non_diffuse);
}

float3 engine_path_debug(Surface s, MaterialAttributes a, float mode) {
    if (mode==1.0) {
        return a.first.albedo;
    }
    if (mode==2.0) {
        return normalize(a.first.normal)*0.5+0.5;
    }
    if (mode==3.0) {
        return surface_lit_roughness(a.first);
    }
    if (mode==4.0) {
        return surface_lit_f0(a.first);
    }
    if (mode==5.0) {
        return a.first.coverage;
    }
    return a.first.emissive+a.second.emissive;
}

// A two-sided proposal covers both independent normal frames and the real back lobe.
float engine_path_back_probability(MaterialAttributes a) {
    return 0.5;
}
