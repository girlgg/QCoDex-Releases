#define BF_GROUND_DETAIL 1
#ifdef BF_GROUND_MASK
BF_GROUND_SLOT(21) Texture2D<float4> groundMask;
#else
BF_GROUND_SLOT(19) Texture2D<float4> heightIndirection;
BF_GROUND_SLOT(21) Texture2D<float> groundHeight;
#endif
BF_GROUND_SLOT(31) Texture2DArray<float2> groundNormal;

#ifndef BF_GROUND_MASK
// 15a8b125 %1221..1348。物理页保留四格边界，256 个区间，首末两点均为原始高度样本。
float bfGroundWeight(float4 page, float2 p, float4 entry, float2 distances, float worldY, float axisY) {
    float above = worldY - (bfHeightSample(groundHeight, p, entry) * page.y + page.z) - 0.01;
    float2 amount = saturate((above - distances) / -distances);
    return saturate(lerp(amount.y, amount.x, abs(axisY)));
}

#endif

// %1205..1220、%1349..1415、%1517..1528、%1698..1705。扩展法线使用未经缩放的世界 XZ 导数。
void bfMixGround(float4 page, float2 distances, bool useDetail, float3 world, float3 axis, float mask,
#ifdef BF_GROUND_UV2
    float2 heightPosition,
#endif
    inout float3 color, inout float scalar, inout float3 normal, inout float2 channels) {
    float2 p = world.xz * page.x + 0.5;
#ifdef BF_GROUND_UV2
    float2 heightUV = heightPosition * page.x + 0.5;
#else
    float2 heightUV = p;
#endif
    int2 cell = int2(floor(heightUV * 256)) & 255;
    float3 dx = ddx_coarse(world), dy = ddy_coarse(world);
#ifdef BF_GROUND_MASK
    float weight = saturate(mask);
#else
    float4 height = heightIndirection.Load(int3(cell, 0));
    if (height.a == 0) {
        discard;
    }
    float weight = bfGroundWeight(page, heightUV, height, distances, world.y, axis.y);
#endif
    if (weight == 0) {
        return;
    }
    float3 uv = bfGroundUV(p);
    float4 c = groundColor.SampleLevel(terrainColourSampler, uv, 0);
    float4 s = groundSurface.SampleLevel(terrainColourSampler, uv, 0);
    float2 xz = groundNormal.SampleLevel(terrainColourSampler, uv, 0);
    color = lerp(color, c.rgb, weight);
    scalar = lerp(scalar, s.w, weight);
    channels = lerp(channels, float2(s.z, c.a), weight);
    float3 mapped = float3(xz.x, s.y, xz.y) * 2 - 1;
    float3 detail = groundCoverage.SampleLevel(terrainColourSampler, uv, 0).rgb;
    if (useDetail && any(detail != 0)) {
        mapped = bfDerivativeNormal(dx, dy, dx.xz, dy.xz, axis, bfProjectedNormal(detail.xy));
    }
    normal = lerp(normal, mapped, weight);
}
