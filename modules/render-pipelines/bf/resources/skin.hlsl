// Float3 和 Half4 排列只在 t1 的步长与解码不同，法线和切线仍为 Half4。
float3 bfSkinPosition(uint streamAddress, uint vertex) {
    uint position = bfStreamOffset(streamAddress, 1);
    if (floatPosition != 0) {
        return asfloat(streams.Load3(position + vertex * 12));
    }
    return bfHalf4(position + vertex * 8).xyz;
}

// 27309814 VS 7e21354d %67..108。原始索引为四个小端 ushort，权重为四个 UNORM8。
struct BfSkin {
    uint4 joints;
    float4 weights;
};

BfSkin bfSkinInputs(uint address, uint vertex, uint indicesSlot, uint weightsSlot) {
    uint2 indices = streams.Load2(bfStreamOffset(address, indicesSlot) + vertex * 8);
    uint packed = streams.Load(bfStreamOffset(address, weightsSlot) + vertex * 4);
    BfSkin skin;
    skin.joints = uint4(indices.x & 65535, indices.x >> 16, indices.y & 65535, indices.y >> 16);
    skin.weights = float4((packed >> uint4(0, 8, 16, 24)) & 255) / 255.0;
    return skin;
}

// %109..264 在骨骼空间加权完成后才加 t66 的实例原点。
float3 bfSkinPoint(BfSkin skin, uint base, float3 local) {
    precise float3 sum = 0;
    [unroll]
    for (uint i = 0; i < 4; ++i) {
        uint row = base + 5 + 3 * skin.joints[i];
        float3x4 pose = float3x4(transforms[row], transforms[row + 1], transforms[row + 2]);
        sum += skin.weights[i] * bfTransform(pose, local);
    }
    return transforms[base + 1].xyz + sum;
}

// 0a32e716 %156..590。高位标识已在上传时经两套骨骼来源映射，交错累加两组权重。
float3 bfEightPoint(BfSkin a, BfSkin b, uint base, float3 local) {
    precise float3 sum = 0;
    [unroll]
    for (uint i = 0; i < 4; ++i) {
        uint ra = base + 5 + 3 * a.joints[i];
        uint rb = base + 5 + 3 * b.joints[i];
        sum += a.weights[i] * bfTransform(float3x4(transforms[ra], transforms[ra + 1], transforms[ra + 2]), local);
        sum += b.weights[i] * bfTransform(float3x4(transforms[rb], transforms[rb + 1], transforms[rb + 2]), local);
    }
    return transforms[base + 1].xyz + sum;
}

float4 skinEightDepth(BfVertex input) : SV_Position {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = bfInstanceAddress(index);
    uint base = bfTransformBase(address, false, 0);
    BfSkin a = bfSkinInputs(address, input.vertex, 2, 4);
    // c709dabf 的权重在 t4，t3、t5 虽有物理流但不参与蒙皮。
    if (firstWeightsOnly != 0) {
        precise float3 v = bfSkinPoint(a, base, bfSkinPosition(address, input.vertex)) - eye;
        return float4(bfProjectRow(clipX, v), bfProjectRow(clipY, v), bfProjectRow(clipZ, v), bfProjectRow(clipW, v));
    }
    BfSkin b = bfSkinInputs(address, input.vertex, 3, 5);
    precise float3 relative = bfEightPoint(a, b, base, bfSkinPosition(address, input.vertex)) - eye;
    return float4(bfProjectRow(clipX, relative), bfProjectRow(clipY, relative),
        bfProjectRow(clipZ, relative), bfProjectRow(clipW, relative));
}

float4 skinDepth(BfVertex input) : SV_Position {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = (firstInstance + index) * 68;
    uint base = bfTransformBase(address, false, 0);
    float3 local = bfSkinPosition(address, input.vertex);
    precise float3 relative = bfSkinPoint(bfSkinInputs(address, input.vertex, 2, 3), base, local) - eye;
    return float4(bfProjectRow(clipX, relative), bfProjectRow(clipY, relative),
        bfProjectRow(clipZ, relative), bfProjectRow(clipW, relative));
}

