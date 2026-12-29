// e30030ef 的 t24[t25[起始索引 + VertexID]]。一次展开所有块，不应用视图实例变换。
[[vk::binding(0, 0)]] StructuredBuffer<float4> patchVertices;
[[vk::binding(1, 0)]] StructuredBuffer<uint> patchIndices;
[[vk::binding(2, 0)]] RWStructuredBuffer<float4> patchPositions;

[numthreads(64, 1, 1)]
void bfOceanPatchPositions(uint3 id : SV_DispatchThreadID) {
    if (id.x < 38430) {
        patchPositions[id.x] = patchVertices[patchIndices[id.x]];
    }
}

// 5ca9470..960a。低位象限先解码，高位字保存深度 16 及以上的节点编号。
[[vk::binding(9, 0)]] StructuredBuffer<uint4> waterRoot;
[[vk::binding(3, 0)]] StructuredBuffer<uint4> waterNodes;
[[vk::binding(4, 0)]] RWStructuredBuffer<float4> waterInstances;
[[vk::binding(5, 0)]] RWStructuredBuffer<uint> waterOffsets;

[numthreads(64, 1, 1)]
void bfOceanInstances(uint3 id : SV_DispatchThreadID) {
    uint4 root = waterRoot[0];
    if (id.x >= root.w) {
        waterInstances[id.x] = 0;
        waterOffsets[id.x] = 0;
        return;
    }
    uint4 node = waterNodes[id.x];
    uint2 key = node.xy;
    float2 uv = 0;
    float side = 65536.0;
    while (key.y != 0 || key.x > 1) {
        uv = (uv + float2(key.x & 1, (key.x >> 1) & 1)) * 0.5;
        key = uint2((key.x >> 2) | (key.y << 30), key.y >> 2);
        side *= 0.5;
    }
    float3 center = asfloat(root.xyz);
    center.xz = center.xz - 32768.0 + 65536.0 * uv + side * 0.5;
    waterInstances[id.x] = float4(center, side);
    uint mask = node.z;
    uint z = (mask & 64) ? 2 : (mask & 4) ? 1 : (mask & 16) ? 4 : (mask & 1) ? 3 : 0;
    uint x = (mask & 32) ? 2 : (mask & 2) ? 1 : (mask & 128) ? 4 : (mask & 8) ? 3 : 0;
    waterOffsets[id.x] = node.w == 0 ? 38400 : (5 * z + x) * 1536;
}

[[vk::binding(6, 0)]] StructuredBuffer<float4> oceanCenters;
[[vk::binding(7, 0)]] StructuredBuffer<uint> oceanFirst;
[[vk::binding(8, 0)]] cbuffer OceanView {
    float4 oceanView[101];
};

struct OceanCoverage {
    float4 position : SV_Position;
    nointerpolation uint leaf : TEXCOORD0;
};

// e30030ef %85..105 的实例取点。远景表仅 30 项，超出部分退化到首点。
float3 oceanBasePosition(uint instance, uint vertex) {
    uint first = oceanFirst[instance];
    if (first == 38400 && vertex >= 30) {
        vertex = 0;
    }
    float3 local = patchVertices[patchIndices[first + vertex]].xyz;
    float4 transform = oceanCenters[instance];
    return local * transform.w + transform.xyz;
}

float4 oceanClip(float3 source) {
    float4 relative = float4(source - oceanView[99].xyz, 1);
    return float4(dot(relative, oceanView[88]), dot(relative, oceanView[89]),
                             dot(relative, oceanView[90]), dot(relative, oceanView[91]));
}

OceanCoverage bfOceanBaseVertex(uint instance : SV_InstanceID, uint vertex : SV_VertexID) {
    float3 source = oceanBasePosition(instance, vertex);
    OceanCoverage result;
    result.position = oceanClip(source);
    result.leaf = instance + 1;
    return result;
}

float bfOceanBasePixel(OceanCoverage input) : SV_Target0 {
    return float(input.leaf);
}

