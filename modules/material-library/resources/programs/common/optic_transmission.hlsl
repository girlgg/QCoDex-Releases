// 原始光学程序的透射目标使用两组源 UV、实例遮罩宽度和 Schlick 反射系数。
NativeScopeColourAttributes evaluate_material(Surface surface) {
    float2 uv = (surface.uv + surface.uv_layers[1]) * params.uv_scale;
    float mask = sample_mask(uv).r;
    // 原始 DXIL 的 Saturate 将 0/0 映为零。正零宽度时只保留大于一的遮罩样本。
    float coverage = params.mask_width > 0.0
        ? saturate((mask - 1.0 + params.mask_width) / params.mask_width)
        : (mask > 1.0 ? 1.0 : 0.0);
    float reflectance = saturate(max(params.reflectance, coverage));
    float grazing = 1.0 - abs(dot(normalize(surface.world_normal), normalize(surface.view_dir)));
    float squared = grazing * grazing;
    float fresnel = reflectance + (1.0 - reflectance) * squared * squared * grazing;
    NativeScopeColourAttributes result;
    result.coefficient = saturate((1.0 - fresnel) * saturate(params.transmission));
    return result;
}
