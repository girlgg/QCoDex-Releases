// Authored T2 and independent height/scattering/absorption/scene-class fields.
// Actual texture values feed consumers; no converted-word or coverage substitute.
[numthreads(8, 8, 1)]
void cs_character_fields(uint3 id : SV_DispatchThreadID) {
    if (id.x >= engine_preparation_extent.grid.x || id.y >= engine_preparation_extent.grid.y) return;
    precise float2 uv = (float2(id.xy) + 0.5) / float2(engine_preparation_extent.grid.xy);
    precise float2 duv = uv - 0.5;
    precise float3 rgb_x = preparation_params.authored_rgb_dx * duv.x;
    precise float3 rgb_y = preparation_params.authored_rgb_dy * duv.y;
    precise float3 rgb = (preparation_params.authored_rgb_base + rgb_x) + rgb_y;
    precise float3 hp = preparation_params.source_height_profile;
    precise float hx = hp.y * duv.x;
    precise float hy = hp.z * duv.y;
    precise float height = (hp.x + hx) + hy;
    precise float3 scatter_x = preparation_params.source_scatter_dx * duv.x;
    precise float3 scatter_y = preparation_params.source_scatter_dy * duv.y;
    precise float3 scatter = (preparation_params.source_scatter_base + scatter_x) + scatter_y;
    precise float3 absorb_x = preparation_params.source_absorb_dx * duv.x;
    precise float3 absorb_y = preparation_params.source_absorb_dy * duv.y;
    precise float3 absorb = (preparation_params.source_absorb_base + absorb_x) + absorb_y;
    precise float3 sp = preparation_params.source_scene_class_profile;
    precise float sr_x = sp.y * duv.x;
    precise float sr_y = sp.z * duv.y;
    precise float scene_r = (sp.x + sr_x) + sr_y;
    engine_preparation_external_rgb[int2(id.xy)] = float4(rgb, 1.0);
    engine_preparation_character_height[int3(id.xy, 0)] = height;
    engine_preparation_character_scatter[int2(id.xy)] = float4(scatter, 0.0);
    engine_preparation_character_absorb[int2(id.xy)] = float4(absorb, 0.0);
    engine_preparation_character_scene_class[int2(id.xy)] = scene_r;
}
