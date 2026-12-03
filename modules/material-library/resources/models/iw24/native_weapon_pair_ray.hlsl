// Same two-group intrinsic kernel as raster. The proposal fields below do not replace that BRDF.
float engine_path_coverage(MaterialAttributes a){return 1.0;}
MaterialSurfaceResponse engine_path_response(Surface s,MaterialAttributes a){
    MaterialSurfaceResponse response=(MaterialSurfaceResponse)0;
    response.normal=a.lower.normal;
    response.diffuse=iw24_077_diffuse(a.lower);
    response.f0=max(iw24_077_f0(a.lower),a.upper_weight*iw24_077_f0(a.upper));
    response.roughness=min(iw24_077_roughness(a.lower),iw24_077_roughness(a.upper));
    response.occlusion=a.lower.native_occlusion;
    response.emission=0.0;
    return response;
}
float3 engine_path_brdf(Surface s,MaterialAttributes a,MaterialSurfaceResponse response,
    float3 normal,float3 view,float3 incoming){return iw24_weapon_pair_brdf(a,view,incoming);}
float3 engine_path_debug(Surface s,MaterialAttributes a,float mode){return engine_debug(s,a,mode);}
// A two-sided workbench proposal covers either actual local normal; it does not create a native transmission lobe.
float engine_path_back_probability(MaterialAttributes a){return 0.5;}
