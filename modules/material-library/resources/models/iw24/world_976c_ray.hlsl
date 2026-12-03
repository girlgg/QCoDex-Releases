/** @brief 976C ray 与 raster 共用独立两路响应和 RGB 背景补系数；保持工作台 straight-delta 传输约定。 */
#define QCODEX_PATH_TRANSMISSION 1
float engine_path_coverage(MaterialAttributes a){return saturate(a.opacity);}
float3 engine_path_transmission(Surface s,MaterialAttributes a){return saturate(world_976c_destination(s,a));}
float3 engine_path_transmission_direction(Surface s,MaterialAttributes a){return -s.view_dir;}
MaterialSurfaceResponse engine_path_response(Surface s,MaterialAttributes a){
    MaterialSurfaceResponse response=(MaterialSurfaceResponse)0;
    response.normal=a.normal;response.diffuse=iw24_077_diffuse(a);response.f0=iw24_077_f0(a);
    response.roughness=iw24_077_roughness(a);response.occlusion=a.native_occlusion;
    response.emission=a.emission*engine_path_coverage(a);
    return response;
}
float3 engine_path_brdf(Surface s,MaterialAttributes a,MaterialSurfaceResponse response,
    float3 normal,float3 view,float3 incoming){return world_976c_brdf(a,normal,view,incoming);}
float3 engine_path_debug(Surface s,MaterialAttributes a,float mode){return engine_debug(s,a,mode);}
float engine_path_back_probability(MaterialAttributes a){return 0.5;}
