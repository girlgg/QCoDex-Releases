// 镜片 GBuffer 输出的原始局部颜色。两个纹理均使用已经确认的重复寻址。
UnlitAttributes evaluate_material(Surface surface) {
    float3 normal = normalize(surface.raw_world_normal);
    float3 right = normalize(frame.view_projection[0].xyz);
    float3 up = normalize(frame.view_projection[1].xyz);
    float2 lut_uv = (0.5 + 0.5 * float2(dot(normal, right), dot(normal, up))) * float2(1, -1);
    float amplitude = max(1.0 - params.attenuation, sample_lens_mask(surface.uv).a);
    UnlitAttributes result;
    result.color = saturate(sample_iridescence(lut_uv).rgb * amplitude);
    result.opacity = 1.0;
    return result;
}
