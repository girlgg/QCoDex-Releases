[[vk::binding(1, 1)]] Texture2D<float4> maskMap;
[[vk::binding(2, 1)]] SamplerState maskSampler;

// 912a1d54 的 68 字节记录只取 t1 位置和 t2 UV。
float4 staticLeafShadow(BfVertex input, out float2 uv : TEXCOORD0) : SV_Position {
    BfRigidPosition p = bfRigidPosition(input, 0);
    uv = bfHalf2(streams.Load(bfStreamOffset(p.address, 2) + input.vertex * 4));
    return p.clip;
}

float4 leafShadow(BfVertex input, out float2 uv : TEXCOORD0) : SV_Position {
    BfRigidPosition p = bfRigidPosition(input, 0, 72);
    uv = bfHalf2(streams.Load(bfStreamOffset(p.address, 3) + input.vertex * 4));
    return p.clip;
}

float4 partLeafShadow(BfVertex input, out float2 uv : TEXCOORD0) : SV_Position {
    BfRigidPosition p = bfRigidPosition(input, 2, 72);
    uv = bfHalf2(streams.Load(bfStreamOffset(p.address, 4) + input.vertex * 4));
    return p.clip;
}

// 3938f96f %14..23。无风记录前缀，部件掩码和 UV 分别为 t2、t3。
float4 rigidLeafShadow(BfVertex input, out float2 uv : TEXCOORD0) : SV_Position {
    BfRigidPosition p = bfRigidPosition(input, 2);
    uv = bfHalf2(streams.Load(bfStreamOffset(p.address, 3) + input.vertex * 4));
    return p.clip;
}

// c5ac9c01、9a6849cb %6..13，独立阴影视图启用裁切。0x41f200c0 的最小 LOD 为 2，采样指令另加 2。
void leafShadowCoverage(float2 uv : TEXCOORD0) {
    float level = maskMap.CalculateLevelOfDetailUnclamped(maskSampler, uv);
    clip(maskMap.SampleLevel(maskSampler, uv, clamp(level + 2, 2, 15)).x - 0.5);
}
