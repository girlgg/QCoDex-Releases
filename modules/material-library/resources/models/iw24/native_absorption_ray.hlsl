// Raster and ray consume the same qualified FF24 primary-light core.
float engine_path_coverage(MaterialAttributes a){return 1.0;}
MaterialSurfaceResponse engine_path_response(Surface s,MaterialAttributes a){
    MaterialSurfaceResponse response=(MaterialSurfaceResponse)0;
    response.normal=a.normal;response.diffuse=iw24_077_diffuse(a);response.f0=iw24_077_f0(a);
    response.roughness=iw24_077_roughness(a);response.occlusion=a.native_occlusion;response.emission=a.emission;
    return response;
}
float3 engine_path_brdf(Surface s,MaterialAttributes a,MaterialSurfaceResponse response,
    float3 normal,float3 view,float3 incoming){return iw24_absorption_brdf(a,normal,view,incoming);}
float3 engine_path_debug(Surface s,MaterialAttributes a,float mode){return engine_debug(s,a,mode);}
float engine_path_back_probability(MaterialAttributes a){return 0.5;}
