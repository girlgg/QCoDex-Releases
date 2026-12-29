// 27309814。VS d682507e / e657b2e3，PS 883013a8。运动排列另用 68 字节记录。
struct BfCoatingParameters {
#ifdef BF_COATING_ARRAY
    uint4 surface_words[11];
#elif defined(BF_PANEL)
    uint4 surface_words[51];
#else
    uint4 surface_words[5];
#endif
    uint4 collection_words[33];
#if defined(BF_PAINT) || defined(BF_PANEL) || defined(BF_COATING_ARRAY)
    uint4 instance_words[6];
#else
    uint4 instance_words[7];
#endif
    uint layer_program;
    float normal_uv_scale;
    float mask_uv_scale;
    uint draw_flags;
#ifdef BF_PAINT
    float3 paint_color;
    float paint_smoothness;
    float tint_smoothness;
    float paint_normal_strength;
    uint paint_tint_uv2;
    float paint_layer_weight;
    uint paint_tint_disabled;
    float paint_normal_uv_scale;
#elif defined(BF_COATING_ARRAY)
    float2 detail_uv_scale;
    float detail_normal_scale;
    float detail_scalar_scale;
#endif
};
[[vk::binding(0, 1)]] ConstantBuffer<BfCoatingParameters> params;
#ifdef BF_COATING_ARRAY
[[vk::binding(1, 1)]] Texture2DArray<float4> surfaceMap;
[[vk::binding(2, 1)]] SamplerState coatingSampler;
[[vk::binding(3, 1)]] Texture2D<float4> normalMap;
[[vk::binding(5, 1)]] Texture2D<float4> baseMap;
[[vk::binding(7, 1)]] Texture2D<float4> detailMap;
[[vk::binding(9, 1)]] Texture2D<float4> patternMap;
[[vk::binding(11, 1)]] Texture2D<float4> maskMap;
static const uint recordSize = 96;
static const uint transformOffset = 20;
#elif defined(BF_PANEL)
[[vk::binding(1, 1)]] Texture2D<float4> overlayMap;
[[vk::binding(2, 1)]] SamplerState overlaySampler;
[[vk::binding(3, 1)]] Texture2D<float4> detailMap;
[[vk::binding(4, 1)]] SamplerState coatingSampler;
[[vk::binding(5, 1)]] Texture2D<float4> patternMap;
[[vk::binding(7, 1)]] Texture2D<float4> maskMap;
[[vk::binding(9, 1)]] Texture2D<float4> layerMap;
[[vk::binding(11, 1)]] Texture2D<float4> baseMap;
[[vk::binding(13, 1)]] Texture2D<float4> blendMap;
static const uint recordSize = 96;
static const uint transformOffset = 20;
#elif defined(BF_PAINT)
[[vk::binding(1, 1)]] Texture2D<float4> normalMap;
[[vk::binding(2, 1)]] SamplerState coatingSampler;
[[vk::binding(3, 1)]] Texture2D<float4> baseMap;
[[vk::binding(4, 1)]] SamplerState paintSampler;
[[vk::binding(5, 1)]] Texture2D<float4> detailMap;
[[vk::binding(7, 1)]] Texture2D<float4> patternMap;
[[vk::binding(9, 1)]] Texture2D<float4> maskMap;
static const uint recordSize = 96;
static const uint transformOffset = 20;
#else
static const uint recordSize = 104;
static const uint transformOffset = 24;
[[vk::binding(1, 1)]] Texture2D<float4> lightMap;
[[vk::binding(2, 1)]] SamplerState coatingSampler;
[[vk::binding(3, 1)]] Texture2D<float4> baseMap;
[[vk::binding(5, 1)]] Texture2D<float4> normalMap;
[[vk::binding(7, 1)]] Texture2D<float4> detailMap;
[[vk::binding(9, 1)]] Texture2D<float4> patternMap;
[[vk::binding(11, 1)]] Texture2D<float4> maskMap;
#endif

#ifdef BF_MASKED_COATING
[[vk::binding(13, 1)]] Texture2D<float4> coverageMap;

