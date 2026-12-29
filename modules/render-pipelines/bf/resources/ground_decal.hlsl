// 07b02c0a。t32 控制贴花覆盖，底色和表面参数来自世界合成页。
struct BfGroundDecalParameters {
    uint4 surface_words[1];
    uint use_ground_normal;
    uint draw_flags;
    float4 ground_page;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfGroundDecalParameters> params;
[[vk::binding(4, 1)]] SamplerState groundSampler;
BF_GROUND_SLOT(31) Texture2DArray<float2> groundNormal;

BfDecalOutput groundDecalGBuffer(BfLayeredVertex v) {
    float3 dx = ddx_coarse(v.world), dy = ddy_coarse(v.world);
    float3 uv = bfGroundUV(v.world.xz * params.ground_page.x + 0.5);
    float3 color = groundColor.SampleLevel(groundSampler, uv, 0).rgb;
    float4 surface = groundSurface.SampleLevel(groundSampler, uv, 0);
    float2 xz = groundNormal.SampleLevel(groundSampler, uv, 0);
    float3 mapped = float3(xz.x, surface.y, xz.y) * 2 - 1;
    // %440..547，原始 u4.a 恒为零，合成图集的 alpha 仅表示有效像素。
    float3 detail = groundCoverage.SampleLevel(groundSampler, uv, 0).rgb;
    if (params.surface_words[0].x == 0 && any(detail != 0)) {
        float3 axis = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));
        mapped = bfDerivativeNormal(dx, dy, dx.xz, dy.xz, axis, bfProjectedNormal(detail.xy));
    }
    float3 view = normalize(eye - v.world);
    float facing = dot(mapped, view);
    if (facing <= 0) {
        mapped -= 2 * facing * view;
    }
    // %581..632，沿接收面的主轴编码；三个目标共用同一覆盖率。
    float alpha = saturate(opacityMap.SampleBias(decalSampler, v.uv.xy, mipBias).x);
    uint face;
    float side = bfDecalSide(v.clip.xy, face);
    float2 xy = bfDecalProjection(normalize(mapped), face, side);
    BfDecalOutput result;
    result.primary = float4(xy * 0.5 + 0.5, bfDecalScalar(surface.w, side), 1) * alpha;
    result.color = float4(saturate(color), 1) * alpha;
    result.attributes = float4(0, 0, saturate(surface.x), 1) * alpha;
    return result;
}
