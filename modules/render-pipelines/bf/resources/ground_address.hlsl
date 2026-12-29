// 5a3584f..5993 和 39c5230。每个 265 宽物理页保留两侧四个样本，首末两点之间有 256 个区间。
// 2164243d %782..811 和 e30030ef %259..288 共享高度图集地址，调用方分别处理采样足迹。
float2 bfHeightAtlasUV(float2 p, float3 indirection, uint2 dimensions) {
    float2 inverseSize = rcp(float2(dimensions));
    float2 tileReciprocal = rcp(float2(dimensions / 256u));
    float2 tile = round(indirection.xy * 255.0);
    float scale = round((2.0 * 256.0 * 255.0) * exp2(indirection.z * 255.0 - 128.0) / 255.0);
    float2 local = frac(p * (scale / 256.0));
    return (4.5 * inverseSize) + (265.0 * inverseSize * tile + local * tileReciprocal);
}

float bfHeightBilinear(Texture2D<float> groundHeight, float2 texel) {
    int2 tap = int2(floor(texel) + 0.5);
    float2 delta = frac(texel);
    float first = lerp(groundHeight.Load(int3(tap, 0)), groundHeight.Load(int3(tap + int2(1, 0), 0)), delta.x);
    float second = lerp(groundHeight.Load(int3(tap + int2(0, 1), 0)), groundHeight.Load(int3(tap + 1, 0)), delta.x);
    return lerp(first, second, delta.y);
}

// 15a8b125 和 5ad7060c 共用 R16 高度页。调用方负责高度范围和坐标原点。
float bfHeightSample(Texture2D<float> groundHeight, float2 p, float4 entry) {
    uint width, heightPixels;
    groundHeight.GetDimensions(width, heightPixels);
    uint2 dimensions = uint2(width, heightPixels);
    float2 texel = bfHeightAtlasUV(p, entry.xyz, dimensions) * float2(dimensions) - 0.5;
    return bfHeightBilinear(groundHeight, texel);
}

// 578232af 的常驻页寻址。核心 248 格，两侧各 4 格扩边。覆盖按实际双线性足迹核对。
bool bfGroundTileAddress(float2 p, float4 tile, Texture2DArray<float4> coverage, out float3 uv) {
    float2 texel = 4 + 248 * frac(p * exp2(tile.z));
    int2 tap = int2(floor(texel - 0.5));
    int layer = int(tile.x + tile.y * 256);
    uv = float3(texel / 256.0, layer);
    return tile.a != 0 && coverage.Load(int4(tap, layer, 0)).a == 1 &&
        coverage.Load(int4(tap + int2(1, 0), layer, 0)).a == 1 &&
        coverage.Load(int4(tap + int2(0, 1), layer, 0)).a == 1 &&
        coverage.Load(int4(tap + 1, layer, 0)).a == 1;
}

bool bfGroundAddress(float2 p, Texture2D<float4> pages, Texture2DArray<float4> coverage, out float3 uv) {
    int2 cell = int2(floor(p * 256)) & 255;
    float4 tile = round(pages.Load(int3(cell, 0)) * 255);
    return bfGroundTileAddress(p, tile, coverage, uv);
}
