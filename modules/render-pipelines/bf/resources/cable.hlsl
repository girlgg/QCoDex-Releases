// VS 185069ea %14..27、%98..162。t1 和 t5 为全精度，三个法线分量来自 t2。
// PS 0c039d51 只读切线坐标系的第三列，与独立法线相同。
struct BfCableVertex {
    float4 clip : SV_Position;
    float3 normal : TEXCOORD0;
    float3 world : TEXCOORD1;
    float2 uv : TEXCOORD2;
};

BfCableVertex staticCable(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 0);
    BfCableVertex v;
    v.clip = p.clip;
    v.world = p.world;
    float3 n = bfHalf4(bfStreamOffset(p.address, 2) + 8 * input.vertex).xyz;
    v.normal = normalize(mul((float3x3)p.rows, n));
    v.uv = asfloat(streams.Load2(bfStreamOffset(p.address, 5) + 8 * input.vertex));
    return v;
}

struct BfCableParameters {
    uint4 surface_words[2];
    float3 tint_color;
    uint draw_flags;
    float surface_scalar;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfCableParameters> params;
[[vk::binding(1, 1)]] Texture2D<float4> normalMap;
[[vk::binding(3, 1)]] Texture2D<float4> colorMap;
[[vk::binding(2, 1)]] SamplerState surfaceSampler;

BfGBuffer cableGBuffer(BfCableVertex v) {
    // %19..179。采样用八倍 U，但构造切线的导数仍来自原始 UV。
    float2 uv = v.uv * float2(8, 1);
    float4 packed = normalMap.SampleBias(surfaceSampler, uv, mipBias);
    float4 surface = asfloat(params.surface_words[0]);
    float3 mapped = v.normal;
    float3 color = surface.rgb;
    float coverage = 0;
    if (params.surface_words[1].x != 0) {
        mapped = bfThirdNormal(v.world, v.uv, normalize(v.normal), bfProjectedNormal(packed.xy));
        float3 texel = colorMap.SampleBias(surfaceSampler, uv, mipBias).rgb;
        color = lerp(texel, 2 * texel * color, packed.a);
        coverage = packed.z;
    }
    return bfProjectedOutput(mapped, normalize(eye - v.world), float4(color, saturate(surface.w)), 0.5, coverage, 1, 1);
}
