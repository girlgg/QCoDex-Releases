// c14406ae %26..43 由 t10 低半字读取部件号。该排列没有独立相机预深度。
float4 rigidForwardOpaque(BfVertex input) : SV_Position {
    return bfRigidPosition(input, 10).clip;
}

// 802c04df %1..4。普通视图在 6070e7b..6070ed8 将同一曝光同时写到 +2080 和 +2084。
// 原生前向布局的 cb4[274].w 在当前视图缓冲中使用已准备的场景曝光。
float4 halfExposure() : SV_Target0 {
    return float4((0.5 * hdrExposure).xxx, 1);
}
