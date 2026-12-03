// 构造原始光学程序写入第二目标的 RGB 透射系数。
NativeScopeColourAttributes evaluate_material(Surface surface) {
    float first_edge = 1.0 - params.gradient.y;
    float edge_delta = 1.0 - params.gradient.x - first_edge;
    float ramp = params.gradient.z;
    if (abs(edge_delta) > asfloat(0x37800000u)) {
        ramp = lerp(ramp, params.gradient.w, saturate((surface.uv.y - first_edge) / edge_delta));
    }
    float smudge = sample_smudge(surface.uv * params.weights.y).r;
    float reflectance = max(saturate(params.weights.z + params.weights.w * smudge), asfloat(0x3e04b5dcu));
    float grazing = 1.0 - abs(dot(normalize(surface.world_normal), normalize(surface.view_dir)));
    float squared = grazing * grazing;
    float fresnel = reflectance + (1.0 - reflectance) * squared * squared * grazing;
    NativeScopeColourAttributes result;
    result.coefficient = saturate((1.0 - fresnel) * saturate(lerp(params.transmission, ramp.xxx, params.weights.x)));
    return result;
}
