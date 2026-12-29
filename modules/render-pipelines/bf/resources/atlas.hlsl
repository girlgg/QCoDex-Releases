// 27309814。表面和深度各自提供 cb1 的原始 16 字节，cb2 为 spc_materialtype。
[[vk::binding(0, 1)]] cbuffer BfAtlasParameters {
    uint4 materialWords;
    uint4 collectionWords[14];
};
[[vk::binding(1, 1)]] Texture2D<float4> primaryMap;
[[vk::binding(2, 1)]] SamplerState atlasSampler;
[[vk::binding(3, 1)]] Texture2D<float4> normalMap;

// 6871d218 %52..109 和 3a5f9399 %23..82。负 U 按整数网格和实例位置选择图集列。
float2 bfAtlasUV(float2 uv, float3 origin, float3 normal, float offset) {
    if (uv.x >= 0) {
        return uv;
    }
    bool upper = uv.y > 0;
    float column = (uv.x + 1) * 10;
    uint2 cell = uint2(abs(origin.xz - normalize(normal).xz * offset));
    uint seed = cell.x + asuint(int(floor(column))) + cell.y;
    uint value = seed * (upper ? 74825u : 37925u);
    value = (value ^ (value >> 6)) * 9u;
    value = (value ^ (value >> 11)) * 32769u;
    float x = float(value % (upper ? 22u : 10u)) + frac(column);
    float row = asfloat(collectionWords[13].x);
    return float2(x / 32 + (upper ? 0.3125 : 0), ((upper ? uv.y : uv.y + 1) + row) * 0.25);
}

struct BfAtlasDepth {
    float3 uv : TEXCOORD0;
    float3 normal : TEXCOORD1;
    nointerpolation float3 origin : TEXCOORD2;
    float4 clip : SV_Position;
};

// 32c46db2 只需切线矩阵的第三列。t4.x 来自独立区段的第三组 UV。
BfAtlasDepth atlasDepth(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 0);
    float3 n = bfHalf4(bfStreamOffset(p.address, 2) + input.vertex * 8).xyz;
    uint offset = input.vertex * 4;
    BfAtlasDepth result;
    result.normal = normalize(mul((float3x3)p.rows, n));
    result.uv = float3(bfHalf2(streams.Load(bfStreamOffset(p.address, 3) + offset)),
        bfHalf2(streams.Load(bfStreamOffset(p.address, 4) + offset)).x);
    result.origin = float3(p.rows[0].w, p.rows[1].w, p.rows[2].w);
    result.clip = p.clip;
    return result;
}

void atlasCoverage(BfAtlasDepth input) {
    float2 coord = bfAtlasUV(input.uv.xy, input.origin, input.normal, asfloat(materialWords.y));
    float4 value = primaryMap.SampleBias(atlasSampler, coord, mipBias);
    float start = asfloat(collectionWords[13].y);
    float group = input.uv.z * 16;
    if (group < start || group > start + 1 || (materialWords.x != 0 ? value.z : value.w) < 0.5) {
        discard;
    }
}

// f9063641 读取 t1..5，没有部件位图。
BfLayeredVertex atlasSurface(BfVertex input) {
    BfLayeredVertex v = bfLayeredVertex(input, false, 68, false);
    uint address = bfInstanceAddress(v.instanceIndex);
    v.uv.zw = bfHalf2(streams.Load(bfStreamOffset(address, 5) + input.vertex * 4));
    uint base = bfTransformBase(address, false, 0);
    v.origin = float3(transforms[base + 1].w, transforms[base + 2].w, transforms[base + 3].w);
    return v;
}

BfGBuffer atlasGBuffer(BfLayeredVertex input) {
    float4 base = primaryMap.SampleBias(atlasSampler, input.uv.zw, mipBias);
    float3 axis = float3(input.rowX.z, input.rowY.z, input.rowZ.z);
    float2 coord = bfAtlasUV(input.uv.xy, input.origin, axis, asfloat(materialWords.w));
    float2 xy = normalMap.SampleBias(atlasSampler, coord, mipBias).xy * 2 - 1;
    float3 local = float3(xy, sqrt(saturate(1 - xy.y * xy.y - xy.x * xy.x)));
    float3 normal = normalize(mul(float3x3(input.rowX, input.rowY, input.rowZ), local));
    float scalar = saturate(base.w);
    float facing = saturate(dot(normalize(normal), normalize(eye - input.world)));
    float exponent = exp2(-1 - (1 - scalar) * (1 - scalar) * 16);
    BfGBuffer result;
    result.primary = bfPackPrimary(normal, scalar);
    result.color = float4(saturate(base.rgb * asfloat(materialWords.xyz)), saturate(exp2(log2(facing + 1) * exponent)));
    result.attributes = float4(0, 0, 0.5, 240.0 / 255.0);
    result.radiance = float4(0, 0, 0, 1);
    result.auxiliary = uint4(bfPackOct24(normal) | uint2(0, 65280), 255, 0);
    return result;
}
