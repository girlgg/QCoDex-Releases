struct BfLeafParams {
#ifdef BF_GROUND_GRASS
    uint4 surface_words[6];
#elif defined(BF_VOLUME_LEAF) || defined(BF_SWAY_LEAF)
    uint4 surface_words[5];
#else
    uint4 surface_words[4];
#endif
    uint4 collection_words[33];
    uint4 lighting_words[5];
    float3 leaf_tint_a;
    float3 leaf_tint_b;
    uint draw_flags;
#if defined(BF_VOLUME_LEAF) || defined(BF_BILLBOARD_LEAF)
    float volume_weight;
    uint volume_enabled;
#endif
    uint plant_layout;
#ifdef BF_GROUND_GRASS
    float4 ground_page;
#endif
#ifdef BF_SWAY_INLINE
    uint4 coverage_words[1];
#endif
};
[[vk::binding(0, 1)]] ConstantBuffer<BfLeafParams> params;
[[vk::binding(2, 1)]] SamplerState surfaceSampler;
#ifndef BF_VOLUME_LEAF
[[vk::binding(1, 1)]] Texture2D<float4> normals;
[[vk::binding(3, 1)]] Texture2D<float4> colors;
#endif

struct BfLeafVertex {
    float4 packed : TEXCOORD0;
    float4 world : TEXCOORD1;
    float2 uv : TEXCOORD2;
    float3 rowX : TEXCOORD3;
    float3 rowY : TEXCOORD4;
    float3 rowZ : TEXCOORD5;
    nointerpolation uint address : TEXCOORD6;
    float3 local : TEXCOORD7;
#ifdef BF_PART_TRANSFORMS
    nointerpolation uint part : TEXCOORD8;
    float originY : TEXCOORD9;
#endif
    float4 clip : SV_Position;
};

BfLeafVertex bfLeafVertex(BfVertex input, bool parts, uint stride, bool matrixPart = false) {
    BfLayeredVertex v = bfLayeredVertex(input, parts, stride, false, 8, matrixPart);
    uint address = (firstInstance + v.instanceIndex) * stride + (stride - 68);
    uint colorSlot = !parts && (params.plant_layout == 6 || (stride == 68 && params.plant_layout != 5)) ? 9 : 6;
    uint color = streams.Load(bfStreamOffset(address, colorSlot) + input.vertex * 4);
    float3 local = bfHalf4(bfStreamOffset(address, 1) + input.vertex * 8).xyz;
    BfLeafVertex result;
    result.packed = ((color >> uint4(0, 8, 16, 24)) & 255) * (1.0 / 255);
    // aadb379c %354..357 和 696b9b68 %112..115 使用物体平移或变换后的位置。
    uint base = bfTransformBase(address, false, 0);
    float3x4 rows = bfObject(base + (matrixPart ? 1 : 0));
#ifdef BF_PART_TRANSFORMS
    result.part = matrixPart ? streams.Load(bfStreamOffset(address, 8) + input.vertex * 4) & 65535 : 0;
    result.originY = rows[1].w;
#endif
    float3 origin = float3(rows[0].w, rows[1].w, rows[2].w);
#ifdef BF_BILLBOARD_LEAF
    // e9771c21 %82..101 由 cb1+36 选择种子。
    float3 seed = params.surface_words[2].y != 0 ? v.world : origin;
#elif defined(BF_SWAY_LEAF) || defined(BF_GROUND_GRASS)
    float3 seed = params.surface_words[3].y != 0 ? v.world : origin;
#else
#ifdef BF_BRANCH_WIND
    float3 initial = bfTransform(rows, local);
#ifdef BF_PART_TRANSFORMS
    if (matrixPart) {
        initial = bfTransform(bfObject(base + 4 + 3 * result.part), local) + transforms[base + 1].xyz;
    }
#endif
    float3 seed = params.surface_words[3].x != 0 ? initial : origin;
#else
    float3 seed = params.surface_words[3].x != 0 ? v.world : origin;
#endif
#endif
    result.world = float4(v.world, frac(dot(seed, float3(-542.510498, 125.642601, 654.584229))));
    result.uv = v.uv.xy;
    result.rowX = v.rowX;
    result.rowY = v.rowY;
    result.rowZ = v.rowZ;
    result.local = local;
    result.address = address;
    result.clip = v.clip;
    return result;
}

