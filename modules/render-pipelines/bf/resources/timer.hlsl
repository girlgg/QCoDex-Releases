// c54d92bd、35524dd2。保留 set0 的 11 行，set2 的四个计时输入按 +0、+4、+76、+80 排列。
struct BfTimer {
    uint4 surface_words[11];
    uint4 collection_words[33];
    uint4 timer_words;
    float grid_scale;
    float grid_intensity;
    uint draw_flags;
};
[[vk::binding(0,1)]] ConstantBuffer<BfTimer> timer;
[[vk::binding(1,1)]] Texture2D<float4> digits;
[[vk::binding(2,1)]] SamplerState surfaceSampler;
[[vk::binding(3,1)]] Texture2D<float4> separator;
[[vk::binding(4,1)]] SamplerState separatorSampler;
[[vk::binding(5,1)]] Texture2D<float4> backgroundMap;
[[vk::binding(7,1)]] Texture2D<float4> gridMap;
[[vk::binding(9,1)]] Texture2D<float4> heightCurveMap;
[[vk::binding(11,1)]] Texture2D<float4> weightMap;
[[vk::binding(13,1)]] Texture2D<float4> localSurfaceMap;

BfLayeredVertex timerVertex(BfVertex input) {
    BfLayeredVertex v = bfLayeredVertex(input, true, 68, false);
    uint address = bfInstanceAddress(v.instanceIndex);
    v.uv.zw = bfHalf2(streams.Load(bfStreamOffset(address, 7) + input.vertex * 4));
    v.origin.y = transforms[bfTransformBase(address, false, 0) + 2].w;
    return v;
}

float timerCell(float2 p) {
    return all(p > 0) && all(p < 1) ? 1 : 0;
}

// %50..215。十位和个位共用十列图集，导数取原始 UV。
float timerPair(float2 p, float2 value, float2 dx, float2 dy, out float weight) {
    float2 u = p.x - float2(3, 2);
    float2 cells = float2(timerCell(float2(u.x, p.y)), timerCell(float2(u.y, p.y)));
    float2 atlas = float2(dot(cells, u + floor(floor(value) + 0.1)) * 0.1, (cells.x + cells.y) * p.y);
    float2 inset = float2(timerCell((float2(u.x, p.y) - 0.05) / 0.9),
        timerCell((float2(u.y, p.y) - 0.05) / 0.9));
    weight = max(inset.x, inset.y) + inset.x + inset.y;
    return digits.SampleGrad(surfaceSampler, atlas, dx, dy).x;
}

float timerSignal(float2 uv, float time, float2 dx, float2 dy) {
    float3 size = asfloat(timer.surface_words[3].xyz);
    float2 local = uv - asfloat(timer.surface_words[4].xy);
    float2 start = local + float2(2 * size.x, 0);
    float2 inverse = rcp(max(size.xy, 1e-5));
    float stepSize = size.z * 0.5 + size.x * 2;
    float minutes = time / 60;
    float hundredths = abs(round(time * 100));
    float3 weights;
    float total = timerPair(start * inverse, floor(minutes) * float2(1, 0.1), dx, dy, weights.x);
    total += timerPair((start - float2(stepSize, 0)) * inverse, frac(minutes) * float2(60, 6), dx, dy, weights.y);
    total += timerPair((start - float2(2 * stepSize, 0)) * inverse, hundredths * float2(1, 0.1), dx, dy, weights.z);
    float2 mark = float2((start.x - 1.5 * stepSize) * 2 * inverse.x - 0.5, start.y * inverse.y);
    total += separator.SampleBias(separatorSampler, mark, mipBias).x;
    mark.x = (start.x - 2.5 * stepSize) * 2 * inverse.x - 0.5;
    total += separator.SampleBias(separatorSampler, mark, mipBias).x;
    total *= weights.x + weights.y + weights.z;
    if (timer.surface_words[5].z != 0) {
        float2 p = local / max(asfloat(timer.surface_words[5].xy), 1e-4);
        float progress = saturate(asfloat(timer.timer_words.z));
        total = lerp(total, p.x <= progress ? timerCell(p) : 0, ceil(progress));
    }
    return total;
}
