// Same own response; cosine transport and no raster footprint are explicit workbench policies.
float engine_path_coverage(MaterialAttributes a){return 1.0;}
MaterialSurfaceResponse engine_path_response(Surface s,MaterialAttributes a) {
    MaterialSurfaceResponse r=(MaterialSurfaceResponse)0;
    r.normal=a.normal;r.diffuse=a.albedo;r.roughness=map0b65_roughness(a);r.occlusion=1.0;
    return r;
}
float3 engine_path_brdf(Surface s,MaterialAttributes a,MaterialSurfaceResponse r,float3 n,float3 v,float3 l) {
    if(!a.material_valid){return 0.0;}
    precise float nl=saturate(dot(n,l));
    if(nl<=0.0){return 0.0;}
    precise float response=map0b65_direct_response(n,v,l,r.roughness);
    precise float coefficient=map0b65_directional(nl)*response;
    return map0b65_colour_sink(a.albedo,coefficient.xxx);
}
float3 engine_path_debug(Surface s,MaterialAttributes a,float mode){return engine_debug(s,a,mode);}
float engine_path_back_probability(MaterialAttributes a){return 0.0;}
