// Native final back output: prefix22 selects Ready, clear selects DirectBurley.
// Additional scene lighting/MRT remain independent preview consumers.
SurfaceLitAttributes evaluate_material(Surface s){
    bool enter_loop=qcm_map_nonzero_control_words(params.l0_words);qcm_map_primary_state value=qcm_map_primary_local(s,enter_loop);
    float3 ready=0.0,direct=0.0,diffuse_mfp=0.0;float4 mfp_lobe=0.0;float diffuse_thickness=0.0;
    if(enter_loop){
        float3 diffuse=qcm_map_material_diffuse(value.local);float4 sampled=0.0;
        if(qcm_map_layer_bit(params.prefix_words.y,22u)){
            if(qcm_map_layer_bit(params.l0_words.x,13u)){
                if(qcm_map_layer_bit(params.l0_words.x,14u)||qcm_map_layer_bit(params.l0_words.x,16u))sampled=sample_l0_side(value.uv);
                ready=qcm_map_ready_backlight(params.l0_words,params.l0_r87,sample_l0_thin(value.uv).rgb,sampled);
                if(qcm_map_layer_bit(params.l0_words.x,16u))mfp_lobe=float4(qcm_map_material_mfp(diffuse,params.l0_words,params.l0_r86,params.prefix_words,sampled,true),1.0);
            }
        }else{
            if(qcm_map_layer_bit(params.l0_words.x,14u)||qcm_map_layer_bit(params.l0_words.x,16u))sampled=sample_l0_side(value.uv);
            diffuse_mfp=qcm_map_material_mfp(diffuse,params.l0_words,params.l0_r86,params.prefix_words,sampled,qcm_map_layer_bit(params.l0_words.x,16u));
            diffuse_thickness=qcm_map_local_thickness(params.l0_words,params.l0_r87,sampled);
        }
    }
    // Keep this outside entry, as in the native loop's retained zero-phi path.
    if(!qcm_map_layer_bit(params.prefix_words.y,22u))direct=qcm_map_direct_burley_thickness(qcm_map_material_diffuse(value.local),diffuse_mfp,diffuse_thickness);
    SurfaceLitAttributes result=qcm_map_layer_surface_transport_output(s,value.local,params.prefix_words,2u,ready,mfp_lobe,surface_lit_side_defaults());result.direct_back_transmission=direct;return result;
}
