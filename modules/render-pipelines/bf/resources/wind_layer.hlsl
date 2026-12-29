// 27309814 0cf11506 %115..198、c268b80e %158..241 和 %380..463。
#define BF_WIND_LAYER 1
float3 bfLayerWind(float3 local, float3 world, float4 wind, uint packed, bool interpolated) {
    float3 color = float3((packed >> uint3(0, 8, 16)) & 255) / 255;
    precise float3 d = float3(wind.x, 0.00001, wind.z);
    precise float speed = length(d);
    precise float position = dot(local, float3(1, -1, 1));
    precise float phaseValue = interpolated ? wind.w + color.y + position : wind.w + (color.y + position);
    precise float4 a = abs(frac(phaseValue * float4(0.8, 1, 4.1, 6.5) + 0.5) * 2 - 1);
    precise float4 wave = a * a * (3 - 2 * a);
    precise float2 sum = wave.xy + speed * wave.zw * 0.05;
    if (interpolated) {
        float weight = color.z * color.z * speed * rsqrt(dot(d, d));
        float x = wave.x + wave.y + speed * (wave.z + wave.w) * 0.05;
        float3 oscillation = (packed & 255) * (0.2 / 255.0) * float3(x, sum.x + sum.y, sum.x + sum.y);
        return world + d * (weight + oscillation);
    }
    precise float3 travel = (color.z * (color.z * speed)) * normalize(d) + d * (color.x * (sum.x + sum.y)) * 0.2;
    return world + travel;
}

float4 bfLayerWindDepth(BfVertex input, out uint address) {
    BfRigidPosition p = bfRigidPosition(input, 0, 72);
    address = p.address;
    uint packed = streams.Load(bfStreamOffset(address, 2) + 4 * input.vertex);
    float4 wind = winds[instanceRecords.Load(address - 4)].current;
    return bfClothClip(bfLayerWind(p.local, p.world, wind, packed, false));
}

float4 windLayerDepth(BfVertex input) : SV_Position {
    uint address;
    return bfLayerWindDepth(input, address);
}

// f2bf87a5 %15..24 仅输出一组 Half2，后续位置和风权重与双组排列一致。
float4 windSingleMaskDepth(BfVertex input, out float2 uv : TEXCOORD0) : SV_Position {
    uint address;
    float4 clipPosition = bfLayerWindDepth(input, address);
    uv = bfHalf2(streams.Load(bfStreamOffset(address, 3) + input.vertex * 4));
    return clipPosition;
}

float4 windLayerMaskDepth(BfVertex input, out float4 uv : TEXCOORD0) : SV_Position {
    uint address;
    float4 clipPosition = bfLayerWindDepth(input, address);
    uv = float4(bfHalf2(streams.Load(bfStreamOffset(address, 3) + input.vertex * 4)),
        bfHalf2(streams.Load(bfStreamOffset(address, 4) + input.vertex * 4)));
    return clipPosition;
}

// 0e304397 与 c268b80e 共用位置、切线基和三组 UV。
BfLayeredVertex windLayered(BfVertex input) {
    BfLayeredVertex v = bfLayeredVertex(input, false, 72);
    uint address = (firstInstance + v.instanceIndex) * 72 + 4;
    float3 local = bfHalf4(bfStreamOffset(address, 1) + input.vertex * 8).xyz;
    uint packed = streams.Load(bfStreamOffset(address, 9) + input.vertex * 4);
    float4 wind = winds[instanceRecords.Load(address - 4)].current;
    v.clip = bfClothClip(bfLayerWind(local, v.world, wind, packed, false));
    v.world = bfLayerWind(local, v.world, wind, packed, true);
    return v;
}

BfLayeredVertex windLayeredUV4(BfVertex input, out float2 fourth : TEXCOORD9) {
    BfLayeredVertex v = windLayered(input);
    uint address = (firstInstance + v.instanceIndex) * 72 + 4;
    fourth = bfHalf2(streams.Load(bfStreamOffset(address, 7) + input.vertex * 4));
    return v;
}

