// 27309814 VS 19b0bdc3、26fdcb7a。权重参与插值，关节编号保持平坦，投影与 7e21354d 共用位置计算。
#define BF_SKIN_LAYERED 1
// 8eaba1bb 同样使用 t1、t2、t3、t10 和 t12，独立于后续 UV 和选择器。
BfLayeredVertex bfSkinLayerBasis(BfVertex input, out BfSkin skin) {
    BfLayeredVertex v = (BfLayeredVertex)0;
    v.instanceIndex = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = bfInstanceAddress(v.instanceIndex);
    uint base = bfTransformBase(address, false, 0);
    skin = bfSkinInputs(address, input.vertex, 10, 12);
    v.world = bfSkinPoint(skin, base, bfSkinPosition(address, input.vertex));
    precise float3 relative = v.world - eye;
    v.clip = float4(bfProjectRow(clipX, relative), bfProjectRow(clipY, relative),
        bfProjectRow(clipZ, relative), bfProjectRow(clipW, relative));
    v.origin = float3(transforms[base + 2].w, transforms[base + 3].w, transforms[base + 4].w);
    uint wide = input.vertex * 8;
    float3 n = bfHalf4(bfStreamOffset(address, 2) + wide).xyz;
    float4 packed = bfHalf4(bfStreamOffset(address, 3) + wide);
    float3 b = bfSkinDirection(skin, base, packed.w * cross(n, -packed.xyz));
    float3 t = bfSkinDirection(skin, base, -packed.xyz);
    n = bfSkinDirection(skin, base, n);
    v.rowX = float3(t.x, b.x, n.x);
    v.rowY = float3(t.y, b.y, n.y);
    v.rowZ = float3(t.z, b.z, n.z);
    return v;
}

#ifdef BF_LAYER_UV4
BfLayeredVertex skinLayeredUV4(BfVertex input, out float2 fourth : TEXCOORD9,
    out nointerpolation uint4 joints : TEXCOORD10, out float4 weights : TEXCOORD11) {
#else
BfLayeredVertex skinLayered(BfVertex input, out nointerpolation uint4 joints : TEXCOORD10,
    out float4 weights : TEXCOORD11) {
#endif
    BfSkin skin;
    BfLayeredVertex v = bfSkinLayerBasis(input, skin);
    uint address = bfInstanceAddress(v.instanceIndex);
    joints = skin.joints;
    weights = skin.weights;
    uint narrow = input.vertex * 4;
    v.uv = float4(bfHalf2(streams.Load(bfStreamOffset(address, 4) + narrow)),
        bfHalf2(streams.Load(bfStreamOffset(address, 5) + narrow)));
    v.overlayUV = bfHalf2(streams.Load(bfStreamOffset(address, 6) + narrow));
#ifdef BF_LAYER_UV4
    fourth = bfHalf2(streams.Load(bfStreamOffset(address, 7) + narrow));
#endif
    uint offset = bfStreamOffset(address, 15);
    uint selectors = offset != 0 ? streams.Load(offset + narrow) : 0;
    v.indices = (selectors >> uint4(0, 8, 16, 24)) & 255;
    return v;
}
