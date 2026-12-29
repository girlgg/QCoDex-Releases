#ifdef BF_BRANCH_WIND
// 27309814 fa880689、0b978178、fe8316b5、1adb6228、a5bb6008、f5cbcbbf。
// 观察器将本地 t2 合入软件顶点缓冲。风场每项 64 字节，前两行是当前和上一帧。
[[vk::binding(19, 0)]] StructuredBuffer<float4> branchHistory;

float3 bfBranchUnit(float3 v) {
    return all(v == 0) ? 0 : v * rsqrt(dot(v, v));
}

float3 bfBranchPosition(uint address, uint vertex, uint weightSlot, float3x4 rows,
    float3 translation, float3 world, bool previous, bool motion, out float3x3 rotation) {
    rotation = float3x3(1,0,0, 0,1,0, 0,0,1);
    uint pair = streams.Load(bfStreamOffset(address, weightSlot) + vertex * 4);
    uint branch = ((pair & 255u) * 256u) / 255u;
    if (branch == 0) {
        return world;
    }
    uint pivot = branch * 2 - 1;
    uint start = bfStreamOffset(address, 16) + pivot * 8;
    float3 a = bfTransform(rows, bfHalf4(start).xyz) + translation;
    float3 b = bfTransform(rows, bfHalf4(start + 8).xyz) + translation;
    float3 direction = bfBranchUnit(b - a);
    uint slot = instanceRecords.Load(address - 4);
    float4 wind = branchHistory[slot * 4 + (previous ? 1 : 0)];
    float3 flow = bfBranchUnit(wind.xyz);
    float3 axis = cross(direction, flow);
    float speed = length(wind.xyz);
    float alignment = abs(dot(flow, direction));
    float influence = 1.0 - alignment * alignment;
    uint h = pivot * 1025u;
    h = (h ^ (h >> 6)) * 9u;
    h = (h ^ (h >> 11)) * 32769u;
    float g = float((pair >> 8) & 255u);
    float angle;
    if (motion) {
        // f5cbcbbf %289..305、%464..480 使用合并常量。
        float bend = saturate(speed) * 1.0210175514 * saturate(g * 0.00588235306);
        float phase = float(h) * 1.46291812e-9 + g * 0.00470588263 + wind.w * 7.5;
        angle = (g * 0.000392156857 * sin(phase) * saturate(speed * 5) + bend) * influence;
    } else {
        float weight = g / 255.0;
        float bend = saturate(speed) * influence * 1.57079637 * 0.65 * saturate(weight * 1.5);
        float phase = float(h) * 2.32830643654e-10 * 6.28318548 + (weight * 1.2 + wind.w * 7.5);
        angle = bend + saturate(speed * 5) * (weight * (sin(phase) * influence) * 0.1);
    }
    // 原生轴未再次归一化。保留枢轴减加及其浮点舍入。
    float s, c;
    sincos(angle, s, c);
    float3 d = axis * (1.0 - c);
    rotation = float3x3(
        c + axis.x * d.x, axis.y * d.x - axis.z * s, axis.x * d.z + axis.y * s,
        axis.y * d.x + axis.z * s, c + axis.y * d.y, axis.z * d.y - axis.x * s,
        axis.x * d.z - axis.y * s, axis.z * d.y + axis.x * s, c + axis.z * d.z);
    return a + mul(rotation, world - a);
}
#endif

// VS 2c840739、fd6ae11d、7b1207fd。软件顶点流合并到一个只读缓冲，实例内各偏移按字节重定位。
struct BfRigidPosition {
    uint index;
    uint address;
    float enabled;
    float3 local;
    float3x4 rows;
#ifdef BF_BRANCH_WIND
    float3x3 branchRotation;
    float3 originalWorld;
#endif
    float3 world;
    float4 clip;
};

