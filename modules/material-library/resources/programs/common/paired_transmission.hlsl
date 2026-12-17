/** @brief 独立预览采用居中、单位缩放和白色透射调制，此时次坐标与原 UV 重合。 */
UnlitAttributes evaluate_material(Surface surface) {
    UnlitAttributes result;
    result.color = sample_primary(surface.uv).rgb * sample_filter_map(surface.uv).rgb;
    result.opacity = 1.0;
    return result;
}

/** @brief 纯透射不贡献辐亮度。只保留 RGB 分支的光学厚度，在可见片元间相加。 */
float4 accumulate_transmission(VertexOutput input, bool front_facing : SV_IsFrontFace) : SV_Target0 {
    float3 transmission = evaluate_material(engine_surface(input, front_facing)).color;
    return float4(-log(1.0 - (1.0 - transmission) * (16383.0 / 16384.0)), 0.0);
}
