// 8234，4248406c %6..43。8×8 细分块，越界线程必须参与同步但不贡献位。
[[vk::binding(0, 0)]] Texture2D<float4> tileSurface;
[[vk::binding(1, 0)]] RWStructuredBuffer<uint> masksOut;
[[vk::binding(2, 0)]] RWStructuredBuffer<uint> arguments;
[[vk::binding(3, 0)]] StructuredBuffer<uint> masksIn;
[[vk::binding(4, 0)]] RWStructuredBuffer<uint> gridOut;
groupshared uint categories[64];

// 单个 VkDispatchIndirectCommand 的 X 维按 Vulkan 保证的上限分页。
// 每页在 0 至 7 八个材质类别下分别保存四个字，第四个字不参与分派。
static const uint pageSize = 65535;

[numthreads(8, 8, 1)]
void classifyTiles(uint3 pixel : SV_DispatchThreadID, uint3 group : SV_GroupID, uint lane : SV_GroupIndex) {
    uint width, height;
    tileSurface.GetDimensions(width, height);
    uint contribution = 0;
    if (pixel.x < width && pixel.y < height) {
        uint category = uint(tileSurface.Load(int3(pixel.xy, 0)).a * 255 + 0.5) & 15;
        contribution = 1u << category;
    }
    categories[lane] = contribution;
    GroupMemoryBarrierWithGroupSync();
    [unroll]
    for (uint step = 32; step != 0; step >>= 1) {
        if (lane < step) {
            categories[lane] |= categories[lane + step];
        }
        GroupMemoryBarrierWithGroupSync();
    }
    if (lane == 0) {
        uint index = group.y * ((width + 7) >> 3) + group.x;
        masksOut[index] = categories[0];
        if (index % pageSize == 0) {
            uint base = (index / pageSize) * 32;
            [unroll]
            for (uint i = 0; i < 32; ++i) {
                arguments[base + i] = uint((i & 3) == 1 || (i & 3) == 2);
            }
        }
    }
}

// 8259，db86e940 %6..29、%52..64。只调度方向光，局部灯和反射数量均为零，
// 对应 k=0。分块边长 8，D=1，原子计数返回值即该类别的块列表位置。
[numthreads(8, 8, 1)]
void buildLightingGrid(uint3 tile : SV_DispatchThreadID) {
    uint width, height;
    tileSurface.GetDimensions(width, height);
    uint2 count = (uint2(width, height) + 7) >> 3;
    if (any(tile.xy >= count)) {
        return;
    }
    uint index = tile.y * count.x + tile.x;
    uint mask = masksIn[index];
    uint page = index / pageSize;
    [unroll]
    for (uint category = 0; category < 8; ++category) {
        if ((mask & (1u << category)) != 0) {
            uint offset;
            InterlockedAdd(arguments[page * 32 + category * 4], 1, offset);
            uint base = category * count.x * count.y + page * pageSize;
            gridOut[base + offset] = (tile.x << 16) | tile.y;
        }
    }
}
