// 原始眼球底色分别沿巩膜与虹膜 UV 采样，原始 t37 的 B 通道控制插值。
UnlitAttributes evaluate_material(Surface surface) {
    UnlitAttributes result;
    float3 iris = sample_iris(surface.uv_layers[1]).rgb;
    float3 sclera = sample_sclera(surface.uv).rgb * params.sclera_color;
    float mix_factor = sample_sclera_mask(surface.uv).b;
    result.color = saturate(lerp(iris, sclera, mix_factor));
    result.opacity = 1;
    return result;
}
