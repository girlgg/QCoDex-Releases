// 27309814，独立根实例的紧密存活列表。每个成员引用同一个网格分段的流表。
[[vk::binding(18, 0)]] ByteAddressBuffer particleData;
[[vk::binding(19, 0)]] ByteAddressBuffer particleProperties;

#ifdef BF_DEBRIS_DEPTH
struct DebrisMaskParameters {
#if defined(BF_CLUSTER) || defined(BF_ATLAS)
    uint4 coverage_words[3];
#else
    uint4 coverage_words[2];
#endif
    uint draw_flags;
};
[[vk::binding(0, 1)]] ConstantBuffer<DebrisMaskParameters> params;
#endif

struct DebrisTransform {
    float4 x, y, z, position;
    uint address;
    float lifetime;
    float3 local;
};

DebrisTransform debrisLoad(uint packedIndex, uint vertexId) {
    uint record = (packedIndex >> 20) * 1632;
    uint index = packedIndex & 0xfffff;
    uint capacity = particleProperties.Load(record + 376);
    float3 local = bfHalf4(bfStreamOffset(0, 1) + vertexId * 8).xyz;
#ifdef BF_CLUSTER
    // 92e66bfe %73..157、003982d4 %94..179、960a5c81 %59..118。
#ifdef BF_DEBRIS_DEPTH
    float3 spacing = asfloat(params.coverage_words[0].xyz);
    int count = asint(params.coverage_words[2].y);
#else
    float3 spacing = asfloat(params.surface_words[0].xyz);
    int count = asint(params.surface_words[4].w);
#endif
    uint stride = count > 0 ? uint(count) : capacity;
    index *= stride;
    if (stride > 1) {
        float side = stride > 64 ? 5 : stride > 27 ? 4 : stride > 8 ? 3 : 2;
        float3 cell = clamp(floor((local + 0.5*side*spacing)/spacing), 0, side-1);
        index += min(uint(cell.x+side*(cell.y+side*cell.z)),stride-1);
        local -= spacing*(cell+0.5-0.5*side);
    }
    bool live = index < capacity && index < particleProperties.Load(record + 372);
    index = live ? index : 0;
#endif
    uint slot = particleProperties.Load(record + 368) + index;
    if (slot >= capacity) {
        slot -= capacity;
    }
    DebrisTransform t;
    t.local = local;
    t.address = particleProperties.Load(record + 400) + slot * particleProperties.Load(record + 404);
    t.lifetime = asfloat(particleProperties.Load(record + 204));
    t.x = asfloat(particleData.Load4(t.address));
    t.y = asfloat(particleData.Load4(t.address + 16));
    t.z = asfloat(particleData.Load4(t.address + 32));
    t.position = asfloat(particleData.Load4(t.address + 48));
#ifdef BF_CLUSTER
    if (!live) {
        t.position.w = 0;
    }
#endif
    return t;
}

float3 debrisVector(DebrisTransform t, float3 v) {
    return t.position.w <= 0 ? 0.0.xxx : mad(v.z, t.z.xyz, mad(v.y, t.y.xyz, v.x * t.x.xyz));
}

float3 debrisPosition(DebrisTransform t) {
    return t.position.w <= 0 ? 0.0.xxx : debrisVector(t, t.local) + t.position.xyz;
}

float4 debrisClip(float3 world) {
    float3 v = world - eye;
    return float4(bfProjectRow(clipX, v), bfProjectRow(clipY, v), bfProjectRow(clipZ, v), bfProjectRow(clipW, v));
}

#if defined(BF_DEBRIS_TINT) || defined(BF_ATLAS)
uint debrisHash(uint attribute, DebrisTransform t) {
    uint record = (attribute >> 20) * 1632;
    uint slot = (t.address - particleProperties.Load(record + 400)) / particleProperties.Load(record + 404);
    uint hash = asuint(float(slot) + asfloat(particleProperties.Load(record + 200))) * 1025u;
    hash = (hash ^ (hash >> 6)) * 9u;
    hash = (hash ^ (hash >> 11)) * 32769u;
    return hash;
}
#endif
#ifdef BF_ATLAS
// bb6980a9 %214..246 与 9975e276 %84..114。行列数为有符号整数。
float2 atlasUV(float2 uv, uint hash, float2 bounds, int2 grid) {
    float choice = frac(float(hash) * asfloat(0x35437a6au));
    float cell = floor(float(grid.x) * float(grid.y) * frac(lerp(bounds.x, bounds.y, choice)));
    float2 reciprocal = 1.0 / float2(grid);
    float column = fmod(cell / float(grid.x), 1.0) * grid.x;
    return (uv + float2(column, floor(cell * reciprocal.x))) * reciprocal;
}
#endif