// e30030ef %106..184、749..778。输出单级联的缩放位移，尚未混合岸线和交互波。
[[vk::binding(10, 0)]] Texture2D<float4> cascadeMap;
[[vk::binding(11, 0)]] SamplerState cascadeSampler;
[[vk::binding(12, 0)]] cbuffer OceanCascade {
    float inversePeriod;
    float pixelsPerUnit;
    float horizontalScale;
};

struct OceanVertexWave {
    float4 position : SV_Position;
    float3 wave : TEXCOORD0;
};

float3 oceanCascadeAt(float3 source, Texture2D<float4> waves, float3 scales) {
    float4 origin = asfloat(waterRoot[1]);
    float2 uv = (source.xz - origin.xy) * scales.x;
    precise float logDistance = log2(origin.w * length(oceanView[99].xyz - source));
    precise float level = log2(scales.y * logDistance);
    return waves.SampleLevel(cascadeSampler, uv, level).xyz *
        float3(scales.z, origin.z, scales.z);
}

OceanVertexWave bfOceanWaveVertex(uint instance : SV_InstanceID, uint vertex : SV_VertexID) {
    float3 source = oceanBasePosition(instance, vertex);
    OceanVertexWave result;
    result.position = oceanClip(source);
    result.wave = oceanCascadeAt(source, cascadeMap, float3(inversePeriod, pixelsPerUnit, horizontalScale));
    return result;
}

float4 bfOceanWavePixel(OceanVertexWave input) : SV_Target0 {
    return float4(input.wave, 1);
}

#if BF_COARSE_MASK
// 1a4e653f %214..262。只钳制页表坐标，页内坐标从原始格位置计算。
[[vk::binding(13, 0)]] Texture2D<uint2> wavePages;
[[vk::binding(14, 0)]] Texture2DArray<float> waveAtlas;
[[vk::binding(16, 0)]] SamplerState maskLinear;
[[vk::binding(17, 0)]] cbuffer CoarseMask {
    float reciprocalSpan;
    uint gridSide;
    float borderFraction;
};

float oceanMaskAt(float3 source) {
    float2 cell = (source.xz * reciprocalSpan + 0.5) * float(gridSide);
    uint2 id = uint2(clamp(cell, 0.0, float(gridSide - 1)));
    uint2 entry = wavePages.Load(int3(id, 0));
    if (entry.x & 0x8000) {
        return float(entry.x & 0x7fff) / 255.0;
    }
    float2 uv = frac(cell / float(1u << (entry.y & 31)));
    uv = borderFraction + (1.0 - 2.0 * borderFraction) * uv;
    return waveAtlas.SampleLevel(maskLinear, float3(uv, entry.x), 0);
}

OceanVertexWave bfOceanMaskVertex(uint instance : SV_InstanceID, uint vertex : SV_VertexID) {
    float3 source = oceanBasePosition(instance, vertex);
    OceanVertexWave result;
    result.position = oceanClip(source);
    result.wave = float3(oceanMaskAt(source), 0, 0);
    return result;
}

float bfOceanMaskPixel(OceanVertexWave input) : SV_Target0 {
    return input.wave.x;
}
#endif
#if !BF_COARSE_MASK || BF_CASCADE_SLOPES >= 4
// 1a4e653f %773..852 使用 t16/s0 与 t15/s6。
// e30030ef %212..298、736..752。高度表 t13 用 s0，图集 t12 用 s5。
[[vk::binding(37, 0)]] Texture2D<float4> heightTable;
[[vk::binding(38, 0)]] Texture2D<float> heightAtlas;
[[vk::binding(39, 0)]] SamplerState pagePoint;
[[vk::binding(40, 0)]] SamplerState heightLinear;
[[vk::binding(41, 0)]] cbuffer OceanShore {
    float4 shoreParams;
    float4 shorePolynomial;
    float4 atlasTransform;
    float shoreDepth;
};

