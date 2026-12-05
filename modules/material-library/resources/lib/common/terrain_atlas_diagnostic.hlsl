/** @brief 没有完整原始图集足迹的接收像素保留诊断色。 */
MaterialAttributes terrain_receiver_diagnostic(Surface surface) {
    MaterialSurfaceResponse response = (MaterialSurfaceResponse)0;
    response.model = 1u;
    response.emission = float3(1.0, 0.0, 1.0);
    response.normal = surface.world_normal;
    response.roughness = 1.0;
    response.occlusion = 1.0;
    response.opacity = 1.0;
    return response;
}
