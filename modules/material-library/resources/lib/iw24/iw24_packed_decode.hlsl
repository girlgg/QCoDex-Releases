// Shared original packed half and native GA normal decode. No material or texture bindings.
float2 iw24_half2(uint value){return f16tof32(uint2(value&65535u,value>>16u));}
float3 iw24_native_diamond_normal(float4 packed,uint coefficients){
    // PS077 SSA1001..1029 and independently PSd11 SSA1002..1030.
    precise float strength=float((coefficients>>16u)&255u)*asfloat(0x3b808080u);
    precise float2 encoded=packed.ga-0.5;
    encoded=encoded*strength;
    encoded=encoded+0.5;
    encoded=encoded*2.0;
    encoded=encoded-1.0;
    precise float x=(encoded.x+encoded.y)*0.5;
    precise float y=(encoded.x-encoded.y)*0.5;
    precise float z=1.0-abs(x);
    z=z-abs(y);
    return normalize(float3(x,y,z));
}

/** @brief 保留原始 byte-square tint、log2 与 packed-half 吸收解码；截断时机由实际调用方处理。 */
float3 iw24_native_absorption_unclamped(float3 sampled,uint4 words){
    precise float3 tint=float3(words.x&255u,(words.x>>8u)&255u,(words.x>>16u)&255u);
    tint=tint*asfloat(0x3b808081u);
    tint=tint*tint;
    precise float3 transmission=tint*sampled;
    precise float3 absorption=log2(transmission)*asfloat(0xbf317218u);
    absorption=absorption*f16tof32((words.z>>7u)&32752u);
    return select(transmission>0.0,absorption,float3(127,127,127));
}

/** @brief 按自身 VS/PS 缺流分支解码 packed 次级法线框架，并保持两个 dot2 的行与分量。
 * @note packed 来自提供方独立缺流请求；不采用 host identity 或小数近似矩阵。
 */
float2 iw24_native_secondary_normal(float2 normal_xy,uint packed){
    precise float4 frame=float4(packed&255u,(packed>>8u)&255u,(packed>>16u)&255u,packed>>24u);
    frame=frame*asfloat(0x3c008081u);
    frame=frame-1.0;
    return float2(dot(normal_xy,frame.xy),dot(normal_xy,frame.zw));
}
