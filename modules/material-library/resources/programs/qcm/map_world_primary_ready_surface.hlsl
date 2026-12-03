// Native final Ready uses prefix22; clear remains literal zero.
SurfaceLitAttributes evaluate_material(Surface s){
    bool enter_loop=qcm_map_nonzero_control_words(params.l0_words);qcm_map_primary_state value=qcm_map_primary_local(s,enter_loop);float3 ready=0.0;
    if(enter_loop&&qcm_map_layer_bit(params.prefix_words.y,22u)&&qcm_map_layer_bit(params.l0_words.x,13u)){
        float4 sampled=0.0;if(qcm_map_layer_bit(params.l0_words.x,14u))sampled=sample_l0_side(value.uv);
        ready=qcm_map_ready_backlight(params.l0_words,params.l0_r87,sample_l0_thin(value.uv).rgb,sampled);
    }return qcm_map_primary_surface_output(s,value.local,params.prefix_words,2u,ready,surface_lit_side_defaults());
}
