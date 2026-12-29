// f28c0ab1 与 5d9d5ef4 仍由 t9 取旋转权重，均不读取 t10 部件位图。
bool bfRotorParts() {
#ifdef BF_ROTOR_UV4
    return (params.layer_program & 1) == 0;
#else
    return true;
#endif
}

// 6cfc7d0c 和 6a322983 的运动常量经来源核对后从表面参数表读取。
float3 bfRotorPoint(BfRigidPosition p, float3x4 rows, uint vertex, float time, out float3x3 rotation) {
#ifdef BF_PROJECTED_LAYER
    const uint row = 59;
#elif defined(BF_ROTOR_WEIGHTED)
    const uint row = 23;
#else
    const uint row = 17;
#endif
    float3 pivot = asfloat(params.surface_words[row].yzw);
    float3 axis = asfloat(params.surface_words[row + 1].yzw);
    float rate = bfRotorRate(p.address, 9, vertex, params.surface_words[row + 3].x, asfloat(params.surface_words[row + 2].x));
    rotation = bfRotorMatrix(mul((float3x3)rows, axis), rate * time);
    return bfRotorWorld(p, rows, pivot, rotation);
}

#ifdef BF_ROTOR_WEIGHTED
BfLayeredVertex rotorWeighted(BfVertex input, out float regionWeight : TEXCOORD9) {
#else
BfLayeredVertex rotorSurface(BfVertex input, out float2 fourth : TEXCOORD9) {
#endif
    BfRigidPosition p = bfRigidPosition(input, bfRotorParts() ? 10 : 0, 72);
    BfLayeredVertex v = bfLayeredVertex(input, bfRotorParts(), 72);
#ifdef BF_ROTOR_WEIGHTED
    // 5ea945d4 %156 用同一顶点颜色的 R 作混合权重，速率另按通道选择。
    regionWeight = float(streams.Load(bfStreamOffset(p.address, 9) + input.vertex * 4) & 255) / 255;
#else
    fourth = bfHalf2(streams.Load(bfStreamOffset(p.address, 7) + input.vertex * 4));
#endif
    float3x3 rotation;
    v.world = bfRotorPoint(p, p.rows, input.vertex, phase, rotation);
    v.clip = bfRotorClip(v.world);
    float3x3 basis = mul(rotation, float3x3(v.rowX, v.rowY, v.rowZ));
    v.rowX = basis[0];
    v.rowY = basis[1];
    v.rowZ = basis[2];
    return v;
}

#ifdef BF_PROJECTED_LAYER
// 8b88bd6d 与 6cfc7d0c 共用旋转基，四套 UV 和选择索引按 532b5057 的输入重新排列。
BfProjectedVertex rotorProjected(BfVertex input) {
    float2 fourth;
    BfLayeredVertex v = rotorSurface(input, fourth);
    BfProjectedVertex result;
    result.world = v.world;
    result.originY = v.origin.y;
    result.uv = v.uv;
    result.extra = float4(v.overlayUV, fourth);
    result.rowX = v.rowX;
    result.rowY = v.rowY;
    result.rowZ = v.rowZ;
    result.selector = v.indices.x;
    result.clip = v.clip;
    return result;
}
#endif

BfMotionOutput rotorMotion(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, bfRotorParts() ? 10 : 0, 72);
    float3x4 priorRows = bfObject(bfTransformBase(p.address, true, frameTag));
    float3x3 rotation;
    float3 prior = bfRotorPoint(p, priorRows, input.vertex, previousPhase, rotation) - previousEye;
    BfMotionOutput result;
    result.clip = bfRotorClip(bfRotorPoint(p, p.rows, input.vertex, phase, rotation));
    result.current = result.clip.xyw;
    result.previous = float3(bfProjectRow(previousX, prior), bfProjectRow(previousY, prior),
        bfProjectRow(previousW, prior));
    return result;
}
