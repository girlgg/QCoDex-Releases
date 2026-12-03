// Native local background composition is represented by a straight delta policy.
#define QCODEX_PATH_TRANSMISSION 1
float engine_path_coverage(MaterialAttributes a){
    return a.native_full_destination_loss!=0.0?1.0:saturate(a.opacity);
}
float3 engine_path_transmission(Surface s,MaterialAttributes a){return saturate(iw24_transparent_destination(s,a));}
float3 engine_path_transmission_direction(Surface s,MaterialAttributes a){return -s.view_dir;}
MaterialSurfaceResponse engine_path_response(Surface s,MaterialAttributes a){
    MaterialSurfaceResponse response=(MaterialSurfaceResponse)0;
    response.normal=a.normal;response.diffuse=iw24_077_diffuse(a);response.f0=iw24_077_f0(a);
    response.roughness=iw24_077_roughness(a);response.occlusion=a.native_occlusion;
    // Effective coverage1 does not remove the original PS105c emission RGB weight.
    response.emission=a.emission*(a.native_full_destination_loss!=0.0?a.opacity:engine_path_coverage(a));return response;
}
float3 engine_path_brdf(Surface s,MaterialAttributes a,MaterialSurfaceResponse response,
    float3 normal,float3 view,float3 incoming){return iw24_transparent_brdf(a,normal,view,incoming);}
float3 engine_path_debug(Surface s,MaterialAttributes a,float mode){return engine_debug(s,a,mode);}
float engine_path_back_probability(MaterialAttributes a){return a.native_back_response>0.5?0.5:0.0;}
