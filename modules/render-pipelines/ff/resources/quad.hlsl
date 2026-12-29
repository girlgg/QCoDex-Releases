// 普通 CPU 四边形。共用一条记录和四个角点，层地址不进入程序变体。
struct QuadView {
    column_major float4x4 model;
    column_major float4x4 viewProjection;
    column_major float4x4 inverseViewProjection;
    float4 cameraExposure;
};
struct QuadInputs {
    uint4 atlas;
    uint4 constants;
    uint4 extent;
    uint4 response;
    float4 motion;
};
[[vk::binding(0,0)]] ConstantBuffer<QuadView> camera;
[[vk::binding(1,0)]] ConstantBuffer<QuadInputs> inputs;
[[vk::binding(2,0)]] ByteAddressBuffer records;
#ifdef QUAD_MASK
[[vk::binding(3,0)]] Texture2D<float4> coverageMap;
#endif
[[vk::binding(4,0)]] Texture2D<float4> modulationMap;
[[vk::binding(5,0)]] SamplerState linearSampler;

#ifdef QUAD_DISTORT
[[vk::binding(16,0)]] Texture2D<float4> distortionMap;
#endif

#ifdef QUAD_DETAIL
[[vk::binding(17,0)]] Texture2D<float4> detailMap;
#endif
#ifdef QUAD_FLOW
[[vk::binding(18,0)]] Texture2D<float4> flowMap;
[[vk::binding(19,0)]] Texture2D<float4> flowMask;
#endif
struct QuadVertex {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float4 tint : COLOR0;
    float distance : TEXCOORD1;
    float2 lightUV : TEXCOORD2;
    float3 nextUV : TEXCOORD3;
    nointerpolation uint flags : TEXCOORD11;
    nointerpolation float2 thresholds : TEXCOORD12;
#ifdef QUAD_DETAIL
    float2 detailUV : TEXCOORD13;
#endif
#ifdef QUAD_NORMAL
    nointerpolation float3 tangent : TEXCOORD8;
    nointerpolation float3 bitangent : TEXCOORD9;
    nointerpolation float3 facing : TEXCOORD10;
#endif
#ifdef QUAD_OFFSET
    nointerpolation float4 axes : TEXCOORD4;
    nointerpolation float mip : TEXCOORD5;
#endif
#ifdef QUAD_EMISSION
    float4 emission : TEXCOORD4;
    float exponent : TEXCOORD5;
#endif
#if defined(QUAD_DISTORT) || defined(QUAD_FLOW)
    nointerpolation float seconds : TEXCOORD6;
    float2 originalUV : TEXCOORD7;
#endif
};
float2 unpackPair(uint v) {
    return float2(f16tof32(v), f16tof32(v >> 16));
}
float4 quadSample(Texture2D<float4> image, QuadVertex input) {
    float4 first = image.Sample(linearSampler, input.uv);
    if (input.nextUV.z == 0) return first;
    return lerp(first, image.Sample(linearSampler, input.nextUV.xy), input.nextUV.z);
}
// 颜色与消光在同一坐标上采样，覆盖权重只重算一次。
float quadCoverage(inout QuadVertex v) {
#ifdef QUAD_DISTORT
    float2 p = v.originalUV * inputs.motion.zw + v.seconds * inputs.motion.xy;
    float2 delta = (2 * distortionMap.Sample(linearSampler, p).rg - 1) * asfloat(inputs.response.z);
    v.uv += delta;
    v.nextUV.xy += delta;
#endif
#ifdef QUAD_MASK
    float a = coverageMap.Sample(linearSampler, v.uv).r;
    float f = v.nextUV.z;
    float b = f == 0 ? a : coverageMap.Sample(linearSampler, v.nextUV.xy).r;
#ifdef QUAD_WEIGHTED
    v.nextUV.z = quad_frame_weight(a, b, f);
#endif
    float mask = lerp(a,b,f);
#elif defined(QUAD_BASE) || defined(QUAD_FILTER) || defined(QUAD_FLOW) || defined(QUAD_DETAIL)
    float mask = 1;
#else
    float mask = 1;
    v.tint.a = 1;
#endif
#ifdef QUAD_FLOW
    float4 flow = flowMap.SampleLevel(linearSampler,v.originalUV,0);
    float4 gate = flowMask.SampleLevel(linearSampler,v.originalUV,0);
    float period = inputs.motion.y;
    float2 phase = fmod(v.seconds + gate.a + float2(0,0.5 * period),period);
    float2 speed = (2 * flow.rg - 1) * flow.b * inputs.motion.x;
    v.uv = v.originalUV + speed * phase.x;
    v.nextUV = float3(v.originalUV + speed * phase.y, saturate(abs(1 - 2 * phase.x / period)));
    mask = gate.r;
#endif
    float coverage = saturate(mask * v.tint.a);
    if (v.flags & 4u) {
        coverage = quad_threshold(mask, v.tint.a, v.thresholds);
    }
#ifdef QUAD_DETAIL
    // 只有普通坐标能直接取 R27。投影路径保留独立的基础贡献并报告未计算的乘项。
    if (!(v.flags & 16u)) coverage *= detailMap.Sample(linearSampler,v.detailUV).r;
#endif
    return coverage;
}

