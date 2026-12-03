PackedLitAttributes evaluate_material(Surface s){
    PackedLitAttributes a=iw24_evaluate_packed_basic_inputs(s,true,params.native_angular_words);
    // PS077 packet+36 bit5; original resource4 is packet+564 and uses the full base UV.
    a.native_occlusion=(params.surface0_words.x&32u)!=0u
        ?sample_native_occlusion(iw24_base_uv(s.uv,params.surface0_words)).b:1.0;
    // The native PS preloads resource38 when any bit11..15 is enabled,
    // including bit21's constant branch; never substitute a missing source.
    a.native_angular_gain=0.0;
    if((params.surface0_words.x&63488u)!=0u){
        float4 angular_mask=sample_native_angular_mask(iw24_base_uv(s.uv,params.surface0_words));
        if((params.surface0_words.x&16384u)!=0u){
            precise float mask=angular_mask.r*asfloat(0x3b808081u);
            if((params.surface0_words.x&2097152u)!=0u)mask=asfloat(0x3b808081u);
            a.native_angular_gain=mask*float(params.native_angular_words.z>>24u);
        }
    }
    // PS309 independently uses two roughness lobes and primary coverage.
    // Its C4 low-byte gain is retained in raw source for the later scene stage.
    a.native_dual_roughness=1.0;
    a.native_secondary_smoothness=saturate(a.smoothness*asfloat(0x3fbae148u));
    a.smoothness=a.smoothness*asfloat(0x3f4ccccdu);
    return a;
}
