// Ordered local/Ready recurrence and retained base weight; capacity two.
// Current packet operands and aliases do not identify a native family.
qcm_map_weighted_surface weighted_transmission_surface(Surface s){
    float2 uv0=qcm_map_layer_uv(qcm_map_layer_source_uv(s,params.l0_words,0u,0u),params.l0_uv,params.l0_words,params.l0_r86,params.l0_r89,params.l0_atlas_phase);
    float2 uv1=qcm_map_layer_uv(qcm_map_layer_source_uv(s,params.l1_words,1u,0u),params.l1_uv,params.l1_words,params.l1_r86,params.l1_r89,params.l1_atlas_phase);
    float2 dx0=ddx_fine(uv0),dy0=ddy_fine(uv0),dx1=ddx_fine(uv1),dy1=ddy_fine(uv1),pdx=ddx_fine(s.uv),pdy=ddy_fine(s.uv);
    float4 color0=1.0,normal0=float4(0,0.5,1,0.5),emission0=0.0,thin0=0.0,side0=0.0;float mask0=1.0;
    if(qcm_map_layer_bit(params.l0_words.x,7u))color0=sample_l0_color_grad(uv0,dx0,dy0);
    if(qcm_map_layer_bit(params.l0_words.x,8u))normal0=sample_l0_normal_grad(uv0,dx0,dy0);
    if(qcm_map_layer_bit(params.l0_words.x,9u))emission0=sample_l0_emissive_grad(uv0,dx0,dy0);
    if(qcm_map_layer_bit(params.l0_words.x,10u))mask0=sample_l0_coverage_mask_grad(uv0,dx0,dy0).r;
    if(qcm_map_layer_bit(params.l0_words.x,13u))thin0=sample_l0_thin_grad(uv0,dx0,dy0);
    if((qcm_map_layer_bit(params.l0_words.x,13u)&&qcm_map_layer_bit(params.l0_words.x,14u)&&qcm_map_layer_bit(params.prefix_words.y,22u))||(qcm_map_layer_bit(params.l0_words.x,18u)&&!qcm_map_layer_bit(params.l0_words.x,24u)))side0=sample_l0_side_grad(uv0,dx0,dy0);
    qcm_map_layer local0=qcm_map_layer_source_frame(qcm_map_layer_local(params.l0_words,params.l0_r86,params.l0_r87,params.l0_r88,params.l0_r89,color0,normal0,float4(1,1,1,1),emission0),params.l0_words,s.normal_transforms[0],0u,0u);
    // Tint-mask/height keep their existing literal-one preview producers.
    float weight0=qcm_map_layer_weight(s.color,params.l0_words.x,0u,sample_l0_gate_grad(s.uv,pdx,pdy).r,mask0,1.0,params.l0_r86.w,1u);
    qcm_map_weighted_surface result=qcm_map_weighted_make(local0,qcm_map_prefix_selected_ready(params.l0_words,params.l0_r87,params.prefix_words,thin0,side0),qcm_map_retro_surface(params.l0_words,params.l0_r86,side0),weight0);
    if(params.layer_count>1u&&qcm_map_layer_active(params.l1_words)){
        float mask=1.0;if(qcm_map_layer_bit(params.l1_words.x,10u))mask=sample_l1_mask_grad(uv1,dx1,dy1).r;
        float weight=qcm_map_layer_weight(s.color,params.l1_words.x,1u,sample_l1_gate_grad(s.uv,pdx,pdy).r,mask,1.0,params.l1_r86.w,1u);
        if(weight>=0.003921568859368563){
            float4 color=1.0,normal=float4(0,0.5,1,0.5),emission=0.0,thin=0.0,side=0.0;
            if(qcm_map_layer_bit(params.l1_words.x,7u))color=sample_l1_color_grad(uv1,dx1,dy1);
            if(qcm_map_layer_bit(params.l1_words.x,8u))normal=sample_l1_normal_grad(uv1,dx1,dy1);
            if(qcm_map_layer_bit(params.l1_words.x,9u))emission=sample_l1_emissive_grad(uv1,dx1,dy1);
            uint mode=(params.l1_words.x>>2u)&3u;
            bool ready_consumed=qcm_map_layer_bit(params.l1_words.x,13u)&&(mode==0u||((mode==1u||mode==2u)&&qcm_map_layer_bit(params.l0_words.x,13u)));
            if(ready_consumed)thin=sample_l1_thin_grad(uv1,dx1,dy1);
            if((ready_consumed&&qcm_map_layer_bit(params.l1_words.x,14u)&&qcm_map_layer_bit(params.prefix_words.y,22u))||(mode!=3u&&qcm_map_layer_bit(params.l1_words.x,18u)&&!qcm_map_layer_bit(params.l1_words.x,24u)))side=sample_l1_side_grad(uv1,dx1,dy1);
            qcm_map_layer local=qcm_map_layer_source_frame(qcm_map_layer_local(params.l1_words,params.l1_r86,params.l1_r87,params.l1_r88,params.l1_r89,color,normal,float4(1,1,1,1),emission),params.l1_words,s.normal_transforms[0],1u,0u);
            float3 ready=0.0;if(ready_consumed)ready=qcm_map_prefix_selected_ready(params.l1_words,params.l1_r87,params.prefix_words,thin,side);
            result=qcm_map_weighted_surface_fold(result,qcm_map_weighted_make(local,ready,qcm_map_retro_surface(params.l1_words,params.l1_r86,side),0.0),params.l1_words,weight);
        }
    }return result;
}
SurfaceLitAttributes evaluate_material(Surface s){return qcm_map_weighted_surface_attributes(s,weighted_transmission_surface(s),params.prefix_words);}
EngineFragmentOutput weighted_transmission_fragment(VertexOutput input,bool front:SV_IsFrontFace){
    Surface s=engine_surface(input,front);qcm_map_weighted_surface value=weighted_transmission_surface(s);
    SurfaceLitAttributes attributes=qcm_map_weighted_surface_attributes(s,value,params.prefix_words);
    float alpha=qcm_map_weighted_transmission_alpha(s,attributes,value,params.prefix_words);float3 rgb=engine_shade(s,attributes,false)*value.base_weight;
    if(!qcm_map_layer_active(params.l0_words)||!qcm_map_weighted_finite3(rgb)||!qcm_map_weighted_finite(alpha)||!qcm_map_weighted_finite3(value.ready)||!qcm_map_weighted_finite(value.base_weight))discard;
    if(max(max(rgb.x,max(rgb.y,rgb.z)),alpha)<=0.00006103515625)discard;
    float mode=frame.environment.w;float3 output=rgb;if(mode>=1.0&&mode<=6.0)output=engine_debug(s,attributes,mode);
    EngineFragmentOutput result;result.color=float4(engine_highlight(output),alpha);result.coverage=0xffffffffu;result.surface_id=engine_material_visibility();return result;
}