float quadOpacity(QuadVertex v, float coverage) {
#ifdef QUAD_FILTER
    float3 modulation = quadSample(modulationMap, v).rgb;
#ifdef QUAD_EMISSION
    return quad_emission_opacity(modulation, inputs.constants.y, coverage, v.exponent);
#else
    float3 tr = quad_transmission(modulation, inputs.constants.y, coverage);
    return saturate(1.0 - dot(tr, (1.0 / 3.0).xxx));
#endif
#elif defined(QUAD_MASK)
    return coverage;
#else
    return 0;
#endif
}

float quadDepth(float distance) {
    return saturate(log2(1.0 + max(0.0, distance - 1.0) / 256.0) * 0.19113589823246);
}
QuadVertex quadVertex(uint vertex : SV_VertexID, uint instance : SV_InstanceID) {
    uint offset = instance * 60;
    float3 center = asfloat(records.Load3(offset));
    uint4 shape = records.Load4(offset + 16);
    float2 corner = float2(vertex & 1u, (vertex >> 1) & 1u);
    float4x4 sourceClip = mul(camera.viewProjection, camera.model);
    QuadVertex o;
    o.position = mul(sourceClip, float4(quad_point(center, shape, corner, sourceClip), 1));
#ifdef QUAD_NORMAL
    float3 t = mul((float3x3)camera.model,quad_point(0,shape,float2(1,0.5),sourceClip));
    float3 b = mul((float3x3)camera.model,quad_point(0,shape,float2(0.5,1),sourceClip));
    o.tangent = t * rsqrt(max(dot(t,t),1e-16));
    o.bitangent = b * rsqrt(max(dot(b,b),1e-16));
    o.facing = normalize(camera.cameraExposure.xyz - mul(camera.model,float4(center,1)).xyz);
#endif
    o.distance = o.position.w / max(1e-8, length(sourceClip[3].xyz));
#if defined(QUAD_DISTORT) || defined(QUAD_FLOW) || defined(QUAD_ROTATE) || defined(QUAD_DETAIL)
    float seconds = asfloat((records.Load(offset+52) & 0xffff0000u) | ((shape.w >> 8) & 65535u));
#endif
#if defined(QUAD_DISTORT) || defined(QUAD_FLOW)
    o.seconds = seconds;
    o.originalUV = quad_uv(corner, records, offset, 0);
#endif
    o.flags = shape.w;
    o.thresholds = float2(asfloat(records.Load(offset + 12)), f16tof32(records.Load(offset + 56) >> 16));
    o.uv = quad_uv(corner, records, offset, inputs.atlas.xyz);
#ifdef QUAD_DETAIL
    o.detailUV = quad_scroll(quad_uv(corner,records,offset,0), inputs.motion.xyz, seconds);
#endif
    o.nextUV = float3(quad_uv(corner, records, offset, inputs.atlas.xyz, 1), frac(f16tof32(records.Load(offset + 52))));
#ifdef QUAD_EMISSION
    o.exponent = float((records.Load(offset + 56) >> 8) & 255u) / 255;
    uint2 hdr = records.Load2(offset + 40);
    o.emission = float4(quad_hdr(hdr.x), f16tof32(hdr.y & 65535u));
#endif
    uint2 tint = records.Load2(offset + 32);
    o.tint = float4(unpackPair(tint.x), unpackPair(tint.y));
#ifdef QUAD_OFFSET
#ifdef QUAD_ROTATE
    o.uv = quad_scroll(o.uv, inputs.motion.xyz, seconds);
#endif
    float2 cs = quad_rotation(shape.xy);
    float2 scale = .5 * float2(length(sourceClip[0].xyz), length(sourceClip[1].xyz));
    uint flip = records.Load(offset + 28) >> 24;
    float2 signUV = float2((flip & 1u) ? -1 : 1, (flip & 2u) ? -1 : 1);
    o.axes = float4(cs.x, -cs.y, -cs.y, -cs.x) * scale.xxyy * signUV.xyxy * o.tint.r;
    o.mip = asfloat(records.Load(offset + 12));
#endif
    uint tile = records.Load(offset + 48);
    o.lightUV = float2((tile >> 13) & 8191u, tile & 8191u) + 0.5 + corner * 7;
    return o;
}

