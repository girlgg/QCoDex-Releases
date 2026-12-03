/** @brief 自身启用发光参考：实际 R73、原字颜色和明确工作台倍率按原顺序求值。
 * @note inactive 请求只选择 RGB 臂，不伪造 cb3[26]；两倍率也不表示原生当前 5.w/32.x。
 */
SurfaceLitAttributes evaluate_material(Surface s) {
    SurfaceLitAttributes a = qcm_weapon_reference_surface(s);
    if (!a.material_valid || params.source_emission_enabled != 1u
        || params.source_emission_frame_scaled != 1u) {
        a.material_valid = false;
        return a;
    }
    precise float3 sampled = sample_emission(s.uv).rgb;
    precise float3 colour = qcm_character_local_packed3(params.emission_colour_word);
    precise float3 product = sampled * colour;
    precise float3 frame_scaled = params.preview_emission_frame_scale * product;
    precise float3 scaled = params.preview_emission_scale * frame_scaled;
    precise float3 emission = min(scaled, float3(32752.0,32752.0,32752.0));
    a.material_valid = engine_emission_is_resident() && qcm_character_finite3(sampled)
        && qcm_character_finite3(colour) && qcm_character_finite3(product)
        && qcm_character_finite(params.preview_emission_frame_scale) && params.preview_emission_frame_scale >= 0.0
        && qcm_character_finite(params.preview_emission_scale) && params.preview_emission_scale >= 0.0
        && qcm_character_finite3(frame_scaled) && qcm_character_finite3(scaled) && qcm_character_finite3(emission);
    if (a.material_valid) a.emissive = emission;
    return a;
}
