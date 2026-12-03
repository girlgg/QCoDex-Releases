// Camera/source geometry coverage is handled by the actual material cutoff first.
float engine_path_coverage(MaterialAttributes a){return 1.0;}
MaterialSurfaceResponse engine_path_response(Surface s,MaterialAttributes a){
    MaterialSurfaceResponse response=(MaterialSurfaceResponse)0;
    response.normal=a.surface.normal;response.diffuse=iw24_077_diffuse(a.surface);response.f0=iw24_077_f0(a.surface);
    response.roughness=iw24_077_roughness(a.surface);response.occlusion=a.surface.native_occlusion;response.emission=a.surface.emission;
    return response;
}
float3 engine_path_brdf(Surface s,MaterialAttributes a,MaterialSurfaceResponse response,
    float3 normal,float3 view,float3 incoming){return iw24_dual_anisotropic_brdf(a,normal,view,incoming);}
float3 engine_path_debug(Surface s,MaterialAttributes a,float mode){return engine_debug(s,a,mode);}
float engine_path_back_probability(MaterialAttributes a){return 0.5;}
