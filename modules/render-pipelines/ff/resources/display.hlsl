// 检查深度和可见性时保留线性数值，不叠加曝光或色调映射。
float4 ff_display(CompositeOutput input) : SV_Target0 {
    if (ff_sun.light.y == 8u) {
        uint width, height;
        ff_sun_depth.GetDimensions(width, height);
        uint2 size = uint2(width, height);
        uint2 p = min(uint2(input.uv * size), size - 1);
        return float4(ff_sun_depth.Load(int3(p, 0)).xxx, 1.0);
    }
    if (ff_sun.light.y == 7u || ff_sun.light.y == 11u) {
        return float4(saturate(hdr_texture.Sample(hdr_sampler, input.uv).rgb), 1.0);
    }
    return FF_COMPOSE(input);
}
