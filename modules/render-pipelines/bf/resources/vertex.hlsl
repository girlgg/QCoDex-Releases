[[vk::binding(17, 0)]] ByteAddressBuffer streams;
cbuffer BfView : register(b4) {
#ifdef BF_DEBRIS
    float particleStep : packoffset(c1.x);
#endif
#ifndef BF_DRAW_HISTORY
    float4 previousX : packoffset(c10);
    float4 previousY : packoffset(c11);
    float4 previousW : packoffset(c13);
#endif
    float4 viewRight : packoffset(c14);
    float4 viewUp : packoffset(c15);
    float2 inverseScreen : packoffset(c22.z);
    float4 outdoorLight : packoffset(c41);
    float responseDepth : packoffset(c44.x);
    float4 distortionPack : packoffset(c52);
    uint4 characterEnvironment[4] : packoffset(c53);
    uint4 globalTint : packoffset(c57);
    uint4 effectsTint : packoffset(c58);
#ifndef BF_DRAW_VIEW
    float4 clipX : packoffset(c88);
    float4 clipY : packoffset(c89);
    float4 clipZ : packoffset(c90);
    float4 clipW : packoffset(c91);
#endif
    float4 depthProjection : packoffset(c94);
    float4 projectionScale : packoffset(c95);
    float materialView : packoffset(c96.x);
    float renderTimeX : packoffset(c96.y);
    float phase : packoffset(c96.z);
    float previousPhase : packoffset(c97.z);
    uint frameTag : packoffset(c98.w);
    float3 eye : packoffset(c99);
    float3 previousEye : packoffset(c100);
    float mipBias : packoffset(c100.w);
    float4 characterLight : packoffset(c101);
    float hdrExposure : packoffset(c102.x);
    float inverseHdrExposure : packoffset(c102.y);
    uint responseFlag : packoffset(c107.z);
};

struct BfVertex {
    uint instance : SV_InstanceID;
    uint attribute : TEXCOORD15;
    uint vertex : SV_VertexID;
};

uint bfStreamOffset(uint address, uint slot) {
    return instanceRecords.Load(address + slot * 4);
}

float2 bfHalf2(uint word) {
    return f16tof32(uint2(word & 65535, word >> 16));
}

float4 bfHalf4(uint offset) {
    uint2 words = streams.Load2(offset);
    return float4(bfHalf2(words.x), bfHalf2(words.y));
}

float3x4 bfObject(uint base) {
    return float3x4(transforms[base + 1], transforms[base + 2], transforms[base + 3]);
}

float bfProjectRow(float4 row, float3 v) {
    precise float value = mad(v.y, row.y, v.x * row.x);
    value = mad(v.z, row.z, value);
    return mad(1.0, row.w, value);
}

float3 bfTransform(float3x4 rows, float3 v) {
    return float3(bfProjectRow(rows[0], v), bfProjectRow(rows[1], v), bfProjectRow(rows[2], v));
}

struct BfMotionOutput {
    float3 current : TEXCOORD0;
    float3 previous : TEXCOORD1;
    float4 clip : SV_Position;
};


// spc_globalparameters +48。没有世界覆盖时保留当前材质绑定的集合初值。
float3 bfGlobalTint(uint3 base) {
    return asfloat(globalTint.w != 0 ? globalTint.xyz : base);
}
