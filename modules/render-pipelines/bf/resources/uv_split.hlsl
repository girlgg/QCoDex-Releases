// 1e1f037f %84..190。t2 原始法线和变换后的切线基分别插值。
BfLayeredVertex staticSplit(BfVertex input) {
    BfLayeredVertex v = bfLayeredVertex(input, false, 68, false);
    uint address = bfInstanceAddress(v.instanceIndex);
    v.origin = bfHalf4(bfStreamOffset(address, 2) + input.vertex * 8).xyz;
    return v;
}

// 85361483 %22..111。无 set0，像素阶段将实例变换后的法线再投到插值切线基。
BfGBuffer splitGBuffer(BfLayeredVertex v) {
    uint base = bfTransformBase(bfInstanceAddress(v.instanceIndex), false, 0);
    float3 local = normalize(mul((float3x3)bfObject(base), v.origin));
    float3 mapped = mul(float3x3(v.rowX, v.rowY, v.rowZ), local);
    float mask = v.uv.x > 0.17 ? 0 : 1;
    float rg = 0.187820777 + mask * 0.0280397534;
    float blue = 0.0612460598 + mask * 0.154614478;
    return bfProjectedOutput(mapped, normalize(eye - v.world), float4(rg, rg, blue, 0.5), 0.5, mask, 1, 1);
}
