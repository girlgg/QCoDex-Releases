/// @brief 共用局部层折叠且无发光图像角色的程序维持原采样条件。
bool qcm_map6e91_emission_ready(uint layer, float2 uv) {
    return true;
}

/// @brief 返回参考变体缺少原侧向响应输入的状态。
bool qcm_map6e91_prepare_side(
    float3 rgb, uint4 words, uint4 r86, uint4 r87, float2 uv, uint layer, out SurfaceLitSide side) {
    side = surface_lit_side_defaults();
    return false;
}
