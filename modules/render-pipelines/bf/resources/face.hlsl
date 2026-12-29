[[vk::binding(0, 1)]] cbuffer BfFace {
    uint4 surface_words[3];
    uint4 collection_words[33];
#ifdef BF_STANDARD_FACE
    uint4 instance_words[10];
#else
    uint4 instance_words[25];
#endif
    float secondary_level;
    float primary_level;
    float secondary_weight;
    float secondary_gloss_bias;
    uint draw_flags;
};
[[vk::binding(2, 1)]] SamplerState faceSampler;
#ifndef BF_STANDARD_FACE
[[vk::binding(30, 1)]] SamplerState wrinkleSampler;
#endif
[[vk::binding(1, 1)]] Texture2D<float4> tex32;
[[vk::binding(3, 1)]] Texture2D<float4> tex35;
[[vk::binding(5, 1)]] Texture2D<float4> tex36;
[[vk::binding(7, 1)]] Texture2D<float4> tex37;
[[vk::binding(9, 1)]] Texture2D<float4> tex38;
[[vk::binding(11, 1)]] Texture2D<float4> tex39;
#ifndef BF_STANDARD_FACE
[[vk::binding(13, 1)]] Texture2D<float4> tex40;
[[vk::binding(15, 1)]] Texture2D<float4> tex41;
[[vk::binding(17, 1)]] Texture2D<float4> tex42;
[[vk::binding(19, 1)]] Texture2D<float4> tex43;
[[vk::binding(21, 1)]] Texture2D<float4> tex44;
[[vk::binding(23, 1)]] Texture2D<float4> tex45;
[[vk::binding(25, 1)]] Texture2D<float4> tex46;
[[vk::binding(27, 1)]] Texture2D<float4> tex47;
[[vk::binding(29, 1)]] Texture2D<float4> tex48;

// 1223dcc5 %57..327。左右两次点采样各展开 18 项。最后一段仅使用 RG。
struct BfWrinkles {
    float4 r, g, b, a;
    float2 last;
};

BfWrinkles bfWrinkles(float4 sampleValue) {
    BfWrinkles m;
    float4 start = float4(0, 0.2, 0.4, 0.6);
    float4 limit = float4(0.18, 0.38, 0.58, 0.78);
    float4 eps = float4(1e-12, 1e-10, 1e-10, 1e-10);
    m.r = saturate((sampleValue.r - start) * 6.25) * float4(sampleValue.r - limit < eps);
    m.g = saturate((sampleValue.g - start) * 6.25) * float4(sampleValue.g - limit < eps);
    m.b = saturate((sampleValue.b - start) * 6.25) * float4(sampleValue.b - limit < eps);
    m.a = saturate((sampleValue.a - start) * 6.25) * float4(sampleValue.a - limit < eps);
    m.last = saturate((sampleValue.rg - 0.8) * 6.25);
    return m;
}

// %328..460。三组系数按实例字节偏移读取，最后一组的 76..91 交换分量对。
float3 bfFaceWeights(uint address, BfWrinkles m, BfWrinkles d) {
    float open = dot(asfloat(instanceRecords.Load2(address + 124)), float2(m.a.y, d.a.y))
        + dot(asfloat(instanceRecords.Load4(address + 108)), float4(m.a.x, d.a.x, m.r.y, d.r.y))
        + dot(asfloat(instanceRecords.Load4(address + 140)), float4(d.a.z, m.a.z, d.a.w, m.a.w))
        + dot(asfloat(instanceRecords.Load4(address + 156)), float4(d.last.x, m.last.x, m.last.y, d.last.y));
    float compress = dot(asfloat(instanceRecords.Load4(address + 60)), float4(d.g.y, m.g.y, d.b.x, m.b.x))
        + dot(asfloat(instanceRecords.Load4(address + 44)), float4(m.b.z, d.b.z, m.b.y, d.b.y))
        + dot(asfloat(instanceRecords.Load2(address + 12)), float2(d.r.x, m.r.x));
    float squish = dot(asfloat(instanceRecords.Load4(address + 28)), float4(d.r.z, m.r.z, m.g.w, d.g.w))
        + dot(asfloat(instanceRecords.Load4(address + 92)), float4(m.g.x, d.g.x, d.b.w, m.b.w))
        + dot(asfloat(instanceRecords.Load4(address + 76)).zwxy, float4(m.r.w, d.r.w, d.g.z, m.g.z));
    return saturate(float3(open, compress, squish));
}

#endif
#ifdef BF_STANDARD_FACE
static const bool standardFace = true;
#else
static const bool standardFace = false;
#endif

float bfFaceValue(uint address, uint offset) {
    return asfloat(instanceRecords.Load(address + offset));
}

float3 bfFaceUnit(float3 v) {
    return all(v == 0) ? 0 : normalize(v);
}