// 160dea01 的 t2、t3 为四权重索引和权重，t4 是相机和独立阴影共用的 Half2。
float4 skinScrollDepth(BfVertex input, out float2 uv : TEXCOORD0) : SV_Position {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = (firstInstance + index) * 68;
    uv = bfHalf2(streams.Load(bfStreamOffset(address, 4) + input.vertex * 4));
    return skinDepth(input);
}

float3 bfSkinRelative(BfSkin skin, uint base, float3 local, float3 origin) {
    float3 sum = transforms[base + 1].xyz - origin;
    [unroll]
    for (uint i = 0; i < 4; ++i) {
        uint row = base + 5 + 3 * skin.joints[i];
        float3x4 pose = float3x4(transforms[row], transforms[row + 1], transforms[row + 2]);
        sum += skin.weights[i] * bfTransform(pose, local);
    }
    return sum;
}

float3 bfSkinDirection(BfSkin skin, uint base, float3 direction) {
    float3 n = 0;
    [unroll]
    for (uint i = 0; i < 4; ++i) {
        uint row = base + 5 + 3 * skin.joints[i];
        float3x3 basis = float3x3(transforms[row].xyz, transforms[row + 1].xyz, transforms[row + 2].xyz);
        n += mul(basis, direction * skin.weights[i]);
    }
    return normalize(n);
}

// 1ba018a4 %284..310、%444..470 先减眼点，光栅位置另按深度次序计算。
BfMotionOutput skinMotion(BfVertex input) {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = (firstInstance + index) * 68;
    uint base = bfTransformBase(address, false, 0);
    uint prior = bfTransformBase(address, true, frameTag);
    BfSkin skin = bfSkinInputs(address, input.vertex, 10, 12);
    float3 local = bfSkinPosition(address, input.vertex);
    float3 a = bfSkinRelative(skin, base, local, eye);
    float3 b = bfSkinRelative(skin, prior, local, previousEye);
    BfMotionOutput result;
    result.current = float3(bfProjectRow(clipX, a), bfProjectRow(clipY, a), bfProjectRow(clipW, a));
    result.previous = float3(bfProjectRow(previousX, b), bfProjectRow(previousY, b), bfProjectRow(previousW, b));
    precise float3 v = bfSkinPoint(skin, base, local) - eye;
    result.clip = float4(bfProjectRow(clipX, v), bfProjectRow(clipY, v), bfProjectRow(clipZ, v), bfProjectRow(clipW, v));
    return result;
}

float3 bfEightNormal(BfSkin a, BfSkin b, uint base, float3 v) {
    float3 n = 0;
    [unroll]
    for (uint i = 0; i < 4; ++i) {
        uint ra = base + 5 + 3 * a.joints[i];
        uint rb = base + 5 + 3 * b.joints[i];
        n += mul(float3x3(transforms[ra].xyz, transforms[ra + 1].xyz, transforms[ra + 2].xyz), v) * a.weights[i];
        n += mul(float3x3(transforms[rb].xyz, transforms[rb + 1].xyz, transforms[rb + 2].xyz), v) * b.weights[i];
    }
    return normalize(n);
}

float3 bfEightRelative(BfSkin a, BfSkin b, uint base, float3 local, float3 origin) {
    float3 sum = transforms[base + 1].xyz - origin;
    [unroll]
    for (uint i = 0; i < 4; ++i) {
        uint ra = base + 5 + 3 * a.joints[i];
        uint rb = base + 5 + 3 * b.joints[i];
        sum += a.weights[i] * bfTransform(float3x4(transforms[ra], transforms[ra + 1], transforms[ra + 2]), local);
        sum += b.weights[i] * bfTransform(float3x4(transforms[rb], transforms[rb + 1], transforms[rb + 2]), local);
    }
    return sum;
}
