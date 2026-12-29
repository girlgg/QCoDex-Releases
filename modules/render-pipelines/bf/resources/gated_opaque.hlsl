struct BfPositionGate {
    uint4 gate_words[1];
    uint draw_flags;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfPositionGate> params;

// 2a6a50f3、6c1843c1 %30..107。开关关闭时使用世界原点，再减眼点投影。
float4 bfGatedClip(BfRigidPosition p, out float3 relative) {
    precise float3 world = params.gate_words[0].x == 0 ? 0 : p.world;
    precise float3 v = world - eye;
    relative = v;
    return float4(bfProjectRow(clipX, v), bfProjectRow(clipY, v),
        bfProjectRow(clipZ, v), bfProjectRow(clipW, v));
}

float4 gatedOpaque(BfVertex input) : SV_Position {
    float3 relative;
    return bfGatedClip(bfRigidPosition(input, 0), relative);
}

float4 gatedDepth(BfVertex input) : SV_Position {
    float3 relative;
    return bfGatedClip(bfRigidPosition(input, 0), relative);
}

// dad1456e %149..181、%208..213。当前帧和精确裁剪位置受开关控制，历史帧仍使用上一对象矩阵。
BfMotionOutput gatedMotion(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 0);
    float3x4 last = bfObject(bfTransformBase(p.address, true, frameTag));
    float3 prior = bfRelative(last, p.local, previousEye);
    float3 now;
    BfMotionOutput result;
    result.clip = bfGatedClip(p, now);
    result.current = float3(bfProjectRow(clipX, now), bfProjectRow(clipY, now), bfProjectRow(clipW, now));
    result.previous = float3(bfProjectRow(previousX, prior), bfProjectRow(previousY, prior),
        bfProjectRow(previousW, prior));
    return result;
}

// 1115e8bb %2..6。保留 HDR 曝光与倒数相乘的顺序。
float4 exposureProduct() : SV_Target0 {
    return float4(hdrExposure * inverseHdrExposure, 0, 0, 1);
}