float3 oceanShoreAt(float3 source) {
    float h = shoreParams.x;
    float2 uv = clamp(source.xz * h + 0.5, 0.5 * h, 1.0 - 0.5 * h);
    float2 tableUV = uv - frac(uv * 256.0) / 256.0 + float2(128.0, 0.5 / 256.0);
    float3 page = heightTable.SampleLevel(pagePoint, tableUV, 0).xyz;
    float2 index = round(page.xy * 255.0);
    float scale = round(130560.0 * exp2(255.0 * page.z - 128.0) / 255.0);
    float2 pixel = frac(uv * (scale / 256.0));
    float2 atlasUV = atlasTransform.xy + atlasTransform.zw * index + pixel * shoreParams.zw;
    float terrain = heightAtlas.SampleLevel(heightLinear, atlasUV, 0) * shoreParams.y;
    float depth = source.y - terrain;
    float mask = 0;
    if (shoreDepth > 0 && depth < shoreDepth) {
        float t = saturate(depth / shoreDepth);
        mask = 1.0 - saturate(dot(float4(t*t*t, t*t, t, 1), shorePolynomial));
    }
    return float3(terrain, depth, mask);
}

OceanVertexWave bfOceanShoreVertex(uint instance : SV_InstanceID, uint vertex : SV_VertexID) {
    float3 source = oceanBasePosition(instance, vertex);
    OceanVertexWave result;
    result.position = oceanClip(source);
    result.wave = oceanShoreAt(source);
    return result;
}

#endif

#ifdef BF_WAVE_MASK
[[vk::binding(18, 0)]] Texture2D<float4> waveMap0;
[[vk::binding(19, 0)]] Texture2D<float4> waveMap1;
[[vk::binding(20, 0)]] Texture2D<float4> waveMap2;
[[vk::binding(21, 0)]] Texture2D<float4> waveMap3;
[[vk::binding(22, 0)]] cbuffer WaveSlots {
    float4 slotScale[4];
    float4 rotationShear;
    float4 overlapScale;
    float overlapHeight;
};

#if BF_CASCADE_SLOPES >= 2
[[vk::binding(28, 0)]] cbuffer OceanMaterial {
    float4 materialRows[25];
};

#endif

struct OceanSurface {
    float4 position : SV_Position;
    float4 worldMask : TEXCOORD0;
#if BF_CASCADE_SLOPES
    float2 sourceXZ : TEXCOORD1;
#if BF_CASCADE_SLOPES >= 4
    float waterDepth : TEXCOORD2;
#if BF_OCEAN_PACKED
    float3 derivativePosition : TEXCOORD3;
#endif
#endif
#endif
};

// e30030ef %133..146、186..209。重用槽 0 的 LOD，采样前后按相反顺序应用剪切。
#if BF_WAVE_OVERLAP
float2 oceanOverlapUV(float2 x) {
    float4 r = rotationShear;
    float h = r.y*x.x + r.x*x.y;
    float g = r.y*x.y - r.x*x.x - r.w*h;
    return float2(h - r.z*g, g) * overlapScale.xy * slotScale[0].x;
}

float3 oceanOverlapAt(float3 source) {
    float4 origin = asfloat(waterRoot[1]);
    float4 r = rotationShear;
    float2 uv = oceanOverlapUV(source.xz - origin.xy);
    precise float logDistance = log2(origin.w * length(oceanView[99].xyz - source));
    precise float level = log2(slotScale[0].y * logDistance);
    float3 wave = waveMap0.SampleLevel(cascadeSampler, uv, level).xyz *
        float3(slotScale[0].z, origin.z, slotScale[0].z);
    float b = overlapScale.w * wave.z;
    float a = overlapScale.z * wave.x + r.z*b;
    float c = b + r.w*a;
    return float3(r.y*a - r.x*c, overlapHeight*wave.y, r.x*a + r.y*c);
}

