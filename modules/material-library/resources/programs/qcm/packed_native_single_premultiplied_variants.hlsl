PackedLitAttributes evaluate_material(Surface s){
    // Independently qualified callers retain their own50-node authored UV and explicit workbench time.
    float2 uv=iw24_height3ceb_layer_uv(s.uv,params.surface0_words,params.native_base_uv_control,
        params.preview_material_time_seconds);
    PackedLitAttributes a=iw24_evaluate_packed_basic_inputs_at_uv(s,uv,true,params.native_angular_words);
    if((params.surface0_words.x&0x100000u)!=0u){
        float mask=sample_opacity(uv).r;
        a.opacity=(mask>asfloat(0x3f008081u)?1.0:0.0)*s.color.a;
        a.output_opacity=iw24_output_opacity(s,a);
    }
    if(params.native_dual_source_coverage!=0u){
        // PS0246 的普通 MRT1.RGB 原值相等，可用同一标量表达目的系数。
        precise float coverage_square=a.opacity*a.opacity;
        a.output_opacity=coverage_square;
    }
    // Decode the original C12 bytes at their actual consumer; the legacy float tint projection is not substituted.
    iw24_LayerPrimaryFields original=iw24_unpack_layer_primary(sample_color(uv),sample_normal(uv),
        params.surface0_words,params.native_angular_words,params.native_surface0_tint_words,0.0);
    a.albedo=original.colour;
    // Each own packet publishes its original surface0 and C4; resource4.B uses that same authored UV.
    a.native_occlusion=(params.surface0_words.x&32u)!=0u
        ?sample_native_occlusion(uv).b:1.0;
    // The native PS preloads resource38 when any bit11..15 is enabled,
    // including bit21's constant branch; never substitute a missing source.
    a.native_angular_gain=0.0;
    if((params.surface0_words.x&63488u)!=0u){
        float4 angular_mask=sample_native_angular_mask(uv);
        if((params.surface0_words.x&16384u)!=0u){
            precise float mask=angular_mask.r*asfloat(0x3b808081u);
            if((params.surface0_words.x&2097152u)!=0u)mask=asfloat(0x3b808081u);
            a.native_angular_gain=mask*float(params.native_angular_words.z>>24u);
        }
    }
    // This programme publishes a fixed single lobe; whole-PS/source qualification remains provider-owned.
    a.native_dual_roughness=0.0;
    return a;
}