// ee44c4d3 %14..23，t4 是原始 Half2，不使用表面的 UV 缩放。
float4 coatingMaskDepth(BfVertex input, out float2 uv : TEXCOORD0) : SV_Position {
    BfRigidPosition p = bfRigidPosition(input, 0);
    uv = bfHalf2(streams.Load(bfStreamOffset(p.address, 4) + input.vertex * 4));
    return p.clip;
}

// f37b827b %6..11，阈值处保留。
void maskCoverage(float2 uv : TEXCOORD0) {
    clip(coverageMap.SampleBias(coatingSampler, uv, mipBias).r - 0.5);
}
#endif

struct BfCoatingVertex {
#ifdef BF_LIGHTMAP
    float2 lightmapUV : TEXCOORD12;
    nointerpolation float4 lightmap : TEXCOORD13;
#endif
    float4 world : TEXCOORD0;
    float4 uv : TEXCOORD1;
    float4 extra : TEXCOORD2;
    float weight : TEXCOORD3;
#ifdef BF_PANEL
    float2 overlayUV : TEXCOORD9;
#endif
    nointerpolation uint index : TEXCOORD4;
    float3 rowX : TEXCOORD5;
    float3 rowY : TEXCOORD6;
    float3 rowZ : TEXCOORD7;
    nointerpolation uint selector : TEXCOORD8;
    float4 clip : SV_Position;
};

BfCoatingVertex bfCoatingVertex(BfVertex input, bool parts, bool partMatrix = false) {
    BfLayeredVertex v = bfLayeredVertex(input, parts, recordSize, true, 10, partMatrix);
    uint address = (firstInstance + v.instanceIndex) * recordSize + transformOffset;
    uint colorOffset = bfStreamOffset(address, 9);
    uint packed = 0;
    if (colorOffset != 0) {
        packed = streams.Load(colorOffset + 4 * input.vertex);
    }
    BfCoatingVertex output;
    output.world = float4(v.world, (packed & 255) / 255.0);
#ifdef BF_LIGHTMAP
    output.lightmapUV = v.lightmapUV;
    output.lightmap = v.lightmap;
#endif
#ifdef BF_PAINT
    // 8f4814d5、6f0cfa2f、721c77ae 的 t5、t6、t7 分别进入 63edcd35 的 %17..18、%19..20 和 %14..15。
    output.uv = float4(v.uv.zw, v.overlayUV);
#elif defined(BF_COATING_ARRAY)
    output.uv = float4(v.uv.xy, v.overlayUV);
#else
    output.uv = v.uv;
#endif
    output.extra = float4(v.overlayUV, bfHalf2(streams.Load(bfStreamOffset(address, 7) + 4 * input.vertex)));
#ifdef BF_PANEL
    output.overlayUV = bfHalf2(streams.Load(bfStreamOffset(address, 8) + 4 * input.vertex));
#endif
    output.weight = (packed >> 24) / 255.0;
    output.index = v.instanceIndex;
    output.rowX = v.rowX;
    output.rowY = v.rowY;
    output.rowZ = v.rowZ;
    #ifdef BF_PAINT
    output.selector = 0;
#else
    output.selector = v.indices.x;
#endif
    output.clip = v.clip;
    return output;
}

