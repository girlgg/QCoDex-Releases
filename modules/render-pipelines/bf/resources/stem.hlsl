struct BfStemParams {
#ifdef BF_GROUND_STEM
    uint4 surface_words[4];
#else
    uint4 surface_words[3];
#endif
    uint4 collection_words[33];
    float3 stem_tint;
    float detail_weight;
    uint draw_flags;
#ifdef BF_VOLUME_STEM
    float volume_weight;
    uint volume_enabled;
#endif
    uint plant_layout;
#ifdef BF_GROUND_STEM
    float4 ground_page;
#endif
};
[[vk::binding(0, 1)]] ConstantBuffer<BfStemParams> params;
#ifndef BF_VOLUME_STEM
[[vk::binding(1, 1)]] Texture2DArray<float4> details;
[[vk::binding(3, 1)]] Texture2D<float4> normals;
[[vk::binding(5, 1)]] Texture2D<float4> colors;
#endif

#ifdef BF_PART_TRANSFORMS
BfLayeredVertex matrixWindStem(BfVertex input) {
    return bfLayeredVertex(input, true, 72, false, 8, true);
}

BfLayeredVertex matrixStem(BfVertex input) {
    return bfLayeredVertex(input, true, 68, false, 8, true);
}
#endif

BfLayeredVertex partStem(BfVertex input) {
    return bfLayeredVertex(input, true, 72, false, 8);
}

BfLayeredVertex staticStem(BfVertex input) {
    return bfLayeredVertex(input, false, 68, false);
}

// 696e8532 %26、%30 从第八个流取部件号，实例步长 68。
BfLayeredVertex rigidStem(BfVertex input) {
    return bfLayeredVertex(input, true, 68, false, 8);
}

BfLayeredVertex stemVertex(BfVertex input) {
    return bfLayeredVertex(input, false, 72, false);
}

[[vk::binding(2, 1)]] SamplerState surfaceSampler;

// 9a29d471 %24..253。细节层只对局部 XY 做加法，Z 使用未叠加的基础法线。
BfGBuffer stemGBuffer(BfLayeredVertex input) {
    float4 tint = asfloat(params.surface_words[0]);
    float4 scale = asfloat(params.surface_words[1]);
#ifdef BF_GROUND_STEM
    tint.w = asfloat(params.surface_words[2].w);
    uint4 flags = params.surface_words[3];
#else
    uint4 flags = params.surface_words[2];
#endif
    float4 base = colors.SampleBias(surfaceSampler, input.uv.xy * scale.zw, mipBias);
    float4 detail = details.SampleBias(surfaceSampler, float3(input.uv.xy * scale.xy, asint(flags.x)), mipBias);
    float4 packed = normals.SampleBias(surfaceSampler, input.uv.xy * scale.zw, mipBias);
    float4 value = lerp(base, base * 2 * detail.w, tint.w);
    float3 color = value.xyz * 2 * tint.xyz;
    float scalar = value.w;
    float unused = 0;
#ifdef BF_VOLUME_STEM
    // c898bbac %193..235。在高度影响之前叠加世界空间体纹理。
    if (flags.w != 0) {
        float y = normalize(float3(input.rowX.z, input.rowY.z, input.rowZ.z)).y;
        float low = volumeMap.SampleBias(surfaceSampler, input.world * 0.3, mipBias).x;
        float high = volumeMap.SampleBias(surfaceSampler, input.world * 4, mipBias).w;
        float ratio = (y - 0.3 + low - high) / max(0.7 - high, 0.01);
        color = lerp(color, bfGlobalTint(params.collection_words[3].xyz), saturate(asfloat(flags.z) * ratio));
    }
#endif
    bfHeightFactors(params.collection_words[0], params.collection_words[1], flags.y != 0, input.world.y,
        0, color, unused, scalar);
    float ao = saturate(min(saturate(detail.z + 1 - saturate(tint.w)), packed.z));
    float3 local = bfProjectedNormal(packed.xy);
    local.xy += tint.w * (detail.xy * 2 - 1);
    float3 v = normalize(eye - input.world);
    float3 n = mul(float3x3(input.rowX, input.rowY, input.rowZ), local);
    n = normalize(dot(n, v) > 0 ? n : reflect(n, v));
    float exponent = exp2(-1 - 16 * (1 - scalar) * (1 - scalar));
    float factor = saturate(dot(normalize(n), v)) + ao;
    BfGBuffer result;
    result.primary = bfPackPrimary(n, scalar);
    result.color = float4(saturate(color), saturate(ao - 1 + exp2(log2(factor) * exponent)));
    result.attributes = float4(0, 0, 0.5, 240.0 / 255.0);
    result.radiance = float4(0, 0, 0, 1);
    result.auxiliary = uint4(bfPackOct24(n) | uint2(0, uint(ao * 255 + 0.5) << 8), 255, 0);
    return result;
}

#ifdef BF_GROUND_STEM
float4 bfStemControls() {
    return asfloat(uint4(params.surface_words[0].w, params.surface_words[2].xyz));
}

BfLayeredVertex groundStem(BfVertex input) {
    BfLayeredVertex result = bfLayeredVertex(input, true, 68, false, 8);
    BfRigidPosition p = bfRigidPosition(input, 8);
    float2 lift = bfStemLift(p, params.ground_page, bfStemControls());
    result.world = (bfTransform(p.rows, p.local) + float3(0, lift.y, 0)) * p.enabled;
    result.clip = bfStemClip(p, lift.x);
    return result;
}

// ede343b5 %392..521。两帧保留各自的矩阵，贴地偏移均从当前对象采样。
BfMotionOutput groundStemMotion(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 8);
    float2 lift = bfStemLift(p, params.ground_page, bfStemControls());
    float3x4 last = bfObject(bfTransformBase(p.address, true, frameTag));
    float3 offset = float3(0, lift.y, 0);
    float3 now = (bfTransform(p.rows, p.local) + offset) * p.enabled - eye;
    float3 prior = (bfTransform(last, p.local) + offset) * p.enabled - previousEye;
    BfMotionOutput result;
    result.clip = bfStemClip(p, lift.x);
    result.current = float3(bfProjectRow(clipX, now), bfProjectRow(clipY, now), bfProjectRow(clipW, now));
    result.previous = float3(bfProjectRow(previousX, prior), bfProjectRow(previousY, prior),
        bfProjectRow(previousW, prior));
    return result;
}
#endif
