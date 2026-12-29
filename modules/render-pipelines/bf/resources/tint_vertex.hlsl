struct BfTintVertex {
#ifdef BF_DEBRIS_TINT
    float3 debrisColor : TEXCOORD8;
#endif
#ifdef BF_LIGHTMAP
    float2 lightmapUV : TEXCOORD12;
    nointerpolation float4 lightmap : TEXCOORD13;
#endif
#if defined(BF_COMPACT_TINT) && defined(BF_GROUND_TINT)
    nointerpolation float2 originXZ : TEXCOORD5;
#endif
    float3 world : TEXCOORD0;
    float2 uv : TEXCOORD1;
    float3 rowX : TEXCOORD2;
    float3 rowY : TEXCOORD3;
    float3 rowZ : TEXCOORD4;
#ifdef BF_TINT_LAYER
    float2 fourth : TEXCOORD5;
    nointerpolation float originY : TEXCOORD6;
#endif
#ifdef BF_TINT_BANDS
    nointerpolation uint selector : TEXCOORD7;
#endif
    float4 clip : SV_Position;
};

// d213ae3c 和 9300e257 共用位置、第一组 UV 与切线基底。此处不读取 t5、t6、t15。
BfTintVertex bfTintVertex(BfVertex input, bool parts, bool partMatrix = false) {
    BfLayeredVertex v = bfLayeredVertex(input, parts, 68, false, 10, partMatrix);
    BfTintVertex output;
#ifdef BF_DEBRIS_TINT
    output.debrisColor = 1;
#endif
    output.world = v.world;
#ifdef BF_LIGHTMAP
    output.lightmapUV = v.lightmapUV;
    output.lightmap = v.lightmap;
#endif
    output.uv = v.uv.xy;
    output.rowX = v.rowX;
    output.rowY = v.rowY;
    output.rowZ = v.rowZ;
#if defined(BF_TINT_LAYER) || defined(BF_TINT_BANDS)
    uint address = bfInstanceAddress(v.instanceIndex);
#endif
#ifdef BF_TINT_LAYER
    output.fourth = bfHalf2(streams.Load(bfStreamOffset(address, 7) + input.vertex * 4));
    output.originY = bfObject(bfTransformBase(address, false, 0))[1].w;
#endif
#ifdef BF_TINT_BANDS
    output.selector = streams.Load(bfStreamOffset(address, 15) + input.vertex * 4) & 255;
#endif
#if defined(BF_COMPACT_TINT) && defined(BF_GROUND_TINT)
    // 6c9ec165 %71、%83 传递放置平移，3f29d47e 使用它选择地表页。
    float3x4 rows = bfObject(bfTransformBase(bfInstanceAddress(v.instanceIndex), false, 0));
    output.originXZ = float2(rows[0].w, rows[2].w);
#endif
    output.clip = v.clip;
    return output;
}

// 1c4a9394 的 t10 索引三行部件矩阵。
#ifdef BF_COMPACT_BANDS
BfTintVertex matrixTintBands(BfVertex input) {
#else
BfTintVertex matrixTint(BfVertex input) {
#endif
    return bfTintVertex(input, true, true);
}

BfTintVertex rigidTint(BfVertex input) {
    return bfTintVertex(input, true);
}

// 6b546c7b 不读取部件号。
BfTintVertex staticTint(BfVertex input) {
    return bfTintVertex(input, false);
}

#ifdef BF_SKIN_LAYERED
// 8eaba1bb %314..331。只读 t4 和 t7，不读取选择器，也不向像素程序输出关节。
BfTintVertex skinTint(BfVertex input) {
    BfSkin skin;
    BfLayeredVertex v = bfSkinLayerBasis(input, skin);
    uint address = bfInstanceAddress(v.instanceIndex);
    BfTintVertex output;
    output.world = v.world;
    output.clip = v.clip;
    output.rowX = v.rowX;
    output.rowY = v.rowY;
    output.rowZ = v.rowZ;
    output.uv = bfHalf2(streams.Load(bfStreamOffset(address, 4) + input.vertex * 4));
    output.fourth = bfHalf2(streams.Load(bfStreamOffset(address, 7) + input.vertex * 4));
    output.originY = v.origin.y;
    return output;
}
#endif
