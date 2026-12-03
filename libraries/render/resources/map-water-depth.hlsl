struct WaterDepthLevel {
    uint4 input_level;
    uint4 output_level;
};
[[vk::binding(0, 0)]] ConstantBuffer<WaterDepthLevel> water_depth_level;
[[vk::binding(1, 0)]] Texture2D<float> opaque_view_depth;
[[vk::binding(2, 0)]] RWStructuredBuffer<float2> depth_bounds;

[numthreads(8, 8, 1)]
void cs_water_depth_seed(uint3 thread : SV_DispatchThreadID) {
    const uint4 stage = water_depth_level.output_level;
    if (all(thread.xy < stage.xy)) {
        const float depth = opaque_view_depth.Load(int3(thread.xy, 0));
        depth_bounds[stage.z + thread.y * stage.x + thread.x] = depth.xx;
    }
}

[numthreads(8, 8, 1)]
void cs_water_depth_reduce(uint3 thread : SV_DispatchThreadID) {
    const uint4 dst = water_depth_level.output_level;
    if (any(thread.xy >= dst.xy)) {
        return;
    }
    const uint4 src = water_depth_level.input_level;
    const uint2 low = thread.xy * 2u;
    const uint2 high = min(low + 1u, src.xy - 1u);
    const float2 a = depth_bounds[src.z + low.y * src.x + low.x];
    const float2 b = depth_bounds[src.z + low.y * src.x + high.x];
    const float2 c = depth_bounds[src.z + high.y * src.x + low.x];
    const float2 d = depth_bounds[src.z + high.y * src.x + high.x];
    // 原 FF24、FF25 MP/SP 逐级从四个已准备的范围生成最小值与最大值。
    depth_bounds[dst.z + thread.y * dst.x + thread.x] =
        float2(min(min(a.x, b.x), min(c.x, d.x)), max(max(a.y, b.y), max(c.y, d.y)));
}
