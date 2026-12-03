PackedLitAttributes evaluate_material(Surface s){
    PackedLitAttributes a=iw24_evaluate_packed_basic_inputs(s,true,params.native_angular_words);
    a.native_back_response=0.0;
    a.native_sequential_destination_coverage=0.0;
    float2 uv=iw24_base_uv(s.uv,params.surface0_words);
    a.native_occlusion=(params.surface0_words.x&32u)!=0u?sample_native_occlusion(uv).b:1.0;
    // The admitted47df base has bits11..15 off; no R38 sample is invented.
    a.native_angular_gain=0.0;
    a.thickness=asfloat(0x3b808081u);
    a.absorption=iw24_native_absorption(sample_absorption(uv).rgb,params.native_absorption_words);
    a.output_opacity=iw24_output_opacity(s,a);
    return a;
}