BfRigidPosition bfRigidPosition(BfVertex input, uint partSlot, uint recordSize = 68, bool partMatrix = false) {
    BfRigidPosition p;
    p.index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    p.address = (firstInstance + p.index) * recordSize + (recordSize == 100 ? 32 : recordSize == 668 ? 408 : recordSize == 80 ? 12 : recordSize == 72 ? 4 : recordSize == 116 ? 28 : recordSize == 104 || recordSize == 92 ? 24 : recordSize == 96 ? 20 : 0);
    uint base = bfTransformBase(p.address, false, 0);
    p.enabled = 1;
    uint bit = 0;
    if (partSlot != 0) {
        bit = streams.Load(bfStreamOffset(p.address, partSlot) + input.vertex * 4) & 65535;
    }
    if (partSlot != 0 && !partMatrix) {
        uint word = asuint(transforms[base + 4 + (bit >> 7)][(bit >> 5) & 3]);
        p.enabled = float((word >> (bit & 31)) & 1);
    }
    // 4e135560、c0b705af、90d10681、81f0375d 和 fffc13fa 的 t1 为 Float3。
    uint positionBase = bfStreamOffset(p.address, 1);
    if (floatPosition != 0) {
        p.local = asfloat(streams.Load3(positionBase + input.vertex * 12));
    } else {
        p.local = bfHalf4(positionBase + input.vertex * 8).xyz;
    }
    if (partMatrix) {
        // 8ebed71a %67..118、552f25c0 %67..170。三行矩阵已含部件平移，最后才加放置平移。
        p.rows = bfObject(base + 4 + 3 * bit);
        p.world = bfTransform(p.rows, p.local) + transforms[base + 1].xyz;
    } else {
        p.rows = bfObject(base);
        p.world = bfTransform(p.rows, p.local) * p.enabled;
    }
#ifdef BF_BRANCH_WIND
    // 219718c6 %192..263。端点与顶点共用部件矩阵，然后加整株平移。
    float3 translation = partMatrix ? transforms[base + 1].xyz : 0;
    p.originalWorld = partMatrix ? p.world : bfTransform(p.rows, p.local);
    p.world = bfBranchPosition(p.address, input.vertex, partSlot == 8 ? 7 : 3, p.rows,
        translation, p.originalWorld, false, false, p.branchRotation) * p.enabled;
#endif
    precise float3 relative = p.world - eye;
    p.clip = float4(bfProjectRow(clipX, relative), bfProjectRow(clipY, relative),
        bfProjectRow(clipZ, relative), bfProjectRow(clipW, relative));
    return p;
}

float4 rigidDepth(BfVertex input) : SV_Position {
    return bfRigidPosition(input, 10).clip;
}

// 91e33fc1 与 fd6ae11d 仅在 %26、%30 的部件索引流地址和寄存器上不同。
float4 partDepth(BfVertex input) : SV_Position {
    return bfRigidPosition(input, 2).clip;
}

// b5fcac6a %32..117。独立深度区段只读取 t1，以自身的索引和顶点顺序绘制。
float4 staticDepth(BfVertex input) : SV_Position {
    return bfRigidPosition(input, 0).clip;
}

BfMotionOutput rigidMotion(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 10);
    float3x4 previous = bfObject(bfTransformBase(p.address, true, frameTag));
    float3 relative = bfTransform(previous, p.local) * p.enabled - previousEye;
    BfMotionOutput result;
    result.current = p.clip.xyw;
    result.previous = float3(bfProjectRow(previousX, relative), bfProjectRow(previousY, relative),
        bfProjectRow(previousW, relative));
    result.clip = p.clip;
    return result;
}

// cf604a11 %131..172。先将平移与眼点相减，然后加上三行旋转缩放的结果。
float3 bfRelative(float3x4 rows, float3 local, float3 origin) {
    precise float3 v = local.x * float3(rows[0].x, rows[1].x, rows[2].x);
    v = mad(local.y, float3(rows[0].y, rows[1].y, rows[2].y), v);
    v = mad(local.z, float3(rows[0].z, rows[1].z, rows[2].z), v);
    return (float3(rows[0].w, rows[1].w, rows[2].w) - origin) + v;
}

