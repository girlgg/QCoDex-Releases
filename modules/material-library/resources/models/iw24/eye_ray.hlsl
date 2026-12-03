// The same declared static-eye workbench response as raster shading.
// Native instance, specialized lighting and scene limits remain unchanged.
MaterialSurfaceResponse engine_path_response(Surface s, MaterialAttributes a) {
    MaterialSurfaceResponse response = (MaterialSurfaceResponse)0;
    response.normal = a.specular_normal;
    response.diffuse = a.albedo;
    response.f0 = a.f0;
    response.roughness = max(a.roughness, 0.03);
    response.occlusion = 1.0;
    return response;
}

float3 engine_path_brdf(Surface s, MaterialAttributes a, MaterialSurfaceResponse response,
    float3 normal, float3 view, float3 incoming) {
    return packed_eye_brdf(a, view, incoming);
}

float3 engine_path_debug(Surface s, MaterialAttributes a, float mode) {
    return engine_debug(s, a, mode);
}

float engine_path_back_probability(MaterialAttributes a) {
    // The diffuse normal may face behind the specular proposal hemisphere.
    // Both hemispheres must remain in the renderer's sampling support.
    return 0.5;
}
