// Provider-owned N64 scalar dense VBT clear. The declared grid is 1:1
// with the opaque-depth viewport; 16 whole uint groups per grid pixel.
[numthreads(8, 8, 1)]
void cs_clear(uint3 invocation : SV_DispatchThreadID) {
    uint previous;
    uint2 grid = engine_preparation_extent.grid.xy;
    if (any(invocation.xy >= grid)) { return; }
    uint pixel = invocation.y * grid.x + invocation.x;
    for (uint group = 0u; group < 16u; group++) {
        InterlockedExchange(engine_preparation_packed_bins[pixel * 16u + group], 0u, previous);
    }
    InterlockedExchange(engine_preparation_overflow_cutoff[pixel], 0xffffffffu, previous);
}