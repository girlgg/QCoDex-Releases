// Complete PS/VS profiles independently fix cb3[255].z or .w; no editable frame selector.
PackedLitAttributes evaluate_material(Surface s){
    PackedLitAttributes a=(PackedLitAttributes)0;
    a.surface=iw24_evaluate_ga_optical_source_inputs(s);
    float2 uv=iw24_height3ceb_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control,
        params.preview_material_time_seconds);
    float4 angular=sample_native_angular_mask(uv);
    float channel=(params.surface0_words.x&2097152u)!=0u?1.0:angular.b;
    a.film=iw24_thin_film_scalar(channel,params.surface0_words,params.native_ga_optical_words);
    a.frame_weight=params.native_weapon_frame_weight;
    return a;
}
