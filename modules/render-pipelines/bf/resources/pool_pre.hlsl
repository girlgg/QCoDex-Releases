// 27309814 c9ce8ad9 / eeda54a0。set0 只有三张图，set2 为变换地址与十六个流偏移。
struct BfPoolPre {
    uint draw_flags;
};
[[vk::binding(0,1)]] ConstantBuffer<BfPoolPre> poolPre;
[[vk::binding(1,1)]] Texture2D<float4> poolNoise;
[[vk::binding(2,1)]] SamplerState poolRepeat;
[[vk::binding(3,1)]] Texture2D<float4> poolNormals;
[[vk::binding(5,1)]] Texture2D<float4> poolHeight;

// %194..266。沿切线视线逐层找交点，梯度来自偏移前的坐标。
float2 poolTrace(float2 uv, float3 tangentView) {
    int last = clamp(int(16 - 10 * abs(tangentView.z)), 2, 32) - 1;
    float dz = rcp(float(last));
    float2 delta = float2(-0.02, 0.02) * tangentView.xy / tangentView.z * dz;
    float2 dx = ddx(uv), dy = ddy(uv), offset = 0;
    float previous = 1, z = 1;
    [loop] for (int i = 0; i <= last; ++i) {
        float h = poolHeight.SampleGrad(poolRepeat, uv + offset, dx, dy).x;
        if (h > z || i == last) {
            float gap = previous - (z + dz);
            offset += (gap / (gap + z - h) - 1) * delta;
            break;
        }
        previous = h;
        offset += delta;
        z -= dz;
    }
    return uv + offset;
}

// d264e94b %163..202。按源尺度传递透视 W，独立视图的距离可见度为一。
BfLayeredVertex poolDistortionVertex(BfVertex input, out float weight : TEXCOORD9) {
    BfLayeredVertex v = poolVertex(input, weight);
    v.uv.z = v.clip.w * projectionScale.z;
    return v;
}

// 917eaa19 %23..43、%65..133、%134..181。RG 为预乘偏移，B 为模糊输入。
float4 poolDistortion(BfLayeredVertex v, float weight : TEXCOORD9) : SV_Target0 {
    float3x3 basis = float3x3(v.rowX, v.rowY, v.rowZ);
    float3 view = normalize(eye - v.world);
    float2 uv = v.uv.xy;
    float3 surface = mul(basis, bfProjectedNormal(poolNormals.Sample(poolRepeat, uv).xy));
    float2 projected = float2(dot(surface, viewRight.xyz), dot(surface, viewUp.xyz));
    float2 offset = -0.005 * weight * projectionScale.xy * projected / v.uv.z;
    offset = clamp(offset, -distortionPack.xy, distortionPack.xy);
    float height = poolHeight.Sample(poolRepeat, poolTrace(uv, mul(view, basis))).x;
    float blur = height > 0.1 ? 0 : saturate(0.1 * projectionScale.z / v.clip.w);
    float alpha = saturate(min(0.9, weight));
    return float4((offset * distortionPack.zw + 0.5) * alpha, blur * alpha, alpha);
}

float4 poolPreForward(BfLayeredVertex v, float weight : TEXCOORD9) : SV_Target0 {
    float2 uv = v.uv.xy;
    float3x3 basis = float3x3(v.rowX, v.rowY, v.rowZ);
    float3 view = normalize(eye - v.world);
    float3 local = bfProjectedNormal(poolNormals.SampleBias(poolRepeat, uv, mipBias).xy);
    float3 mapped = mul(basis, local);
    float3 normal = normalize(mapped);
    float up = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z)).y;
    float flatness = 1 - saturate((1 - saturate(up)) * 200);
    float roughness = 1 - saturate(0.9 + 0.1 * saturate((1 - saturate(lerp(mapped.y, up, 0.8))) * 400));
    float noise = (poolNoise.SampleBias(poolRepeat, uv, mipBias).z - 0.4) * 0.3;
    float h = poolHeight.SampleBias(poolRepeat, poolTrace(uv, mul(view, basis)), mipBias).x;
    float2 a = float2(0.934523165, 0.436748117) * h;
    float3 base = float3(a + float2(0.0654768199, 0.0484018251) + (float2(0.558483541, 0.222095966) - a) * h, 0);
    float blend = poolNoise.SampleBias(poolRepeat, h.xx, mipBias).y * 0.5;
    float3 color = saturate((lerp(base, float3(0.719474018, 0.413274348, 0.0543892682), blend) + noise)
        * (0.25 + flatness * 0.25));
    if (materialView != 0) {
        return float4(bfTransparentDisplay(color, normal, roughness, 0.04), 1);
    }
    float3 radiance = bfTransparentLighting(v.world, normal, view, color, 0.04, 0, roughness,
        saturate(dot(normal, view)), 1);
    float alpha = saturate(min(weight, 0.9));
    return float4(radiance * alpha, alpha);
}
