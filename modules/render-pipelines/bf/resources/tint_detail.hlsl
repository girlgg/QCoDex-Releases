// 2c84c45c。UV1 与 UV3 分别来自流 5、7，实例首字选择原始对象变换。
BfLayeredVertex staticDetail(BfVertex input) {
    BfLayeredVertex v = bfDetailVertex(input, false, true);
#ifdef BF_GROUND_TINT_DETAIL
    // 2c84c45c %71、77、83 输出变换三行的平移分量。
    float3x4 rows = bfObject(bfTransformBase(bfInstanceAddress(v.instanceIndex), false, 0));
    v.origin.xz = float2(rows[0].w, rows[2].w);
#endif
    return v;
}

struct BfTintDetailParameters {
    uint4 surface_words[11];
    uint4 collection_words[33];
    uint layer_program;
    float3 tint_color;
    uint tint_enabled;
    float detail_weight;
    float volume_normal_strength;
    uint volume_enabled;
    uint draw_flags;
#ifdef BF_GROUND_TINT_DETAIL
    float ground_color_weight;
    float4 ground_page;
#endif
};
[[vk::binding(0, 1)]] ConstantBuffer<BfTintDetailParameters> params;
[[vk::binding(1, 1)]] Texture2D<float4> detailMask;
[[vk::binding(2, 1)]] SamplerState surfaceSampler;
[[vk::binding(3, 1)]] Texture2D<float4> detailNormal;
[[vk::binding(5, 1)]] Texture2D<float4> detailColor;
[[vk::binding(7, 1)]] Texture2D<float4> tintMask;
[[vk::binding(9, 1)]] Texture2D<float4> baseNormal;
[[vk::binding(11, 1)]] Texture2D<float4> baseColor;

// 3d2c0de4。+84、+92 均为零时，地表页不影响五个输出。
BfGBuffer detailGBuffer(BfLayeredVertex v) {
    float4 base = baseColor.SampleBias(surfaceSampler, v.uv.xy, mipBias);
    float4 tint = asfloat(params.surface_words[4]);
    if (params.surface_words[5].x != 0) {
        float mask = tintMask.SampleBias(surfaceSampler, v.world.xz * (1 - tint.y), mipBias).x;
        float amount = saturate((1 + tint.w) * (mask - 0.5) + 0.5);
        base = lerp(base, float4(asfloat(params.surface_words[2].xyz), tint.z * base.w), amount);
    }
    // %92..144 只给细节颜色和法线缩放坐标。遮罩及 %566..569 的导数保留原始 UV。
    float scale = 1;
    if (params.surface_words[4].x != 0) {
        float3x4 object = bfObject(bfTransformBase(bfInstanceAddress(v.instanceIndex), false, 0));
        scale = length(float3(object[0].x, object[1].x, object[2].x));
    }
    float4 controls = asfloat(params.surface_words[3]);
    float2 uv = v.uv.zw * scale * controls.xy;
    float4 color = detailColor.SampleBias(surfaceSampler, uv, mipBias);
    float weight = controls.w * detailMask.SampleBias(surfaceSampler, v.uv.zw, mipBias).x;
    base.rgb = lerp(base.rgb, bfDetailOverlay(base.rgb, color.rgb), weight);
    base.w = lerp(base.w, 2 * base.w * color.w, weight);
#ifdef BF_GROUND_TINT_DETAIL
    // %201..204 取实例原点。%423、430、449、456 对 t80 都只取 R。
    float3 groundUV = bfGroundUV(v.origin.xz * params.ground_page.x + 0.5);
    bool tintFromGround = params.surface_words[5].w != 0;
    if (tintFromGround) {
        float3 ground = groundColor.SampleLevel(groundSampler, groundUV, 0).rgb;
        base.rgb = lerp(base.rgb, 2 * base.rgb * ground, asfloat(params.surface_words[6].x));
    }
    if (params.surface_words[5].y != 0) {
        float value = groundSurface.SampleLevel(groundSampler, groundUV, 0).r;
        base.a = clamp(base.a + asfloat(params.surface_words[5].z) * value, 0, 0.9);
    }
#endif
    float4 micro = detailNormal.SampleBias(surfaceSampler, uv, mipBias);
    float4 packed = baseNormal.SampleBias(surfaceSampler, v.uv.xy, mipBias);
    float3x3 basis = float3x3(v.rowX, v.rowY, v.rowZ);
    float3 mapped = bfThirdNormal(v.world, v.uv.zw, mul(basis, bfProjectedNormal(packed.xy)),
        bfProjectedNormal((micro.xy - 0.5) * weight + 0.5));
    float2 channels = lerp(packed.zw, packed.zw * micro.zw, weight);
    float coefficient = 0.5;
    // %644..905。遮罩曲线固定在 1 求值，附加法线以几何基第三列为轴。
    float mask = 0;
    float4 c6 = asfloat(params.surface_words[6]);
    float4 c7 = asfloat(params.surface_words[7]);
    float4 c8 = asfloat(params.surface_words[8]);
    float4 c9 = asfloat(params.surface_words[9]);
    float3 axis = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));
    bfApplySurfaceLayer(asfloat(params.surface_words[0]), asfloat(params.surface_words[1]), float2(0, c6.z),
        float4(c6.w, c7.xyz), float4(c7.w, c8.xyz), float4(c8.w, c9.xyz), float4(c9.w, asfloat(params.surface_words[10].xyz)),
        params.collection_words, surfaceSampler, v.world, v.world.y - v.origin.y, v.overlayUV, axis, 0, 0,
        base.rgb, base.a, coefficient, mask, mapped);
#ifdef BF_GROUND_TINT_DETAIL
    float3 layerColor = base.rgb;
#endif
    bfHeightFactors(params.collection_words[0], params.collection_words[1], params.surface_words[6].y != 0,
        v.world.y, 0, base.rgb, coefficient, base.a);
#ifdef BF_GROUND_TINT_DETAIL
    // %999..1023 仅在未采纳地表颜色时应用高度染色。
    if (tintFromGround) {
        base.rgb = layerColor;
    }
#endif
    float3 view = normalize(eye - v.world);
    if (dot(mapped, view) <= 0) {
        mapped = reflect(mapped, view);
    }
    float a = params.surface_words[3].z != 0 ? saturate(channels.x) : 1;
    float b = params.surface_words[2].w != 0 ? saturate(channels.y) : 1;
    return bfProjectedOutput(mapped, view, base, coefficient, 0, a, b);
}