#ifdef BF_WIND_LAYER
// af54608c %16..36 的 t6 同时提供颜色和风权重。随机种子使用位移前的位置。
BfLeafVertex windLeaf(BfVertex input) {
    BfLeafVertex v = bfLeafVertex(input, false, 72);
    uint packed = streams.Load(bfStreamOffset(v.address, 6) + input.vertex * 4);
    float4 wind = winds[instanceRecords.Load(v.address - 4)].current;
    v.clip = bfClothClip(bfLayerWind(v.local, v.world.xyz, wind, packed, false));
    v.world.xyz = bfLayerWind(v.local, v.world.xyz, wind, packed, true);
    return v;
}

BfMotionOutput windLeafMotion(BfVertex input) {
    return bfWindMotion(input, 0, 6);
}
#endif

BfLeafVertex leafVertex(BfVertex input) {
    return bfLeafVertex(input, false, 72);
}

BfLeafVertex partLeaf(BfVertex input) {
    return bfLeafVertex(input, true, 72);
}
// 78598acd、ad400187 使用 t9，38ef2ec0 使用 t6。静态路径均不读取部件位图。
BfLeafVertex staticLeaf(BfVertex input) {
    return bfLeafVertex(input, false, 68);
}

#ifdef BF_PART_TRANSFORMS
// 219718c6 %316..356。旋转前的位置参与叶片随机种子。
BfLeafVertex matrixWindLeaf(BfVertex input) {
    return bfLeafVertex(input, true, 72, true);
}

BfLeafVertex matrixLeaf(BfVertex input) {
    return bfLeafVertex(input, true, 68, true);
}
#endif

BfLeafVertex rigidLeaf(BfVertex input) {
    return bfLeafVertex(input, true, 68);
}

float bfLeafAngle(float x) {
    float a = (1.56723 - 0.168577 * abs(x)) * sqrt(1 - abs(x));
    return x >= 0 ? a : 3.14159274 - a;
}

// 1d55ac13 %321..402。根据两个球冠的张角和中心夹角计算反射可见比例。
float bfLeafVisibility(float ao, float scalar, float3 v, float3 n, float3 bent) {
    float r = max((1 - scalar) * (1 - scalar), 0.002);
    float a = sqrt(1 - ao);
    float b = exp2(-3.32192802 * r * r);
    float x = bfLeafAngle(a), y = bfLeafAngle(b);
    float z = bfLeafAngle(dot(reflect(-v, normalize(n)), normalize(bent)) * 0.5 + 0.5);
    float gap = abs(x - y);
    float area = 6.28318548 - max(a, b) * 6.28318548;
    if (z > gap) {
        float t = saturate(1 - saturate((z - gap) / (x + y - gap)));
        area = z < x + y ? t * t * (3 - 2 * t) * area : 0;
    }
    return area / (6.28318548 * (1 - b));
}

