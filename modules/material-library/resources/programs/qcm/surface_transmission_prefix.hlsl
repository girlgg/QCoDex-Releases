// Original f9d0 scalar incremental prefix. Running float survives across all
// bins; each post-increment store is independently quantized by RGBA8_UNORM.
[numthreads(8, 8, 1)]
void cs_prefix(uint3 invocation : SV_DispatchThreadID) {
    uint2 grid = engine_preparation_extent.grid.xy;
    if (any(invocation.xy >= grid)) { return; }
    uint pixel = invocation.y * grid.x + invocation.x;
    uint overflow = engine_preparation_overflow_cutoff[pixel];
    uint words[16];
    uint occupied = 0u;
    for (uint group = 0u; group < 16u; group++) {
        words[group] = engine_preparation_packed_bins[pixel * 16u + group];
        occupied |= words[group];
    }
    // Native image clears establish the exact empty prefix/cutoff every frame.
    // Retain overflow-only cells: whole-word atomic wrap may leave zero bins.
    if (occupied == 0u && overflow == 0xffffffffu) { return; }
    qcm_VbtScalarPrefix state = qcm_vbt_scalar_prefix_begin(64u);
    for (uint group = 0u; group < 16u; group++) {
        uint packed = words[group];
        for (uint lane = 0u; lane < 4u; lane++) {
            uint bin = group * 4u + lane;
            uint value = qcm_vbt_packed_lane(packed, lane);
            state = qcm_vbt_scalar_prefix_step(state, value, overflow, bin);
            engine_preparation_integral[int3(((int2)(invocation.xy)), int(bin))] = float4(state.running, 0.0, 0.0, 1.0);
        }
    }
    // Empty first_cutoff=N regularizes to>1, clamped by typed storage only.
    precise float cutoff = qcm_vbt_cutoff_depth(state.first_cutoff, 64u);
    engine_preparation_cutoff_depth[((int2)(invocation.xy))] = float4(cutoff, 0.0, 0.0, 1.0);
}
