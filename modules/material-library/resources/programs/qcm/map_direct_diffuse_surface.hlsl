// Base local surface, linear MFP and direct Burley RGB. Native colour/depth
// pairing stays provider-owned; weather/scene/MRT/sampler state retain their
// authored preview boundaries, without replacing current file coefficients.
SurfaceLitAttributes evaluate_material(Surface s){
    float2 uv=qcm_map_layer_uv(s.uv,params.l0_uv,params.l0_words,params.l0_r86,params.l0_r89,params.l0_atlas_phase);
    float4 color=1.0,normal=float4(0,0.5,1,0.5),tint=1.0,emission=0.0,sampled=0.0;
    if(qcm_map_layer_bit(params.l0_words.x,7u))color=sample_l0_color(uv);
    if(qcm_map_layer_bit(params.l0_words.x,8u))normal=sample_l0_normal(uv);
    if(qcm_map_layer_bit(params.l0_words.x,12u))tint=sample_l0_tint_mask(uv);
    if(qcm_map_layer_bit(params.l0_words.x,9u))emission=sample_l0_emissive(uv);
    if(qcm_map_layer_bit(params.l0_words.x,14u)||qcm_map_layer_bit(params.l0_words.x,16u))sampled=sample_l0_side(uv);
    qcm_map_layer local=qcm_map_layer_local(params.l0_words,params.l0_r86,params.l0_r87,params.l0_r88,params.l0_r89,color,normal,tint,emission);
    qcm_map_layer current=qcm_map_layer_source_frame(local,params.l0_words,s.normal_transforms[0],0u,0u);
    float3 diffuse=qcm_map_material_diffuse(local),mfp=qcm_map_material_mfp(diffuse,params.l0_words,params.l0_r86,params.prefix_words,sampled,qcm_map_layer_bit(params.l0_words.x,16u));
    float4 mfp_attribute=0.0;if(qcm_map_layer_bit(params.l0_words.x,16u))mfp_attribute=float4(mfp,1.0);
    float3 direct=qcm_map_direct_burley(diffuse,mfp,params.l0_words,params.l0_r87,sampled);
    SurfaceLitSide side=(SurfaceLitSide)0;side.presence=qcm_map_layer_bit(params.l0_words.y,17u)?1.0:0.0;
    SurfaceLitAttributes result=qcm_map_layer_surface_transport_output(s,current,params.prefix_words,1u,float3(0,0,0),mfp_attribute,side);result.direct_back_transmission=direct;return result;
}
uint evaluate_coverage(Surface s){
    // Static UV once; external fade is authored unit preview input, not A.
    float2 uv=qcm_map_layer_static_uv(s.uv_layers[0],params.l0_uv,params.l0_words),dx=ddx_fine(uv),dy=ddy_fine(uv);
    float width=max(sqrt(max(dot(dx,dx),dot(dy,dy))),0.000001);uint count=max(frame.light_count.z,1u),mask=0u;
    for(uint i=0u;i<min(count,4u);++i){float2 offset=engine_sample_offset(count,i);float red=sample_l0_coverage_mask(uv+offset.x*dx+offset.y*dy).r;
        if(qcm_map_smooth_coverage(red,width)>0.5019608139991751)mask|=1u<<i;
    }return mask;
}