BfGBuffer leafGBuffer(BfLeafVertex input, bool front : SV_IsFrontFace) {
    float4 packed = normals.SampleBias(surfaceSampler, input.uv, mipBias);
    float4 base = colors.SampleBias(surfaceSampler, input.uv, mipBias);
    float4 low = asfloat(params.surface_words[0]);
    float3 high = asfloat(params.surface_words[1].xyz);
    uint4 flags = params.surface_words[3];
    uint4 bentWords = params.surface_words[2];
    uint powerWord = params.surface_words[1].w;
#ifdef BF_BILLBOARD_LEAF
    // 1debed45 的颜色权重在 +40/+44，高度开关在 +48，透光强度在 +32。
    powerWord = params.surface_words[0].w;
    bentWords = uint4(params.surface_words[1].w, bentWords.x, 0, 0);
    flags = uint4(0, params.surface_words[2].zw, flags.x);
#elif defined(BF_GROUND_GRASS)
    // b306fa10 %394..409、%605..632。近远两端的颜色权重和法线权重各自独立。
    low.w = asfloat(powerWord);
    powerWord = bentWords.x;
    bentWords = uint4(bentWords.yzw, flags.x);
    float4 fade = asfloat(params.surface_words[4]);
    float distanceWeight = saturate((length(input.world.xyz - eye) - fade.z) / fade.w);
    float3 groundUV = bfGroundUV(input.world.xz * params.ground_page.x + 0.5);
    float4 ground = groundSurface.SampleLevel(terrainColourSampler, groundUV, 0);
    float3 groundRGB = groundColor.SampleLevel(terrainColourSampler, groundUV, 0).rgb;
    float2 xz = groundNormal.SampleLevel(terrainColourSampler, groundUV, 0);
    flags = uint4(flags.y, params.surface_words[4].y, params.surface_words[5].yz);
#elif defined(BF_SWAY_LEAF)
    // f06ebcf1 的 cb1+12 选择风权重。遮蔽移到 +28，辐射和颜色控制顺移一字。
    low.w = asfloat(powerWord);
    powerWord = bentWords.x;
    bentWords = uint4(bentWords.yzw, flags.x);
    flags = uint4(flags.yzw, params.surface_words[4].x);
#endif
    float weight = (flags.y != 0 ? 1 : base.w) * asfloat(flags.z);
    float3 color = lerp(base.xyz, 2 * base.xyz * lerp(low.xyz, high, input.world.w), weight);
    uint address = input.address;
#if defined(BF_VOLUME_LEAF) || defined(BF_BILLBOARD_LEAF)
#ifdef BF_BILLBOARD_LEAF
    uint4 volume = params.surface_words[3].yzwx;
#else
    uint4 volume = params.surface_words[4];
#endif
    // e819a462 %230..268。只加平移，体纹理坐标不乘实例旋转。
    if (volume.y != 0) {
        float3x4 rows = bfObject(bfTransformBase(address, false, 0));
        float3 origin = float3(rows[0].w, rows[1].w, rows[2].w);
        float value = volumeMap.SampleBias(surfaceSampler, (input.local + origin) * 0.1, mipBias).x;
        float t = saturate((value - 0.1) * 1.25000012);
        float amount = t * t * (3 - 2 * t) * asfloat(volume.x);
        color = lerp(color, bfGlobalTint(params.collection_words[3].xyz), amount);
    }
#endif
#ifdef BF_GROUND_GRASS
    float blend = (flags.y != 0 ? 1 : base.w) * lerp(fade.x, asfloat(params.surface_words[5].x), distanceWeight);
    color = lerp(color, groundRGB, blend);
    float scalar = lerp(packed.w, ground.w, distanceWeight);
#else
    float scalar = packed.w;
#endif
    float coefficient = 0.5;
#ifdef BF_GROUND_GRASS
    // %469..514 只调制标量和系数，不改写草色。
    float3 unusedColor = 0;
    bfHeightFactors(params.collection_words[0], params.collection_words[1], flags.w != 0, input.world.y,
        0, unusedColor, coefficient, scalar);
#else
    bfHeightFactors(params.collection_words[0], params.collection_words[1], flags.w != 0, input.world.y,
        0, color, coefficient, scalar);
#endif
    float ao = saturate(input.packed.w + 1 - low.w);
    float3 local = bfProjectedNormal(packed.xy);
    local.z = front ? local.z : -local.z;
    float3 mapped = mul(float3x3(input.rowX, input.rowY, input.rowZ), local);
#ifdef BF_GROUND_GRASS
    ao = saturate(lerp(ao, ground.z, distanceWeight));
    float2 factors = asfloat(params.surface_words[3].zw);
    mapped = lerp(mapped, float3(xz.x, ground.y, xz.y) * 2 - 1, lerp(factors.y, factors.x, distanceWeight));
    if (any(mapped != 0)) {
        mapped = normalize(mapped);
    }
#endif
    float3 v = normalize(eye - input.world.xyz);
    float3 facing = dot(mapped, v) > 0 ? mapped : reflect(mapped, v);
#ifdef BF_BILLBOARD_LEAF
    // 1debed45 %122..156。视线加上切平面内的法线分量，保留三倍偏移。
    float3 tangent = float3(input.rowX.x, input.rowY.x, input.rowZ.x);
    float3 bitangent = float3(input.rowX.y, input.rowY.y, input.rowZ.y);
    float3 n = normalize(v + 3 * (dot(facing, tangent) * tangent + dot(facing, bitangent) * bitangent));
#else
    float3 n = normalize(facing);
#endif
    uint transformBase = bfTransformBase(address, false, 0);
    float3x4 objectRows = bfObject(transformBase);
#ifdef BF_PART_TRANSFORMS
    if (params.plant_layout == 9 || params.plant_layout == 10) {
        objectRows = bfObject(transformBase + 4 + 3 * input.part);
    }
#endif
#ifdef BF_BILLBOARD_LEAF
    float3 bent = n;
    ao = 1;
#else
    if (bentWords.w != 0) {
        mapped.y = abs(mapped.y);
    }
    float3 bent = normalize(mapped + asfloat(bentWords.z) * mul((float3x3)objectRows, input.packed.xyz * 2 - 1));
#endif
    BfGBuffer result;
    result.primary = bfPackPrimary(n, scalar);
    result.color = float4(saturate(color), bfLeafVisibility(ao, scalar, v, n, bent));
    result.attributes = float4(1, saturate(1 - packed.z), saturate(coefficient), 225.0 / 255.0);
    // 1d55ac13 %538..602。cb2 来自 SPC_Lighting，cb4[41] 为室外光照度与镜面比例。
    float a = input.packed.w + 0.5;
    float power = lerp(saturate(a * a * a), 1, asfloat(powerWord));
    if (bentWords.x != 0) {
        power *= saturate(-2 * v.y) + 0.5;
    }
    float4 light = asfloat(params.lighting_words[1]);
    float3 ratio = saturate(light.xyz / max(dot(light.xyz, 0.33333.xxx), 1e-12));
#ifdef BF_BILLBOARD_LEAF
    // %516..520 减去顶点阶段传入的对象平移。
    float height = dot(objectRows[1].xyz, input.local);
#else
    float height = (objectRows[1].w - input.local.y) + dot(objectRows[1].xyz, input.local);
#endif
#ifdef BF_PART_TRANSFORMS
    // be8d2098 %581..588。减去整株的原点，再补入放置平移。
    if (params.plant_layout == 9 || params.plant_layout == 10) {
        height = ((objectRows[1].w - input.originY) + dot(objectRows[1].xyz, input.local)) +
            transforms[transformBase + 1].y;
    }
#endif
    float gain = saturate(height * 0.33) * 0.5 + 0.5;
    float energy = dot(outdoorLight.xyz, 0.33333.xxx) * power;
    float3 radiance = characterLight.w * packed.z * energy * ratio * gain * light.w * asfloat(bentWords.y);
    result.radiance = float4(radiance, 1);
    result.auxiliary = uint4(bfPackOct24(bent) | uint2(0, uint(ao * 255 + 0.5) << 8), 255, 0);
    return result;
}

