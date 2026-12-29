struct BfRotorDepth {
    uint4 rotation_words[3];
    uint draw_flags;
    uint static_rotor;
};
[[vk::binding(0,1)]] ConstantBuffer<BfRotorDepth> rotor;

float4 rotorDepth(BfVertex input) : SV_Position {
    BfRigidPosition p = bfRigidPosition(input, rotor.static_rotor != 0 ? 0 : 2, 72);
    float4 axis = asfloat(rotor.rotation_words[1]);
    float rate = bfRotorRate(p.address, rotor.static_rotor != 0 ? 2 : 3, input.vertex, rotor.rotation_words[2].x, axis.w);
    float3x3 rotation = bfRotorMatrix(mul((float3x3)p.rows, axis.xyz), rate * phase);
    return bfRotorClip(bfRotorWorld(p, p.rows, asfloat(rotor.rotation_words[0].xyz), rotation));
}
