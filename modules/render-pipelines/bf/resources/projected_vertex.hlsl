// ea762d37、0cc7251b 比对应分层入口多读 t7，输出第四组 Half2。
struct BfProjectedVertex {
#ifdef BF_LIGHTMAP
    float2 lightmapUV : TEXCOORD9;
    nointerpolation float4 lightmap : TEXCOORD10;
#endif
    float3 world : TEXCOORD0;
    float4 uv : TEXCOORD1;
    float4 extra : TEXCOORD2;
#ifdef BF_PROJECTED_LAYER
    nointerpolation float originY : TEXCOORD7;
#endif
#ifdef BF_ARRAY_PROJECTED
    float weight : TEXCOORD8;
#endif
    float3 rowX : TEXCOORD3;
    float3 rowY : TEXCOORD4;
    float3 rowZ : TEXCOORD5;
    nointerpolation uint selector : TEXCOORD6;
    float4 clip : SV_Position;
};

BfProjectedVertex bfProjected(BfVertex input, bool parts, bool partMatrix = false) {
    BfLayeredVertex v = bfLayeredVertex(input, parts, 68, true, 10, partMatrix);
    BfProjectedVertex o;
    o.world = v.world;
#ifdef BF_LIGHTMAP
    o.lightmapUV = v.lightmapUV;
    o.lightmap = v.lightmap;
#endif
#ifdef BF_PROJECTED_LAYER
    o.originY = v.origin.y;
#endif
#ifdef BF_ARRAY_PROJECTED
    uint colors = bfStreamOffset(bfInstanceAddress(v.instanceIndex), 9);
    o.weight = (streams.Load(colors + input.vertex * 4) & 255) * (1.0 / 255);
#endif
    o.uv = v.uv;
    uint offset = bfStreamOffset(bfInstanceAddress(v.instanceIndex), 7);
    o.extra = float4(v.overlayUV, bfHalf2(streams.Load(offset + input.vertex * 4)));
    o.rowX = v.rowX;
    o.rowY = v.rowY;
    o.rowZ = v.rowZ;
    o.selector = v.indices.x;
    o.clip = v.clip;
    return o;
}

#ifdef BF_INTACT
BfProjectedVertex intactProjected(BfVertex input) {
    return bfProjected(input, true);
}
#else
BfProjectedVertex rigidProjected(BfVertex input) {
    return bfProjected(input, true);
}

#endif

#ifdef BF_PART_TRANSFORMS
BfProjectedVertex matrixProjected(BfVertex input) {
    return bfProjected(input, true, true);
}
#endif

BfProjectedVertex staticProjected(BfVertex input) {
    return bfProjected(input, false);
}
