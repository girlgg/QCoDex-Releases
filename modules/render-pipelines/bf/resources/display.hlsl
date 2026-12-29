// 27309814，cdb2b4d1 / 77b1b25c。set1.t1 图集单独绑定，set0 的纹理维持原生槽序。
struct BfDisplayParams {
#ifdef BF_COMPACT_DISPLAY
    uint4 surface_words[12];
#else
    uint4 surface_words[18];
#endif
    uint4 fixture_source[2];
    uint draw_flags;
    float atlas_rate;
    float masked_rate;
    uint static_surface;
};
[[vk::binding(0,1)]] ConstantBuffer<BfDisplayParams> display;
[[vk::binding(1,1)]] Texture2D<float4> displayAtlas;
[[vk::binding(2,1)]] SamplerState displaySampler;
[[vk::binding(5,1)]] Texture2D<float4> displayNormal;
[[vk::binding(7,1)]] Texture2D<float4> displayGrid;

BfLayeredVertex bfDisplayVertex(BfVertex input, bool parts) {
    BfLayeredVertex v = bfLayeredVertex(input, parts, 68, false);
    uint address = bfInstanceAddress(v.instanceIndex);
    v.indices.x = streams.Load(bfStreamOffset(address, 15) + input.vertex * 4) & 255;
    return v;
}

BfLayeredVertex displayVertex(BfVertex input) {
    return bfDisplayVertex(input, true);
}

// ffeab87a 的 t1 为 Half4，6f54f4b3 为 Float3，均不访问部件位集。
BfLayeredVertex staticDisplay(BfVertex input) {
    return bfDisplayVertex(input, false);
}

#ifdef BF_COMPACT_DISPLAY
BfGBuffer compactDisplayGBuffer(BfLayeredVertex v) {
    const uint first = 0;
#else
BfGBuffer displayGBuffer(BfLayeredVertex v) {
    const uint first = 2;
#endif
    uint selector = v.indices.x;
    float4 scale = asfloat(display.surface_words[first + 4]);
    float4 map = asfloat(display.surface_words[first + 3]);
    float2 uv = v.uv.xy * scale.xy + map.zw;
    float3 grid = displayGrid.SampleBias(displaySampler, uv * asfloat(display.surface_words[first + 11].y) * scale.zw, 1).rgb;
    float peak = max(max(grid.x, grid.y), grid.z);
    float4 color = float4(lerp(0.1, grid * 0.08, peak), 0.5 + 0.4 * peak);
    float4 detail = displayNormal.SampleBias(displaySampler, v.uv.xy * map.xy, mipBias);
    float3 axis = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));
    float3 view = normalize(eye - v.world);
    bool mapped = selector == 1 || selector == 2 || display.surface_words[first + 5].z != 0;
    float3 normal = mapped ? mul(float3x3(v.rowX, v.rowY, v.rowZ), bfProjectedNormal(detail.xy)) : axis;
    float mask = mapped ? detail.w : 1;
    BfGBuffer result = bfProjectedOutput(normal, view, color, 0.5, 0, 1, saturate(mask));

    // 77b1b25c %633..737，b221e234 %356..465，按整帧计算原生行、列，UV 不裁剪。
    float rate = selector == 1 ? display.masked_rate : selector == 2 ? 0 : display.atlas_rate;
    uint4 control = display.surface_words[first + 10];
    float2 dimensions = float2(asint(control.wz));
    float frame = floor(dimensions.y * dimensions.x * frac(rate * phase));
    float2 tile = float2(fmod(frame, dimensions.x), floor(frame * rcp(dimensions.x)));
    float3 signal = displayAtlas.SampleBias(displaySampler, (uv + tile) * rcp(dimensions), mipBias).rgb;
    signal *= selector == 1 ? mask : selector == 2 ? 0 : 1;
    float grazing = 1 - saturate(dot(view, axis));
    float4 emission = asfloat(display.surface_words[first + 0]);
    signal = pow(signal, 1 + 2 * grazing) + grazing * emission.rgb;
    float3 intensity = emission.w;
    if (control.x != 0) {
        uint base = bfTransformBase(bfInstanceAddress(v.instanceIndex), false, 0);
        float3x3 rows = (float3x3)bfObject(base);
        float2 extent = asfloat(display.surface_words[first + 2].zw) * (control.y ? 1 : length(rows._m01_m11_m21));
        float4 source = asfloat(display.fixture_source[0]);
        uint4 alternate = display.fixture_source[1];
        float3 tint = alternate.w ? asfloat(alternate.xyz) : source.rgb;
        intensity = source.w / max(3.14159274 * extent.x * extent.y, 1e-5) * tint;
    }
    result.radiance.rgb = characterLight.w * grid * signal * intensity;
    return result;
}
