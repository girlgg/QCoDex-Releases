// The same source-qualified local eye response is used by raster and ray.
MaterialSurfaceResponse engine_path_response(Surface s,MaterialAttributes a) {
    MaterialSurfaceResponse response=(MaterialSurfaceResponse)0;
    response.normal=a.specular_normal;
    response.diffuse=a.albedo;
    response.f0=a.f0;
    response.roughness=max(a.roughness,0.009999999776482582);
    response.occlusion=1.0;
    if(a.native_emission_enabled>0.5) {
        response.emission=a.native_emission;
    }
    return response;
}
float3 engine_path_brdf(Surface s,MaterialAttributes a,MaterialSurfaceResponse response,
    float3 normal,float3 view,float3 incoming) {
    return iw24_eye_native_brdf(a,view,incoming);
}
float3 engine_path_debug(Surface s,MaterialAttributes a,float mode) {
    return engine_debug(s,a,mode);
}
float engine_path_back_probability(MaterialAttributes a) {
    // Native wrap/scattering retains support in both proposal hemispheres.
    return 0.5;
}
