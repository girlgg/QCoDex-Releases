struct MapDecalTexture {
    uint format, layer, width, height;
};
struct MapDecalVolume {
    float4 row_x, row_y, row_z;
    float4 facing, edge_fade, mask_range, color_modulation;
    float4 surface_u, surface_v, mask_u, mask_v;
    float4 reflectance, gloss_normal;
    MapDecalTexture color, coverage, modulation, mask, surface;
};
struct MapDecalGrid {
    float4 minimum;
    float4 inverse_cell_size;
    uint4 dimensions;
};
[[vk::binding(25, 0)]] ConstantBuffer<MapDecalGrid> map_decal_grid;
[[vk::binding(26, 0)]] StructuredBuffer<uint2> map_decal_cells;
[[vk::binding(27, 0)]] StructuredBuffer<uint> map_decal_indices;
[[vk::binding(28, 0)]] StructuredBuffer<MapDecalVolume> map_decal_volumes;
[[vk::binding(29, 0)]] Texture2DArray<float4> map_decal_bc4;
[[vk::binding(30, 0)]] Texture2DArray<float4> map_decal_bc1_srgb;
[[vk::binding(31, 0)]] Texture2DArray<float4> map_decal_bc7_srgb;
[[vk::binding(32, 0)]] Texture2DArray<float4> map_decal_rgba8_srgb;
[[vk::binding(33, 0)]] Texture2DArray<float4> map_decal_bc3_srgb;
[[vk::binding(34, 0)]] Texture2DArray<float4> map_decal_r8;
[[vk::binding(35, 0)]] SamplerState map_decal_sampler;
[[vk::binding(47, 0)]] Texture2DArray<float4> map_decal_bc7_linear;
[[vk::binding(48, 0)]] Texture2DArray<float4> map_decal_rgba8_linear;

float3 scene_decal_atlas_uv(MapDecalTexture source, float2 uv, uint width, uint height, bool wrap) {
    const float2 extent = float2(source.width, source.height);
    // 空间对齐后的数组层仍使用原始图像的逻辑尺寸。
    const float2 xy = clamp((wrap ? frac(uv) : saturate(uv)) * extent, 0.5, extent - 0.5);
    return float3(xy / float2(width, height), source.layer);
}

float4 scene_decal_sample(MapDecalTexture source, float2 uv, bool wrap) {
    uint width, height, layers;
    if (source.format == 0u) {
        map_decal_bc4.GetDimensions(width, height, layers);
        return map_decal_bc4.SampleLevel(map_decal_sampler, scene_decal_atlas_uv(source, uv, width, height, wrap), 0.0);
    }
    if (source.format == 1u) {
        map_decal_bc1_srgb.GetDimensions(width, height, layers);
        return map_decal_bc1_srgb.SampleLevel(map_decal_sampler, scene_decal_atlas_uv(source, uv, width, height, wrap), 0.0);
    }
    if (source.format == 2u) {
        map_decal_bc7_srgb.GetDimensions(width, height, layers);
        return map_decal_bc7_srgb.SampleLevel(map_decal_sampler, scene_decal_atlas_uv(source, uv, width, height, wrap), 0.0);
    }
    if (source.format == 3u) {
        map_decal_rgba8_srgb.GetDimensions(width, height, layers);
        return map_decal_rgba8_srgb.SampleLevel(map_decal_sampler, scene_decal_atlas_uv(source, uv, width, height, wrap), 0.0);
    }
    if (source.format == 4u) {
        map_decal_bc3_srgb.GetDimensions(width, height, layers);
        return map_decal_bc3_srgb.SampleLevel(map_decal_sampler, scene_decal_atlas_uv(source, uv, width, height, wrap), 0.0);
    }
    if (source.format == 6u) {
        map_decal_bc7_linear.GetDimensions(width, height, layers);
        return map_decal_bc7_linear.SampleLevel(map_decal_sampler,
            scene_decal_atlas_uv(source, uv, width, height, wrap), 0.0);
    }
    if (source.format == 7u) {
        map_decal_rgba8_linear.GetDimensions(width, height, layers);
        return map_decal_rgba8_linear.SampleLevel(map_decal_sampler,
            scene_decal_atlas_uv(source, uv, width, height, wrap), 0.0);
    }
    map_decal_r8.GetDimensions(width, height, layers);
    return map_decal_r8.SampleLevel(map_decal_sampler, scene_decal_atlas_uv(source, uv, width, height, wrap), 0.0);
}

/** @brief 在光照前使用原始遮罩、边缘权重及表面图合成静态贴花。
 * @note 视口分支使用接收面余弦及选中 mip，按区内原始记录顺序合成。
 */