#ifdef BF_PART_TRANSFORMS
float4 matrixDepth(BfVertex input) : SV_Position {
    return bfRigidPosition(input, 2, 68, true).clip;
}

// 342ff9ce %71..225。运动插值量按各自帧的眼点计算，光栅位置沿用表面顺序。
BfMotionOutput bfMatrixMotion(BfVertex input, uint partSlot) {
    BfRigidPosition p = bfRigidPosition(input, partSlot, 68, true);
    uint part = streams.Load(bfStreamOffset(p.address, partSlot) + input.vertex * 4) & 65535;
    uint base = bfTransformBase(p.address, false, 0);
    uint last = bfTransformBase(p.address, true, frameTag);
    precise float3 now = bfRelative(p.rows, p.local, eye) + transforms[base + 1].xyz;
    precise float3 prior = bfRelative(bfObject(last + 4 + 3 * part), p.local, previousEye) + transforms[last + 1].xyz;
    BfMotionOutput result;
    result.current = float3(bfProjectRow(clipX, now), bfProjectRow(clipY, now), bfProjectRow(clipW, now));
    result.previous = float3(bfProjectRow(previousX, prior), bfProjectRow(previousY, prior),
        bfProjectRow(previousW, prior));
    result.clip = p.clip;
    return result;
}

BfMotionOutput matrixMotion(BfVertex input) {
    return bfMatrixMotion(input, 10);
}

// 820acecc %192..210、%355..372、%536..553。先合并放置平移，再减去各帧眼点。
BfMotionOutput matrixWindPlantMotion(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 8, 72, true);
    uint part = streams.Load(bfStreamOffset(p.address, 8) + input.vertex * 4) & 65535;
    uint last = bfTransformBase(p.address, true, frameTag);
    float3x4 priorRows = bfObject(last + 4 + 3 * part);
    precise float3 prior = bfTransform(priorRows, p.local) + transforms[last + 1].xyz;
    BfMotionOutput result;
#ifdef BF_BRANCH_WIND
    // 820acecc 的两套插值坐标使用合并常量，光栅坐标仍取表面公式。
    float3x3 rotation;
    uint base = bfTransformBase(p.address, false, 0);
    precise float3 current = bfBranchPosition(p.address, input.vertex, 7, p.rows,
        transforms[base + 1].xyz, p.originalWorld, false, true, rotation) - eye;
    precise float3 relative = bfBranchPosition(p.address, input.vertex, 7, priorRows,
        transforms[last + 1].xyz, prior, true, true, rotation) - previousEye;
    result.current = float3(bfProjectRow(clipX, current), bfProjectRow(clipY, current), bfProjectRow(clipW, current));
#else
    precise float3 relative = prior - previousEye;
    result.current = p.clip.xyw;
#endif
    result.previous = float3(bfProjectRow(previousX, relative), bfProjectRow(previousY, relative),
        bfProjectRow(previousW, relative));
    result.clip = p.clip;
    return result;
}

BfMotionOutput matrixPlantMotion(BfVertex input) {
    return bfMatrixMotion(input, 8);
}
#endif

BfMotionOutput staticMotion(BfVertex input) {
    BfRigidPosition p = bfRigidPosition(input, 0);
    float3x4 last = bfObject(bfTransformBase(p.address, true, frameTag));
    float3 now = bfRelative(p.rows, p.local, eye);
    float3 prior = bfRelative(last, p.local, previousEye);
    BfMotionOutput result;
    result.current = float3(bfProjectRow(clipX, now), bfProjectRow(clipY, now), bfProjectRow(clipW, now));
    result.previous = float3(bfProjectRow(previousX, prior), bfProjectRow(previousY, prior),
        bfProjectRow(previousW, prior));
    result.clip = p.clip;
    return result;
}

