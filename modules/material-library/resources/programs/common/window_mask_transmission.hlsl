/** @brief 按原始实例原点计算法线扰动所用的源单位相机距离。 */
VertexOutput window_mask_vertex(VertexInput input) {
    VertexOutput output = placed_prepare_tangent_basis(input, engine_vertex_values(input));
    const float3 origin = mul(frame.model, input.instance3).xyz;
    output.uv_normal2.w = distance(engine_source_position(frame.camera_exposure.xyz), engine_source_position(origin));
    return output;
}

/** @brief 重放两条原始透明技术共用的局部无色透射系数。 */
NativeScopeColourAttributes evaluate_material(Surface surface) {
    // 该软件顶点排列的 t4、t5 引用同一 UV，原始 t36、t37 使用同一纹理与采样器。
    const float2 mask = sample_pair_mask(surface.uv).rg;
    const float weight = saturate(dot(mask, mask) * (0.2 * params.mask_scale));
    const float f0 = saturate(params.reflectance + params.reflectance_scale * weight);
    const float2 xy = float2(surface.uv.x - 0.5, 0.5 - surface.uv.y);
    const float z = sqrt(saturate(1.0 - dot(xy, xy)));
    const float amount = (0.5 - 0.45 * saturate(surface.normal_transforms[1].w * 0.1)) * params.normal_strength;
    const float3 normal = normalize(surface.raw_world_normal * (1.0 + amount * (z - 1.0)) -
        amount * (xy.x * surface.world_tangent.xyz + xy.y * surface.normal_transforms[0].xyz));
    const float grazing = 1.0 - abs(dot(surface.view_dir, normal));
    const float grazing_squared = grazing * grazing;
    const float reflected = f0 + (1.0 - f0) * grazing_squared * grazing_squared * grazing;
    NativeScopeColourAttributes result;
    result.coefficient = saturate(1.0 - reflected).xxx;
    return result;
}
