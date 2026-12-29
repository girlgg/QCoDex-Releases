// e3137057 与 dee6e001 的 t7 追加另一组 Half2，其他流和部件条件与分层程序相同。
#define BF_LAYER_UV4 1
BfLayeredVertex bfFourUV(BfVertex input, bool parts, out float2 fourth) {
#ifdef BF_DIRECT_UV4
    // 947ad76c、91a5dad7 跳过 t6，保留 t4、t5、t7 与 t15 的细节选择器。
    BfLayeredVertex v = bfLayeredVertex(input, parts, 68, true, 10, false, false);
#else
    BfLayeredVertex v = bfLayeredVertex(input, parts);
#endif
    uint offset = bfStreamOffset(bfInstanceAddress(v.instanceIndex), 7);
    fourth = bfHalf2(streams.Load(offset + input.vertex * 4));
    return v;
}

#ifdef BF_PART_TRANSFORMS
BfLayeredVertex matrixLayeredUV4(BfVertex input, out float2 fourth : TEXCOORD9,
    out nointerpolation uint part : TEXCOORD10) {
    BfLayeredVertex v = bfLayeredVertex(input, true, 68, true, 10, true);
    uint address = bfInstanceAddress(v.instanceIndex);
    fourth = bfHalf2(streams.Load(bfStreamOffset(address, 7) + input.vertex * 4));
    part = streams.Load(bfStreamOffset(address, 10) + input.vertex * 4) & 65535;
    return v;
}
#endif

#ifdef BF_WEIGHTED_UV4
BfLayeredVertex bfFourWeighted(BfVertex input, bool parts, out float2 fourth, out float regionWeight) {
    BfLayeredVertex v = bfFourUV(input, parts, fourth);
    uint offset = bfStreamOffset(bfInstanceAddress(v.instanceIndex), 9);
    regionWeight = float(streams.Load(offset + input.vertex * 4) & 255) / 255;
    return v;
}

BfLayeredVertex staticLayeredUV4(BfVertex input, out float2 fourth : TEXCOORD9, out float weight : TEXCOORD10) {
    return bfFourWeighted(input, false, fourth, weight);
}

BfLayeredVertex rigidLayeredUV4(BfVertex input, out float2 fourth : TEXCOORD9, out float weight : TEXCOORD10) {
    return bfFourWeighted(input, true, fourth, weight);
}

[[vk::binding(15, 1)]] Texture2D<float4> heightCurveMap;
[[vk::binding(17, 1)]] Texture2D<float4> weightMap;
[[vk::binding(19, 1)]] Texture2D<float4> localSurfaceMap;
[[vk::binding(21, 1)]] Texture2DArray<float4> detailMap;
[[vk::binding(23, 1)]] Texture2D<float4> layerMap;
#else
BfLayeredVertex staticLayeredUV4(BfVertex input, out float2 fourth : TEXCOORD9) {
    return bfFourUV(input, false, fourth);
}

BfLayeredVertex rigidLayeredUV4(BfVertex input, out float2 fourth : TEXCOORD9) {
    return bfFourUV(input, true, fourth);
}

#ifndef BF_DIRECT_UV4
[[vk::binding(9, 1)]] Texture2D<float4> heightCurveMap;
[[vk::binding(11, 1)]] Texture2D<float4> weightMap;
[[vk::binding(13, 1)]] Texture2D<float4> localSurfaceMap;
[[vk::binding(15, 1)]] Texture2DArray<float4> detailMap;
[[vk::binding(17, 1)]] Texture2D<float4> layerMap;
#endif
#endif