#ifdef BF_LIGHTMAP
// 27309814 a2667154。保留原生变换的计算顺序，图集拼接的坐标修正在采样前进行。
struct BfLightmapPlacement {
    float4 scaleOffset;
    float4 extentOriginGain;
};
[[vk::binding(41, 0)]] StructuredBuffer<BfLightmapPlacement> bfLightmapPlacements;
[[vk::binding(42, 0)]] Texture2D<float4> bfIrradianceAtlas;
[[vk::binding(43, 0)]] Texture2D<float4> bfDirectionAtlas;
[[vk::binding(44, 0)]] SamplerState bfLightmapSampler;

void bfLightmapVertex(uint index, uint address, uint vertex, out float2 lightmapUV, out float4 lightmap) {
    BfLightmapPlacement placement = bfLightmapPlacements[firstInstance + index];
    uint lightmapBase = bfStreamOffset(address, 14);
    float2 originalUV = asfloat(streams.Load2(lightmapBase + vertex * 12));
    lightmapUV = originalUV * placement.scaleOffset.xy + placement.scaleOffset.zw;
    lightmap = placement.extentOriginGain;
}

float3 bfSingleDirection(float2 lightmapUV, float4 lightmap, float3 mapped) {
    // s2 41f002d2 为线性边缘箝制。必须在本层 texel 中心范围内过滤，避免跨层采样。
    uint width, height;
    bfIrradianceAtlas.GetDimensions(width, height);
    float2 location = clamp(lightmapUV * lightmap.xy, 0.5, lightmap.xy - 0.5);
    float2 atlasUV = (location + float2(0, lightmap.z)) / float2(width, height);
    float3 incident = bfIrradianceAtlas.SampleLevel(bfLightmapSampler, atlasUV, 0).rgb;
    float4 direction = bfDirectionAtlas.SampleLevel(bfLightmapSampler, atlasUV, 0);
    // 9d09674a %984..985、%1119..1157，40790ed9 %1007..1045。场景曝光在预览视图 c101.w，点积不饱和。
    float3 halfNormal = (mapped * 0.5) * rsqrt(dot(mapped, mapped));
    float response = dot(float4(halfNormal, 0.5), float4(direction.rgb * 2 - 1, 1));
    return (incident * lightmap.w) * response / max(direction.a, 0.0001);
}
#endif

struct BfLayeredVertex {
#ifdef BF_GROUND_UV2
    float3 localPosition : TEXCOORD14;
#endif
    float3 world : TEXCOORD0;
    float4 uv : TEXCOORD1;
    float2 overlayUV : TEXCOORD2;
#ifdef BF_RADIAL_SURFACE
    float3 origin : TEXCOORD3;
#else
    nointerpolation float3 origin : TEXCOORD3;
#endif
    float3 rowX : TEXCOORD4;
    float3 rowY : TEXCOORD5;
    float3 rowZ : TEXCOORD6;
    nointerpolation uint4 indices : TEXCOORD7;
    nointerpolation uint instanceIndex : TEXCOORD8;
#ifdef BF_LIGHTMAP
    float2 lightmapUV : TEXCOORD12;
    nointerpolation float4 lightmap : TEXCOORD13;
#endif
    float4 clip : SV_Position;
};

