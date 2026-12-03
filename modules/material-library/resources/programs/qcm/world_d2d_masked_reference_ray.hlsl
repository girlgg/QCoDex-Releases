/** @brief 射线命中从同一实际 Source31/packed 缓冲重建三个顶点；BLAS 用提供方相同f32位置。 */
VertexInput path_vertex(uint vertex,uint placement);
VertexOutput path_interpolate(VertexOutput a,VertexOutput b,VertexOutput c,float3 weights);
VertexOutput d2d_source_ray_vertex(uint vertex,uint placement){
    VertexInput input=path_vertex(vertex,placement);
    input.position=d2d_source_position(vertex);
    return engine_vertex_values(input);
}
Surface material_path_hit_surface(uint3 indices,float3 weights,uint placement,bool front){
    VertexOutput a=d2d_source_ray_vertex(indices.x,placement);
    VertexOutput b=d2d_source_ray_vertex(indices.y,placement);
    VertexOutput c=d2d_source_ray_vertex(indices.z,placement);
    Surface s=engine_surface(path_interpolate(a,b,c,weights),front);
    s.triangle_available=true;
    s.triangle_world_a=a.world_position;s.triangle_world_b=b.world_position;s.triangle_world_c=c.world_position;
    return s;
}
MaterialSurfaceResponse material_path_response(Surface s,MaterialAttributes a){
    MaterialSurfaceResponse r=(MaterialSurfaceResponse)0;
    r.normal=a.normal;r.diffuse=iw24_077_diffuse(a);r.f0=iw24_077_f0(a);
    r.roughness=iw24_077_roughness(a);r.occlusion=a.native_occlusion;r.emission=a.emission;
    return r;
}
float3 material_path_brdf(Surface s,MaterialAttributes a,MaterialSurfaceResponse r,float3 n,float3 v,float3 l){
    return iw24_077_brdf(a,n,v,l);
}
float3 material_path_direct(Surface s,MaterialAttributes a,MaterialSurfaceResponse r,float3 n,float3 v,float3 l,float3 incoming){
    return iw24_077_brdf(a,n,v,l)*incoming;
}
float3 material_path_debug(Surface s,MaterialAttributes a,float mode){return engine_debug(s,a,mode);}
float material_path_back_probability(MaterialAttributes a){return 0.0;}