#ifdef QUAD_COLOR
[[vk::binding(6,0)]] StructuredBuffer<uint> counts;
[[vk::binding(7,0)]] Texture3D<float> integrated;
[[vk::binding(8,0)]] Texture2D<float4> baseMap;
#ifdef QUAD_NORMAL
[[vk::binding(9,0)]] Texture2DArray<float4> lighting;
#else
[[vk::binding(9,0)]] Texture2D<float4> lighting;
#endif
[[vk::binding(10,0)]] Texture2DArray<float4> medium;
#ifdef QUAD_NORMAL
[[vk::binding(11,0)]] Texture2D<float4> normalMap;
#endif
#if defined(QUAD_NORMAL) && !defined(QUAD_RGB_NORMAL)
[[vk::binding(12,0)]] Texture2D<float4> quadEnergy;
#endif
#ifdef QUAD_EMISSION
[[vk::binding(13,0)]] Texture2D<float4> emissionMap;
#endif
#ifdef QUAD_EMISSION_RAMP
[[vk::binding(14,0)]] Texture2D<float4> emissionRamp;
#endif
#ifdef QUAD_COLOR_RAMP
[[vk::binding(15,0)]] Texture2D<float4> colorRamp;
#endif

float4 quadColor(QuadVertex input) : SV_Target0 {
    float coverage = quadCoverage(input);
    float opacity = quadOpacity(input, coverage);
    uint w,h,layers;
    medium.GetDimensions(w,h,layers);
    float2 uv = input.lightUV / float2(w,h);
    float3 rgb = 0;
#ifdef QUAD_BASE
    float4 base = quadSample(baseMap, input);
#ifdef QUAD_COLOR_RAMP
    float3 reflectance = colorRamp.SampleLevel(linearSampler, float2(base.r, input.tint.r), 0).rgb
        * quad_squared_rgb(inputs.constants.z);
#elif defined(QUAD_MASK)
    float3 reflectance = quad_reflectance(base, input.tint.rgb, inputs.constants.x, inputs.constants.z);
#else
    float3 reflectance = base.rgb * input.tint.rgb * quad_squared_rgb(inputs.constants.z);
#endif
#ifdef QUAD_NORMAL
    float4 texel = quadSample(normalMap, input);
#ifdef QUAD_RGB_NORMAL
    float2 xy = quad_rgb_normal(texel.rgb);
#else
    cod_Nog nog = cod_decode_nog(texel, inputs.response.x);
    float2 xy = nog.normal_xy;
    float nv = sqrt(saturate(1 - dot(nog.normal_xy, nog.normal_xy)));
    float v = (float(inputs.constants.x & 255u) * base.a + float((inputs.constants.x >> 8) & 255u)) / 255.0;
    float3 f0 = saturate(min(v, 0.1) + saturate(v - 0.1) / 0.9 * base.rgb * input.tint.rgb * quad_squared_rgb(inputs.constants.z));
    float2 coeff = quadEnergy.SampleLevel(linearSampler, (float2(nv,saturate(nog.gloss)) * 63 + 0.5) / 64, 0).zw;
    float3 reflected = f0 * coeff.x + coeff.y;
    reflectance *= 1 - max(reflected.x, max(reflected.y, reflected.z));
#endif
    float3 n = normalize(input.tangent * xy.x + input.bitangent * xy.y
        + input.facing * sqrt(saturate(1-dot(xy,xy))));
    float4 basis = float4(0.282095,float3(-n.y,n.z,-n.x)*0.488603);
    [unroll] for (uint c=0; c<3; ++c) {
        rgb[c] = dot(lighting.SampleLevel(linearSampler,float3(uv,c),0),basis) * reflectance[c];
    }
#else
    rgb = lighting.SampleLevel(linearSampler, uv, 0).rgb * reflectance;
#endif
#endif
#ifdef QUAD_EMISSION
    float3 glow = quadSample(emissionMap, input).rgb;
    if (input.flags & 8u) glow = dot(glow, float3(0.2126,0.7152,0.0722)).xxx;
#ifdef QUAD_EMISSION_RAMP
    glow = emissionRamp.SampleLevel(linearSampler, float2(glow.r, input.emission.r), 0).rgb;
#else
    glow *= input.emission.rgb;
#endif
    rgb += glow * quad_hdr(inputs.response.y) * input.emission.a;
#endif
    rgb = rgb * coverage * saturate(medium.SampleLevel(linearSampler, float3(uv,1), 0).rgb)
        + medium.SampleLevel(linearSampler, float3(uv,0), 0).rgb * opacity;
    uint2 cell = uint2(input.position.xy) >> 3;
    if (counts[(cell.y * inputs.extent.x + cell.x) * 34 + 33]) {
        float3 p = float3(input.position.xy / inputs.extent.zw, max(0, quadDepth(input.distance) - 1.5/128));
        float d = integrated.SampleLevel(linearSampler, p, 0);
        rgb *= saturate((exp2(-7.994353294 * d) - 1.0/255) * (255.0/254));
    }
    return float4(min(rgb, 32255.0), opacity);
}
#endif

