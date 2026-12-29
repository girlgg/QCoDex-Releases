// 27309814 2b35fcaa %100..183、ff9892b0 %168..245。绿色通道平滑调制风位移。
float3 bfCableWorld(BfRigidPosition p, float3x4 rows, float4 wind, float green) {
    precise float3 world = bfTransform(rows, p.local);
    precise float angle = (wind.w + (world.x + world.y + world.z) * 0.1) * 5;
    float speed = length(wind.xyz);
    float c = cos(angle);
    float lateral = speed * (2 * c);
    float3 oscillation = float3(lateral, speed * (c + sin(angle * 2)), lateral);
    float3 travel = float3(wind.x, max(0, wind.y), wind.z) + mul((float3x3)rows, oscillation);
    return (world + green * green * (3 - 2 * green) * travel) * p.enabled;
}

float bfCableWeight(uint address, uint vertex) {
    return float((streams.Load(bfStreamOffset(address, 9) + vertex * 4) >> 8) & 255) / 255;
}

float4 windCableDepth(BfVertex input) : SV_Position {
    BfRigidPosition p = bfRigidPosition(input, 10, 72);
    return bfClothClip(bfCableWorld(p, p.rows, winds[instanceRecords.Load(p.address - 4)].current,
        bfCableWeight(p.address, input.vertex)));
}

BfMotionOutput windCableMotion(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 10, 72);
    BfWind wind = winds[instanceRecords.Load(p.address - 4)];
    float green = bfCableWeight(p.address, input.vertex);
    float3x4 history = bfObject(bfTransformBase(p.address, true, frameTag));
    float3 previous = bfCableWorld(p, history, wind.previous, green) - previousEye;
    BfMotionOutput result;
    result.clip = bfClothClip(bfCableWorld(p, p.rows, wind.current, green));
    result.current = result.clip.xyw;
    result.previous = float3(bfProjectRow(previousX, previous), bfProjectRow(previousY, previous),
        bfProjectRow(previousW, previous));
    return result;
}

struct BfWindCableVertex {
    float4 clip : SV_Position;
    float3 world : TEXCOORD0;
    float3 normal : TEXCOORD1;
};

// 8ec159d7 %252..260、ea146e84 %226..228。三轴位移的系数均为常量零。
// 两组着色器保留 72 字节记录。09d764ad 使用 t8 的部件位图，f7df8d99 不读取部件。
BfWindCableVertex bfFixedCable(BfRigidPosition p, uint vertex) {
    BfWindCableVertex v;
    v.world = p.world;
    v.clip = p.clip;
    float3 n = bfHalf4(bfStreamOffset(p.address, 2) + 8 * vertex).xyz;
    v.normal = normalize(mul((float3x3)p.rows, n));
    return v;
}

BfWindCableVertex partCable(BfVertex input) {
    return bfFixedCable(bfRigidPosition(input, 7, 72), input.vertex);
}

BfWindCableVertex staticCable72(BfVertex input) {
    return bfFixedCable(bfRigidPosition(input, 0, 72), input.vertex);
}

float4 partCableDepth(BfVertex input) : SV_Position {
    return bfRigidPosition(input, 7, 72).clip;
}

// 8625174a %27..48。t8 的部件索引偏移位于变换地址后 28 字节。
BfMotionOutput partCableMotion(BfVertex input) {
    return bfPlantMotion(input, 7, 72);
}

float4 staticCable72Depth(BfVertex input) : SV_Position {
    return bfRigidPosition(input, 0, 72).clip;
}

// 68d64f50 %90..103、%256..269。像素阶段仅用切线基第三列。
BfWindCableVertex windCable(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 10, 72);
    BfWindCableVertex v;
    v.world = bfCableWorld(p, p.rows, winds[instanceRecords.Load(p.address - 4)].current,
        bfCableWeight(p.address, input.vertex));
    v.clip = bfClothClip(v.world);
    float3 n = bfHalf4(bfStreamOffset(p.address, 2) + 8 * input.vertex).xyz;
    v.normal = normalize(mul((float3x3)p.rows, n));
    return v;
}

[[vk::binding(0, 1)]] cbuffer BfWindCableParams {
    uint4 surface_words;
    float3 tint_color;
    uint draw_flags;
    float surface_scalar;
    uint cable_layout;
};

// 1c9fed00 %9..34，颜色和标量均来自 cb1[0]，无贴图输入。
BfGBuffer windCableGBuffer(BfWindCableVertex v) {
    float4 color = saturate(asfloat(surface_words));
    return bfProjectedOutput(v.normal, normalize(eye - v.world), color, 0.5, 0, 1, 1);
}
