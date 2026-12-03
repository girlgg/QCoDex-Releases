/** @brief 相同314个原packed帧和16个实际文件pose服务真实三角形命中，不使用identity。 */
VertexInput path_vertex(uint vertex,uint placement);
VertexOutput path_interpolate(VertexOutput a,VertexOutput b,VertexOutput c,float3 weights);
VertexOutput world_d591_reference_ray_vertex(uint vertex,uint placement){
    world_d591_reference_Input source;
    source.packed_q=asfloat(path_material_vertices.Load4(vertex*16u));
    source.pose_q=asfloat(path_placements.Load4(placement*192u+128u));
    source.pose_scale=asfloat(path_placements.Load4(placement*192u+144u));
    return world_d591_reference_values(path_vertex(vertex,placement),source,vertex);
}
Surface material_path_hit_surface(uint3 indices,float3 weights,uint placement,bool front){
    VertexOutput a=world_d591_reference_ray_vertex(indices.x,placement);
    VertexOutput b=world_d591_reference_ray_vertex(indices.y,placement);
    VertexOutput c=world_d591_reference_ray_vertex(indices.z,placement);
    Surface s=engine_surface(path_interpolate(a,b,c,weights),front);
    s.triangle_available=true;
    s.triangle_world_a=a.world_position;s.triangle_world_b=b.world_position;s.triangle_world_c=c.world_position;
    return s;
}
MaterialSurfaceResponse material_path_response(Surface s,MaterialAttributes a){
    MaterialSurfaceResponse r=(MaterialSurfaceResponse)0;
    r.normal=a.specular_normal;r.diffuse=a.albedo;r.f0=a.f0;
    r.roughness=max(a.roughness,0.009999999776482582);r.occlusion=1.0;r.emission=a.native_emission;
    return r;
}
float3 material_path_brdf(Surface s,MaterialAttributes a,MaterialSurfaceResponse r,float3 n,float3 v,float3 l){
    return iw24_eye_native_brdf(a,v,l);
}
float3 material_path_direct(Surface s,MaterialAttributes a,MaterialSurfaceResponse r,float3 n,float3 v,float3 l,float3 incoming){
    return material_path_brdf(s,a,r,n,v,l)*incoming;
}
float3 material_path_debug(Surface s,MaterialAttributes a,float mode){return engine_debug(s,a,mode);}
float material_path_back_probability(MaterialAttributes a){return 0.5;}
