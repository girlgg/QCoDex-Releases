[[vk::binding(112, 0)]] StructuredBuffer<uint> ff_grid;
// 地表像素和体素中心使用同一深度分箱、屏幕块和灯号顺序。
uint3 ff_grid_span(float3 position, uint2 pixel, uint count, uint ranges) {
    float3 forward = asfloat(uint3(ff_grid[0], ff_grid[1], ff_grid[2]));
    float depth = dot(position - frame.camera_exposure.xyz, forward);
    uint bin = uint(clamp(depth * asfloat(ff_grid[3]), 0.0, 8191.0));
    uint range = ff_grid[ranges + bin];
    uint first = range >> 16;
    uint last = range & 65535u;
    if (first > last) return uint3(1, 0, 0);
    uint columns = (frame.viewport.x + 15u) >> 4;
    uint tile = (pixel.y >> 4) * columns + (pixel.x >> 4);
    uint base = ranges + 8192 + tile * ((count + 31u) >> 5);
    // 首尾独立截断，避免移位 32 以及跨字区间多选，保持灯号递增。
    return uint3(first, last, base);
}

uint ff_grid_mask(uint3 span, uint word) {
    uint mask = ff_grid[span.z + word];
    if (word == (span.x >> 5)) mask &= 0xffffffffu << (span.x & 31u);
    if (word == (span.y >> 5)) mask &= 0xffffffffu >> (31u - (span.y & 31u));
    return mask;
}
