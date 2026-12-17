#ifdef FF_SLOT_COVERAGE
// COD26 遮罩预通道和太阳投影共享的红通道增益与位置阈值。
float ff_mask_gain(float2 uv, float factor) {
    // 增益取偏移前的逻辑 UV 导数。物理纹理可能为块压缩对齐而扩边。
    uint w, h;
    coverage_texture.GetDimensions(w, h);
    float2 size = float2(w, h) * engine_coverage_metrics().xy;
    float d = max(size.x, size.y);
    float2 dx = ddx_fine(uv);
    float2 dy = ddy_fine(uv);
    float rho2 = max(dot(dx, dx), dot(dy, dy));
    float mip = 0.5 * log2(max(1.0, d * d * rho2));
    float q = 16.0 * mip / d;
    // 极点附近回到单位增益，保留极点另一侧的负分母。
    float denominator = 0.5 - q;
    return abs(denominator) < 1e-6 ? 1.0 : 1.0 + factor * q / denominator;
}

float ff_mask_threshold(float2 p) {
    float2 noise = frac(float2(0.5545496940613, 0.30851700901985) * p) * p + p.yx;
    return clamp(frac(noise.x * noise.y), 1.0 / 255.0, 254.0 / 255.0);
}
#endif
