// 9f48d131 的变形中心在 cb1+16，0fda575a 的在 +48。
#ifdef BF_RADIAL_DETAIL
static const uint radialCenterRow = 1;
#else
static const uint radialCenterRow = 3;
#endif

float3 bfRadialWorld(BfRigidPosition p, float3x4 rows, out float coverage) {
    float4 center = asfloat(params.surface_words[radialCenterRow]);
    float radius = asfloat(params.surface_words[radialCenterRow + 2].z);
    float amount = asfloat(instanceRecords.Load(p.address - 4));
    float3 offset = bfRadialOffset(p.local, (float3x3)rows, center.xyz, radius, amount, center.w,
        asfloat(params.surface_words[radialCenterRow + 1].w), coverage);
    return (bfTransform(rows, p.local) + mul((float3x3)rows, offset)) * p.enabled;
}

float4 bfRadialClip(float3 world) {
    precise float3 relative = world - eye;
    return float4(bfProjectRow(clipX, relative), bfProjectRow(clipY, relative),
        bfProjectRow(clipZ, relative), bfProjectRow(clipW, relative));
}

BfLayeredVertex radialSurface(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 10, 72);
    BfLayeredVertex v = bfLayeredVertex(input, true, 72, false);
    v.world = bfRadialWorld(p, p.rows, v.origin.x);
    v.clip = bfRadialClip(v.world);
    v.origin.y = p.rows[1].w;
    v.uv.zw = bfHalf2(streams.Load(bfStreamOffset(p.address, 5) + input.vertex * 4));
#ifndef BF_RADIAL_DETAIL
    v.overlayUV = bfHalf2(streams.Load(bfStreamOffset(p.address, 7) + input.vertex * 4));
#endif
    return v;
}

BfMotionOutput radialMotion(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 10, 72);
    float3x4 priorRows = bfObject(bfTransformBase(p.address, true, frameTag));
    float amount;
    float3 prior = bfRadialWorld(p, priorRows, amount) - previousEye;
    BfMotionOutput result;
    result.clip = bfRadialClip(bfRadialWorld(p, p.rows, amount));
    result.current = result.clip.xyw;
    result.previous = float3(bfProjectRow(previousX, prior), bfProjectRow(previousY, prior),
        bfProjectRow(previousW, prior));
    return result;
}

// 0fda575a %37..214、%236..384。变形系数在插值后参与 t34 的两路法线解码。
BfGBuffer radialGBuffer(BfLayeredVertex v) {
    float4 base = colorMap.SampleBias(surfaceSampler, v.uv.xy, mipBias);
    float4 packed = normalMap.SampleBias(surfaceSampler, v.uv.xy, mipBias);
    uint4 routes = params.surface_words[radialCenterRow + 5];
    float4 weights = asfloat(params.surface_words[radialCenterRow + 3]);
    float4 detail = asfloat(params.surface_words[radialCenterRow + 4]);
    bool allColor = routes.x != 0;
    float3 target = asfloat(params.surface_words[radialCenterRow + 1].xyz);
    float3 color = lerp(base.rgb, bfDetailOverlay(base.rgb, target), allColor ? 1 : packed.w);
    uint address = (firstInstance + v.instanceIndex) * 72 + 4;
    float3x4 rows = bfObject(bfTransformBase(address, false, frameTag));
    float scale = asuint(detail.w) != 0 ? length(float3(rows[0].x, rows[1].x, rows[2].x)) : 1;
    float2 uv = scale * v.uv.zw * asfloat(params.surface_words[radialCenterRow + 2].xy);
    float4 layer = detailColorMap.SampleBias(surfaceSampler, uv, mipBias);
    color = lerp(color, bfDetailOverlay(color, layer.rgb), weights.z);
    float scalar = asuint(detail.z) != 0 ? bfProjectedCurve(asfloat(params.surface_words[0]), base.w) : base.w;
    scalar = lerp(scalar, scalar * 2 * layer.w, weights.w);
    float mask = !allColor && routes.w == 0 ? packed.z : 0;
    float4 micro = detailNormalMap.SampleBias(surfaceSampler, uv, mipBias);
    float3x3 basis = float3x3(v.rowX, v.rowY, v.rowZ);
    float2 xy = lerp(float2(0, 1), packed.xy, v.origin.x);
    float3 mapped = bfThirdNormal(v.world, uv, mul(basis, bfProjectedNormal(xy)),
        bfProjectedNormal((micro.xy - 0.5) * detail.x + 0.5));
    float a = allColor || routes.w == 1 ? packed.z : 1;
    float b = allColor ? saturate((packed.w - asfloat(routes.y)) / (asfloat(routes.z) - asfloat(routes.y)))
                       : routes.w == 2 ? packed.z : 1;
    a = lerp(a, a * micro.z, detail.y);
    b = asuint(weights.y) != 0 ? lerp(b, b * micro.w, detail.y) : 1;
    float3 axis = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));
    float coefficient = 0.5;
#ifdef BF_RADIAL_DETAIL
    // 9f48d131 %372..440，仅使用高度调制；+116 是开关。
    bfHeightFactors(params.collection_words[0], params.collection_words[1], params.surface_words[7].y != 0,
        v.world.y, mask, color, coefficient, scalar);
#else
    float4 c9 = asfloat(params.surface_words[9]);
    float4 c10 = asfloat(params.surface_words[10]);
    float4 c11 = asfloat(params.surface_words[11]);
    float4 c12 = asfloat(params.surface_words[12]);
    bfApplySurfaceLayer(asfloat(params.surface_words[1]), asfloat(params.surface_words[2]), c9.xy,
        float4(c9.zw, c10.xy), float4(c10.zw, c11.xy), float4(c11.zw, c12.xy), float4(c12.zw, 0, 0),
        params.collection_words, surfaceSampler, v.world, v.world.y - v.origin.y, v.overlayUV,
        axis, a, b, color, scalar, coefficient, mask, mapped);
    bfHeightFactors(params.collection_words[0], params.collection_words[1], params.surface_words[13].x != 0,
        v.world.y, mask, color, coefficient, scalar);
#endif
    return bfProjectedOutput(mapped, normalize(eye - v.world), float4(color, scalar), coefficient, mask, saturate(a), saturate(b));
}
