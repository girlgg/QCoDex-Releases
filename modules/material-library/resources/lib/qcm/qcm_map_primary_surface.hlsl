// Shared primary-input local/output operations. Facing is an explicit shader
// operation; it is never selected by a material or instance identity.
// requires: qcm_map_layers
struct qcm_map_primary_state {qcm_map_layer local;float2 uv;};
qcm_map_primary_state qcm_map_primary_local(Surface s,bool enter_loop){
    qcm_map_layer local=(qcm_map_layer)0;float2 uv=0.0;
    if(enter_loop){
        uv=qcm_map_layer_uv(s.uv_layers[0],params.l0_uv,params.l0_words,params.l0_r86,params.l0_r89,params.l0_atlas_phase);
        float4 color=1.0,normal=float4(0,0.5,1,0.5),tint=1.0,emission=0.0;
        if(qcm_map_layer_bit(params.l0_words.x,7u))color=sample_l0_color(uv);
        if(qcm_map_layer_bit(params.l0_words.x,8u))normal=sample_l0_normal(uv);
        if(qcm_map_layer_bit(params.l0_words.x,12u))tint=sample_l0_tint_mask(uv);
        if(qcm_map_layer_bit(params.l0_words.x,9u))emission=sample_l0_emissive(uv);
        local=qcm_map_layer_local(params.l0_words,params.l0_r86,params.l0_r87,params.l0_r88,params.l0_r89,color,normal,tint,emission);
    }qcm_map_primary_state result={local,uv};return result;
}
SurfaceLitAttributes qcm_map_primary_surface_output(Surface s,qcm_map_layer local,uint4 prefix,uint facing,float3 ready,SurfaceLitSide side){return qcm_map_layer_surface_output(s,local,prefix,facing,ready,side);}
