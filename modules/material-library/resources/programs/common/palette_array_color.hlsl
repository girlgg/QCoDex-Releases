// 保留原生调色程序的 HSV 重排、弱色阈值和绝对色相，不对调整后的色相环绕。
float3 palette_array_adjust(float3 rgb, float hue_delta, float saturation_delta, float value_delta) {
    float4 order = rgb.g >= rgb.b ? float4(rgb.gb, 0.0, -1.0 / 3.0) : float4(rgb.bg, -1.0, 2.0 / 3.0);
    float4 sorted = rgb.r >= order.x ? float4(rgb.r, order.yzx) : float4(order.xyw, rgb.r);
    float chroma = sorted.x - min(sorted.w, sorted.y);
    float hue = abs(sorted.z + (sorted.w - sorted.y) / (6.0 * chroma + 1e-10)) + hue_delta;
    float saturation = chroma / (sorted.x + 1e-10) + saturation_delta;
    float3 ramp = saturate(float3(abs(6.0 * hue - 3.0) - 1.0,
        2.0 - abs(6.0 * hue - 2.0), 2.0 - abs(6.0 * hue - 4.0)));
    return lerp(1.0.xxx, ramp, saturation) * (sorted.x + value_delta);
}

// PS 451876：目标 1 的 RGB。调色板行、Alpha 区间、纹理层及噪声权重来自原生颜色分支。
UnlitAttributes evaluate_material(Surface surface) {
    float4 colors = surface.color;
    float2 uv = surface.uv * params.uv_scale;
    float secondary_weight = saturate(colors.g * 100.0);
    float primary_weight = 1.0 - secondary_weight;
    float palette_column = (floor(colors.r * primary_weight * params.layers.x) + 0.5) / params.layers.x;
    int primary_layer = int(floor(palette_column * params.layers.y));
    int secondary_layer = int(floor(colors.g * params.layers.z));
    float4 primary = sample_primary_layers_bias(uv, primary_layer, params.layer_mip_bias);
    float4 secondary = sample_secondary_layers_bias(uv, secondary_layer, params.layer_mip_bias);
    float code = primary.a * 255.0;
    float first_band = (code > 5.0 && code < 120.0) ? 1.0 : 0.0;
    float second_band = (code > 120.0 && code < 220.0) ? 1.0 : 0.0;
    float third_band = (code > 230.0 && code < 256.0) ? 1.0 : 0.0;
    float3 first_palette = sample_palette(float2(colors.a, 0.09375)).rgb;
    float3 first_color = primary.b * lerp(1.0.xxx, 2.0 * first_palette, first_band);
    float noise = sample_noise(surface.uv * 0.2).r;
    float primary_noise = primary_weight * (secondary_weight + colors.b) *
        (1.0 - max(second_band, third_band)) * noise;
    float3 primary_color = lerp(first_color * lerp(params.tone.x, 1.0, saturate(1.0 - colors.b)),
        palette_array_adjust(first_color, 0.0, -0.1, params.tone.z), primary_noise);
    float second_column = saturate((second_band * primary.a - asfloat(0x3ef5c290u)) * asfloat(0x401fffffu)) +
        palette_column + params.tone.y;
    float3 second_palette = sample_palette(float2(second_column, 0.03 + 0.125)).rgb;
    primary_color *= lerp(1.0.xxx, 2.0 * second_palette, second_band * primary_weight);
    float3 secondary_color = sample_palette(float2(colors.a, 0.03125)).rgb * secondary.b;
    float remaining = 1.0 - colors.b - primary_weight;
    float squared = remaining * remaining;
    float secondary_noise = (squared < 0.5 ? 2.0 * squared * noise :
        1.0 - 2.0 * (1.0 - squared) * (1.0 - noise)) * secondary_weight * secondary.a;
    secondary_color = lerp(secondary_color,
        palette_array_adjust(secondary_color, -0.05, 0.2, params.tone.w), secondary_noise);
    UnlitAttributes result;
    result.color = frame.light_count.y != 0u ? saturate(lerp(primary_color, secondary_color, secondary_weight)) : 0.0.xxx;
    result.opacity = 1.0;
    return result;
}
