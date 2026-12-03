// Reference-pose Ready has its own native branch; it does not borrow the
// primary final-output prefix22 requirement. Runtime t24 is not recovered.
SurfaceLitAttributes evaluate_material(Surface s){
    bool enter_loop=qcm_map_nonzero_control_words(params.l0_words);qcm_map_primary_state input=qcm_map_primary_local(s,enter_loop);float3 ready=0.0;
    if(enter_loop&&qcm_map_layer_bit(params.l0_words.x,13u)){
        float4 thickness=0.0;if(qcm_map_layer_bit(params.l0_words.x,14u))thickness=sample_l0_side(input.uv);
        ready=qcm_map_ready_backlight(params.l0_words,params.l0_r87,sample_l0_thin(input.uv).rgb,thickness);
    }return qcm_map_primary_surface_output(s,input.local,params.prefix_words,2u,ready,surface_lit_side_defaults());
}
