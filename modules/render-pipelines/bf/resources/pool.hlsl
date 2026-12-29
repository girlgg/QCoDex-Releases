// e1a22de8 %887..903。红色权重保持逐顶点插值，set2 的尾字作为实例基础值上传。
struct BfPool {
    uint4 surface_words[2];
    uint fade_word;
    float alpha_limit;
    uint draw_flags;
};
[[vk::binding(0,1)]] ConstantBuffer<BfPool> pool;
[[vk::binding(1,1)]] Texture2D<float4> poolCoverage;
[[vk::binding(2,1)]] SamplerState poolSampler;
[[vk::binding(3,1)]] Texture2D<float4> poolSurface;

// 9a5ac351 %135..235、%287..299、%796、%5212..5271。独立直射视图使用单位曝光与距离可见度。
float4 poolForward(BfLayeredVertex v, float weight : TEXCOORD9) : SV_Target0 {
    uint address = bfInstanceAddress(v.instanceIndex);
    float3x4 rows = bfObject(bfTransformBase(address, false, 0));
    float scale = max(length(rows._m00_m10_m20), max(length(rows._m01_m11_m21), length(rows._m02_m12_m22)));
    float2 uv = v.uv.xy * scale;
    float4 data = poolSurface.SampleBias(poolSampler, uv, mipBias);
    float3 local = lerp(float3(0, 0, 1), bfProjectedNormal(data.xy), 0.5);
    float3 normal = normalize(mul(float3x3(v.rowX, v.rowY, v.rowZ), local));
    float3 color = saturate((asfloat(pool.surface_words[1].xyz) + data.w) * weight);
    float3 f0 = lerp(0.04, color, 0.6);
    float3 view = normalize(eye - v.world);
    if (materialView != 0) {
        return float4(bfTransparentDisplay(color, normal, 0.2, f0), 1);
    }
    float3 light = bfTransparentLighting(v.world, normal, view, color, f0, 0.6, 0.2, saturate(dot(normal, view)), 1);
    float coverage = poolCoverage.SampleBias(poolSampler, uv, mipBias).y;
    float alpha = min(2 * weight * max(weight, coverage), pool.alpha_limit);
    alpha = saturate(alpha * (1 - saturate(asfloat(pool.fade_word) * 0.01)) * saturate(distance(eye, v.world) - 0.1));
    return float4((color * asfloat(pool.surface_words[0].xyz) + light) * alpha, alpha);
}
