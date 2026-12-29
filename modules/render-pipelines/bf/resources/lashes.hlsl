// 1479d58c、a3ef076b。两种技术的前 76 字节相同，透明末项来自与深度共享的参数。
[[vk::binding(0, 1)]] cbuffer BfLashes {
    uint4 surface_words[5];
    uint coverage_word;
    uint lod_word;
    float3 base_tint;
    float3 tip_tint;
    float gloss;
    float primary_level;
    float metal;
    uint draw_flags;
};
[[vk::binding(1, 1)]] Texture2D<float4> lashDirection;
[[vk::binding(2, 1)]] SamplerState lashSampler;
[[vk::binding(3, 1)]] Texture2D<float4> lashMask;

#ifdef BF_PRE_SKIN
// 6238 的 d4604941 和 78e98573 共用预蒙皮位置与方向，LOD 已单独打包至 lod_word。
BfEyeVertex rigidLashVertex(BfVertex input) {
    return preSkinEyeInput(preSkinVertex(input,68,0,false));
}
BfEyeVertex rigidLashForwardVertex(BfVertex input) {
    return rigidLashVertex(input);
}
#else
BfEyeVertex lashVertex(BfVertex input) {
    if ((draw_flags & 0x100) != 0) {
        return bfCardVertex(input);
    }
    return bfEyeVertex(input, 68, 0);
}

BfEyeVertex lashForwardVertex(BfVertex input) {
    return lashVertex(input);
}

#endif

struct BfLashDepth {
    float2 uv : TEXCOORD0;
    float4 clip : SV_Position;
};

#ifdef BF_PRE_SKIN
BfLashDepth rigidLashDepth(BfVertex input) {
#else
BfLashDepth lashDepth(BfVertex input) {
#endif
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    BfLashDepth o;
#ifdef BF_PRE_SKIN
    o.clip = preSkinDepth(input);
#else
    o.clip = eyeDepth(input);
#endif
    o.uv = asfloat(streams.Load2(bfStreamOffset(bfInstanceAddress(index), 5) + input.vertex * 8));
    return o;
}

// 90b35749 %9..15。相机与阴影使用同一张覆盖图和同一个阈值。
void lashCoverage(BfLashDepth input) {
    clip(lashMask.SampleBias(lashSampler, input.uv, mipBias).a * asfloat(coverage_word) - 0.5);
}

struct BfLash {
    float3 normal;
    float3 strand;
    float3 color;
    float ao;
    float opacity;
};

BfLash bfLash(BfEyeVertex v) {
    float4 texel = lashMask.SampleBias(lashSampler, v.uv.xy, mipBias);
    float4 d = asfloat(surface_words[3]);
    float3 e = asfloat(surface_words[4].xyz);
    float3 u = float3(v.rowX.x, v.rowY.x, v.rowZ.x);
    float3 b = float3(v.rowX.y, v.rowY.y, v.rowZ.y);
    BfLash o;
    o.normal = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));
    o.color = saturate(lerp(asfloat(surface_words[0].xyz), asfloat(surface_words[1].xyz), texel.g));
    o.ao = saturate(1 + d.z * (texel.g - 1));
    o.opacity = saturate(texel.a * asfloat(coverage_word));
    if (asint(lod_word) < 2) {
        if (surface_words[3].w != 0 && texel.b >= 1 - d.y) {
            o.color = saturate(asfloat(surface_words[2].xyz));
        }
        float2 tilt = lashDirection.SampleBias(lashSampler, v.uv.xy, mipBias).rg - 0.5;
        float angle = texel.r * 12.56637061;
        o.strand = normalize(sin(angle) * u + cos(angle) * b + o.normal * (dot(tilt, e.xz) + e.y));
    } else {
        o.strand = -normalize(b);
    }
    return o;
}

BfFaceTargets lashGBuffer(BfEyeVertex v) {
    BfLash a = bfLash(v);
    BfFaceTargets result = bfFaceSurface(a.normal, saturate(asfloat(surface_words[1].w)), a.color, a.ao,
        normalize(eye - v.world), float3(0, saturate(asfloat(surface_words[3].x)), saturate(asfloat(surface_words[2].w))),
        a.strand, 0, 0, 255);
    result.attributes.a = 247.0 / 255;
    uint axis;
    float2 p = bfProjectNormal(a.strand, axis);
    uint2 q = uint2(round(saturate(0.707106769 * p + 0.5) * 4095));
    uint word = q.x | (q.y << 12);
    result.secondary = uint4(26112, 2 * axis + uint(a.strand[axis] < 0), (word >> 16) | 65280, word & 65535);
    return result;
}

float4 lashForward(BfEyeVertex v) : SV_Target {
    BfLash a = bfLash(v);
    float level = saturate(asfloat(surface_words[2].w));
    float m = saturate(asfloat(surface_words[3].x));
    float3 f0 = lerp(0.16 * level * level, a.color, m);
    float roughness = 1 - saturate(asfloat(surface_words[1].w));
    float3 rgb;
    if (materialView != 0) {
        rgb = bfTransparentDisplay(a.color, a.normal, roughness, f0);
    } else {
        rgb = bfLashSun(a.normal, a.strand, normalize(eye - v.world), a.color * (1 - m), f0,
                        roughness, bfForwardVisibility(v.world)).direct;
        rgb += bfFiberLocal(7, v.world - punctualEye, a.normal, a.strand, normalize(eye - v.world),
                            roughness, a.color * (1 - m), f0, 0);
    }
    return float4(rgb * a.opacity, a.opacity);
}