#ifdef BF_SWAY_LEAF
BfLeafVertex swayLeaf(BfVertex input) {
    BfLeafVertex v = bfLeafVertex(input, false, 72);
    float2 pair = bfLeafWindPair(v.address, input.vertex, params.surface_words[0].w);
    float3 axis = float3(v.rowX.z, v.rowY.z, v.rowZ.z);
    float4 wind = winds[instanceRecords.Load(v.address - 4)].current;
    v.world.xyz += bfLeafSway(v.local, axis, pair, wind);
    v.clip = bfClothClip(v.world.xyz);
    return v;
}

#ifdef BF_SWAY_INLINE
struct BfSwayDepth {
    float3 world : TEXCOORD0;
    float2 uv : TEXCOORD1;
    float3 normal : TEXCOORD2;
    float4 clip : SV_Position;
};

BfSwayDepth swayLeafDepth(BfVertex input) {
    BfLeafVertex v = swayLeaf(input);
    BfSwayDepth d;
    d.world = v.world.xyz;
    d.uv = v.uv;
    d.normal = float3(v.rowX.z, v.rowY.z, v.rowZ.z);
    d.clip = v.clip;
    return d;
}

// 222d34fe %12..48。角度开关与除数位于覆盖常量的 +4 和 +8。
void swayLeafCoverage(BfSwayDepth input) {
    float value = leafMask.SampleBias(leafMaskSampler, input.uv, mipBias).x;
    if (params.coverage_words[0].y != 0) {
        float cosine = abs(dot(normalize(input.normal), normalize(eye - input.world)));
        value *= saturate(cosine / asfloat(params.coverage_words[0].z));
    }
    clip(value - 0.5);
}

#endif

// fec71583 %99..158、%280..317。历史变换按帧号取出，历史风使用独立分量。
BfMotionOutput swayLeafMotion(BfVertex input) {
    BfLeafVertex v = swayLeaf(input);
    float3x4 prior = bfObject(bfTransformBase(v.address, true, frameTag));
    float2 pair = bfLeafWindPair(v.address, input.vertex, params.surface_words[0].w);
    float3 localAxis = bfHalf4(bfStreamOffset(v.address, 2) + input.vertex * 8).xyz;
    float4 oldWind = winds[instanceRecords.Load(v.address - 4)].previous;
    float3 offset = bfLeafSway(v.local, mul((float3x3)prior, localAxis), pair, oldWind);
    precise float3 relative = bfTransform(prior, v.local) + offset - previousEye;
    BfMotionOutput result;
    result.current = v.clip.xyw;
    result.previous = float3(bfProjectRow(previousX, relative), bfProjectRow(previousY, relative),
        bfProjectRow(previousW, relative));
    result.clip = v.clip;
    return result;
}
#endif
