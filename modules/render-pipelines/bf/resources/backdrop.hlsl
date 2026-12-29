// 27309814，49af215d / 6afe0b57。两个法线数组与行调色板共用一套顶点选择量。
struct BfBackdrop {
    uint4 surface_words[13];
    uint4 lighting_words[5];
    uint draw_flags;
    float2 array_uv_scale;
    uint window_emission;
    float array_mip_bias;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfBackdrop> params;
[[vk::binding(1, 1)]] Texture2D<float4> paletteMap;
[[vk::binding(2, 1)]] SamplerState paletteSampler;
[[vk::binding(3, 1)]] Texture2D<float4> noiseMap;
[[vk::binding(4, 1)]] SamplerState noiseSampler;
[[vk::binding(5, 1)]] Texture2DArray<float4> upperMap;
[[vk::binding(6, 1)]] SamplerState arraySampler;
[[vk::binding(7, 1)]] Texture2DArray<float4> lowerMap;

BfLayeredVertex staticBackdrop(BfVertex input, out float4 vertexColor : TEXCOORD9) {
    BfLayeredVertex v = bfLayeredVertex(input, false, 68, false);
    uint address = bfInstanceAddress(v.instanceIndex);
    uint rgba = streams.Load(bfStreamOffset(address, 9) + 4 * input.vertex);
    vertexColor = float4((rgba >> uint4(0, 8, 16, 24)) & 255) / 255.0;
    v.indices.x = streams.Load(bfStreamOffset(address, 15) + 4 * input.vertex) & 255;
    return v;
}

// %134..181 和 %279..327。偏移后直接生成三角波，色相不做环绕。
float3 bfBackdropShift(float3 rgb, float3 offset) {
    float4 p = rgb.g < rgb.b ? float4(rgb.bg, -1, 2.0 / 3.0) : float4(rgb.gb, 0, -1.0 / 3.0);
    float4 q = rgb.r < p.x ? float4(p.xyw, rgb.r) : float4(rgb.r, p.yzx);
    float delta = q.x - min(q.y, q.w);
    float hue = abs(q.z + (q.w - q.y) / (6 * delta + 1e-10)) + offset.x;
    float sat = delta / (q.x + 1e-10) + offset.y;
    float h = hue * 6;
    float3 ramp = saturate(float3(abs(h - 3) - 1, 2 - abs(h - 2), 2 - abs(h - 4)));
    return (1 + (ramp - 1) * sat) * (q.x + offset.z);
}

BfGBuffer backdropGBuffer(BfLayeredVertex v, float4 vertexColor : TEXCOORD9) {
    float4 grid = asfloat(params.surface_words[7]);
    float4 ranges = asfloat(params.surface_words[8]);
    float4 surface = asfloat(params.surface_words[9]);
    float4 controls = asfloat(params.surface_words[10]);
    float4 palette = asfloat(params.surface_words[11]);
    float bias = asfloat(params.surface_words[12].x);
    float2 uv = v.uv.xy * surface.xy;
    float upper = saturate(vertexColor.g * 100);
    float lower = 1 - upper;
    float column = (floor(lower * vertexColor.r * grid.z) + 0.5) / grid.z;
    float index = floor(column * asint(controls.z));
    float4 first = lowerMap.SampleBias(arraySampler, float3(uv, index), bias);
    int row = asint(params.surface_words[min(v.indices.x, 7u)].x);
    row = row >= 1 && row <= 3 ? row : 0;
    float y = row * (4 / grid.z) + 0.03;
    float code = first.a * 255;
    float primary = code > 5 && code < 120 ? 1 : 0;
    float secondary = code > 120 && code < 220 ? 1 : 0;
    float window = code > 230 && code < 256 ? 1 : 0;
    bool byVertex = asint(controls.w) != 0;

    // %84..238。两处调色板分别在 HSV 调制前后乘入。
    float x = saturate((primary * first.a - 0.0200000014) * 2.173913) + column + palette.y;
    float2 coord = byVertex ? float2(vertexColor.a, row * 0.25 + 0.09375) : float2(x, y + 0.0625);
    float3 tint = paletteMap.SampleBias(paletteSampler, coord, mipBias).rgb;
    float3 base = lerp(first.zzz, 2 * first.z * tint, primary);
    float3 dark = base * lerp(surface.z, 1, saturate(1 - vertexColor.b));
    float3 changed = bfBackdropShift(base, float3(0, -0.1, palette.z));
    float noise = noiseMap.SampleBias(noiseSampler, v.uv.xy * 0.2, mipBias).x;
    float amount = upper + vertexColor.b;
    float3 color = lerp(dark, changed, lower * amount * (1 - max(secondary, window)) * noise);
    x = saturate((secondary * first.a - 0.480000019) * 2.49999976) + column + palette.y;
    tint = paletteMap.SampleBias(paletteSampler, float2(x, y + 0.125), mipBias).rgb;
    color = lerp(color, 2 * color * tint, secondary * lower);

    // %239..359。第二组切片的 alpha 只调制颜色变化。
    index = floor(asint(surface.w) * vertexColor.g);
    float4 second = upperMap.SampleBias(arraySampler, float3(uv, index), bias);
    x = (floor(upper * vertexColor.r * grid.y) + 0.5) / grid.y + palette.y;
    coord = byVertex ? float2(vertexColor.a, row * 0.25 + 0.03125) : float2(x, y);
    float3 other = paletteMap.SampleBias(paletteSampler, coord, mipBias).rgb * second.z;
    float3 adjusted = bfBackdropShift(other, float3(-0.05, 0.2, palette.w));
    float w = 1 - vertexColor.b - lower;
    w *= w;
    float modulation = w < 0.5 ? 2 * w * noise : 1 - 2 * (1 - w) * (1 - noise);
    color = lerp(color, lerp(other, adjusted, modulation * upper * second.a), upper);

    // %360..424。世界坐标量化、按分区控制标量和视向响应。
    float3 cell = floor(v.world / controls.y);
    float random = frac(dot(cell, float3(4439.72021484375, 4375.2099609375, 457.16400146484375))) * window;
    bool emit = asint(palette.x) != 0;
    float2 start = clamp(ranges.zx, 0.0001, 1);
    float2 end = max(start, saturate(ranges.wy));
    float2 factors = lerp(start, end, color.rg * float2(1, 3));
    float scalar = lerp(factors.x, factors.y, upper);
    scalar = lerp(scalar, scalar * amount, 0.5);
    scalar = saturate(lerp(scalar, max(scalar, emit ? random : window * first.z), lower));
    float a = saturate(max(saturate(amount + 0.25), secondary) *
        saturate(2 * (0.25 + lerp(first.z, second.z, upper))));
    float3 normal = lerp(bfProjectedNormal(first.xy), bfProjectedNormal(second.xy), upper);
    normal.xy *= 3;
    float3 mapped = mul(float3x3(v.rowX, v.rowY, v.rowZ), normal);
    BfGBuffer result = bfProjectedOutput(mapped, normalize(eye - v.world), float4(color, scalar), 0.5, 0, a, 1);

    // %603..646。cb2[4].y 来自当前材质的参数集合。
    if (emit) {
        float3 light = paletteMap.SampleBias(paletteSampler, float2(palette.y + random, y + 0.1875), mipBias).rgb * 1000;
        float f = saturate((random - 1 + controls.x) / controls.x);
        result.radiance.rgb = light * light * (random * lower) * asfloat(params.lighting_words[4].y) *
            (f * f * (3 - 2 * f)) * characterLight.w;
    }
    return result;
}
