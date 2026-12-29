// 27309814。首轮按 8×8 类别列表调度，次轮按 06435f14 / 1c117299 的分类与目标合成。
Texture2D<float4> originalLight : register(t0);
Texture2D<float4> firstLight : register(t1);
Texture2D<float> depthImage : register(t2);
Texture2D<float4> classification : register(t3);
Texture2D<uint4> auxiliary : register(t4);
Texture2D<float4> baseColor : register(t9);
StructuredBuffer<uint> tiles : register(t5);
cbuffer Projection : register(b6) {
    float4 inverseW : packoffset(c3);
};
cbuffer Camera : register(b7) {
    float4 clipY : packoffset(c89);
    float4 clipW : packoffset(c91);
};
cbuffer Profiles : register(b8) {
    uint gridBase : packoffset(c0.x);
    uint category : packoffset(c0.z);
    uint enabled : packoffset(c17.z);
    float maximumRadius : packoffset(c17.w);
    float4 profile[8] : packoffset(c18);
    float4 support[2] : packoffset(c26);
};
// 光栅首轮 5e8ac272 %267..271 同时输出输入原色，第二轮 %114..117 从此附件回注。
[[vk::binding(11,0), vk::image_format("r11g11b10f")]] RWTexture2D<float4> packedFirst;
[[vk::binding(12,0), vk::image_format("r11g11b10f")]] RWTexture2D<float4> packedOriginal;

uint2 codes(int2 p) {
    return uint2(classification.Load(int3(p, 0)).xw * 255 + 0.5);
}
float viewDepth(int2 p, float scale) {
    return rcp((depthImage.Load(int3(p, 0)) * inverseW.z + inverseW.w) * scale);
}

float3 scatter(uint2 p, uint2 code, uint width, uint height, float3 original, bool vertical) {
    uint j = code.x >> 5;
    float3 value = vertical ? firstLight.Load(int3(p, 0)).rgb : original;
    // 84cbd6a、84cc109 的默认阈值与半核，626895c 的全宽采样。
    const float threshold = 3;
    const uint h = 8;
    float scale = length(clipW.xyz);
    if ((enabled & (1u << j)) && scale > 0) {
        float z = viewDepth(p, scale);
        float projection = length(clipY.xyz) / scale;
        float rho = (float(code.x & 31) / 31) * support[j >> 2][j & 3];
        float radius = 0.5 * height * projection * rho / z;
        if (radius > threshold) {
            float limit = 2 * maximumRadius * projection * height / threshold + maximumRadius;
            float4 v = profile[j];
            float angle = 0.8 * frac(0.512345672 * p.x + 0.71234566 * p.y);
            float s, c;
            sincos(angle, s, c);
            float2 axis = vertical ? float2(0,1) : float2(1,0);
            float3 sum = vertical ? value + (v.w - 1) * original : value;
            float3 weights = (vertical ? v.w : 1) + 0.00000095367431640625;
            [loop]
            for (uint i = 1; i <= h; ++i) {
                float t = float(i) / h;
                float sine = (i & 1) ? s : -s;
                float2 tilted = vertical ? float2(-sine, c) : float2(c, sine);
                float2 dir = i < (h >> 1) ? lerp(tilted, axis, saturate(0.005 * radius - 0.5)) : axis;
                [unroll]
                for (int signIndex = 1; signIndex >= -1; signIndex -= 2) {
                    int2 q = int2(float2(p) + 0.5 + signIndex * dir * (t * radius));
                    if (any(q < 0) || any(q >= int2(width, height))) {
                        continue;
                    }
                    uint2 other = codes(q);
                    if ((other.y & 11) != 2 || (other.x >> 5) != j) {
                        continue;
                    }
                    float neighbor = viewDepth(q, scale);
                    if (neighbor < limit) {
                        float delta = (neighbor - z) * rcp(rho);
                        float3 w = exp2(v.xyz * (t * t + delta * delta));
                        float3 color = vertical ? firstLight.Load(int3(q, 0)).rgb : originalLight.Load(int3(q, 0)).rgb;
                        sum += w * color;
                        weights += w;
                    }
                }
            }
            value = sum / weights;
        }
    }
    return value;
}

[numthreads(8,8,1)]
void scatterFirst(uint3 group : SV_GroupID, uint3 lane : SV_GroupThreadID) {
    uint packed = tiles[gridBase + group.x];
    uint2 p = uint2(packed >> 16, packed & 65535) * 8 + lane.xy;
    uint width, height;
    classification.GetDimensions(width, height);
    if (p.x >= width || p.y >= height) {
        return;
    }
    uint2 code = codes(p);
    if ((code.y & 15) != category) {
        return;
    }
    float3 original = originalLight.Load(int3(p, 0)).rgb;
    packedFirst[p] = float4(scatter(p, code, width, height, original, false), 0);
    packedOriginal[p] = float4(original, 0);
}

float4 scatterVertex(uint id : SV_VertexID) : SV_Position {
    return float4(id == 1 ? 3 : -1, id == 2 ? 3 : -1, 0, 1);
}

// PS %9..45。只有类别 2、6 进入混合，其他像素保留分块光照。
float4 scatterSecond(float4 position : SV_Position) : SV_Target0 {
    uint2 p = uint2(position.xy);
    uint2 code = codes(p);
    if ((code.y & 11) != 2) {
        discard;
    }
    uint width, height;
    classification.GetDimensions(width, height);
    float3 original = originalLight.Load(int3(p, 0)).rgb;
    float3 light = scatter(p, code, width, height, original, true);
    // %27..42、312..314。两类均乘线性底色，类别 6 另取 RT4.zw 拼接后的最高字节。
    uint2 zw = auxiliary.Load(int3(p, 0)).zw;
    float factor = (code.y & 15) == 6 ? 1 - (((zw.x << 16) | zw.y) >> 24) / 255.0 : 1;
    return float4(light * baseColor.Load(int3(p, 0)).rgb * factor, 0);
}

struct ScatterTargets {
    float4 lighting : SV_Target0;
    float4 contribution : SV_Target1;
};

ScatterTargets scatterSecondPair(float4 position : SV_Position) {
    ScatterTargets result;
    result.lighting = scatterSecond(position);
    result.contribution = result.lighting;
    return result;
}
