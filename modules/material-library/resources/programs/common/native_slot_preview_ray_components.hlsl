/** @brief 检查真实基础色和法线能否进入标准表面的首命中分量路径。 */
bool material_path_components_valid(MaterialAttributes a) {
    return all(isfinite(a.diffuse)) && all(a.diffuse >= 0.0) && all(isfinite(a.normal));
}

/** @brief 使用标准 BRDF 的原漫反射和镜面分量，无独立的邻域 BRDF。 */
void material_path_brdf_components(Surface s, MaterialAttributes a, MaterialSurfaceResponse response,
    float3 n, float3 v, float3 l, out float3 coefficient, out float3 non_diffuse) {
    material_surface_brdf(n, v, l, response, -1.0, coefficient, non_diffuse);
}