OceanVertexWave bfOceanOverlapVertex(uint instance : SV_InstanceID, uint vertex : SV_VertexID) {
    float3 source = oceanBasePosition(instance, vertex);
    OceanVertexWave result;
    result.position = oceanClip(source);
    result.wave = oceanOverlapAt(source);
    return result;
}
#endif

// %749..804 中的四槽和重叠层。互动位移和 WaveEntity 尚未叠加。
OceanSurface bfOceanShoreWaveVertex(uint instance : SV_InstanceID, uint vertex : SV_VertexID) {
    float3 source = oceanBasePosition(instance, vertex);
#if BF_COARSE_MASK
    float mask = oceanMaskAt(source);
#else
    float mask = oceanShoreAt(source).z;
#endif
    float3 low1 = 0, low0 = 0;
#if BF_WAVE_MASK & 2
    low1 = oceanCascadeAt(source, waveMap1, slotScale[1].xyz) * (1 - mask);
#endif
#if BF_WAVE_MASK & 1
    low0 = oceanCascadeAt(source, waveMap0, slotScale[0].xyz) * (1 - mask);
#endif
    float3 high = 0;
#if BF_WAVE_MASK & 8
    high = oceanCascadeAt(source, waveMap3, slotScale[3].xyz);
#endif
#if BF_WAVE_MASK & 4
    high += oceanCascadeAt(source, waveMap2, slotScale[2].xyz);
#endif
    OceanSurface result;
#if BF_COARSE_MASK
    float3 displacement = high + low1 + low0;
#else
    float3 displacement = high + low0 + low1;
#endif
#if BF_WAVE_OVERLAP
    displacement += oceanOverlapAt(source) * (1 - mask);
#endif
    float3 world = source + displacement;
    result.position = oceanClip(world);
    result.worldMask = float4(world, mask);
#if BF_CASCADE_SLOPES
    result.sourceXZ = source.xz;
#if BF_CASCADE_SLOPES >= 4
    result.waterDepth = oceanShoreAt(source).y;
#if BF_OCEAN_PACKED
    // 1a4e653f %1155..1175。无交互和波实体时只有导数位置的 Y 需要浅水修正。
    float t = saturate((result.waterDepth - 0.15) * -9.999999046);
    result.derivativePosition = world;
    result.derivativePosition.y -= t*t * high.y * (3 - 2*t) * materialRows[24].w;
#endif
#endif
#endif
    return result;
}

#if BF_CASCADE_SLOPES
[[vk::binding(23, 0)]] SamplerState normalSampler;
[[vk::binding(24, 0)]] Texture2D<float4> normalMap0;
[[vk::binding(25, 0)]] Texture2D<float4> normalMap1;
[[vk::binding(26, 0)]] Texture2D<float4> normalMap2;
[[vk::binding(27, 0)]] Texture2D<float4> normalMap3;

// fdcdb71f %273..347、%926..953。采样的 GB 存储 XZ，按纵向尺度还原坡度。
float3 oceanSlope(Texture2D<float4> field, float2 uv, float scale) {
    float3 sampleValue = field.SampleBias(normalSampler, uv, oceanView[100].w).rgb;
    float2 n = sampleValue.gb * 2 - 1;
    return float3((n * scale) * rsqrt(1 - dot(n, n)), sampleValue.r);
}

#if BF_CASCADE_SLOPES >= 2
// fdcdb71f %1236..1258。保持材质给出的两个区间方向。
float oceanDistanceGain(float d, float2 interval, float gain) {
    return 1 + (gain - 1) * saturate((interval.y - d) / (interval.y - interval.x));
}
#endif

#if BF_CASCADE_SLOPES >= 3
[[vk::binding(29, 0)]] SamplerState materialSampler;
[[vk::binding(32, 0)]] Texture2D<float4> oceanNoise;
[[vk::binding(33, 0)]] Texture2D<float4> oceanZone;
[[vk::binding(34, 0)]] Texture2D<float4> oceanBreakup;
[[vk::binding(35, 0)]] Texture2D<float4> oceanMoving;
[[vk::binding(36, 0)]] Texture2D<float4> oceanDetail;

