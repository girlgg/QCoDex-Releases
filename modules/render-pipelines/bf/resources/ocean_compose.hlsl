// OceanCompose 6d8a51c9。静态混合水面、非交错视图，未启用屏幕反射和泡沫变体。
cbuffer OceanView : register(b28) {
    float oceanDisplay : packoffset(c96.x);
    float oceanHasSun : packoffset(c96.w);
    float sceneExposure : packoffset(c101.w);
};
[[vk::binding(29, 0)]] Texture2D<float4> probeLighting;

float4 oceanComposeVertex(uint id : SV_VertexID) : SV_Position {
    return float4(id == 1 ? 3 : -1, id == 2 ? 3 : -1, 0, 1);
}

struct OceanResult {
    float4 hdr : SV_Target0;
#ifdef BF_OCEAN_TERMS
    float4 specular : SV_Target1;
    float4 diffuse : SV_Target2;
    float4 uv : SV_Target3;
    float4 refracted : SV_Target4;
    float4 transmitted : SV_Target5;
    float4 fg : SV_Target6;
    float4 sky : SV_Target7;
#endif
};

OceanResult oceanComposePixel(float4 position : SV_Position, out float depth : SV_Depth) {
    uint2 pixel = uint2(position.xy);
    uint2 words = oceanWords.Load(int3(pixel, 0));
    float4 probe = probeLighting.Load(int3(pixel, 0));
    if (oceanDisplay != 0 || !oceanTileActive(pixel >> 3) || (words.x | words.y) == 0 || probe.a < 0) {
        discard;
    }
    uint width, height;
    oceanDepth.GetDimensions(width, height);
    uint2 size = uint2(width, height);
    float4 nr, color, ray;
    decodeOcean(pixel, size, words, nr, color, ray);
    if (ray.w < 0) {
        discard;
    }
    OceanLookup value = oceanLookup(pixel, size, ray, nr, color.rgb);
    depth = oceanDepth.Load(int3(pixel, 0));
    float3 relative = oceanSunRelative(pixel, size, depth);
    // %1574..1575、%2303..2308。无太阳时，探针零阶项不乘方向光散射相函数。
    float4 spec = 0, diffuse = float4(0, 0, 0, 1);
    if (oceanHasSun != 0) {
        oceanSun(relative, nr, ray.xyz, spec, diffuse);
    }
    // %2303..2374。方向光能量在视图准备时已曝光，探针和远景卷积使用各自的曝光单位。
    float3 incident = diffuse.rgb + probe.rgb * (value.fg.z * diffuse.w * sceneExposure);
    float3 sky = value.sky.rgb * (value.sky.w * value.fg.w * skyExposure);
    // %2367..2374 仅补偿远景反射。太阳高光由 %2299..2305、%2314..2316 独立送到 %2445。
    float3 reflected = sky * (0.02560000122 / value.fg.x + 0.9743999839);
    // %2418..2475。c51.y 为配置 +68，f5ab59 构造值 0.5。
    float3 sampleRGB = value.refracted.rgb;
    float3 scattered = incident * color.rgb;
    float3 result = spec.rgb - sampleRGB + reflected + scattered +
        (value.transmitted.rgb - scattered) * (1 - color.a);
    OceanResult output;
    output.hdr = float4(clamp(sampleRGB + result * saturate(value.transmitted.w / 0.5), 0, 65504), 1);
#ifdef BF_OCEAN_TERMS
    output.specular = spec;
    output.diffuse = diffuse;
    output.uv = value.coordinates;
    output.refracted = value.refracted;
    output.transmitted = value.transmitted;
    output.fg = value.fg;
    output.sky = value.sky;
#endif
    return output;
}