#ifndef BF_DEBRIS_DEPTH
float2 debrisUV(uint vertexId) {
    return bfHalf2(streams.Load(bfStreamOffset(0, 4) + vertexId * 4));
}

// cea53da4 %154..246。切线取负，沿三根带比例的粒子轴变换基底。
#ifdef BF_ATLAS
BfTintVertex debrisAtlasSurface(BfVertex input) {
#elif defined(BF_CLUSTER)
BfTintVertex clusterSurface(BfVertex input) {
#elif defined(BF_DEBRIS_TINT)
BfTintVertex debrisTint(BfVertex input) {
#else
BfTintVertex debrisSurface(BfVertex input) {
#endif
    DebrisTransform t = debrisLoad(input.attribute, input.vertex);
    BfTintVertex output;
#ifdef BF_DEBRIS_TINT
    // 7744f0a1 %57..66 与 %150..195。颜色由环形槽号和本次发射的初始随机数决定。
    uint hash = debrisHash(input.attribute, t);
    float random = frac(float(hash) * asfloat(0x360f0549u));
#ifdef BF_ATLAS
    float amount = asfloat(params.surface_words[6].x);
    float weight = params.surface_words[5].w != 0 ? exp2(log2(random) * max(amount, 0.01))
        : saturate(floor(amount + random));
#else
    float amount = asfloat(params.surface_words[5].z);
    float weight = params.surface_words[5].y != 0 ? exp2(log2(random) * max(amount, 0.01))
        : saturate(floor(amount + random));
#endif
    output.debrisColor = lerp(asfloat(params.surface_words[2].xyz), asfloat(params.surface_words[3].xyz), weight);
#endif
    output.world = debrisPosition(t);
    output.clip = debrisClip(output.world);
    output.uv = debrisUV(input.vertex);
#ifdef BF_ATLAS
    output.uv = atlasUV(output.uv, hash, asfloat(params.surface_words[4].xy), asint(params.surface_words[4].wz));
#endif
    float3 n = bfHalf4(bfStreamOffset(0, 2) + input.vertex * 8).xyz;
    float4 tangent = bfHalf4(bfStreamOffset(0, 3) + input.vertex * 8);
    float3 x = debrisVector(t, -tangent.xyz);
    float3 y = debrisVector(t, cross(n, -tangent.xyz) * tangent.w);
    float3 z = debrisVector(t, n);
    output.rowX = float3(x.x, y.x, z.x);
    output.rowY = float3(x.y, y.y, z.y);
    output.rowZ = float3(x.z, y.z, z.z);
    return output;
}

#endif

#ifdef BF_SHELL
// 881370ad 与 cea53da4 只在原始流表选择字段上有差别。这里已由分段给出流起点。
BfTintVertex shellThermal(BfVertex input) {
    return debrisSurface(input);
}

// e6eae5f4 %20..69。独立整数附件使用两路原始 Alpha 和未归一化的粒子法线。
uint shellHeat(BfTintVertex input) : SV_Target0 {
    uint4 words = params.thermal_words[0];
    float2 uv = input.uv * asfloat(words.xy);
    float color = colorMap.Sample(surfaceSampler, uv).a;
    float packed = normalMap.Sample(surfaceSampler, uv).a;
    float heat = 100 + 100 * asfloat(words.w) * (words.z != 0 ? packed : color);
    float3 normal = float3(input.rowX.z, input.rowY.z, input.rowZ.z);
    float facing = saturate(dot(normalize(eye - input.world), normal));
    float factor = 1 - 0.2 * exp2(log2(1 - facing));
    return uint(1 + 254 * heat * factor);
}
#elif (!defined(BF_CLUSTER) && !defined(BF_ATLAS)) || defined(BF_DEBRIS_DEPTH)
struct DebrisDepthVertex {
#ifdef BF_ATLAS
    float2 cell : TEXCOORD1;
#endif
    float3 uvFade : TEXCOORD0;
    float4 clip : SV_Position;
};

#ifdef BF_DEBRIS_DEPTH
#ifdef BF_ATLAS
DebrisDepthVertex debrisAtlasMask(BfVertex input) {
#elif defined(BF_CLUSTER)
DebrisDepthVertex clusterMask(BfVertex input) {
#else
DebrisDepthVertex debrisMask(BfVertex input) {
#endif
    float2 uv = bfHalf2(streams.Load(bfStreamOffset(0, 2) + input.vertex * 4));
#else
DebrisDepthVertex debrisDepth(BfVertex input) {
    float2 uv = debrisUV(input.vertex);
#endif
    DebrisTransform t = debrisLoad(input.attribute, input.vertex);
    DebrisDepthVertex output;
    output.clip = debrisClip(debrisPosition(t));
#ifdef BF_CLUSTER
    output.uvFade = float3(uv,saturate((t.position.w/t.lifetime)*asfloat(params.coverage_words[2].z)));
#else
    float2 ramp = asfloat(params.coverage_words[0].zw);
    float remaining = t.position.w / t.lifetime;
    float fadeIn = ramp.x > 0 ? saturate((1 - remaining) * ramp.x) : 1;
    float fadeOut = ramp.y > 0 ? saturate(remaining * ramp.y) : 1;
#ifdef BF_ATLAS
    output.cell = atlasUV(uv, debrisHash(input.attribute, t), asfloat(params.coverage_words[0].xy),
        asint(uint2(params.coverage_words[2].x, params.coverage_words[1].w)));
#endif
    output.uvFade = float3(uv, fadeIn * fadeOut);
#endif
    return output;
}

// 69d8f78b %14..58，共用相机与阴影的覆盖判定。
void debrisCoverageTest(DebrisDepthVertex input, bool biased) {
#ifdef BF_CLUSTER
    float2 uv = input.uvFade.xy * asfloat(params.coverage_words[1].xy);
    bool colorAlpha = params.coverage_words[2].x != 0;
    float2 control = asfloat(params.coverage_words[1].zw);
#else
#ifdef BF_ATLAS
    float2 uv = input.cell;
#else
    float2 uv = input.uvFade.xy * asfloat(params.coverage_words[0].xy);
#endif
    bool colorAlpha = params.coverage_words[1].z != 0;
    float2 control = asfloat(params.coverage_words[1].xy);
#endif
    float t32Alpha = biased ? normalMap.SampleBias(surfaceSampler, uv, mipBias).a : normalMap.Sample(surfaceSampler, uv).a;
    float t33Alpha = biased ? colorMap.SampleBias(surfaceSampler, uv, mipBias).a : colorMap.Sample(surfaceSampler, uv).a;
    // %23 的选择顺序与表面程序 70c47c89 %40 相反。
    float alpha = colorAlpha ? t33Alpha : t32Alpha;
    float coverage = saturate(ceil((1 - control.x) + (alpha - 1) * control.y)) * input.uvFade.z;
    float result = saturate(coverage);
    if (round(result) != result) {
    #ifdef BF_ATLAS
        uint h = asuint(input.uvFade.y + 32.651 + input.uvFade.x + phase) * 1025u;
#else
        uint h = asuint(input.uvFade.x + 32.651 + input.uvFade.y + phase) * 1025u;
#endif
        h = (h ^ (h >> 6)) * 9u;
        h = (h ^ (h >> 11)) * 32769u;
        result = coverage >= float(h) * 2.3283064365386963e-10 ? 1 : 0;
    }
    clip(result - 0.5);
}

#ifdef BF_ATLAS
void debrisAtlasCoverage(DebrisDepthVertex input) {
#else
void debrisCoverage(DebrisDepthVertex input) {
#endif
    debrisCoverageTest(input, true);
}

#ifdef BF_CLUSTER
// 7de7993b %14、%16 的独立阴影分段不使用相机 mip 偏置。
void clusterShadow(DebrisDepthVertex input) {
    debrisCoverageTest(input, false);
}
#endif
#endif
#ifndef BF_DEBRIS_DEPTH
// d843381f %185..265 从当前速度和打包角速度回推上帧位置。
#ifdef BF_CLUSTER
BfMotionOutput clusterMotion(BfVertex input) {
#else
BfMotionOutput debrisMotion(BfVertex input) {
#endif
    DebrisTransform t = debrisLoad(input.attribute, input.vertex);
    float3 p = debrisPosition(t);
    float3 local = p - t.position.xyz;
    uint2 words = particleData.Load2(t.address + 64);
    float4 spin = float4(bfHalf2(words.x), bfHalf2(words.y));
    float sine, cosine;
    sincos(-spin.w * particleStep, sine, cosine);
    float3 prevLocal = cosine * local + sine * cross(spin.xyz, local) + (1 - cosine) * spin.xyz * dot(spin.xyz, local);
    float3 prev = t.position.w <= 0 ? 0.0.xxx :
        prevLocal + t.position.xyz - float3(t.x.w, t.y.w, t.z.w) * particleStep;
    float3 relative = prev - previousEye;
    BfMotionOutput output;
    output.clip = debrisClip(p);
    output.current = output.clip.xyw;
    output.previous = float3(bfProjectRow(previousX, relative), bfProjectRow(previousY, relative),
        bfProjectRow(previousW, relative));
    return output;
}
#endif
