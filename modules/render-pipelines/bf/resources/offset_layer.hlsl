// 27309814，bdc5739d。八项 UV 偏移表按每行 16 字节寻址。
struct BfOffsetLayerParameters {
    uint4 surface_words[17];
    uint4 collection_words[33];
    float3 base_color;
    float2 uv_scale;
    uint texture_enabled;
    uint layer_enabled;
    uint draw_flags;
    uint static_surface;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfOffsetLayerParameters> params;

BfGBuffer tintGBuffer(BfTintVertex input) {
    // %29..111。关闭贴图后改用常量和几何法线，仍可应用高度层。
    float4 base = asfloat(params.surface_words[10]);
    float4 transform = asfloat(params.surface_words[11]);
    float2 offset = params.surface_words[10].w != 0 ?
        asfloat(params.surface_words[min(input.selector, 7u)].xy) : transform.xy;
    float2 uv = (input.uv + offset) * transform.zw;
    float4 color = colorMap.SampleBias(surfaceSampler, uv, mipBias);
    float3 packed = normalMap.SampleBias(surfaceSampler, uv, mipBias).xyz;
    float3 axis = normalize(float3(input.rowX.z, input.rowY.z, input.rowZ.z));
    float3 mapped = axis;
    float metal = packed.z;
    if (params.surface_words[12].x != 0) {
        mapped = mul(float3x3(input.rowX, input.rowY, input.rowZ), bfProjectedNormal(packed.xy));
    } else {
        color = float4(base.xyz, asfloat(params.surface_words[12].z));
        metal = asfloat(params.surface_words[12].y);
    }

    // %112..374。+204 选择遮罩，+208 为法线权重，控制从 +212 起。
    float4 c13 = asfloat(params.surface_words[13]);
    float4 c14 = asfloat(params.surface_words[14]);
    float4 c15 = asfloat(params.surface_words[15]);
    float4 c16 = asfloat(params.surface_words[16]);
    float coefficient = 0.5;
    bfApplySurfaceLayer(asfloat(params.surface_words[8]), asfloat(params.surface_words[9]),
        float2(asfloat(params.surface_words[12].w), c13.x), float4(c13.yzw, c14.x),
        float4(c14.yzw, c15.x), float4(c15.yzw, c16.x), float4(c16.yz, 0, 0),
        params.collection_words, surfaceSampler, input.world, input.world.y - input.originY,
        input.fourth, axis, 1, 1, color.rgb, color.a, coefficient, metal, mapped);
    bfHeightFactors(params.collection_words[0], params.collection_words[1], params.surface_words[16].w != 0,
        input.world.y, metal, color.rgb, coefficient, color.a);
    return bfProjectedOutput(mapped, normalize(eye - input.world), color, coefficient, metal, 1, 1);
}
