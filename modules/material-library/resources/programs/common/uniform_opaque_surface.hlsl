/** @brief 使用原始常量与静态几何法线准备不依赖贴图的金属度零表面。 */
MaterialAttributes evaluate_material(Surface surface) {
    MaterialSurfaceResponse response = (MaterialSurfaceResponse)0;
    response.normal = normalize(surface.raw_world_normal);
    response.diffuse = saturate(params.color);
    response.receiver_dielectric_f0 = 0.04;
    response.f0 = response.receiver_dielectric_f0.xxx;
    response.receiver_source = float4(response.diffuse, 1.0);
    response.roughness = 1.0 - saturate(params.smoothness);
    response.occlusion = 1.0;
    response.opacity = 1.0;
    return response;
}
