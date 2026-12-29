// d71546c2。像素输入只消费切线基的第三列，省去未使用的切线和副切线。
float4 bfConstantPosition(BfVertex input, bool matrixPart, out float3 world, out float3 normal) {
    BfRigidPosition p = bfRigidPosition(input, matrixPart ? 10 : 0, 68, matrixPart);
    float3 n = bfHalf4(bfStreamOffset(p.address, 2) + input.vertex * 8).xyz;
    normal = normalize(mul((float3x3)p.rows, n));
    world = p.world;
    return p.clip;
}

float4 constantVertex(BfVertex input, out float3 world : TEXCOORD0, out float3 normal : TEXCOORD1) : SV_Position {
    return bfConstantPosition(input, false, world, normal);
}

float4 matrixConstant(BfVertex input, out float3 world : TEXCOORD0, out float3 normal : TEXCOORD1) : SV_Position {
    return bfConstantPosition(input, true, world, normal);
}

// 87e3b710 %8..125。没有材质资源，RT1.rgb 为程序常量 0.214041144，RT2.xyz 为零。
BfGBuffer constantGBuffer(float3 world : TEXCOORD0, float3 normal : TEXCOORD1) {
    return bfProjectedOutput(normal, normalize(eye - world), float4(0.214041144.xxx, 0.5), 0, 0, 1, 1);
}
