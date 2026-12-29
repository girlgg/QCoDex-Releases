// 35db7b05、fa44767f、b6845d0c、7d36f44f。发片由带手性符号的切线生成副切线。
BfEyeVertex bfCardVertex(BfVertex input) {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = bfInstanceAddress(index);
    uint base = bfTransformBase(address, false, 0);
    BfSkin a = bfSkinInputs(address, input.vertex, 10, 12);
    float3 local = bfSkinPosition(address, input.vertex);
    float3 normal = bfHalf4(bfStreamOffset(address, 2) + input.vertex * 8).xyz;
    float4 tangent = bfHalf4(bfStreamOffset(address, 3) + input.vertex * 8);
    float3 bitangent = cross(normal, -tangent.xyz) * tangent.w;
    BfEyeVertex o = (BfEyeVertex)0;
    float3 t, b, n;
    if (firstWeightsOnly != 0) {
        o.world = bfSkinRelative(a, base, local, 0);
        t = bfSkinDirection(a, base, -tangent.xyz);
        b = bfSkinDirection(a, base, bitangent);
        n = bfSkinDirection(a, base, normal);
    } else {
        BfSkin second = bfSkinInputs(address, input.vertex, 11, 13);
        o.world = bfEightRelative(a, second, base, local, 0);
        t = bfEightNormal(a, second, base, -tangent.xyz);
        b = bfEightNormal(a, second, base, bitangent);
        n = bfEightNormal(a, second, base, normal);
    }
    o.clip = skinSurfaceDepth(input);
    o.rowX = float3(t.x, b.x, n.x);
    o.rowY = float3(t.y, b.y, n.y);
    o.rowZ = float3(t.z, b.z, n.z);
    o.uv.xy = bfHalf2(streams.Load(bfStreamOffset(address, 4) + input.vertex * 4));
    return o;
}

// 330c257c、a8aff21a 与 2f0b444b。t4 是独立副切线，t5 为 Float2，骨骼索引从 t7 开始。
BfEyeVertex fullCardVertex(BfVertex input) {
    if (firstWeightsOnly != 0) {
        return bfEyeVertex(input, 68, 0);
    }
    BfFaceVertex v = bfFaceVertex(input, 68, 0, false);
    BfEyeVertex o = (BfEyeVertex)0;
    o.clip = v.clip;
    o.world = v.world;
    o.rowX = v.rowX;
    o.rowY = v.rowY;
    o.rowZ = v.rowZ;
    o.uv = v.uv;
    return o;
}