// fdcdb71f %562..596、%617..635、%648..709、%748..749、%766..795、%865..879。
// 输出在与交互泡沫和深度图混合前截取，保留源程序的两个坐标空间。
void oceanMaterialInputs(OceanSurface input, float2 relative,
    out float4 controls, out float4 detail, out float2 fieldNoise,
    out float4 foamPattern, out float2 glossInputs) {
    float time = oceanView[96].y;
    float bias = oceanView[100].w;
    float2 world = input.worldMask.xz;
    float2 anchor = lerp(world, input.sourceXZ, 0.85);
    float2 uv = anchor * materialRows[19].w;
    float2 slow = uv * materialRows[17].y * 0.000584 + time * 0.01;
    float4 first = oceanNoise.SampleBias(materialSampler, slow, bias);
    float w = saturate((dot(first.yz, float2(0.8, 0.2)) + 0.05) * 1.176470518);
    // %596。后续比较使用 VS %852 的水深，不能用位移遮罩代替。
    controls.x = lerp(materialRows[8].x, materialRows[8].y, w);
    float zone = oceanZone.SampleBias(materialSampler, world / materialRows[4].w - 0.5, bias).x;
    controls.y = materialRows[15].x * saturate((zone - materialRows[14].w) / (1 - materialRows[14].w));

    float4 r = materialRows[13];
    float2 flow = float2(0.01, 0.001) * time * r.y;
    float4 a = oceanNoise.SampleBias(materialSampler, uv * materialRows[14].y + flow * 0.1, bias);
    float4 b = oceanNoise.SampleBias(materialSampler, uv * r.z - flow, bias);
    float4 c = oceanNoise.SampleBias(materialSampler, relative * slotScale[0].x * materialRows[20].w, bias);
    fieldNoise = c.yz;
    float m = lerp(1, dot(a, materialRows[1]), r.x);
    float k = materialRows[12].z * (1 + materialRows[12].w * (2 * c.w - 1));
    controls.z = saturate((lerp(m, dot(b, materialRows[0]) * m, k) - r.w) / (materialRows[14].x - r.w));
    controls.w = oceanBreakup.SampleBias(materialSampler, uv * 0.033, bias).x;

    float2 movingUV = anchor * materialRows[19].z;
    float phase = materialRows[12].y * time;
    float4 p = oceanMoving.SampleBias(materialSampler, movingUV + 0.01 * phase, bias);
    float4 q = oceanMoving.SampleBias(materialSampler, movingUV - float2(0.008, 0.0075) * phase, bias);
    float4 fixedDetail = oceanDetail.SampleBias(materialSampler, uv, bias);
#if BF_OCEAN_PACKED
    float2 otherUV = (materialRows[16].y * 0.000584) * (uv * materialRows[17].y) - time * float2(0.011, 0.008);
    float4 other = oceanNoise.SampleBias(materialSampler, otherUV, bias);
    float edge = materialRows[17].x;
    float otherWeight = saturate((dot(other.zw, float2(0.3, 0.7)) - edge) / (0.8 - edge));
    foamPattern = float4(lerp(w, 2*w*otherWeight, first.a), fixedDetail.a, max(p.a, q.a), 0);
    glossInputs = float2(p.z * 0.134 * q.z, fixedDetail.z);
#else
    foamPattern = 0;
    glossInputs = 0;
#endif
    detail = float4(((p.xy + q.xy) * 0.5 - 0.5) * materialRows[10].y,
        (fixedDetail.xy - 0.5) * materialRows[10].x);
}
#endif

#if BF_CASCADE_SLOPES == 6
[[vk::binding(42, 0)]] Texture2D<float4> oceanColourTable;
[[vk::binding(43, 0)]] Texture2D<float4> oceanColourAtlas;
[[vk::binding(44, 0)]] SamplerState oceanColourPoint;
[[vk::binding(45, 0)]] cbuffer OceanColour {
    float4 colourParams;
};

