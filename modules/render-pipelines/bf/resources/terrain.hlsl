// 963ecb76 与 4e40fd29 直接投影已生成的位置。场景放置后使用当前视图的相对原点。
float4 terrainDepth(BfVertex input) : SV_Position {
    return bfRigidPosition(input, 0).clip;
}

// 3c787fbd %48..77。静态地形沿用同一个位置，分别减去当前和上帧视点。
BfMotionOutput terrainMotion(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 0);
    float3 now = p.world - eye;
    float3 prior = p.world - previousEye;
    BfMotionOutput result;
    result.current = float3(bfProjectRow(clipX, now), bfProjectRow(clipY, now), bfProjectRow(clipW, now));
    result.previous = float3(bfProjectRow(previousX, prior), bfProjectRow(previousY, prior),
        bfProjectRow(previousW, prior));
    result.clip = p.clip;
    return result;
}

struct TerrainDepthOutput {
    float4 clip : SV_Position;
    float2 xz : TEXCOORD0;
};

TerrainDepthOutput terrainMaskedDepth(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 0);
    TerrainDepthOutput output;
    output.clip = p.clip;
    output.xz = p.local.xz;
    return output;
}
