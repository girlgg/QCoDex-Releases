// 27309814。02cbd58e 保留 fa6bced4 实际读取的世界位置、UV 和切线空间第三列。
struct BfLensVertex {
    float3 world : TEXCOORD0;
    float2 uv : TEXCOORD1;
    float3 normal : TEXCOORD2;
    float4 clip : SV_Position;
};

[[vk::binding(0, 1)]] cbuffer BfLens {
#ifdef BF_OPAQUE_VISOR
    uint4 surface_words[4];
    float3 color_a;
    float boundary_a;
    float3 color_b;
    float boundary_b;
    float3 grazing_color;
    float weight_b;
    float weight_a;
    float grime_uv_scale;
    float grime_strength;
#else
    uint4 surface_words;
    float mask_scale;
#endif
    uint draw_flags;
#ifndef BF_OPAQUE_VISOR
    uint static_surface;
#endif
};
[[vk::binding(1, 1)]] Texture2D<float4> lensMask;
[[vk::binding(2, 1)]] SamplerState lensSampler;
[[vk::binding(3, 1)]] Texture2D<float4> lensColor;

#ifndef BF_OPAQUE_VISOR
// a4eb8eb8 直接读取对象三行，不通过 t10、t12。
BfLensVertex staticLens(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 0);
    float3 normal = bfHalf4(bfStreamOffset(p.address, 2) + input.vertex * 8).xyz;
    BfLensVertex result;
    result.world = p.world;
    result.normal = normalize(mul((float3x3)p.rows, normal));
    result.uv = bfHalf2(streams.Load(bfStreamOffset(p.address, 4) + input.vertex * 4));
    result.clip = p.clip;
    return result;
}
#endif

BfLensVertex skinLens(BfVertex input) {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = (firstInstance + index) * 68;
    uint base = bfTransformBase(address, false, 0);
    BfSkin skin = bfSkinInputs(address, input.vertex, 10, 12);
    float3 local = bfSkinPosition(address, input.vertex);
    float3 normal = bfHalf4(bfStreamOffset(address, 2) + input.vertex * 8).xyz;
    BfLensVertex result;
    precise float3 worldPosition;
#ifdef BF_OPAQUE_VISOR
    // ae118e6c 与 4a5a8c43 的第二组索引和权重位于 t11、t13。
    if (firstWeightsOnly == 0) {
        BfSkin second = bfSkinInputs(address, input.vertex, 11, 13);
        result.world = bfEightRelative(skin, second, base, local, 0);
        result.normal = bfEightNormal(skin, second, base, normal);
        worldPosition = bfEightPoint(skin, second, base, local);
    } else
#endif
    {
        result.world = bfSkinRelative(skin, base, local, 0);
        result.normal = bfSkinDirection(skin, base, normal);
        worldPosition = bfSkinPoint(skin, base, local);
    }
    result.uv = bfHalf2(streams.Load(bfStreamOffset(address, 4) + input.vertex * 4));
    precise float3 v = worldPosition - eye;
    result.clip = float4(bfProjectRow(clipX, v), bfProjectRow(clipY, v), bfProjectRow(clipZ, v), bfProjectRow(clipW, v));
    return result;
}

#ifdef BF_OPAQUE_VISOR
// a68c7a70 %28..39、%101..123。t33 调制光滑度，t32.r 写入 RT2.z。
BfGBuffer visorGBuffer(BfLensVertex input) {
    float4 a = asfloat(surface_words[0]);
    float4 b = asfloat(surface_words[1]);
    float4 edge = asfloat(surface_words[2]);
    float3 controls = asfloat(surface_words[3].xyz);
    float grime = lensColor.SampleBias(lensSampler, input.uv * controls.y, mipBias).r;
    float scalar = saturate(0.95 - (grime * 0.95) * controls.z);
    float3 view = normalize(eye - input.world);
    float3 axis = normalize(input.normal);
    float gradient = bfVisorGradient(a, b, edge, controls.x, input.uv.y);
    float3 color = bfVisorColor(a.rgb, b.rgb, edge.rgb, gradient, axis, view);
    float mask = saturate(lensMask.SampleBias(lensSampler, input.uv * 15, mipBias).r);
    float3 n = normalize(axis);
    float factor = saturate(dot(n, view));
    float power = exp2(-1 - 16 * (1 - scalar) * (1 - scalar));
    BfGBuffer result;
    result.primary = bfPackPrimary(n, scalar);
    result.color = float4(color, saturate(pow(1 + factor, power)));
    result.attributes = float4(0, 0, mask, 208.0 / 255.0);
    result.radiance = float4(0, 0, 0, 1);
    result.auxiliary = uint4(bfPackOct24(n) | uint2(0, 65280), 255, 0);
    return result;
}
#else
BfGBuffer lensGBuffer(BfLensVertex input) {
    float3 normal = normalize(input.normal);
    float3 n = normalize(normal);
    float3 dx = ddx_fine(n);
    float3 dy = ddy_fine(n);
    float variance = (dot(dx, dx) + dot(dy, dy)) * 0.159154937;
    float scalar = saturate(1 - sqrt(sqrt(saturate(min(variance, 0.18) + 0.00000625000575))));
    float mask = max(1 - asfloat(surface_words.x), lensMask.SampleBias(lensSampler, input.uv, mipBias).a);
    float2 uv = float2(dot(viewRight.xyz, normal), dot(viewUp.xyz, normal)) * 0.5 + 0.5;
    float3 color = lensColor.SampleBias(lensSampler, float2(uv.x, -uv.y), mipBias).rgb;
    float factor = saturate(dot(normalize(n), normalize(eye - input.world)));
    float power = exp2(-1 - 16 * (1 - scalar) * (1 - scalar));
    BfGBuffer result;
    result.primary = bfPackPrimary(n, scalar);
    result.color = float4(saturate(mask * color), saturate(pow(1 + factor, power)));
    result.attributes = float4(0, 0.88, 0.5, 128.0 / 255.0);
    result.radiance = float4(0, 0, 0, 1);
    result.auxiliary = uint4(bfPackOct24(n) | uint2(0, 65280), 0, 0);
    return result;
}
#endif