float bfFaceCurve(float x) {
    x = saturate(x);
    return x * x * (3 - 2 * x);
}

float bfFaceLobe(float3 delta, float3 normal, float inner, float slope) {
    return saturate((dot(bfFaceUnit(delta), normal) + 0.5) * (2.0 / 3.0)) *
        (1 - bfFaceCurve((length(delta) - inner) * slope));
}

// %671..889 和 %978..1095 共用局部坐标与原始法线，但实例系数各自独立。
float2 bfFaceZones(uint address, float3 p, float3 normal, out float upper) {
    float2 falloff;
    float facing = normal.z * 0.75 + 0.25;
    [unroll]
    for (int i = 0; i < 2; ++i) {
        float side = i == 0 ? -1 : 1;
        falloff[i] = bfFaceCurve((length(p - float3(side * 0.56, 1.3, 0.12)) - 0.2) * 5);
        float3 direction = bfFaceUnit(float3(side * 0.45, 1.15, -side * 0.03) - p);
        facing += (1 - falloff[i]) * saturate(2 * dot(direction, normal));
    }
    float height = p.y + 0.07;
    float offset = (6 - height * 1.8) * p.z * falloff.x * falloff.y;
    upper = saturate((p.y - 0.83) * 9.99999809);
    float2 lowerFade = float2(bfFaceValue(address, standardFace ? 40 : 232), bfFaceValue(address, standardFace ? 144 : 352));
    float2 amount = 1 - saturate(saturate(height) / (0.25 * lowerFade));
    float2 hi = float2(bfFaceValue(address, standardFace ? 32 : 220), bfFaceValue(address, standardFace ? 56 : 260));
    float2 lo = float2(bfFaceValue(address, standardFace ? 4 : 8), bfFaceValue(address, standardFace ? 28 : 216));
    amount = max(amount, upper * saturate((hi - 1 + saturate(facing + hi * offset)) / hi));
    amount = max(amount, (1 - upper) * saturate((lo - 1 + saturate(facing + lo * offset)) / lo));
    hi = float2(bfFaceValue(address, standardFace ? 24 : 212), bfFaceValue(address, standardFace ? 72 : 280));
    lo = float2(bfFaceValue(address, standardFace ? 148 : 356), bfFaceValue(address, standardFace ? 44 : 236));
    amount = max(amount, upper * saturate(((saturate((0.1 - p.z) * 2.5) - 1) + hi) / hi));
    amount = max(amount, (1 - upper) * saturate(((saturate((0.1 - p.z) * 4.5) - 1) + lo) / lo));
    float lobe = max(bfFaceLobe(float3(0.15, 0.45, 0.15) - p, normal, 0, 2.85714293),
        bfFaceLobe(float3(-0.15, 0.45, 0.15) - p, normal, 0, 2.85714293));
    float2 gain = float2(bfFaceValue(address, standardFace ? 68 : 276), bfFaceValue(address, standardFace ? 152 : 384));
    return max(amount, saturate(4 * lobe * gain));
}

float bfFaceHeight(float y, float amount, bool invert) {
    float v = bfFaceCurve((y * 0.8 + 0.07) / (amount + 0.07));
    float start = (0.55 + amount * 0.199999988) * amount;
    float end = 1 + amount * 0.100000024;
    float t = bfFaceCurve((v - start) / (end - start));
    return (invert ? 1 - t : t) * (amount * 0.25 + 0.75);
}

// %1131..1278。四路方向分别对应 +176 起的四个分量。
float bfFaceSides(float3 p, float3 normal, uint address) {
    float4 scales = asfloat(instanceRecords.Load4(address + (standardFace ? 8 : 176)));
    float4 values;
    values.x = bfFaceLobe(float3(0, 1, 1) - p, normal, 1.35, 5.00000191);
    values.y = bfFaceLobe(float3(1, 1, 0) - p, normal, 1.35, 5.00000191);
    values.z = bfFaceLobe(float3(-1, 1, 0) - p, normal, 1.35, 5.00000191);
    values.w = bfFaceLobe(float3(0, 1, -1) - p, normal, 1.35, 5.00000191);
    values = saturate(values * scales);
    return max(max(values.x, values.y), max(values.z, values.w));
}

float3 bfFaceNormal(float2 xy) {
    return float3(xy, sqrt(saturate(1 - xy.y * xy.y - xy.x * xy.x)));
}

#ifdef BF_STANDARD_FACE
// 36638354、3abdfdcc。标准面部直接读取基础颜色、法线和散射，不采样表情与汗液。
BfFaceVertex standardFaceVertex(BfVertex input) {
    return bfFaceVertex(input, 156, 76, true);
}