#ifdef BF_COATING_ARRAY
// cd3e127e 使用 t4、t6、t7 三组 UV，颜色只取 t9 最高字节。
BfCoatingVertex skinCoatingArray(BfVertex input) {
    BfCoatingVertex output;
    output.index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint at = (firstInstance + output.index) * recordSize + transformOffset;
    uint base = bfTransformBase(at, false, 0);
    uint offset = input.vertex * 4;
    BfSkin skin = bfSkinInputs(at, input.vertex, 10, 12);
    float3 local = bfSkinPosition(at, input.vertex);
    float3 n = bfHalf4(bfStreamOffset(at, 2) + offset * 2).xyz;
    float4 tangent = bfHalf4(bfStreamOffset(at, 3) + offset * 2);
    float3 t = -tangent.xyz;
    float3 b = tangent.w * cross(n, t);
    t = bfSkinDirection(skin, base, t);
    b = bfSkinDirection(skin, base, b);
    n = bfSkinDirection(skin, base, n);
    output.rowX = float3(t.x, b.x, n.x);
    output.rowY = float3(t.y, b.y, n.y);
    output.rowZ = float3(t.z, b.z, n.z);
    output.weight = (streams.Load(bfStreamOffset(at, 9) + offset) >> 24) / 255.0;
    output.world = float4(bfSkinRelative(skin, base, local, 0), output.weight);
    float2 masks = bfHalf2(streams.Load(bfStreamOffset(at, 6) + offset));
    output.uv = float4(bfHalf2(streams.Load(bfStreamOffset(at, 4) + offset)), masks);
    output.extra = float4(masks, bfHalf2(streams.Load(bfStreamOffset(at, 7) + offset)));
    output.selector = streams.Load(bfStreamOffset(at, 15) + offset) & 255;
    precise float3 v = bfSkinPoint(skin, base, local) - eye;
    output.clip = float4(bfProjectRow(clipX, v), bfProjectRow(clipY, v), bfProjectRow(clipZ, v), bfProjectRow(clipW, v));
    return output;
}

BfCoatingVertex staticCoatingArray(BfVertex input) {
    return bfCoatingVertex(input, false);
}

BfCoatingVertex matrixCoatingArray(BfVertex input) {
    return bfCoatingVertex(input, true, true);
}

BfCoatingVertex rigidCoatingArray(BfVertex input) {
    return bfCoatingVertex(input, true);
}
#elif defined(BF_PANEL)
BfCoatingVertex matrixPanel(BfVertex input) {
    return bfCoatingVertex(input, true, true);
}

BfCoatingVertex rigidPanel(BfVertex input) {
    return bfCoatingVertex(input, true);
}

BfCoatingVertex staticPanel(BfVertex input) {
    return bfCoatingVertex(input, false);
}
#elif defined(BF_PAINT)
BfCoatingVertex matrixPaint(BfVertex input) {
    return bfCoatingVertex(input, true, true);
}

BfCoatingVertex rigidPaint(BfVertex input) {
    return bfCoatingVertex(input, true);
}

BfCoatingVertex staticPaint(BfVertex input) {
    return bfCoatingVertex(input, false);
}
#else
BfCoatingVertex matrixCoating(BfVertex input) {
    return bfCoatingVertex(input, true, true);
}

BfCoatingVertex rigidCoating(BfVertex input) {
    return bfCoatingVertex(input, true);
}

BfCoatingVertex staticCoating(BfVertex input) {
    return bfCoatingVertex(input, false);
}

#endif

float bfCubic(float x) {
    float t = saturate(x);
    return t * t * (3 - 2 * t);
}

// %212..260。两个四节点曲线共享区间索引和小数权重。
float3 bfCoatingRamp(float x, float factor) {
    static const float3 a[4] = {
        float3(0.0184784718, 0.0198369734, 0.0227242578),
        float3(0.0496833362, 0.047347188, 0.0619129166),
        float3(0.063010022, 0.0722718537, 0.0802198276),
        float3(0.088655591, 0.10224174, 0.122138776)
    };
    static const float3 b[4] = {
        float3(0.752942204, 0.597201824, 0.278894305),
        float3(0.501076102, 0.564288974, 0.677306592),
        float3(0.404528826, 0.193847865, 0.0303755961),
        float3(0.0212190114, 0.0159962941, 0.00972121768)
    };
    float t = saturate(x) * 3;
    uint i = min(uint(t), 3u);
    uint j = min(i + 1, 3u);
    return lerp(lerp(b[i], b[j], frac(t)), lerp(a[i], a[j], frac(t)), factor);
}