// fdcdb71f %150..208。t21 的页坐标用整格起点，t22 采样保留原始两像素边框。
float2 oceanColourFactors(float2 world) {
    float2 uv = saturate(world * colourParams.x + 0.5);
    float2 cell = floor(uv * colourParams.y) / colourParams.y;
    float4 entry = oceanColourTable.SampleLevel(oceanColourPoint, cell, 0);
    if (entry.a < 0.5) {
        return float2(0.5, 1);
    }
    float scale = float(1u << (uint(entry.b * 255) & 31u));
    float2 page = round(entry.rg * 255);
    float2 texel = page * 132 + 2 + frac(uv * scale) * 128;
    float2 factors = oceanColourAtlas.SampleLevel(heightLinear, texel * colourParams.zw, 0).gb;
    return factors * float2(1, 2);
}
#endif

#if BF_OCEAN_PACKED
// fdcdb71f %977..1061、%1269..1338。两段使用同一组粗导数，分别供光滑度方差和法线编码。
float3 oceanDetailNormal(float2 slope, float2 localNormal, float3 position, float2 uv) {
    float3 n = normalize(float3(slope.x, 1, slope.y));
    float3 dx = ddx_coarse(position), dy = ddy_coarse(position);
    float2 du = ddx_coarse(uv), dv = ddy_coarse(uv);
    float2 horizontal = n.xz;
    if (any(abs(du) > 1e-6) && any(abs(dv) > 1e-6)) {
        float3 a = cross(dy, n), b = cross(n, dx);
        float3 tangent = a * du.x + b * dv.x;
        float3 bitangent = a * du.y + b * dv.y;
        float inv = rsqrt(max(dot(tangent, tangent), dot(bitangent, bitangent)));
        float up = sqrt(saturate(1 - dot(localNormal, localNormal)));
        horizontal = up*n.xz + (localNormal.y*bitangent.xz - localNormal.x*tangent.xz)*inv;
    }
    return normalize(float3(horizontal.x, 1, horizontal.y));
}

// fdcdb71f %1341..1412。两字均是整数目标，第二字最高六位全一。
uint2 oceanSurfaceWords(float3 colour, float foam, float3 normal, float smoothness) {
    float3 gamma = 1.055 * pow(abs(colour), 0.4166666567) - 0.055;
    float3 rgb = float3(colour.r <= 0.0031308 ? 12.92*colour.r : gamma.r,
                        colour.g <= 0.0031308 ? 12.92*colour.g : gamma.g,
                        colour.b <= 0.0031308 ? 12.92*colour.b : gamma.b);
    uint4 c = uint4(saturate(float4(rgb, foam))*255 + 0.5);
    uint2 n = uint2(saturate(normalize(normal).xz*0.5 + 0.5)*1023 + 0.5);
    uint s = uint(saturate(smoothness)*63 + 0.5);
    return uint2(c.x | c.y << 8 | c.z << 16 | c.w << 24, n.x | n.y << 10 | s << 20 | 0xfc000000u);
}

