// 静态图集与逐实例投影共享解码，纹理寻址及接收空间由调用方提供。
float3 decal_color(float3 albedo, float3 tint, float modulation) {
    return albedo * lerp(1.0, tint * tint, modulation);
}

float3 decal_normal(float2 ga, float strength) {
    float2 n = (ga * 2.0 - 1.0) * strength;
    float2 oct = 0.5 * float2(n.x + n.y, n.x - n.y);
    return normalize(float3(oct, 1.0 - abs(oct.x) - abs(oct.y)));
}
