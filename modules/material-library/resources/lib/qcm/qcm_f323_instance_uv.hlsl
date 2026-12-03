// Own f323 first140 / 1x1-UV slice. Origin1 is an authored semantic snapshot.
// Library success is local UV/tint production, not native VS/SamplerState/whole lighting.
struct qcm_F323IPlan { float2 uv; float3 tint; bool valid; };
qcm_F323IPlan qcm_F323IPlan_make(float2 uv, float3 tint, bool valid) { qcm_F323IPlan result_struct = {uv, tint, valid}; return result_struct; }
bool qcm_f323_i_finite(float x) { return (asuint(x)&0x7f800000u)!=0x7f800000u; }
bool qcm_f323_i_finite2(float2 x) { return qcm_f323_i_finite(x.x)&&qcm_f323_i_finite(x.y); }
bool qcm_f323_i_finite3(float3 x) { return qcm_f323_i_finite2(x.xy)&&qcm_f323_i_finite(x.z); }
bool qcm_f323_i_finite4(float4 x) { return qcm_f323_i_finite3(x.xyz)&&qcm_f323_i_finite(x.w); }
bool qcm_f323_i_gate(uint3 x) { return x.x==1u&&x.y==1u&&x.z==1u; }
float qcm_f323_i_byte(uint x, uint k) { return float((x>>(k*8u))&255u)*0.003921568859368563; }
float3 qcm_f323_i_packed3(uint x) {
    return float3(float2(f16tof32(((x<<4u)&32752u) & 65535u), f16tof32(((x<<4u)&32752u) >> 16u)).x, float2(f16tof32(((x>>7u)&32752u) & 65535u), f16tof32(((x>>7u)&32752u) >> 16u)).x, float2(f16tof32(((x>>22u)<<5u) & 65535u), f16tof32(((x>>22u)<<5u) >> 16u)).x);
}
// The original branch decodes all packed lanes BEFORE testing the scope selector.
// Additional unconditional half reads are preserved even in the selected 1x1 atlas domain.
// `r91` is own +236 low-half bump magnitude, `r95` is own +284 low-half atlas phase.
qcm_F323IPlan qcm_f323_i_plan(uint4 words, uint4 r86, uint4 r88, uint4 r89, uint r91, uint r95, float2 uv, float time, uint scope, uint tint_word, uint offset_word, uint atlas_word, uint3 scope_gate, uint3 tint_gate, uint3 offset_gate, uint3 atlas_gate) {
    bool valid = qcm_f323_i_gate(scope_gate);
    precise float3 tint = float3(qcm_f323_i_byte(r88.x,0u), qcm_f323_i_byte(r88.x,1u), qcm_f323_i_byte(r88.x,2u));
    if ((words.y&33554432u)!=0u) {
        precise float3 decoded = qcm_f323_i_packed3(tint_word);
        valid=valid&&qcm_f323_i_gate(tint_gate)&&qcm_f323_i_finite3(decoded);
        tint=select((scope&8u)!=0u, decoded, tint);
    }
    precise float2 offset = float2(f16tof32((words.w) & 65535u), f16tof32((words.w) >> 16u));
    if ((words.y&67108864u)!=0u) {
        precise float2 decoded = float2(f16tof32((offset_word) & 65535u), f16tof32((offset_word) >> 16u));
        valid=valid&&qcm_f323_i_gate(offset_gate)&&qcm_f323_i_finite2(decoded);
        offset=select((scope&4u)!=0u, decoded, offset);
    }
    // Own t8@20+24*k load/sitofp precedes atlas-size dispatch even for 1x1.
    precise float atlas_decoded = float(asint(atlas_word));
    precise float atlas_index = select((scope&32u)!=0u, atlas_decoded, -1.0);
    valid=valid&&qcm_f323_i_gate(atlas_gate)&&qcm_f323_i_finite(atlas_decoded)&&qcm_f323_i_finite(atlas_index);
    // EXEC22 clear, FLAGS21 clear, EXEC6/8/30 clear, actual file atlas exactly1x1.
    precise float2 scale = float2(float2(f16tof32(((words.z<<4u)&32752u) & 65535u), f16tof32(((words.z<<4u)&32752u) >> 16u)).x, float2(f16tof32(((words.z>>7u)&32752u) & 65535u), f16tof32(((words.z>>7u)&32752u) >> 16u)).x);
    precise float angle0 = float2(f16tof32(((words.z>>22u)<<5u) & 65535u), f16tof32(((words.z>>22u)<<5u) >> 16u)).x;
    precise float2 centring = float2(f16tof32((r89.w) & 65535u), f16tof32((r89.w) >> 16u));
    precise float2 atlas = float2(float((r86.x>>16u)&255u), float(r86.x>>24u));
    precise float2 scroll = float2(f16tof32((r89.z) & 65535u), f16tof32((r89.z) >> 16u));
    precise float atlas_rate = float2(f16tof32((r88.w) & 65535u), f16tof32((r88.w) >> 16u)).y;
    precise float atlas_phase = float2(f16tof32((r95) & 65535u), f16tof32((r95) >> 16u)).x;
    precise float spin = float2(f16tof32((r89.y) & 65535u), f16tof32((r89.y) >> 16u)).y;
    precise float bump = float2(f16tof32((r91) & 65535u), f16tof32((r91) >> 16u)).x;
    precise float sx = time*scroll.x; precise float fx = frac(sx); precise float ox = fx+offset.x;
    precise float sy = time*scroll.y; precise float fy = frac(sy); precise float oy = fy+offset.y;
    precise float sa = time*spin; precise float fa = frac(sa); precise float ar = fa*6.2831854820251465; precise float angle = ar+angle0;
    precise float sine = sin(angle); precise float cosine = cos(angle); precise float minus_sine = -0.0-sine;
    precise float cx = uv.x+-0.5; precise float cy = uv.y+-0.5;
    precise float px = cx*centring.x; precise float py = cy*centring.y;
    precise float bx = px+0.5; precise float by = py+0.5;
    precise float x = bx*scale.x; precise float y = by*scale.y;
    precise float rx = x*cosine; precise float vx = mad(minus_sine,y,rx);
    precise float ry = x*sine; precise float vy = mad(cosine,y,ry);
    precise float2 result = float2(ox+vx, oy+vy);
    valid=valid&&qcm_f323_i_finite2(uv)&&qcm_f323_i_finite(time)&&qcm_f323_i_finite2(offset)
        &&qcm_f323_i_finite3(tint)&&qcm_f323_i_finite2(scale)&&all(scale>((float2)(0.0)))
        &&qcm_f323_i_finite(angle0)&&qcm_f323_i_finite2(centring)&&all(atlas==((float2)(1.0)))
        &&qcm_f323_i_finite2(scroll)&&qcm_f323_i_finite(atlas_rate)&&qcm_f323_i_finite(atlas_phase)
        &&qcm_f323_i_finite(spin)&&qcm_f323_i_finite(bump)&&qcm_f323_i_finite(sx)&&qcm_f323_i_finite(fx)
        &&qcm_f323_i_finite(ox)&&qcm_f323_i_finite(sy)&&qcm_f323_i_finite(fy)&&qcm_f323_i_finite(oy)
        &&qcm_f323_i_finite(sa)&&qcm_f323_i_finite(fa)&&qcm_f323_i_finite(ar)&&qcm_f323_i_finite(angle)
        &&qcm_f323_i_finite(sine)&&qcm_f323_i_finite(cosine)&&qcm_f323_i_finite(minus_sine)
        &&qcm_f323_i_finite(cx)&&qcm_f323_i_finite(cy)&&qcm_f323_i_finite(px)&&qcm_f323_i_finite(py)
        &&qcm_f323_i_finite(bx)&&qcm_f323_i_finite(by)&&qcm_f323_i_finite(x)&&qcm_f323_i_finite(y)
        &&qcm_f323_i_finite(rx)&&qcm_f323_i_finite(vx)&&qcm_f323_i_finite(ry)&&qcm_f323_i_finite(vy)
        &&qcm_f323_i_finite2(result);
    // Never substitute a zero UV as if it were the original sampled coordinate.
    return qcm_F323IPlan_make(result,tint,valid);
}