void scene_project_static_decals(float3 world_position, float3 world_normal, bool apply_surface,
    inout float3 color, inout float3 shading_normal, inout float reflectance,
    inout float smoothness, inout float occlusion) {
    const uint3 dims = map_decal_grid.dimensions.xyz;
    if (dims.x == 0u) {
        return;
    }
    const float3 x = engine_column4(frame.model, 0).xyz;
    const float3 y = engine_column4(frame.model, 1).xyz;
    const float3 z = engine_column4(frame.model, 2).xyz;
    const float3 relative = world_position - engine_column4(frame.model, 3).xyz;
    const float3 native_position = float3(dot(relative, cross(y, z)), dot(relative, cross(z, x)),
        dot(relative, cross(x, y))) / dot(x, cross(y, z));
    const float3 cell = (native_position - map_decal_grid.minimum.xyz) * map_decal_grid.inverse_cell_size.xyz;
    if (!all(cell >= 0.0) || !all(cell < float3(dims))) {
        return;
    }
    const uint3 tile = uint3(cell);
    const uint2 range = map_decal_cells[tile.x + dims.x * (tile.y + dims.y * tile.z)];
    const float3 n = normalize(float3(dot(world_normal, x), dot(world_normal, y), dot(world_normal, z)));
    const float4 position = float4(native_position, 1.0);
    for (uint i = 0u; i < range.y; ++i) {
        const MapDecalVolume volume = map_decal_volumes[map_decal_indices[range.x + i]];
        const float3 p = float3(dot(volume.row_x, position), dot(volume.row_y, position), abs(dot(volume.row_z, position)));
        const float facing = saturate(dot(volume.facing.xyz, n));
        if (!all(p >= 0.0) || !all(p < 1.0) || facing == 0.0) {
            continue;
        }
        const float3 uv = float3(p.xy, 1.0);
        const float2 mask_uv = float2(dot(volume.mask_u.xyz, uv), dot(volume.mask_v.xyz, uv));
        const float2 surface_uv = float2(dot(volume.surface_u.xyz, uv), dot(volume.surface_v.xyz, uv));
        const float value = scene_decal_sample(volume.mask, mask_uv, false).r;
        const float mask = saturate((value - volume.mask_range.x) * volume.mask_range.z /
            (volume.mask_range.y - volume.mask_range.x));
        const float coverage = scene_decal_sample(volume.coverage, surface_uv, false).r;
        const float3 edge = saturate((abs(float3(p.xy * 2.0 - 1.0, p.z)) - 1.0) * volume.edge_fade.xyz);
        const float opacity = mask * coverage * edge.x * edge.y * edge.z * facing * volume.facing.w;
        if (opacity > 0.0) {
            if (volume.color.width != 0u) {
                float modulation = 1.0;
                if (volume.modulation.width != 0u) {
                    modulation = scene_decal_sample(volume.modulation, surface_uv, false).r;
                }
                const float3 tint = volume.color_modulation.xyz;
                const float4 decal = scene_decal_sample(volume.color, surface_uv, true);
                color = lerp(color, decal.rgb * lerp(1.0, tint * tint, modulation), opacity);
                if (apply_surface && volume.reflectance.z != 0.0) {
                    reflectance = lerp(reflectance, decal.a * volume.reflectance.x + volume.reflectance.y, opacity);
                }
            }
            if (apply_surface && volume.surface.width != 0u) {
                const float4 packed = scene_decal_sample(volume.surface, surface_uv, true);
                const float2 signed_normal = (packed.ga * 2.0 - 1.0) * volume.gloss_normal.z;
                const float2 oct = 0.5 * float2(signed_normal.x + signed_normal.y, signed_normal.x - signed_normal.y);
                const float3 tangent_normal = normalize(float3(oct, 1.0 - abs(oct.x) - abs(oct.y)));
                const float2 oriented = tangent_normal.x * volume.surface_u.xy + tangent_normal.y * volume.surface_v.xy;
                const float3 projected = tangent_normal.z * volume.facing.xyz +
                    oriented.x * normalize(volume.row_x.xyz) + oriented.y * normalize(volume.row_y.xyz);
                const float3 world_projected = normalize(projected.x * x + projected.y * y + projected.z * z);
                if (volume.reflectance.w == 2.0) {
                    const float3 source_x = normalize(x), source_y = normalize(y), source_z = normalize(z);
                    const float3 native = float3(dot(shading_normal, source_x), dot(shading_normal, source_y),
                        dot(shading_normal, source_z));
                    const float3 combined = normalize(float3(native.xy + projected.xy, native.z));
                    const float3 world_combined = combined.x * source_x + combined.y * source_y + combined.z * source_z;
                    shading_normal = lerp(shading_normal, world_combined, opacity);
                } else if (volume.reflectance.w == 1.0) {
                    shading_normal += world_projected * opacity;
                } else {
                    shading_normal = lerp(shading_normal, world_projected, opacity);
                }
                if (volume.gloss_normal.w != 0.0) {
                    smoothness = lerp(smoothness, packed.r * volume.gloss_normal.x + volume.gloss_normal.y, opacity);
                    occlusion = lerp(occlusion, packed.b, opacity);
                }
            }
        }
    }
}
