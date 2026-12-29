// 按实际采样图层号连续读出，支持非方形链。保留四通道 UNORM8 或半精度值。
[[vk::binding(0, 0)]] Texture2D<float4> sourceLevels;
#ifdef BF_CAPTURE_UNORM8
[[vk::binding(1, 0)]] RWStructuredBuffer<uint> levelTexels;
#else
[[vk::binding(1, 0)]] RWStructuredBuffer<uint2> levelTexels;
#endif
[numthreads(8, 8, 1)]
void captureMips(uint3 id : SV_DispatchThreadID) {
    uint width, height, levels;
    sourceLevels.GetDimensions(0, width, height, levels);
    uint start = 0;
    for (uint i = 0; i < levels && id.x < width && id.y < height; ++i) {
#ifdef BF_CAPTURE_UNORM8
        uint4 v = uint4(round(sourceLevels.Load(int3(id.xy, i)) * 255));
        levelTexels[start + id.y * width + id.x] = v.x | (v.y << 8) | (v.z << 16) | (v.w << 24);
#else
        uint4 v = f32tof16(sourceLevels.Load(int3(id.xy, i)));
        levelTexels[start + id.y * width + id.x] = v.xz | (v.yw << 16);
#endif
        start += width * height;
        width = max(1u, width >> 1);
        height = max(1u, height >> 1);
    }
}
