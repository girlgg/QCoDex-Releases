/** @brief 在场景混合前应用原始纹理 Alpha 和逐面覆盖，并输出线性预乘颜色。 */
UnlitAttributes evaluate_material(Surface surface) {
    const float4 original = sample_emission_coverage(surface.uv);
    const float opacity = saturate(original.a * surface.color.a);
    UnlitAttributes result;
    result.color = original.rgb * surface.color.r * opacity;
    result.opacity = opacity;
    return result;
}