BfFaceTargets standardFaceGBuffer(BfFaceVertex v) {
#else
BfFaceTargets faceGBuffer(BfFaceVertex v) {
#endif
    uint address = v.address;
    float2 uv = v.uv.xy;
    float3x3 basis = float3x3(v.rowX, v.rowY, v.rowZ);
    float3 view = normalize(eye - v.world);
    float4 first = asfloat(surface_words[1]);
    float4 second = asfloat(surface_words[2]);
#ifdef BF_STANDARD_FACE
    float4 base = tex39.SampleBias(faceSampler, uv, mipBias);
    float4 packed = tex38.SampleBias(faceSampler, uv, mipBias);
    float3 color = base.rgb;
    float3 n = bfFaceNormal(2 * packed.xy - 1);
#else
    BfWrinkles m = bfWrinkles(tex48.SampleBias(wrinkleSampler, float2(-uv.x, uv.y), mipBias));
    BfWrinkles d = bfWrinkles(tex48.SampleBias(wrinkleSampler, uv, mipBias));
    float3 weights = bfFaceWeights(address, m, d);
    float4 base = tex47.SampleBias(faceSampler, uv, mipBias);
    float4 packed = tex46.SampleBias(faceSampler, uv, mipBias);
    float3 color = lerp(base.rgb, tex41.SampleBias(faceSampler, uv, mipBias).rgb, weights.x);
    color = lerp(color, tex42.SampleBias(faceSampler, uv, mipBias).rgb, weights.y);
    color = lerp(color, tex40.SampleBias(faceSampler, uv, mipBias).rgb, weights.z);
    // %396..484。颜色依次插值，切线法线使用有符号的剩余权重。
    float3 n = bfFaceNormal(2 * packed.xy - 1) * (1 - weights.x - weights.y - weights.z);
    n += weights.x * (2 * tex44.SampleBias(faceSampler, uv, mipBias).rgb - 1);
    n += weights.y * (2 * tex45.SampleBias(faceSampler, uv, mipBias).rgb - 1);
    n += weights.z * (2 * tex43.SampleBias(faceSampler, uv, mipBias).rgb - 1);
    n = bfFaceUnit(float3(n.xy * bfFaceValue(address, 192), n.z));
    float3 light = instanceRecords.Load(address + 264) != 0 ? characterLight.xyz :
        asfloat(instanceRecords.Load3(address + 196));
    float ndl = saturate(dot(normalize(float3(v.rowX.z, v.rowY.z, v.rowZ.z)), light));
    float2 localLight = mul(light, basis).xy;
    localLight = all(localLight == 0) ? 0 : normalize(localLight);
    float4 drop = tex37.SampleBias(faceSampler, uv, mipBias);
    float sweat = bfFaceValue(address, 368);
    float wet = sweat * drop.a;
    float2 dropXY = drop.xy * 2 - 1;
    float direction = dot(localLight, dropXY);
    float3 dryNormal = bfAdjustViewNormal(mul(basis, n), view);
    float3 wetNormal = lerp(dryNormal, mul(basis, bfFaceNormal(dropXY)), wet);

#endif
    float3 p = v.local;
    if ((standardFace ? surface_words[1].y : surface_words[0].w) != 0) {
        p += asfloat(surface_words[0].xyz);
    }
    float upper;
    float2 zones = bfFaceZones(address, p, v.normal, upper);
    bool useInstance = collection_words[18].y != 0;
    float nearValue = asfloat(collection_words[17].x);
    float farValue = asfloat(collection_words[16].w);
    float dist = saturate((length(v.origin - eye) - nearValue) / (farValue - nearValue));
    float visibility = useInstance ? max(bfFaceValue(address, standardFace ? 56 : 260), bfFaceValue(address, standardFace ? 32 : 220)) :
        saturate((1 - dist) * dist + dist);
    float height = bfFaceValue(address, 0);
    float2 weightsUV = v.uv.zw * 6;
    float3 layer = tex35.SampleBias(faceSampler, weightsUV, mipBias).xyz;
    float4 detail = tex36.SampleBias(faceSampler, v.uv.zw * 4, mipBias);
    float detailMask = saturate(detail.w * 2.00000024 - detail.w * detail.w * 0.999999046 -
        detail.w * detail.w * detail.w * 9.53674316e-7);
    float2 blend = zones * visibility * bfFaceHeight(p.y, height, false);
    blend.x *= layer.z;
    blend.y = useInstance ? blend.y * detailMask : saturate(blend.y * detailMask / (1 - blend.y * 0.5));
    float sides = bfFaceSides(p, v.normal, address) * visibility;
    bool layers = (standardFace ? surface_words[1].z : surface_words[1].x) != 0;
    float fade = max(bfFaceHeight(p.y, layers ? height : 0, true), bfFaceValue(address, standardFace ? 64 : 272) * upper);
    fade = max(float(collection_words[0].y != 0), fade * visibility);
#ifdef BF_STANDARD_FACE
    float2 response = tex37.SampleBias(faceSampler, uv, mipBias).rg;
    float scalar = base.a;
#else
    float2 response = tex39.SampleBias(faceSampler, uv, mipBias).rg;
    float scalar = bfFaceValue(address, 376) * base.a;
    float gain = bfFaceValue(address, 240);
    if (gain > 0) {
        scalar = lerp(scalar, 1, drop.b * gain);
    }
#endif
    if (layers) {
        scalar = lerp(scalar * (1 - blend.x), 0.35, blend.y) * (1 - sides);
        n = lerp(n, bfFaceNormal(2 * layer.xy - 1), blend.x);
        float3 detailNormal = bfFaceNormal(1 - 2 * detail.xy);
        detailNormal.y = abs(detailNormal.y);
        n = lerp(n, detailNormal, blend.y);
    }
    scalar = saturate(lerp(scalar, saturate(scalar * 1.2), fade));
    float3 normal = normalize(bfAdjustViewNormal(mul(basis, n), view));
    float occlusion = packed.a;
#ifdef BF_STANDARD_FACE
    float specLevel = asfloat(surface_words[0].w);
    float specWeight = first.x;
    float specGloss = second.y + base.a;
#else
    float specLevel = first.z * bfFaceValue(address, 252);
    float specWeight = second.x * bfFaceValue(address, 372);
    float specGloss = (second.y + base.a) * bfFaceValue(address, 4);
    if (sweat > 0) {
        float shine = saturate(-direction) * wet;
        color += (1 + ndl) * bfFaceValue(address, 268) * (shine * shine) * (shine * shine);
        color += saturate((dot(bfFaceUnit(view + light), wetNormal) - 0.9) * 9.99999809) *
            wet * bfFaceValue(address, 228);
        occlusion = lerp(occlusion, 0.2 + 0.8 * saturate((1 - ndl) * 1.42857146), wet);
        occlusion = lerp(occlusion, 1 - bfFaceValue(address, 248), wet * saturate(direction));
        float3 shadow = tex38.SampleBias(faceSampler, uv, mipBias).rgb;
        occlusion *= 1 - sweat * bfFaceValue(address, 360) * shadow.b *
            saturate(10 * dot(localLight, 1 - 2 * shadow.xy));
        float edge = 1 - saturate(dot(mul(view, basis), wetNormal));
        specLevel = lerp(specLevel, 0.5, wet);
        specWeight = lerp(lerp(specWeight, 1, wet), 0.2, wet * edge * edge * edge * edge * edge);
        specGloss = lerp(specGloss, 0.8, wet);
    }
#endif
    if (layers) {
        color = lerp(color, bfGlobalTint(collection_words[3].xyz), blend.x);
        float3 tint = asfloat(collection_words[6].yzw);
        color = lerp(color, lerp(tint, saturate(tint + 0.05), detail.z), blend.y);
        color = lerp(color, asfloat(collection_words[15].xyz), layer.z * v.normal.y * bfFaceValue(address, standardFace ? 52 : 256));
        color = lerp(color, tex32.SampleBias(faceSampler, weightsUV, mipBias).rgb, sides);
        uint choice = instanceRecords.Load(address + (standardFace ? 36 : 224));
        float3 channel = choice == 0 ? float3(1, 0, 0) : choice == 1 ? float3(0, 1, 0) : float3(0, 0, 1);
        color = lerp(color, channel, bfFaceCurve((v.normal.y - 0.2) * 5) * bfFaceValue(address, standardFace ? 48 : 244));
    }
    color = lerp(color, asfloat(collection_words[0].w) * color, fade);
    float ao = saturate(packed.b);
#ifdef BF_STANDARD_FACE
    color -= color * bfFaceValue(address, 60);
    float3 channels = float3((31.0 / 255.0) * saturate(response.r),
        saturate(1 - response.g), saturate(lerp(first.w, 0.6, fade)));
    float3 secondary = normal;
    float occlusionScale = 1;
#else
    float3 channels = float3((31.0 / 255.0) * saturate(bfFaceValue(address, 172) * response.r),
        saturate(1 - bfFaceValue(address, 364) * response.g),
        saturate(lerp(first.w * bfFaceValue(address, 380), 0.6, fade)));
    float3 secondary = normalize(sweat > 0 ? wetNormal : dryNormal);
    float occlusionScale = bfFaceValue(address, 208);
#endif
    uint3 terms = uint3(saturate(float3(specLevel, specWeight, specGloss)) * 255 + 0.5);
    return bfFaceSurface(normal, scalar, color, ao, view, channels, secondary, terms.z,
        terms.x | (terms.y << 8), uint(saturate(occlusionScale * occlusion) * 255 + 0.5));
}
