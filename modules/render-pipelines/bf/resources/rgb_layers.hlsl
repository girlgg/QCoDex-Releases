struct BfRgbLayers {
    uint4 surface_words[15];
    float3 tint_color;
    uint draw_flags;
    float detail_color_weight;
    float detail_normal_weight;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfRgbLayers> params;
[[vk::binding(1, 1)]] Texture2DArray<float4> detailNormal;
[[vk::binding(2, 1)]] SamplerState surfaceSampler;
[[vk::binding(3, 1)]] Texture2DArray<float4> detailColor;
[[vk::binding(5, 1)]] Texture2D<float4> secondNormal;
[[vk::binding(7, 1)]] Texture2D<float4> secondColor;
[[vk::binding(9, 1)]] Texture2D<float4> layerMask;
[[vk::binding(11, 1)]] Texture2D<float4> normalMap;
[[vk::binding(13, 1)]] Texture2D<float4> colorMap;

float3 bfRgbOverlay(float3 a, float3 b) {
    return select(a < 0.5, 2 * a * b, 1 - 2 * (1 - a) * (1 - b));
}

// 122a9b59 %32..236。数组索引只取 0..3，后续分支仍以未裁剪的三位编码为准。
BfGBuffer rgbLayersGBuffer(BfTintVertex input) {
    float3 mask = layerMask.SampleBias(surfaceSampler, input.uv, mipBias).rgb;
    int3 bits = int3(round(mask));
    int code = bits.x + 2 * bits.y + 4 * bits.z;
    float4 scales = asfloat(params.surface_words[7]);
    float3 coord = float3(scales.xy * input.uv, clamp(code, 0, 3));
    float4 base = colorMap.SampleBias(surfaceSampler, input.uv, mipBias);
    float4 packed = normalMap.SampleBias(surfaceSampler, input.uv, mipBias);
    float4 detail = detailColor.SampleBias(surfaceSampler, coord, mipBias);
    float3 bumps = detailNormal.SampleBias(surfaceSampler, coord, mipBias).xyz;
    float4 alt = secondColor.SampleBias(surfaceSampler, scales.zw * input.uv, mipBias);
    float3 altNormal = secondNormal.SampleBias(surfaceSampler, scales.zw * input.uv, mipBias).xyz;
    float4 weights = asfloat(params.surface_words[10]);
    float4 factors = asfloat(params.surface_words[11]);
    float4 accent = asfloat(params.surface_words[12]);
    uint mode = params.surface_words[11].y;
    float3 color = bfRgbOverlay(base.rgb, asfloat(params.surface_words[6].rgb));
    if (mode == 3) {
        color = lerp(detail.rgb, bfRgbOverlay(detail.rgb, color), weights.y * saturate(weights.y));
    } else if (mode != 1) {
        color = lerp(color, bfRgbOverlay(color, detail.rgb), weights.y);
    }

    float3 original = bfProjectedNormal(packed.xy);
    original.xy *= asfloat(params.surface_words[13].w);
    if (any(original != 0)) {
        original = normalize(original);
    }
    float3 local = original;
    float2 offset = (bumps.xy * 2 - 1) * factors.x;
    local.xy += offset;
    float3x3 basis = float3x3(input.rowX, input.rowY, input.rowZ);
    float3 view = normalize(eye - input.world);
    float angle = pow(1 - saturate(dot(mul(view, basis), local)), accent.x);
    float grazing = saturate((min(code == 2 ? 1.0 : 0.0, angle) - 0.1) * 1.25000012);
    float source = params.surface_words[14].x != 0 ? base.b : base.a;
    float scalar = bfProjectedCurve(asfloat(params.surface_words[2]), source);
    float ao = bfProjectedCurve(asfloat(params.surface_words[1]), packed.z);
    float a = lerp(ao, ao * bumps.z, weights.w);
    float delta = weights.x * (bfRgbOverlay(scalar.xxx, detail.www).x - scalar);
    bool enabled = params.surface_words[10].z != 0;
    if (mode == 1) {
        scalar *= enabled ? a : 1;
    } else if (mode == 3) {
        scalar += saturate(weights.x) * delta;
    } else {
        scalar = mode != 2 && enabled ? 0 : scalar + delta;
    }
    if (params.surface_words[4].w != 0) {
        color = lerp(color, color * 2 * asfloat(params.surface_words[4].xyz), grazing * grazing);
        scalar = lerp(scalar, saturate(factors.w + scalar), grazing);
    }

    // %420..564。第二组颜色、平面法线及独立色块各有开关。
    if (params.surface_words[8].x != 0 && code == 4) {
        color = alt.rgb;
        local.xy += altNormal.xy * 2 - 1 - offset;
        scalar = alt.w;
        a = altNormal.z * ao;
    }
    bool flatLayer = code == 6 || (params.surface_words[8].y == 0 && code == 7);
    if (params.surface_words[6].w != 0 && flatLayer) {
        color = asfloat(params.surface_words[3].xyz);
        local = float3(0, 0, 1);
        scalar = factors.z;
        a = 1;
    }
    if (params.surface_words[5].w != 0 && code == 5) {
        color = lerp(color, asfloat(params.surface_words[5].xyz), asfloat(params.surface_words[13].x));
        local = lerp(local, float3(0, 0, 1), accent.w);
        scalar = accent.y;
        a = lerp(a, ao, accent.z);
    }

    // %565..676。t66 的变换第二行乘局部位置即世界 Y。
    float3 mapped = mul(basis, local);
    if (params.surface_words[3].w != 0 && !flatLayer && code != 5) {
        float3 unmodified = mul(basis, original);
        float2 slopes = saturate((float2(unmodified.y, mapped.y) - asfloat(params.surface_words[8].zw)) * 3.33333325);
        float4 heights = asfloat(params.surface_words[9]);
        float2 ramp = saturate((input.world.y - heights.xz) / (heights.yw - heights.xz));
        float amount = saturate((ramp.x * lerp(slopes.y, max(slopes.x, slopes.y), ramp.y) - 0.4) * 10.000001);
        color = lerp(color, 0.8796224.xxx, amount);
        mapped = lerp(mapped, unmodified, amount);
        scalar = lerp(scalar, 0.2, amount);
        a = lerp(a, ao, amount);
    }
    if (dot(mapped, view) <= 0) {
        mapped = reflect(mapped, view);
    }
    if (params.surface_words[13].z != 0) {
        color = mask;
    }
    float b = 1;
    if (params.surface_words[13].y != 0) {
        float3 axis = normalize(float3(input.rowX.z, input.rowY.z, input.rowZ.z));
        b = lerp(bfProjectedCurve(asfloat(params.surface_words[0]), a), 1, pow(1 - saturate(dot(view, axis)), 10));
    }
    return bfProjectedOutput(mapped, view, float4(color, saturate(scalar)), 0.5, 0, saturate(a), saturate(b));
}
