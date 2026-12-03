// Same material-local front/back kernel as raster. Zero native destination
// contribution is opaque ray coverage; source RGB weights do not transmit rays.
float engine_path_coverage(MaterialAttributes a){return 1.0;}
MaterialSurfaceResponse engine_path_response(Surface s,MaterialAttributes a){
    MaterialSurfaceResponse response=(MaterialSurfaceResponse)0;
    response.normal=a.surface.normal;
    response.diffuse=iw24_077_diffuse(a.surface);
    response.f0=iw24_077_f0(a.surface);
    response.roughness=max(1.0-a.shifted_smoothness,asfloat(0x3c23d70au));
    response.occlusion=a.surface.native_occlusion;
    response.emission=a.surface.emission*a.surface.opacity;
    return response;
}
float3 engine_path_brdf(Surface s,MaterialAttributes a,MaterialSurfaceResponse response,
    float3 normal,float3 view,float3 incoming){
    return iw24_weapon_anisotropic_brdf(a,normal,view,incoming)*a.surface.opacity;
}
float3 engine_path_debug(Surface s,MaterialAttributes a,float mode){return engine_debug(s,a,mode);}
float engine_path_back_probability(MaterialAttributes a){return 0.5;}