#ifdef QUAD_VBT
// 一列保存 32 个四字节累积字、首个进位层和贡献数。只使用标量透射的普通路径。
[[vk::binding(6,0)]] RWStructuredBuffer<uint> columns;
[earlydepthstencil]
void quadExtinction(QuadVertex input) {
    uint2 pixel = uint2(input.position.xy);
    float coverage = quadCoverage(input);
    float opacity = quadOpacity(input, coverage);
    if (any((pixel & 7u) != 4u) || opacity < 1e-7) return;
    uint start = ((pixel.y >> 3) * inputs.extent.x + (pixel.x >> 3)) * 34;
    float layer = 128.0 * quadDepth(input.distance);
    uint a = min(127u, uint(layer)), b = min(127u, uint(layer + 1.0));
    float value = saturate(-0.12508828938 * log2(1.0 - 0.99993896484 * opacity)) * 255.0;
    uint2 add = uint2(value * float2(1.0 - frac(layer), frac(layer)) + 0.5);
    uint sa = (a & 3) * 8, sb = (b & 3) * 8;
    bool same = (a >> 2) == (b >> 2);
    uint oldA, oldB;
    InterlockedAdd(columns[start + (a >> 2)], (add.x << sa) | (same ? (add.y << sb) : 0u), oldA);
    if (same) oldB = oldA;
    else InterlockedAdd(columns[start + (b >> 2)], add.y << sb, oldB);
    bool overflowA = ((oldA >> sa) & 255) + add.x > 255;
    bool overflowB = ((oldB >> sb) & 255) + add.y > 255;
    // 倒置编码允许全零清除，原版的原子最小等价于反向序号的原子最大。
    if (overflowA || overflowB) InterlockedMax(columns[start + 32], 128u - (overflowA ? a : b));
    InterlockedAdd(columns[start + 33], 1);
}
[[vk::binding(7,0), vk::image_format("r32f")]] RWTexture3D<float> integrated;
[numthreads(8,8,1)]
void integrateColumns(uint3 id : SV_DispatchThreadID) {
    uint w,h,d;
    integrated.GetDimensions(w,h,d);
    if (id.x >= w || id.y >= h) return;
    uint start = (id.y * w + id.x) * 34u;
    uint stopAt = 128u - columns[start + 32];
    uint count = columns[start + 33];
    float sum = 0.0;
    for (uint z = 0; z < 128u; ++z) {
        uint packed = count ? columns[start + (z >> 2)] : 0u;
        float density = float((packed >> ((z & 3u) * 8)) & 255u) / 255.0;
        sum = z >= stopAt ? 1.0 : saturate(sum + density);
        integrated[uint3(id.xy, z)] = sum;
    }
}
#endif
#ifdef QUAD_OFFSET
[[vk::binding(8,0)]] Texture2D<float4> offsetMap;
#ifdef QUAD_DIRECT
[[vk::binding(9,0)]] Texture2D<float4> sceneMap;
#endif
float4 quadOffset(QuadVertex input) : SV_Target0 {
    // 两种布局的偏移程序都只读当前单元，不能混入普通颜色的下一帧。
    float3 sampleValue = quad_displacement(offsetMap.Sample(linearSampler, input.uv), asfloat(inputs.constants), input.tint.a);
    float2 pixelSize = rcp(float2(inputs.extent.zw));
    float2 uv = input.position.xy * pixelSize;
    float2 delta = float2(dot(input.axes.xy, sampleValue.xy), dot(input.axes.zw, sampleValue.xy));
    float2 target = clamp(uv + delta * input.position.w, .25 * pixelSize, 1 - .25 * pixelSize);
    float a = sampleValue.z;
    float level = a * input.mip;
#ifdef QUAD_DIRECT
    return float4(sceneMap.SampleLevel(linearSampler, target, 5 * level).rgb * (a * input.tint.b), a);
#else
    return float4(10 * a * (target - uv), level, a);
#endif
}
#endif
