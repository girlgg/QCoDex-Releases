/** @brief 传递原生角色参考姿态的三列切线方向。 */
VertexOutput character_detail_vertex(VertexInput input) {
    VertexOutput output = engine_vertex_values(input);
    if (params.native_frame != 0u) {
        output = placed_prepare_explicit_tangent_basis(input, output);
    }
    return output;
}

/** @brief 从原始主纹理和按作者区域选择的法线数组求参考姿态主表面。 */
MaterialAttributes evaluate_material(Surface surface) {
    const float2 uv = surface.uv_layers[0];
    const float4 color = sample_color(uv);
    const float4 normal_ao = sample_normal_ao(uv);
    const uint3 bits = uint3(round(sample_regions(uv).rgb));
    const uint region = bits.r + 2u * bits.g + 4u * bits.b;
    const uint slice = region < 4u ? params.detail_slices_low[region] : params.detail_slices_high[region & 3u];
    const float uv_scale = slice == 2u ? 0.6 : ((slice & ~1u) == 6u ? 0.3 : 1.0);
    const float2 detail_uv = surface.uv_layers[1] * (50.0 * params.detail_scale * uv_scale);
    const float2 detail = sample_detail_layers(detail_uv, slice).rg;
    const float2 main_xy = normal_ao.rg * 2.0 - 1.0;
    const float2 xy = main_xy + detail * 2.0 - 1.0;
    const float z = sqrt(saturate(1.0 - dot(main_xy, main_xy)));

    float3 tangent = surface.world_tangent.xyz;
    float3 normal = surface.raw_world_normal;
    float3 bitangent = cross(normal, tangent) * surface.world_tangent.w;
    if (params.native_frame != 0u) {
        tangent = surface.normal_transforms[0].xyz;
        bitangent = surface.normal_transforms[1].xyz;
        normal = surface.normal_transforms[2].xyz;
    }
    normal = tangent * xy.x + bitangent * xy.y + normal * z;
    normal = normalize(normal - (2.0 * min(0.0, dot(normal, surface.view_dir))) * surface.view_dir);

    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    result.diffuse = color.rgb;
    result.f0 = 0.04;
    result.normal = normal;
    result.roughness = 1.0 - saturate(4.0 * color.a * detail.r * detail.g);
    result.occlusion = saturate(normal_ao.b);
    result.opacity = 1.0;
    if (params.metalness_from_alpha != 0u) {
        // The original deferred pass reads target 2.G as metalness, with dielectric reflectance squared.
        const float metalness = saturate(normal_ao.a);
        result.diffuse = color.rgb * (1.0 - metalness);
        result.f0 = lerp(0.04.xxx, color.rgb, metalness);
        result.occlusion = 1.0;
    }
    return result;
}