// 9134f2dd %76..90、%217..223 与 1d8b6ddd %241..244 共用部件位和第三路风权重。
float4 bfWindPartDepth(BfVertex input, out uint address) {
    BfRigidPosition p = bfRigidPosition(input, 2, 72);
    address = p.address;
    uint packed = streams.Load(bfStreamOffset(address, 3) + 4 * input.vertex);
    float4 wind = winds[instanceRecords.Load(address - 4)].current;
    return bfClothClip(bfLayerWind(p.local, p.world, wind, packed, false) * p.enabled);
}

float4 windPartDepth(BfVertex input) : SV_Position {
    uint address;
    return bfWindPartDepth(input, address);
}

float4 windPartMaskDepth(BfVertex input, out float4 uv : TEXCOORD0) : SV_Position {
    uint address;
    float4 position = bfWindPartDepth(input, address);
    uv = float4(bfHalf2(streams.Load(bfStreamOffset(address, 4) + input.vertex * 4)),
        bfHalf2(streams.Load(bfStreamOffset(address, 5) + input.vertex * 4)));
    return position;
}

// 83306e0d %263..266、%489..491 使用原生 72 字节实例。
// 80a856a0 %264..267、%468..470。两条风分支共享可见性，原始实例流在上传时压缩为 72 字节。
BfLayeredVertex windPartUV4(BfVertex input, out float2 fourth : TEXCOORD9) {
    BfLayeredVertex v = bfLayeredVertex(input, true, 72);
    BfRigidPosition p = bfRigidPosition(input, 10, 72);
    fourth = bfHalf2(streams.Load(bfStreamOffset(p.address, 7) + input.vertex * 4));
    uint packed = streams.Load(bfStreamOffset(p.address, 9) + input.vertex * 4);
    float4 wind = winds[instanceRecords.Load(p.address - 4)].current;
    v.clip = bfClothClip(bfLayerWind(p.local, p.world, wind, packed, false) * p.enabled);
    v.world = bfLayerWind(p.local, p.world, wind, packed, true) * p.enabled;
    return v;
}

BfMotionOutput bfWindMotion(BfVertex input, uint partSlot, uint colorSlot = 9) {
    BfRigidPosition p = bfRigidPosition(input, partSlot, 72);
    uint packed = streams.Load(bfStreamOffset(p.address, colorSlot) + input.vertex * 4);
    BfWind wind = winds[instanceRecords.Load(p.address - 4)];
    float3x4 history = bfObject(bfTransformBase(p.address, true, frameTag));
    // 15329ce7 %238..247、%344..355，先从平移中减去各自的眼点。
    float3 current = bfLayerWind(p.local, bfRelative(p.rows, p.local, eye), wind.current, packed, true);
    float3 previous = bfLayerWind(p.local, bfRelative(history, p.local, previousEye), wind.previous, packed, true);
    BfMotionOutput result;
    if (partSlot != 0) {
        // c8a7318b %268..274、%378..383。相机相减位于可见性乘法之后。
        current = bfLayerWind(p.local, p.world, wind.current, packed, true) * p.enabled - eye;
        previous = bfLayerWind(p.local, bfTransform(history, p.local), wind.previous, packed, true) * p.enabled - previousEye;
    }
    result.clip = bfClothClip(bfLayerWind(p.local, p.world, wind.current, packed, false) * p.enabled);
    result.current = float3(bfProjectRow(clipX, current), bfProjectRow(clipY, current), bfProjectRow(clipW, current));
    result.previous = float3(bfProjectRow(previousX, previous), bfProjectRow(previousY, previous),
        bfProjectRow(previousW, previous));
    return result;
}

BfMotionOutput windLayerMotion(BfVertex input) {
    return bfWindMotion(input, 0);
}

BfMotionOutput windPartMotion(BfVertex input) {
    return bfWindMotion(input, 10);
}
