/** @brief 自身活动 R85/R89 解码；时间0只来自已授权静态工作台参数，不提供原 cb3[520].w。 */
float2 map0b65_uv(float2 primary) {
    uint4 words=params.words,uv=params.uv_words;
    precise float2 offset=float2(f16tof32(words.w&65535u),f16tof32(words.w>>16u));
    precise float2 scale=float2(f16tof32((words.z<<4u)&32752u),f16tof32((words.z>>7u)&32752u));
    precise float angle0=f16tof32((words.z>>22u)<<5u);
    precise float2 center=float2(f16tof32(uv.w&65535u),f16tof32(uv.w>>16u));
    precise float2 scroll=float2(f16tof32(uv.z&65535u),f16tof32(uv.z>>16u));
    precise float spin=f16tof32(uv.y>>16u);
    precise float sx=params.uv_time*scroll.x,sy=params.uv_time*scroll.y,sa=params.uv_time*spin;
    precise float2 animated_offset=float2(frac(sx)+offset.x,frac(sy)+offset.y);
    precise float rotation=frac(sa)*6.2831854820251465;
    precise float angle=rotation+angle0;
    return qcm_material_uv_ordered(primary,scale,angle,animated_offset,center,float2(1.0,1.0),0.0,false);
}
qcm_Map0b65Attributes evaluate_material(Surface s) {
    qcm_Map0b65Attributes a=(qcm_Map0b65Attributes)0;
    float2 uv=map0b65_uv(s.uv);
    float4 colour=sample_colour(uv);
    // Original R78 and R81 eager source preparation is required independently;
    // their values cannot replace actual original native instance/damage records.
    a.material_valid=engine_source_record_validated()&&engine_colour_is_resident()
        &&engine_side_is_resident()&&engine_gate_is_resident()
        &&all(isfinite(colour))&&all(isfinite(uv));
    precise float3 initial=0.0;
    precise float3 delta=colour.rgb-initial;
    precise float3 folded=initial+delta;
    a.albedo=saturate(folded);
    a.normal=s.world_normal;
    return a;
}
