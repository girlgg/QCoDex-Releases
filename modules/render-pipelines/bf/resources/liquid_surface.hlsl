// 27309814，677f28cc 和 5ad7060c。绑定保留原始 cb1 六组字，编辑字段按来源重新准备。
struct BfLiquidParameters {
    uint4 surface_words[6];
    uint draw_flags;
    float4 ground_page;
    float3 transmission_tint;
    float smoothness;
    float3 surface_color;
    float normal_scale;
    float opacity_scale;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfLiquidParameters> params;
[[vk::binding(1, 1)]] Texture2D<float4> rippleMap;
[[vk::binding(2, 1)]] SamplerState liquidSampler;
[[vk::binding(3, 1)]] Texture2D<float4> waveMap;
[[vk::binding(5, 1)]] Texture2D<float4> heightIndirection;
[[vk::binding(7, 1)]] Texture2D<float> groundHeight;

float4 rigidLiquid(BfVertex input, out float3 world : TEXCOORD0) : SV_Position {
    BfRigidPosition p = bfRigidPosition(input, 10);
    world = p.world;
    return p.clip;
}

// %179..361。门限只影响水平分量，竖直分量仍使用完整波形。
float3 bfRipple(float4 texel, float clock, float strength, float limit, float threshold) {
    float cycle = clock + texel.a;
    float tick = floor(fmod(cycle * 0.01, 1) * 100);
    float gate = threshold > frac(tick * 0.137153849 + texel.a) ? 1 : 0;
    float t = frac(cycle);
    float r = clamp((texel.b - 1 + t) * strength * (20 - 5 * pow(t, 0.25)), 0, limit);
    float s = r / limit;
    float w = saturate((t - 0.01) * 3.448275566) * texel.b * (1 - saturate((t - 0.3) * 1.449275374))
        * saturate((s - 0.01) * 3.448275566) * (1 - saturate((s - 0.5) * 2.040816307))
        * sin(r * 3.141592741 - 3.141592741);
    return float3((texel.r * 2 - 1) * gate * w, 1 - w, (1 - texel.g * 2) * gate * w);
}

BfGlassSources liquidForward(float3 world : TEXCOORD0) {
    float4 tint = asfloat(params.surface_words[0]);
    float4 surface = asfloat(params.surface_words[1]);
    float4 speed = asfloat(params.surface_words[2]);
    float4 scale = asfloat(params.surface_words[3]);
    float2 uv = world.xz * scale.xy;
    float2 first = waveMap.SampleBias(liquidSampler, uv + float2(0.004, 0.008) * renderTimeX * speed.zw, mipBias).xy;
    float2 second = waveMap.SampleBias(liquidSampler, uv * 0.4 - float2(0.014, 0.028) * renderTimeX * speed.zw, mipBias).xy;
    float3 projected = bfProjectedNormal(first - 0.5 + second);
    float3 n = float3(projected.x * surface.w, projected.z, -projected.y * surface.w);
    if (params.surface_words[3].z != 0) {
        float4 rain = asfloat(params.surface_words[4]);
        float2 a = world.xz * rain.y + speed.xy * phase * rain.z;
        float2 b = (world.xz + float2(0.4848479927, 0.6165480018)) * (1.25 * rain.y)
            - 0.7 * phase * speed.xy * (1.3 * rain.z);
        float3 q = bfRipple(rippleMap.SampleBias(liquidSampler, a, mipBias), phase * rain.z, 1.5, rain.w, rain.x)
            + 0.9 * bfRipple(rippleMap.SampleBias(liquidSampler, b, mipBias), phase * (1.3 * rain.z), 1.2, 0.8 * rain.w, rain.x);
        n += float3(q.x, 0.5 * q.y - 0.01, q.z) * scale.w;
        n.y += 0.01;
    }
    float3 view = normalize(eye - world);
    if (dot(n, view) <= 0) {
        n = reflect(n, view);
    }
    // %5836..5943。此处直接比较世界 Y，未使用贴地混合的偏移与距离衰减。
    float2 p = world.xz * params.ground_page.x + 0.5;
    int2 cell = int2(floor(p * 256)) & 255;
    float4 entry = heightIndirection.Load(int3(cell, 0));
    if (entry.a == 0) {
        discard;
    }
    float height = bfHeightSample(groundHeight, p, entry) * params.ground_page.y;
    float opacity = saturate(asfloat(params.surface_words[5].x) * saturate(2 * (world.y - height)));
    return bfGlassOutput(world, normalize(n), view, saturate(surface.rgb), 0.35, 0, saturate(tint.a), opacity,
        saturate(tint.rgb), 0);
}
