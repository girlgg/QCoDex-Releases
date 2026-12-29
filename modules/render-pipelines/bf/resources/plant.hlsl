// 5682ae1b %204..286，静风时转角和位移均为零。保留 72 字节记录和独立位置流。
float4 stemDepth(BfVertex input) : SV_Position {
    return bfRigidPosition(input, 0, 72).clip;
}

float4 matrixWindStemDepth(BfVertex input) : SV_Position {
    return bfRigidPosition(input, 2, 72, true).clip;
}

float4 partStemDepth(BfVertex input) : SV_Position {
    return bfRigidPosition(input, 2, 72).clip;
}

BfMotionOutput bfPlantMotion(BfVertex input, uint partSlot, uint stride) {
    BfRigidPosition p = bfRigidPosition(input, partSlot, stride);
    float3x4 prior = bfObject(bfTransformBase(p.address, true, frameTag));
    BfMotionOutput result;
#ifdef BF_BRANCH_WIND
    float3x3 rotation;
    precise float3 current = bfBranchPosition(p.address, input.vertex, 7, p.rows, 0,
        bfTransform(p.rows, p.local), false, true, rotation) * p.enabled - eye;
    precise float3 relative = bfBranchPosition(p.address, input.vertex, 7, prior, 0,
        bfTransform(prior, p.local), true, true, rotation) * p.enabled - previousEye;
    result.current = float3(bfProjectRow(clipX, current), bfProjectRow(clipY, current), bfProjectRow(clipW, current));
#else
    precise float3 relative = bfTransform(prior, p.local) * p.enabled - previousEye;
    result.current = p.clip.xyw;
#endif
    result.previous = float3(bfProjectRow(previousX, relative), bfProjectRow(previousY, relative),
        bfProjectRow(previousW, relative));
    result.clip = p.clip;
    return result;
}

BfMotionOutput plantMotion(BfVertex input) {
    return bfPlantMotion(input, 0, 72);
}

BfMotionOutput partPlantMotion(BfVertex input) {
    return bfPlantMotion(input, 8, 72);
}

BfMotionOutput rigidLeafMotion(BfVertex input) {
    return bfPlantMotion(input, 8, 68);
}