uint2 bfOceanShoreWavePixel(OceanSurface input) : SV_Target0 {
    float4 slopes, surface, controls, detail, coastal, field, sources;
#else
float4 bfOceanShoreWavePixel(OceanSurface input, out float4 slopes : SV_Target1
#if BF_CASCADE_SLOPES >= 2
    , out float4 surface : SV_Target2
#if BF_CASCADE_SLOPES >= 3
    , out float4 controls : SV_Target3, out float4 detail : SV_Target4
#if BF_CASCADE_SLOPES >= 4
    , out float4 coastal : SV_Target5
#if BF_CASCADE_SLOPES >= 5
    , out float4 field : SV_Target6
#if BF_CASCADE_SLOPES == 6
    , out float4 sources : SV_Target7
#endif
#endif
#endif
#endif
#endif
) : SV_Target0 {
#endif
    float4 origin = asfloat(waterRoot[1]);
    float2 x = input.sourceXZ - origin.xy;
    float2 low = 0, high = 0;
    float2 foam = 0;
#if BF_WAVE_MASK & 1
    float3 first = oceanSlope(normalMap0, x * slotScale[0].x, origin.z);
    low = first.xy;
    foam.x = first.z;
#endif
#if BF_WAVE_OVERLAP
    float2 gradient = oceanSlope(normalMap0, oceanOverlapUV(x), origin.z * overlapHeight).xy;
    float4 r = rotationShear;
    float b = gradient.y - gradient.x * r.z;
    float a = gradient.x - b * r.w;
    low += float2(r.y*a - r.x*b, r.y*b + r.x*a);
#endif
#if BF_WAVE_MASK & 2
    float3 second = oceanSlope(normalMap1, x * slotScale[1].x, origin.z);
    low += second.xy;
    foam.y = second.z;
#endif
#if BF_WAVE_MASK & 8
    high = oceanSlope(normalMap3, x * slotScale[3].x, origin.z).xy;
#endif
#if BF_WAVE_MASK & 4
    high += oceanSlope(normalMap2, x * slotScale[2].x, origin.z).xy;
#endif
    // %959、%962、%968、%971。
    slopes = float4(low, high);
#if BF_CASCADE_SLOPES >= 2
    // %501..508、%511..523、%1259..1268。1a4e653f 的 TEXCOORD1.w 固定为零。
    float shore = 1 - input.worldMask.w;
    float d = length(input.worldMask.xyz - oceanView[99].xyz);
    float lowGain = oceanDistanceGain(d, materialRows[11].yz, materialRows[9].y) * shore;
    float highGain = oceanDistanceGain(d, float2(materialRows[11].w, materialRows[12].x), materialRows[9].x);
    surface = float4(high * highGain + low * lowGain, foam * shore * materialRows[20].zy);
#if BF_CASCADE_SLOPES >= 3
    float2 fieldNoise;
    float4 foamPattern;
    float2 glossInputs;
    oceanMaterialInputs(input, x, controls, detail, fieldNoise, foamPattern, glossInputs);
#if BF_CASCADE_SLOPES >= 4
    // fdcdb71f %545、%602、%615。先插值位移前水深，再按像素比较噪声阈值。
    float depth = input.waterDepth;
    float band = saturate((depth - materialRows[18].w) / (materialRows[19].x - materialRows[18].w));
    float weight = saturate((depth - controls.x) / (materialRows[17].z - controls.x));
    float nearWeight = saturate((materialRows[10].z - d) / materialRows[10].z);
    float gain = lerp(materialRows[5].w, materialRows[6].w, nearWeight);
    coastal = float4(depth, band, weight, gain * weight);
#if BF_CASCADE_SLOPES >= 5
    // fdcdb71f %114..149。椭圆位置来自位移后坐标，宽度和深度区间保持作者端点顺序。
    float4 bounds = materialRows[23];
    float depthMix = saturate((depth - bounds.y) / (bounds.z - bounds.y));
    float2 pos = input.worldMask.xz + materialRows[7].xy;
    float4 ellipse = materialRows[21];
    float sn, cs;
    sincos(ellipse.y * 0.01745329238, sn, cs);
    float2 local = float2(cs * pos.x - sn * pos.y, cs * pos.y + sn * pos.x) / ellipse.zw;
    float radial = saturate((length(local) - 1) / (bounds.x - 1));

    // %524..554。该系数还需乘后续泡沫和页表样本。
    float fade = saturate((materialRows[11].x - d) / (materialRows[11].x - materialRows[10].w));
    float base = 1 + (1 - materialRows[8].w) * (fade - 1);
    float attenuation = lerp(base, base * exp2(log2(band) * materialRows[8].z), materialRows[18].z);

    // %819..856。第三尺度 t32 的 GB 分别控制两端，%854 在此之后才加入。
    float4 ranges = materialRows[22];
    float2 ends = ranges.xz + (2 * fieldNoise * ranges.xz - ranges.xz) * ranges.yw;
    float start = lerp(ends.x, ellipse.x, depthMix);
    float shallow = saturate((depth - materialRows[17].w) / (materialRows[18].x - materialRows[17].w));
    float offset = shallow * gain * materialRows[18].y + start + (ends.y - start) * radial;
    field = float4(depthMix, radial, attenuation, offset);
#if BF_CASCADE_SLOPES == 6
    // %509..510、%555、%712..713。保留与交互波比较之前的值。
    float2 factors = oceanColourFactors(input.worldMask.xz);
    sources = float4(fieldNoise, max(surface.z, surface.w) * factors.x * attenuation,
        factors.y * controls.z * materialRows[15].y);
#if BF_OCEAN_PACKED
    // %555..561、%616、%635、%714..818。无交互 FFT 时 %500 为零。
    float sum = max(sources.z, 0)*materialRows[19].y + coastal.w + controls.y + sources.w;
    float shaped = lerp(sum, sum*foamPattern.x, materialRows[16].w);
    float scale = 0.35 - saturate((shaped - 0.1) * 1.333333373)*0.23;
    float broken = shaped - (1-controls.w)*0.75*materialRows[16].z*scale;
    float level = lerp(broken, sum, 0.5);
    float edge = saturate(broken + (broken - 0.5) + foamPattern.y - foamPattern.z*foamPattern.z);
    float blend = saturate((edge-materialRows[24].y)/(materialRows[24].z-materialRows[24].y));
    float threshold = materialRows[15].w;
    float foamMask = saturate((level - threshold + (blend*level-level)*0.519)/(1-threshold));
    float density = field.w + materialRows[16].x * foamMask;

    // %858..899、%1062..1107。方差使用归一化后的法线细导数。
    float attenuationDetail = saturate((materialRows[7].w - d)/(materialRows[7].w - materialRows[7].z));
    float2 perturbation = lerp(detail.xy, detail.zw, blend) * attenuationDetail;
    float2 uv = lerp(input.worldMask.xz, input.sourceXZ, 0.85) * materialRows[19].w;
    float3 n = oceanDetailNormal(surface.xy, (perturbation + 0.5)*2-1, input.derivativePosition, uv);
    float micro = glossInputs.x - 0.03350001574 + blend*(glossInputs.y - (glossInputs.x + 0.4664999843));
    float gloss = materialRows[23].w + lerp(materialRows[9].z, materialRows[9].w, blend)*micro;
    float rough = 1-saturate(lerp(gloss*materialRows[24].x, gloss, attenuationDetail));
    float3 nx = ddx_fine(normalize(n)), ny = ddy_fine(normalize(n));
    float variance = min((dot(nx,nx) + dot(ny,ny))*0.1591549367, 0.03759537637);
    float smoothness = 1-sqrt(sqrt(saturate(rough*rough*rough*rough + variance)));

    // %1111..1208。先计算两次颜色插值，再按光程条件选择对数分支。
    float3 colour = lerp(materialRows[5].rgb, materialRows[6].rgb, depthMix);
    colour = lerp(colour, materialRows[4].rgb, radial);
    colour = lerp(colour, materialRows[3].rgb, materialRows[15].z*foamMask);
    colour = lerp(colour, materialRows[2].rgb, materialRows[3].w*density);
    if (materialRows[2].w > 0.01) {
        colour = 1 - (-0.6931471825 * log2(colour)) / max(materialRows[2].w, 0.01);
    }
    return oceanSurfaceWords(saturate(colour), density, n, smoothness);
#endif
#endif
#endif
#endif
#endif
#endif
#else
float4 bfOceanShoreWavePixel(OceanSurface input) : SV_Target0 {
#endif
#if !BF_OCEAN_PACKED
    return input.worldMask;
#endif
}
#endif
