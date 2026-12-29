// 32590037、69b3a025。80 字节记录的前三个字为实例颜色。
struct BfPaneLayerParameters {
#ifdef BF_PANE_MASK
    uint4 surface_words[11];
#else
    uint4 surface_words[16];
#endif
    uint4 collection_words[33];
    uint4 instance_words[1];
    float3 overlay_color;
    float opacity_bias;
#ifdef BF_PANE_MASK
    float surface_scalar;
#endif
    uint draw_flags;
    uint static_surface;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfPaneLayerParameters> params;
[[vk::binding(1, 1)]] Texture2D<float4> detailMap;
[[vk::binding(2, 1)]] SamplerState paneSampler;
[[vk::binding(3, 1)]] Texture2D<float4> controlMap;
[[vk::binding(5, 1)]] Texture2D<float4> maskMap;

#ifdef BF_PANE_MASK
// 6d4ad28f 与 32590037 共用 t10 部件索引，不读取第三组 UV 或输出原点。
BfLayeredVertex rigidPaneMask(BfVertex input) {
    return bfLayeredVertex(input, true, 80, true, 10, false, false);
}

// 94d96d93 %90..102。从 t10 的低 16 位取部件号，地址为 base + 5 + 3 * part。
BfLayeredVertex matrixPaneMask(BfVertex input) {
    return bfLayeredVertex(input, true, 80, true, 10, true, false);
}

BfLayeredVertex staticPaneMask(BfVertex input) {
    return bfLayeredVertex(input, false, 80, true, 10, false, false);
}
#else
BfLayeredVertex bfPaneLayerVertex(BfVertex input, bool parts, bool partMatrix = false) {
    BfLayeredVertex v = bfLayeredVertex(input, parts, 80, true, 10, partMatrix);
    uint address = (firstInstance + v.instanceIndex) * 80;
    v.overlayUV = bfHalf2(streams.Load(bfStreamOffset(address + 12, 7) + input.vertex * 4));
    return v;
}

BfLayeredVertex rigidPaneLayer(BfVertex input) {
    return bfPaneLayerVertex(input, true);
}

// 5d3350dd %75..128。实例颜色仍在前三个字，部件索引来自 t10。
BfLayeredVertex matrixPaneLayer(BfVertex input) {
    return bfPaneLayerVertex(input, true, true);
}

BfLayeredVertex staticPaneLayer(BfVertex input) {
    return bfPaneLayerVertex(input, false);
}

#endif

#ifdef BF_PANE_MASK
float4 paneMaskForward(BfLayeredVertex v, bool front : SV_IsFrontFace) : SV_Target0 {
    // 9001720e %136..227 选择实例或分量颜色，蒙版与法线细节和分层变体共用。
    uint4 flags = params.surface_words[9];
    float4 overlay = asfloat(params.surface_words[8]);
#else
float4 paneLayerForward(BfLayeredVertex v, bool front : SV_IsFrontFace) : SV_Target0 {
    // 14481bbf %142..233。两组 UV 分别读取权重和遮罩，法线细节与覆盖共用 t32。
    uint4 flags = params.surface_words[11];
    float4 overlay = asfloat(params.surface_words[10]);
#endif
    uint address = (firstInstance + v.instanceIndex) * 80;
    float3 base = flags.x ? asfloat(params.surface_words[min(v.indices.x, 7u)].xyz) :
        asfloat(instanceRecords.Load3(address));
    float2 mask = maskMap.SampleBias(paneSampler, v.uv.zw, mipBias).xy;
    float3 control = controlMap.SampleBias(paneSampler, v.uv.xy, mipBias).xyz;
    float3 detail = detailMap.SampleBias(paneSampler, v.uv.zw, mipBias).xyz;
    float amount = saturate(dot(mask, control.xy));
    float3 color = lerp(base, overlay.rgb, amount);
    float scalar = saturate(overlay.w - amount);
    float3 axis = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));
    float3 mapped = axis;
    if (flags.y) {
        float3x3 frame = float3x3(v.rowX, v.rowY, v.rowZ);
        float3 local = mul(axis, frame);
        local.xy += (detail.xy * 2 - 1) * control.z;
        mapped = mul(frame, local);
    }

    float coefficient = 0.5;
#ifdef BF_PANE_MASK
    // 9001720e %228..295。只按高度混合颜色、标量与反射系数。
    bool useHeight = params.surface_words[10].x != 0;
#else
    // %234..493。层参数从 +196 开始，跨四个常量寄存器。
    float4 c12 = asfloat(params.surface_words[12]);
    float4 c13 = asfloat(params.surface_words[13]);
    float4 c14 = asfloat(params.surface_words[14]);
    float4 c15 = asfloat(params.surface_words[15]);
    float metal = 0;
    bfApplySurfaceLayer(asfloat(params.surface_words[8]), asfloat(params.surface_words[9]),
        float2(asfloat(flags.w), c12.x), float4(c12.yzw, c13.x), float4(c13.yzw, c14.x),
        float4(c14.yzw, c15.x), c15.yzwx, params.collection_words, paneSampler,
        v.world, v.world.y - v.origin.y, v.overlayUV, axis, 1, 1, color, scalar, coefficient, metal, mapped);
    bool useHeight = params.surface_words[15].w != 0;
#endif
    bfHeightFactors(params.collection_words[0], params.collection_words[1], useHeight,
        v.world.y, 0, color, coefficient, scalar);
    float3 normal = normalize(!front && (params.draw_flags & 4) == 0 ? -mapped : mapped);
    float3 view = normalize(eye - v.world);
    // %5725..5782。完整直接光乘一次覆盖率，独立观察的距离可见度为一。
    color = saturate(color);
    float3 f0 = 0.16 * coefficient * coefficient;
    float roughness = 1 - scalar;
    if (materialView != 0) {
        return float4(bfTransparentDisplay(color, normal, roughness, f0), 1);
    }
    float3 lit = bfTransparentLighting(v.world, normal, view, color, f0, 0, roughness, dot(normal, view), 1);
    float alpha = saturate(asfloat(flags.z) + amount + (flags.y ? detail.z * control.z : 0));
    return float4(lit * alpha, alpha);
}
