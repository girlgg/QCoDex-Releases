// Same retained workbench Eye response and proposal as the ordinary ray path.
// Only the camera-first-hit MFP adapter consumes this explicit K*C+N split.

/** @brief 验证 Eye 真实来源与 sqrt(C) 域；有符号照明域仍由既有路径发布检查判断。 */
bool material_path_components_valid(MaterialAttributes a) {
    return engine_source_record_validated() && all(isfinite(a.albedo)) && all(a.albedo >= 0.0);
}

/** @brief 返回原 Eye 方向响应的 K/N，不改变已有 proposal、pdf、主响应或散射 LUT。 */
void material_path_brdf_components(Surface s, MaterialAttributes a, MaterialSurfaceResponse r,
    float3 n, float3 v, float3 l, out float3 coefficient, out float3 non_diffuse) {
    EyeCurrentLightingComponents lighting = eye_current_response_components(s,a,l);
    coefficient = lighting.diffuse_coefficient;
    non_diffuse = lighting.non_diffuse;
}
