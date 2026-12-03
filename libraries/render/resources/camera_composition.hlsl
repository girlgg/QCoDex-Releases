// A real GPU broadcast of the completed linear single-sample background into every
// sample of the separate camera raster target. This is not native MSAA data.
[[vk::binding(0,3)]] Texture2D<float4> camera_path_background;

/** @brief 为当前视口的实际四采样目标生成全屏三角形。 */
float4 vs_camera_composition(uint vertex : SV_VertexID) : SV_Position {
    return float4(vertex == 2u ? 3.0 : -1.0, vertex == 1u ? 3.0 : -1.0, 0.0, 1.0);
}

/** @brief 将已完成路径或延迟背景的同像素线性 HDR 广播给真实光栅样本，不推定原生 MSAA 颜色。 */
float4 fs_camera_composition(float4 position : SV_Position) : SV_Target0 {
    return camera_path_background.Load(int3(int2(position.xy),0));
}
