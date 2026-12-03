// Authored origin1 RGB field. RGBA8_UNORM encoding is the existing preview
// storage policy; consumers sample its decoded value, not a free native packet.
[numthreads(8, 8, 1)]
void cs_character_t2(uint3 id : SV_DispatchThreadID) {
    if (id.x >= engine_preparation_extent.grid.x || id.y >= engine_preparation_extent.grid.y) return;
    precise float2 uv = (float2(id.xy) + 0.5) / float2(engine_preparation_extent.grid.xy);
    precise float2 duv = uv - 0.5;
    precise float3 dx = preparation_params.authored_rgb_dx * duv.x;
    precise float3 dy = preparation_params.authored_rgb_dy * duv.y;
    precise float3 base_x = preparation_params.authored_rgb_base + dx;
    precise float3 rgb = base_x + dy;
    // Main qualification rejects nonfinite producer inputs; out-of-range finite
    // values undergo declared UNORM format encoding without a replacement value.
    engine_preparation_external_rgb[int2(id.xy)] = float4(rgb, 1.0);
}