// %365..457。独立预览使用冻结的脉冲相位 0 和单位辐射比例。
float3 bfCoatingLight(uint address, float3 mask, uint selector) {
    float4 c0 = asfloat(params.surface_words[0]);
    float4 c1 = asfloat(params.surface_words[1]);
    float4 c2 = asfloat(params.surface_words[2]);
    float4 g20 = asfloat(params.collection_words[20]);
    float4 g21 = asfloat(params.collection_words[21]);
    float3 light = 0;
    if (instanceRecords.Load(address + 100) != 0) {
        light = c1.xyz * mask.x * g20.z;
    }
    if (instanceRecords.Load(address + 8) != 0) {
        uint mode = asuint(c2.w);
        float amount = mode == 0 ? g20.w : mode == 1 ? g21.x : mode == 2 ? g21.y : 0;
        light += c0.xyz * mask.y * amount;
        light += float3(1, 0.00769131025, 0.00769131025) * mask.z * g20.z;
    }
    float4 factors = float4(c1.w, c2.xyz);
    return selector >= 1 && selector <= 4 ? light * factors[clamp(selector, 1u, 4u) - 1] : 0;
}

// %584..683。导数模式的两个坐标方向分别检查，任一退化时沿原始法线。
float3 bfCoatingNormal(BfCoatingVertex v, float3 local, float3 n) {
    if (params.surface_words[0].w == 0) {
        return float3(dot(local, v.rowX), dot(local, v.rowY), dot(local, v.rowZ));
    }
    float2 dx = ddx_coarse(v.extra.xy);
    float2 dy = ddy_coarse(v.extra.xy);
    float3 p = cross(ddy_coarse(v.world.xyz), n);
    float3 q = cross(n, ddx_coarse(v.world.xyz));
    if (all(abs(dx) <= 1e-6) || all(abs(dy) <= 1e-6)) {
        return n;
    }
    float3 t = p * dx.x + q * dy.x;
    float3 b = p * dx.y + q * dy.y;
    float scale = rsqrt(max(dot(t, t), dot(b, b)));
    return (-local.x * t + local.y * b) * scale + local.z * n;
}

