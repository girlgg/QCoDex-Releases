/** @brief 在放置矩阵下独立归一化原始 T、B、N 三列。 */
VertexOutput face_masked_vertex(VertexInput input) {
    return placed_prepare_tangent_basis(input, engine_vertex_values(input));
}

/** @brief 执行静态逐面颜色替换、原贴图遮罩、光滑度和切线空间法线。 */
MaterialAttributes evaluate_material(Surface surface) {
    float4 color = sample_base_color(surface.uv);
    const float4 packed = sample_normal_metal_tint(surface.uv);
    const float4 face_color = sample_face_color(surface.uv_layers[1]);
    const float3 tint = params.replace_tint != 0 ? params.base_tint : 2.0 * color.rgb * params.base_tint;
    color.rgb = lerp(color.rgb, tint, (1.0 - packed.b) * packed.a);

    const bool select_face = surface.color.r > 0.5;
    if (select_face) {
        color = float4(face_color.rgb, face_color.a * params.mask_controls.z);
    }
    const float mask = sample_tint_mask(surface.uv_layers[2]).r;
    const float gradient = saturate((mask - params.mask_controls.x) / params.mask_controls.y);
    const float weight = gradient * gradient * (3.0 - 2.0 * gradient);
    color.rgb = lerp(color.rgb, params.mask_tint, weight * (1.0 - packed.b));
    const float metalness = saturate(lerp(packed.b, 0.1, saturate(weight + float(select_face))));

    const float2 xy = packed.rg * 2.0 - 1.0;
    const float z = sqrt(saturate(1.0 - dot(xy, xy)));
    const float3 normal = xy.x * surface.world_tangent.xyz + xy.y * surface.normal_transforms[0].xyz +
        z * surface.raw_world_normal;
    MaterialSurfaceResponse result = (MaterialSurfaceResponse)0;
    const float3 base_color = saturate(color.rgb);
    result.diffuse = base_color * (1.0 - metalness);
    result.f0 = lerp(float3(0.04, 0.04, 0.04), base_color, metalness);
    result.normal = normalize(normal);
    result.roughness = 1.0 - saturate(color.a);
    result.occlusion = 1.0;
    result.opacity = 1.0;
    return result;
}
