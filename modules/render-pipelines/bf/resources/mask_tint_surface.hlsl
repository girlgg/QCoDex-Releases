struct BfMaskTintParams {
#ifdef BF_COMPACT_TINT
    uint4 surface_words[4];
#else
    uint4 surface_words[10];
#endif
    uint4 collection_words[33];
    uint layer_program;
    float3 tint_color;
    uint tint_enabled;
    uint draw_flags;
#ifdef BF_GROUND_TINT
    float4 ground_page;
#endif
};
[[vk::binding(0, 1)]] ConstantBuffer<BfMaskTintParams> params;
[[vk::binding(1, 1)]] Texture2D<float4> tintMask;
[[vk::binding(2, 1)]] SamplerState surfaceSampler;
[[vk::binding(3, 1)]] Texture2D<float4> normalMap;
[[vk::binding(5, 1)]] Texture2D<float4> colorMap;

// d6a46ebc %38..82、%376..438。在 +68 与 +76 均为零时 t80、t81 不影响输出。
BfGBuffer maskTintGBuffer(BfTintVertex input) {
#ifdef BF_COMPACT_TINT
    const uint start = 0;
#else
    const uint start = 2;
#endif
    float4 base = colorMap.SampleBias(surfaceSampler, input.uv, mipBias);
    float4 packed = normalMap.SampleBias(surfaceSampler, input.uv, mipBias);
    if (params.surface_words[start + 2].x != 0) {
        float4 controls = asfloat(params.surface_words[start + 1]);
        float2 uv = (1 - controls.y) * input.world.xz;
        float mask = tintMask.SampleBias(surfaceSampler, uv, mipBias).r;
        float amount = saturate((1 + controls.w) * (mask - 0.5) + 0.5);
        base = lerp(base, float4(asfloat(params.surface_words[start + 0].xyz), controls.z * base.a), amount);
    }
#ifdef BF_GROUND_TINT
#ifdef BF_COMPACT_TINT
    float3 atlasUV = bfGroundUV(input.originXZ * params.ground_page.x + 0.5);
#else
    float3 atlasUV = bfGroundUV(input.world.xz * params.ground_page.x + 0.5);
#endif
    bool tintFromGround = params.surface_words[start + 2].w != 0;
    if (tintFromGround) {
        float3 ground = groundColor.SampleLevel(groundSampler, atlasUV, 0).rgb;
        base.rgb = lerp(base.rgb, base.rgb * 2 * ground, asfloat(params.surface_words[start + 3].x));
    }
    if (params.surface_words[start + 2].y != 0) {
        float smoothness = groundSurface.SampleLevel(groundSampler, atlasUV, 0).w;
        base.a = clamp(base.a + asfloat(params.surface_words[start + 2].z) * smoothness, 0, 0.9);
    }
#endif
    float3x3 basis = float3x3(input.rowX, input.rowY, input.rowZ);
    float3 mapped = mul(basis, bfProjectedNormal(packed.xy));
    float coefficient = 0.5;
#ifndef BF_COMPACT_TINT
    float mask = 0;
    float3 axis = normalize(float3(input.rowX.z, input.rowY.z, input.rowZ.z));
    float4 c5 = asfloat(params.surface_words[5]);
    float4 c6 = asfloat(params.surface_words[6]);
    float4 c7 = asfloat(params.surface_words[7]);
    float4 c8 = asfloat(params.surface_words[8]);
    bfApplySurfaceLayer(asfloat(params.surface_words[0]), asfloat(params.surface_words[1]), float2(0, c5.z),
        float4(c5.w, c6.xyz), float4(c6.w, c7.xyz), float4(c7.w, c8.xyz), float4(c8.w, asfloat(params.surface_words[9].xyz)),
        params.collection_words, surfaceSampler, input.world, input.world.y - input.originY, input.fourth,
        axis, 0, 0, base.rgb, base.a, coefficient, mask, mapped);
#endif
    float3 layerColor = base.rgb;
    bfHeightFactors(params.collection_words[0], params.collection_words[1], params.surface_words[start + 3].y != 0,
        input.world.y, 0, base.rgb, coefficient, base.a);
#ifdef BF_GROUND_TINT
    if (tintFromGround) {
        base.rgb = layerColor;
    }
#endif
    float3 view = normalize(eye - input.world);
    if (dot(mapped, view) <= 0) {
        mapped = reflect(mapped, view);
    }
    float a = params.surface_words[start + 1].x != 0 ? saturate(packed.z) : 1;
    // 5d2da391 固定写 RT4.zw = (255,0)，不读取 t33.w 与 cb1+44。
    float b = (params.layer_program & 32) == 0 && params.surface_words[start].w != 0 ? saturate(packed.w) : 1;
    base.w = saturate(base.w);
    return bfProjectedOutput(mapped, view, base, coefficient, 0, a, b);
}
