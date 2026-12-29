// 3037、6238，零表情增量时合并位置复制及 047411f6、7995c431、b113966c、1107ef81 计算蒙皮。
[[vk::binding(0,0)]] cbuffer SkinFrame {
    uint count;
    uint bankStride;
    uint rows;
    uint influences;
};
[[vk::binding(1,0)]] ByteAddressBuffer source;
[[vk::binding(2,0)]] StructuredBuffer<float4> palette;
[[vk::binding(3,0)]] RWByteAddressBuffer result;

float3x4 skinJoint(uint bank, uint bone) {
    uint base = bank + 5 + bone * 3;
    return float3x4(palette[base], palette[base+1], palette[base+2]);
}

// 每组从高字节向低字节累加，六权重程序只消费第二组的高两槽。
float3x4 skinMatrix(uint bank, uint vertex) {
    if (influences == 1) {
        return skinJoint(bank, source.Load(source.Load(24) + vertex*8 + 4) >> 16);
    }
    float3x4 m = (float3x4)0;
    [unroll]
    for (uint group=0; group<2; ++group) {
        if (group*4 >= influences) {
            break;
        }
        uint2 joints = source.Load2(source.Load(24 + group*4) + vertex*8);
        uint weights = source.Load(source.Load(32 + group*4) + vertex*4);
        [unroll]
        for (uint lane=0; lane<4; ++lane) {
            if (group*4 + lane < influences) {
                uint slot = 3 - lane;
                uint bone = (joints[slot/2] >> ((slot & 1)*16)) & 65535;
                float weight = ((weights >> (slot*8)) & 255) * (1.0/255.0);
                m += skinJoint(bank,bone) * weight;
            }
        }
    }
    return m;
}

float3 skinPosition(uint bank, float3x4 m, float3 local) {
    return mul((float3x3)m, local) + (palette[bank+1].xyz + float3(m[0].w,m[1].w,m[2].w));
}

[numthreads(64,1,1)]
void skinFaceStreams(uint3 tid : SV_DispatchThreadID) {
    uint i = tid.x;
    if (i >= count) {
        return;
    }
    uint prior = tid.y * bankStride;
    uint current = prior + bankStride - rows;
    float3 local = asfloat(source.Load3(source.Load(0) + i*12));
    uint dst = (tid.y*count + i)*48;
    float3x4 pose = skinMatrix(current,i);
    result.Store3(dst, asuint(skinPosition(current, pose, local)));
    result.Store3(dst+12, asuint(skinPosition(prior, skinMatrix(prior,i), local)));
    float3x3 m = (float3x3)pose;
    [unroll]
    for (uint slot=1; slot<=3; ++slot) {
        uint2 raw = source.Load2(source.Load(slot*4) + i*8);
        float3 v = f16tof32(uint3(raw.x & 65535, raw.x >> 16, raw.y & 65535));
        uint3 packed = f32tof16(mul(m,normalize(v)));
        result.Store2(dst+16+8*slot, uint2(packed.x | (packed.y << 16), packed.z | (raw.y & 0xffff0000u)));
    }
}
