// d8b58e9e、a61f7cd0。高度与观察方向控制虹膜偏移。
[[vk::binding(0, 1)]] cbuffer BfEye {
    uint4 surface_words[3];
    uint4 instance_words[6];
    uint draw_flags;
};
[[vk::binding(2, 1)]] SamplerState eyeSampler;
[[vk::binding(1, 1)]] Texture2D<float4> tex32;
[[vk::binding(3, 1)]] Texture2D<float4> tex33;
[[vk::binding(5, 1)]] Texture2D<float4> tex34;
[[vk::binding(7, 1)]] Texture2D<float4> tex35;
[[vk::binding(9, 1)]] Texture2D<float4> tex36;
[[vk::binding(11, 1)]] Texture2D<float4> tex37;

BfEyeVertex standardEyeVertex(BfVertex input) {
    return bfEyeVertex(input, 96, 20);
}

BfFaceTargets standardEyeGBuffer(BfEyeVertex v) {
    uint p = v.address;
    bool detailed = asint(instanceRecords.Load(p)) < 1;
    float4 c0 = asfloat(surface_words[0]);
    float4 c1 = asfloat(surface_words[1]);
    float4 c2 = asfloat(surface_words[2]);
    float2 uv = v.uv.xy;
    float3x3 basis = float3x3(v.rowX, v.rowY, v.rowZ);
    float3 front = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));
    float3 view = normalize(eye - v.world);
    float height = tex33.SampleBias(eyeSampler, uv, mipBias).r * 2 - 1;
    float scale = (1 + 1.5 * saturate(1 - 1.5 * dot(front, view))) * height * c1.z;
    float2 pupil = (uv - 0.5) * 1.75 + float2(scale, -scale) * mul(view, basis).xy;
    float2 irisUV = bfPupilUV(pupil, saturate(c2.y) - 0.5);
    float4 iris = tex32.SampleBias(eyeSampler, irisUV, mipBias);
    float3 mask = tex34.SampleBias(eyeSampler, uv, mipBias).rgb;
    float gloss;
    float3 normal = bfCorneaNormal(basis, front, mask, iris, detailed, c0.w, gloss);
    float3 irisColor = instanceRecords.Load(p + 4) != 0
        ? tex35.SampleBias(eyeSampler, detailed ? irisUV : v.uv.zw, mipBias).rgb
        : asfloat(instanceRecords.Load3(p + 8)) * iris.b * lerp(1, iris.a, c1.y);
    float4 sclera = tex37.SampleBias(eyeSampler, uv, mipBias);
    float3 color = bfSclera(sclera, asfloat(instanceRecords.Load2(p + 88)), c1.x, c0.rgb, irisColor, mask);
    float3 secondary = detailed ? bfEyeNormal(basis, tex36.SampleBias(eyeSampler, uv, mipBias).rg) : front;
    float response = lerp(c1.w, c2.x, mask.b);
    float packed = (32 + 31 * saturate(response)) / 255;
    return bfFaceSurface(normal, gloss, color, 1, view, float3(packed, saturate(1 - response), 0.5),
                         secondary, 230, 59008, 255);
}