BfLayeredVertex bfLayeredVertex(BfVertex input, bool parts, uint recordSize = 68, bool layered = true, uint partSlot = 10,
    bool partMatrix = false, bool overlay = true) {
    BfRigidPosition p = bfRigidPosition(input, parts ? partSlot : 0, recordSize, partMatrix);
    uint wide = input.vertex * 8;
    uint narrow = input.vertex * 4;
    float3 n = bfHalf4(bfStreamOffset(p.address, 2) + wide).xyz;
    float4 packed = bfHalf4(bfStreamOffset(p.address, 3) + wide);
    float3 t = -packed.xyz;
    float3 b = packed.w * cross(n, t);
    float3x3 basis = (float3x3)p.rows;
    t = normalize(mul(basis, t));
    b = normalize(mul(basis, b));
    n = normalize(mul(basis, n));
#ifdef BF_BRANCH_WIND
    t = mul(p.branchRotation, t);
    b = mul(p.branchRotation, b);
    n = mul(p.branchRotation, n);
#endif
    BfLayeredVertex result;
#ifdef BF_LIGHTMAP
    bfLightmapVertex(p.index, p.address, input.vertex, result.lightmapUV, result.lightmap);
#endif
    result.rowX = float3(t.x, b.x, n.x);
    result.rowY = float3(t.y, b.y, n.y);
    result.rowZ = float3(t.z, b.z, n.z);
    result.world = p.world;
#ifdef BF_GROUND_UV2
    // 3b90c9c2 的局部位置单独插值，像素着色器再变换到高度页空间。
    result.localPosition = p.local;
#endif
    if (!layered) {
        result.uv = float4(bfHalf2(streams.Load(bfStreamOffset(p.address, 4) + narrow)), 0, 0);
        result.overlayUV = 0;
        result.origin = 0;
        result.indices = 0;
        result.instanceIndex = p.index;
        result.clip = p.clip;
        return result;
    }
    result.uv = float4(bfHalf2(streams.Load(bfStreamOffset(p.address, 4) + narrow)),
        bfHalf2(streams.Load(bfStreamOffset(p.address, 5) + narrow)));
    result.overlayUV = overlay ? bfHalf2(streams.Load(bfStreamOffset(p.address, 6) + narrow)) : 0;
    if (partMatrix) {
        uint base = bfTransformBase(p.address, false, 0);
        result.origin = float3(transforms[base + 2].w, transforms[base + 3].w, transforms[base + 4].w);
    } else {
        result.origin = float3(p.rows[0].w, p.rows[1].w, p.rows[2].w);
    }
    uint selectorOffset = bfStreamOffset(p.address, 15);
    uint selectors = 0;
    if (selectorOffset != 0) {
        selectors = streams.Load(selectorOffset + narrow);
    }
    result.indices = (selectors >> uint4(0, 8, 16, 24)) & 255;
    result.instanceIndex = p.index;
    result.clip = p.clip;
    return result;
}

// e1a22de8 和 c9ce8ad9 共用 t9 的红色权重。预览实例流只上传变换与流表。
BfLayeredVertex poolVertex(BfVertex input, out float weight : TEXCOORD9) {
    BfLayeredVertex v = bfLayeredVertex(input, false, 68, false);
    uint address = bfInstanceAddress(v.instanceIndex);
    weight = (streams.Load(bfStreamOffset(address, 9) + 4 * input.vertex) & 255) / 255.0;
    return v;
}

BfLayeredVertex rigidLayered(BfVertex input) {
    return bfLayeredVertex(input, true);
}

// 8263e425 从 t1..6 和 t15 读取静态几何，无 t10 部件选择。
BfLayeredVertex staticLayered(BfVertex input) {
    return bfLayeredVertex(input, false);
}

// 4f366810 读取 t1..t5。2c84c45c 和 1fb31a1c 另取 t7，后者还使用 t10 的部件位图索引。
BfLayeredVertex bfDetailVertex(BfVertex input, bool parts, bool fourth) {
    BfLayeredVertex v = bfLayeredVertex(input, parts, 68, false);
    uint offset = bfStreamOffset(bfInstanceAddress(v.instanceIndex), 5);
    v.uv.zw = bfHalf2(streams.Load(offset + 4 * input.vertex));
    if (fourth) {
        uint address = bfInstanceAddress(v.instanceIndex);
        v.overlayUV = bfHalf2(streams.Load(bfStreamOffset(address, 7) + 4 * input.vertex));
        v.origin.y = bfObject(bfTransformBase(address, false, 0))[1].w;
    }
    return v;
}
