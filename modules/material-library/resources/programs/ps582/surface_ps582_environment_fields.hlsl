// Authored origin1 independent TopDown/scattering/absorption inputs.
// This is the existing preview producer, not a recovered native water writer.
[numthreads(8, 8, 1)]
void cs_environment(uint3 id : SV_DispatchThreadID) {
    if (id.x >= engine_preparation_extent.grid.x || id.y >= engine_preparation_extent.grid.y) return;
    precise float2 uv = (float2(id.xy) + 0.5) / float2(engine_preparation_extent.grid.xy);
    precise float2 duv = uv - 0.5;
    precise float3 hp = preparation_params.ps582_rain_height_profile;
    precise float hx = hp.y * duv.x;
    precise float hy = hp.z * duv.y;
    precise float height = (hp.x + hx) + hy;
    precise float3 scatter_x = preparation_params.ps582_rain_scatter_dx * duv.x;
    precise float3 scatter_y = preparation_params.ps582_rain_scatter_dy * duv.y;
    precise float3 scatter = (preparation_params.ps582_rain_scatter_base + scatter_x) + scatter_y;
    precise float3 absorb_x = preparation_params.ps582_rain_absorb_dx * duv.x;
    precise float3 absorb_y = preparation_params.ps582_rain_absorb_dy * duv.y;
    precise float3 absorb = (preparation_params.ps582_rain_absorb_base + absorb_x) + absorb_y;
    // No clipping or failed-input replacement; main consumers reject nonfinite values.
    engine_preparation_environment_height[int3(id.xy, 0)] = height;
    engine_preparation_environment_scatter[int2(id.xy)] = float4(scatter, 0.0);
    engine_preparation_environment_absorb[int2(id.xy)] = float4(absorb, 0.0);
}