#ifdef BF_COATING_ARRAY
BfGBuffer coatingArrayGBuffer(BfCoatingVertex v) {
#elif defined(BF_PANEL)
BfGBuffer panelGBuffer(BfCoatingVertex v) {
#elif defined(BF_PAINT)
BfPaintBuffer paintGBuffer(BfCoatingVertex v) {
#else
BfGBuffer coatingGBuffer(BfCoatingVertex v) {
#endif
    uint address = (firstInstance + v.index) * recordSize;
#ifdef BF_COATING_ARRAY
    // a7a263a6 %340..407。仅在启用缩放时取当前变换的第一列长度。
    float4 factors = asfloat(params.surface_words[9]);
    float4 controls = asfloat(params.surface_words[8]);
    float4 c3 = float4(0, asfloat(params.surface_words[10].y), 0, factors.x);
    float4 c4 = float4(0, 0, factors.w, asfloat(params.surface_words[10].x));
    float slopeWidth = factors.z;
    float4 pattern = patternMap.SampleBias(coatingSampler, v.extra.zw * factors.y, mipBias);
    float4 base = baseMap.SampleBias(coatingSampler, v.uv.xy, mipBias);
    float3 packed = normalMap.SampleBias(coatingSampler, v.uv.xy, mipBias).xyz;
    float scale = 1;
    if (params.surface_words[7].w != 0) {
        // 875e9063 和 e352c635 %355..363 取整体对象矩阵，蒙皮和部件排列均多一行平移量。
        uint baseIndex = bfTransformBase(address + transformOffset, false, 0);
        float3x4 rows = bfObject(baseIndex + (params.layer_program == 8 || params.layer_program == 16 ? 1 : 0));
        scale = length(float3(rows[0].x, rows[1].x, rows[2].x));
    }
    int slice = round(packed.z) > 0 ? 1 : 0;
    if (slice == 0 && params.surface_words[8].z == 1) {
        slice = asint(params.surface_words[min(v.selector, 7u)].x);
    }
    float2 tiled = v.uv.xy * scale * asfloat(params.surface_words[7].yz);
    float3 surface = surfaceMap.SampleBias(coatingSampler, float3(tiled, slice), mipBias).xyz;
    base.w = saturate(base.w + (surface.z - 0.5) * controls.y);
#elif defined(BF_PANEL)
    // 7167507c %42..108、%407..431。选择字分别索引颜色、标量与覆盖开关。
    uint index = min(v.selector, 7u);
    float4 firstLayer = baseMap.SampleBias(coatingSampler, v.uv.xy, mipBias);
    float4 secondLayer = layerMap.SampleBias(coatingSampler, v.uv.xy, mipBias);
    float m = blendMap.SampleBias(coatingSampler, v.uv.zw, mipBias).x;
    float4 controls = asfloat(params.surface_words[48]);
    float ratio = lerp(m, 2 * secondLayer.w * m, controls.w);
    float3 a = firstLayer.z * asfloat(params.surface_words[40 + index].xyz);
    float3 b = secondLayer.z * asfloat(params.surface_words[32 + index].xyz);
    float4 base;
    base.rgb = lerp(a, b, ratio);
    base.w = saturate(lerp((1 + asfloat(params.surface_words[24 + index].x)) * firstLayer.z,
        (1 + asfloat(params.surface_words[16 + index].x)) * secondLayer.z, ratio));
    float4 overlay = overlayMap.SampleBias(overlaySampler, v.overlayUV, mipBias);
    if (params.surface_words[8 + index].x != 0) {
        base.rgb = lerp(base.rgb, overlay.rgb, overlay.w);
    }
    if (params.surface_words[index].x != 0) {
        base.w = lerp(base.w, controls.y, overlay.w);
    }
    float4 factors = asfloat(params.surface_words[49]);
    float4 c3 = float4(0, asfloat(params.surface_words[50].y), 0, factors.x);
    float4 c4 = float4(0, 0, factors.w, asfloat(params.surface_words[50].x));
    float slopeWidth = factors.z;
    float4 pattern = patternMap.SampleBias(coatingSampler, v.extra.zw * factors.y, mipBias);
#elif defined(BF_PAINT)
    // 63edcd35 %34..93、%367..383。两种排列的输入偏移与 UV 来源不同。
    float4 c0 = asfloat(params.surface_words[0]);
    float4 c1 = asfloat(params.surface_words[1]);
    float4 c2 = asfloat(params.surface_words[2]);
    float4 c3 = float4(0, c0.w, 0, c2.z);
    float4 c4 = asfloat(params.surface_words[3]);
    float slopeWidth = c4.x;
    float2 uv = asuint(c1.w) != 0 ? v.uv.xy : v.extra.zw;
    float4 tint = baseMap.SampleBias(paintSampler, uv, mipBias);
    float4 base = float4(c0.xyz, c1.x);
    if (asuint(c2.y) == 0) {
        base = lerp(base, float4(tint.xyz, c1.y), tint.w);
    }
    float4 pattern = patternMap.SampleBias(coatingSampler, v.extra.zw * c2.w, mipBias);
#else
    float4 c3 = asfloat(params.surface_words[3]);
    float4 c4 = asfloat(params.surface_words[4]);
    float2 uv = asuint(c3.z) != 0 ? v.uv.zw : v.uv.xy;
    float4 base = baseMap.SampleBias(coatingSampler, uv, mipBias);
    float4 pattern = patternMap.SampleBias(coatingSampler, v.extra.zw * c4.x, mipBias);
    float slopeWidth = c4.y;
#endif
    float4 masks = maskMap.SampleBias(coatingSampler, v.extra.xy, mipBias);
    float3 n = normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z));

    // 四块 UV 分区。96 字节记录读取 +12、4、88、8，104 字节记录读取 +16、4、92、12。
    bool left = v.extra.x < -1;
    bool bottom = v.extra.y < 1;
    bool negative = v.extra.x < 0;
    float low = bottom && v.extra.x >= 1 ? 0 : 1;
    float high = !bottom && v.extra.x >= 1 ? 0 : 1;
    float area = 1;
    if (negative) {
        uint offset = left ? (bottom ? transformOffset - 8 : 4) : (bottom ? transformOffset + 68 : transformOffset - 12);
        area = max(0.0, asfloat(instanceRecords.Load(address + offset)));
    }
    float weight = area * c4.w;
    float cube = pattern.y * pattern.y * pattern.y;
    float raw = masks.x * low;
    float first = saturate(lerp(raw, raw * cube, c4.z));
    float threshold = (1 - weight) * 1.5;
    float lo = saturate(threshold - 0.5);
    float hi = saturate(threshold + 0.534999967);
    float mixA = bfCubic((first - lo) / (hi - lo));

    // %144..201。朝向项只取原始法线的 Y 分量。
    float3 color = lerp(base.xyz, asfloat(params.collection_words[12].xyz) * (0.25 + 0.75 * cube), mixA);
    float slope = n.y - 0.8;
    float angle = saturate(0.986666679 + 0.6 * slope * slope * slope);
    float mixB = pattern.y * low * area * saturate((angle - 1 + slopeWidth) / slopeWidth) *
        saturate((slopeWidth + 0.6) * 0.714285672);
    color = lerp(color, asfloat(params.collection_words[11].yzw) * (0.25 + 0.75 * cube), mixB);
    float blend = max(mixA, mixB);

    // %202..345。各段保留原生过渡区间，端点退化时按 saturate 处理。
    float power = masks.z * masks.z * masks.z;
    float ramp = lerp(pattern.x, exp2(log2(pattern.x) * 0.6), power);
    float control = asfloat(instanceRecords.Load(address));
    float cut = (lerp(1.0, v.weight, c3.y) * pattern.x < 0.08 ? 0 : pattern.w) - (1 - control);
    float strength = bfCubic(cut / control);
    float3 curve = bfCoatingRamp(ramp, 1 - strength * power);
    float edge = saturate(cut * 9.99999809);
    color = lerp(color, curve * (0.5 + high * (low * 0.64 - 0.139999986)), edge);
    float coverage = area * low * masks.w;
    float amount = asfloat(instanceRecords.Load(address + transformOffset - 4));
    float start = 1 - amount * 0.65;
    float end = min(1.0, min(1.35 - amount * 0.65, 1.7 - amount * 1.105));
    float fade = bfCubic((coverage - start) / (end - start));
    color = lerp(color, 0.638283193, fade);

    float scalar = lerp(base.w, base.w * 0.95 * pattern.y, weight);
    scalar = lerp(scalar, 0.1, blend);
    float alpha = pattern.w - 0.35;
    scalar = saturate(lerp(scalar, saturate(alpha * alpha * 8 * alpha) * masks.z, edge));
#ifdef BF_COATING_ARRAY
    float3 light = 0;
    float attribute = packed.z;
    float2 xy = packed.xy * 2 - 1;
    float z = sqrt(saturate(1 - dot(xy, xy)));
    xy += controls.x * (surface.xy * 2 - 1);
#elif defined(BF_PANEL)
    // %450..496。阈值下界和最后一项染色共用第 47 行。
    float3 light = 0;
    float attribute = v.uv.w > 0 ? 0 : 1;
    if (params.surface_words[48].z != 0) {
        float lower = asfloat(params.surface_words[47].w);
        attribute *= bfCubic((ratio - lower) / (controls.x - lower));
    }
    float2 xy = firstLayer.xy * 2 - 1;
    float z = sqrt(saturate(1 - xy.y * xy.y - xy.x * xy.x));
    xy += ratio * (secondLayer.xy * 2 - 1);
    float sourceAO = 1;
#elif defined(BF_PAINT)
    float3 light = 0;
    float attribute = c4.y;
    float3 bump = normalMap.SampleBias(coatingSampler, v.extra.zw * asfloat(params.surface_words[4].x), mipBias).xyz;
    float distanceWeight = 1 - saturate((length(v.world.xyz - eye) - 0.4) * 0.277777791);
    float3 perturbation = (bump * 2 - float3(1, 1, 2)) * (c1.z * distanceWeight * (1 - tint.w));
    float2 xy = perturbation.xy;
    float z = 1 + perturbation.z;
    float sourceAO = 1;
#else
    float3 light = bfCoatingLight(address, lightMap.SampleBias(coatingSampler, uv, mipBias).xyz, v.selector);
    float4 packed = normalMap.SampleBias(coatingSampler, v.uv.xy, mipBias);
    float attribute = 0;
    if (dot(light, light) > 1e-4) {
        attribute = saturate(packed.z + (asuint(c3.x) != 0 && v.selector == 1 ? 1 : 0));
    }
    float sourceAO = packed.w;
    float2 xy = packed.xy * 2 - 1;
    float z = sqrt(saturate(1 - dot(xy, xy)));
#endif
    attribute *= (1 - blend) * (1 - edge);
    attribute = lerp(attribute, 1, fade * high);

    // 883013a8 %484..571 与 63edcd35 %447..520 的共同细节法线与遮蔽项。
    xy += float2(-ddx_coarse(blend), ddy_coarse(blend)) * (blend * 1.5);
    float4 detail = detailMap.SampleBias(coatingSampler, v.extra.zw * c3.w, mipBias) * 2 - 1;
    xy += detail.zw * (strength * 0.4);
    float3 local = lerp(float3(xy, z), float3(0, 0, 1), fade);
    float detailZ = sqrt(saturate(1 - dot(detail.xy, detail.xy)));
    float intensity = area * low * 0.75 * asfloat(instanceRecords.Load(address + transformOffset + 72));
    local.xy += detail.xy * max(0.3 * amount * bfCubic((coverage - 0.1) * 4.99999952), intensity);
    float detailAO = lerp(1.0, max(max(detail.x, detail.y), detailZ), intensity);
#if defined(BF_PANEL) || defined(BF_COATING_ARRAY)
    float ao = saturate(detailAO);
    float3 normal = normalize(float3(dot(local, v.rowX), dot(local, v.rowY), dot(local, v.rowZ)));
    BfGBuffer result;
#else
    float ao = saturate(lerp(sourceAO, sourceAO * v.world.w, c3.y) * detailAO);
#ifdef BF_PAINT
    float3 normal = normalize(float3(dot(local, v.rowX), dot(local, v.rowY), dot(local, v.rowZ)));
    BfPaintBuffer result;
#else
    float3 receiverNormal = bfCoatingNormal(v, local, n);
    float3 normal = normalize(receiverNormal);
    BfGBuffer result;
#endif
#endif
    float facing = saturate(dot(normalize(normal), normalize(eye - v.world.xyz)));
    float exponent = exp2(-1 - (1 - scalar) * (1 - scalar) * 16);
    result.primary = bfPackPrimary(normal, scalar);
    result.color = float4(saturate(color), saturate(ao - 1 + exp2(log2(facing + ao) * exponent)));
#ifdef BF_PAINT
    float layer = c2.x * (asuint(c2.y) == 0 ? 1 - tint.w : 1);
    float amount2 = saturate(layer * (1 - bfCubic(5 * max(blend, max(edge, fade)))));
    result.attributes = float4(amount2, saturate(attribute), 0.5, 244.0 / 255.0);
    result.second = bfPackPaint(normalize(n), base.w);
#else
    float response = 0.5;
#ifdef BF_COATING_ARRAY
    // %518..525、%563。其余枚举沿用默认值。
    uint mode = params.surface_words[8].w;
    response = mode == 0 ? 0.326086968 : mode == 1 ? 0.416666657 : mode == 3 ? 0.227272704 : mode == 5 ? 1 : 0.5;
#endif
    result.attributes = float4(0, saturate(attribute), response, 240.0 / 255.0);
#endif
    // 883013a8 %1028..1032。12723549 %1033..1176 使用同一法线分支，在曝光前加上间接光。
    result.radiance = float4(light * characterLight.w, 1);
#ifdef BF_LIGHTMAP
    if (v.lightmap.w > 0) {
        float3 flux = bfSingleDirection(v.lightmapUV, v.lightmap, receiverNormal);
        result.radiance = float4((flux + light) * characterLight.w, 0);
    }
#endif
    result.auxiliary = uint4(bfPackOct24(normal) | uint2(0, uint(ao * 255 + 0.5) << 8), 255, 0);
    return result;
}
