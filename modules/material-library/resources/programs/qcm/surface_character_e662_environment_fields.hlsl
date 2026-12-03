// Explicit origin1 environment fields. Each authored layer retains its own
// semantic inputs; this producer does not grant a native identity or sampler.
[numthreads(8, 8, 1)]
void cs_e662_environment(uint3 id : SV_DispatchThreadID) {
    if (id.x >= engine_preparation_extent.grid.x || id.y >= engine_preparation_extent.grid.y) return;
    precise float2 uv = (float2(id.xy) + 0.5) / float2(engine_preparation_extent.grid.xy);
    precise float2 duv = uv - 0.5;
    precise float height_x = preparation_params.e662_environment_height.y * duv.x;
    precise float height_y = preparation_params.e662_environment_height.z * duv.y;
    precise float height = (preparation_params.e662_environment_height.x + height_x) + height_y;
    precise float3 scatter_x = preparation_params.e662_environment_scatter_dx * duv.x;
    precise float3 scatter_y = preparation_params.e662_environment_scatter_dy * duv.y;
    precise float3 scatter = (preparation_params.e662_environment_scatter_base + scatter_x) + scatter_y;
    precise float3 absorb_x = preparation_params.e662_environment_absorb_dx * duv.x;
    precise float3 absorb_y = preparation_params.e662_environment_absorb_dy * duv.y;
    precise float3 absorb = (preparation_params.e662_environment_absorb_base + absorb_x) + absorb_y;
    precise float scene_x = preparation_params.e662_environment_sceneclass.y * duv.x;
    precise float scene_y = preparation_params.e662_environment_sceneclass.z * duv.y;
    precise float scene_class = (preparation_params.e662_environment_sceneclass.x + scene_x) + scene_y;
    // Initialize every texel in all four layers, without clamping source values.
    engine_preparation_e662_environment[int3(id.xy, 0)] = float4(height, 0.0, 0.0, 0.0);
    engine_preparation_e662_environment[int3(id.xy, 1)] = float4(scatter, 0.0);
    engine_preparation_e662_environment[int3(id.xy, 2)] = float4(absorb, 0.0);
    engine_preparation_e662_environment[int3(id.xy, 3)] = float4(scene_class, 0.0, 0.0, 0.0);
}
