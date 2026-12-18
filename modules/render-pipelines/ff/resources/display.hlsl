#ifdef FF_MAP_SDR
[[vk::binding(25,0)]] Texture3D<float4> ff_display_lut;

float4 ff_map_display(float2 uv) {
    float3 value = hdr_texture.SampleLevel(hdr_sampler,uv,0).rgb;
    if (params.values.y == 0 || params.values.z != 0) {
        return display_color(value*exp2(params.values.x));
    }
#ifdef FF_MAP_VEIL
    float3 veil = clamp(map_veil.SampleLevel(hdr_sampler,uv,0).rgb,0,32255);
    value = lerp(value,veil,veil_params.values.x);
#endif
#ifdef FF_EXPOSURE_CURVE
    float2 meter = local_meter.Load(int3(0,0,0));
    float gain = exp2(params.values.x);
    if (meter.y > 0) {
#ifdef FF_ADAPTED_GAIN
        gain *= exp(meter.x);
#else
        gain *= exp(ff_log_gain(meter.x/meter.y));
#endif
    }
#else
    float gain = display_exposure();
#endif
    // 无游戏相机状态的自由视图将暗角中心置于光轴，保留圆形窗口和混合斜率。
    float radius = saturate(length((uv-0.5)*1.41421356)-0.35);
    float vignette = 1-0.75*lerp(radius,smoothstep(0,1,radius),0.6);
    // 预览直接保存未预曝光的线性场景，采样时只施加一次净倍率。
    float3 coord = saturate(log2(1+1024*max(0,value*gain*vignette))/20);
    return float4(ff_display_lut.SampleLevel(hdr_sampler,(coord*63+0.5)/64,0).rgb,1);
}
#endif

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
#ifdef FF_MAP_SDR
    return ff_map_display(input.uv);
#else
    return FF_COMPOSE(input);
#endif
}
