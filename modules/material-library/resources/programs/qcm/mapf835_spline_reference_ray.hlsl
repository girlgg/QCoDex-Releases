/** @brief 同一实际曲线参考顶点用于 ray 命中插值；BLAS 使用提供方同一 P，原 UV/COLOR 不重建。 */
VertexInput path_vertex(uint vertex,uint placement);
VertexOutput path_interpolate(VertexOutput a,VertexOutput b,VertexOutput c,float3 weights);
/** @brief 与raster同一实际material_values平面；primitive顶点索引由已有path布局给出。 */
VertexOutput mapf835_spline_ray_vertex(uint vertex,uint placement){
    qcm_SplineReferenceInput source;
    source.packed_q=asfloat(path_material_vertices.Load4(vertex*16u));
    return qcm_spline_reference_vertex(path_vertex(vertex,placement),source);
}
Surface material_path_hit_surface(uint3 indices,float3 weights,uint placement,bool front){
    VertexOutput a=mapf835_spline_ray_vertex(indices.x,placement);
    VertexOutput b=mapf835_spline_ray_vertex(indices.y,placement);
    VertexOutput c=mapf835_spline_ray_vertex(indices.z,placement);
    Surface s=engine_surface(path_interpolate(a,b,c,weights),front);
    s.triangle_available=true;
    s.triangle_world_a=a.world_position;s.triangle_world_b=b.world_position;s.triangle_world_c=c.world_position;
    return s;
}
/** @brief 转发已选自身局部 surface_lit 响应，不新增 native 场景或光学尾部。 */
MaterialSurfaceResponse material_path_response(Surface s,MaterialAttributes a){
    MaterialSurfaceResponse r=(MaterialSurfaceResponse)0;
    r.normal=a.normal;r.diffuse=surface_lit_diffuse(a);r.f0=surface_lit_f0(a);
    r.roughness=surface_lit_roughness(a);r.occlusion=a.occlusion;r.emission=a.emissive;
    return r;
}
float3 material_path_brdf(Surface s,MaterialAttributes a,MaterialSurfaceResponse r,float3 n,float3 v,float3 l){
    float3 result=0.0;
    surface_lit_accumulate_direct(result,a,n,v,l,r.diffuse,r.roughness,r.f0,1.0,1.0);
    return result*a.coverage;
}
float3 material_path_direct(Surface s,MaterialAttributes a,MaterialSurfaceResponse r,float3 n,float3 v,float3 l,float3 incoming){
    return material_path_brdf(s,a,r,n,v,l)*incoming;
}
float3 material_path_debug(Surface s,MaterialAttributes a,float mode){
    if(mode==1.0)return a.albedo;
    if(mode==2.0)return normalize(a.normal)*0.5+0.5;
    if(mode==3.0)return surface_lit_roughness(a);
    if(mode==4.0)return surface_lit_f0(a);
    if(mode==5.0)return a.occlusion;
    return a.emissive;
}
float material_path_back_probability(MaterialAttributes a){return 0.0;}
