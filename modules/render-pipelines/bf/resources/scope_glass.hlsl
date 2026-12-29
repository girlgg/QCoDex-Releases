// 27309814 ea3a2c9e / aec1356a。面参数保留原字布局，实例取 +0..24 和 +100。
struct BfScopeParameters {
#if defined(BF_RETICLE) && !defined(BF_EDGE_RETICLE)
#ifdef BF_MAPPED_RETICLE
    uint4 surface_words[3];
    uint4 instance_words[2];
#else
    uint4 surface_words[5];
    uint4 instance_words[3];
#endif
    float mask_power;
    float3 plane_offset;
    float plane_mix;
    float3 lens_center;
    float lens_width;
    float outer_width;
#else
#ifdef BF_RADIAL_GLASS
    uint4 surface_words[8];
    uint4 instance_words[3];
#else
#ifdef BF_EDGE_RETICLE
    uint4 surface_words[5];
#else
    uint4 surface_words[6];
#endif
    uint4 instance_words[2];
#endif
#ifndef BF_EDGE_RETICLE
    float3 transmission_color;
#endif
    float mask_power;
    float3 plane_offset;
    float plane_mix;
    float3 lens_center;
    float lens_width;
    float2 mask_extent;
    float outer_width;
    float edge_fade;
    float edge_strength;
    uint rounded_mask;
#endif
    float3 lens_zoom_fovs;
    uint reticle_compensation;
    uint draw_flags;
#if defined(BF_RADIAL_GLASS) && !defined(BF_RETICLE)
    uint static_surface;
#endif
};
[[vk::binding(0,1)]] ConstantBuffer<BfScopeParameters> params;
[[vk::binding(1,1)]] Texture2D<float4> reticleMap;
[[vk::binding(2,1)]] SamplerState reticleSampler;
[[vk::binding(3,1)]] Texture2D<float4> specMap;
[[vk::binding(4,1)]] SamplerState specSampler;
#ifdef BF_RADIAL_GLASS
[[vk::binding(5,1)]] Texture2D<float4> envMap;
[[vk::binding(6,1)]] SamplerState envSampler;
[[vk::binding(7,1)]] Texture2D<float4> maskMap;
[[vk::binding(8,1)]] SamplerState maskSampler;
#else
[[vk::binding(5,1)]] Texture2D<float4> maskMap;
[[vk::binding(6,1)]] SamplerState maskSampler;
[[vk::binding(7,1)]] Texture2D<float4> envMap;
[[vk::binding(8,1)]] SamplerState envSampler;
#endif

#ifdef BF_MAPPED_RETICLE
[[vk::binding(9,1)]] Texture2D<float4> ringMap;
[[vk::binding(10,1)]] SamplerState ringSampler;
#endif
struct BfScopeVertex {
    float3 world : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float4 weights : TEXCOORD2;
    nointerpolation uint4 joints : TEXCOORD3;
    nointerpolation uint base : TEXCOORD4;
    float4 clip : SV_Position;
};

#ifdef BF_EDGE_RETICLE
BfScopeVertex skinEdgeReticle(BfVertex input) {
#elif defined(BF_MAPPED_RETICLE)
BfScopeVertex skinMappedReticle(BfVertex input) {
#elif defined(BF_RETICLE)
BfScopeVertex skinReticle(BfVertex input) {
#elif defined(BF_RADIAL_GLASS)
BfScopeVertex skinRadialGlass(BfVertex input) {
#else
BfScopeVertex skinScopeGlass(BfVertex input) {
#endif
    uint at = bfInstanceAddress(useInstanceAttribute != 0 ? input.attribute : input.instance);
    uint base = bfTransformBase(at, false, 0);
    BfSkin skin = bfSkinInputs(at, input.vertex, 10, 12);
    float3 local = bfSkinPosition(at, input.vertex);
    BfScopeVertex v;
    v.world = bfSkinRelative(skin, base, local, 0);
    v.normal = bfSkinDirection(skin, base, bfHalf4(bfStreamOffset(at, 2) + input.vertex * 8).xyz);
    v.weights = skin.weights;
    v.joints = skin.joints;
    v.base = base;
    precise float3 relative = bfSkinPoint(skin, base, local) - eye;
    v.clip = float4(bfProjectRow(clipX, relative), bfProjectRow(clipY, relative),
        bfProjectRow(clipZ, relative), bfProjectRow(clipW, relative));
    return v;
}

#if defined(BF_RADIAL_GLASS) && !defined(BF_RETICLE)
// cadb317d / a04e1a2a。刚体使用包含平移的三行对象矩阵。
BfScopeVertex staticRadialGlass(BfVertex input) {
    uint at = bfInstanceAddress(useInstanceAttribute != 0 ? input.attribute : input.instance);
    BfScopeVertex v = (BfScopeVertex)0;
    v.base = bfTransformBase(at, false, 0);
    float3x4 rows = bfObject(v.base);
    v.world = bfTransform(rows, bfSkinPosition(at, input.vertex));
    float3 normal = bfHalf4(bfStreamOffset(at, 2) + input.vertex * 8).xyz;
    v.normal = normalize(mul((float3x3)rows, normal));
    precise float3 relative = v.world - eye;
    v.clip = float4(bfProjectRow(clipX, relative), bfProjectRow(clipY, relative),
        bfProjectRow(clipZ, relative), bfProjectRow(clipW, relative));
    return v;
}
#endif

struct BfLens {
    float3x4 rows;
    float3 origin;
    float3 right;
    float3 up;
    float3 axis;
};

float3 bfLensAxis(float3 v) {
    return dot(v, v) > 0 ? normalize(v) : 0;
}

// %152..585、590..804、910..1127、1171..1341 共用蒙皮矩阵。相机相对坐标下点积保持不变。
float2 bfLensProjection(BfLens lens, float3 view, float3 center, float width) {
    float3 p = lens.origin + bfTransform(lens.rows, center);
    float3 delta = p - view * (dot(p, lens.axis) / max(dot(lens.axis, view), 0.001));
    return float2(dot(lens.right, delta), dot(lens.up, delta)) / max(width, 0.01);
}

#ifdef BF_EDGE_RETICLE
BfGBuffer edgeReticleGBuffer(BfScopeVertex v) {
#elif defined(BF_MAPPED_RETICLE)
BfGBuffer mappedReticleGBuffer(BfScopeVertex v) {
#elif defined(BF_RETICLE)
BfGBuffer reticleGBuffer(BfScopeVertex v) {
#elif defined(BF_RADIAL_GLASS)
BfGlassSources radialForward(BfScopeVertex v) {
#else
BfGlassSources scopeForward(BfScopeVertex v) {
#endif
#ifndef BF_RETICLE
    if (v.clip.z < 0) discard;
#endif
    float3 normal = normalize(v.normal);
    float3 view = normalize(eye - v.world);
    float3x4 rows = 0;
    BfLens lens;
#if defined(BF_RADIAL_GLASS) && !defined(BF_RETICLE)
    if (params.static_surface != 0) {
        rows = bfObject(v.base);
        lens.origin = -eye;
    } else
#endif
    {
        [unroll] for (uint k = 0; k < 4; ++k) {
            uint j = v.base + 5 + 3 * v.joints[k];
            rows += float3x4(transforms[j], transforms[j+1], transforms[j+2]) * v.weights[k];
        }
        lens.origin = transforms[v.base+1].xyz - eye;
    }
    lens.rows = rows;
    lens.right = bfLensAxis(float3(rows[0].x, rows[1].x, rows[2].x));
    lens.up = bfLensAxis(float3(rows[0].y, rows[1].y, rows[2].y));
    lens.axis = bfLensAxis(-float3(rows[0].z, rows[1].z, rows[2].z));

#ifdef BF_MAPPED_RETICLE
    // 359cf894 %484..506、%746..763、%967..985，两个宽度均直接来自 cb1。
    float4 a = asfloat(params.surface_words[0]);
    float4 b = asfloat(params.surface_words[1]);
    float power = b.w;
    float2 widths = asfloat(params.surface_words[2].xy);
    float innerWidth = widths.y;
    float2 outer = bfLensProjection(lens, view, b.xyz + a.xyz, widths.x) + 0.5;
    float outerMask = saturate(maskMap.SampleBias(maskSampler, outer, mipBias).a);
    float3 reticleOffset = asfloat(params.instance_words[0].yzw);
    float4 instance = float4(1, asfloat(params.instance_words[1].xyz));
#elif defined(BF_RADIAL_GLASS)
    // cf102a74 / eee9d666 %386..602、%613..755、%904..924。两组阈值作用在半径平方。
    float4 thresholds = asfloat(params.surface_words[0]);
#ifdef BF_RETICLE
    // f6c75d7a / 8956a86f，cb1 保留两个不同的遮罩平面偏移，t1 提供准星。
    float4 a = asfloat(params.surface_words[1]);
    float4 b = asfloat(params.surface_words[2]);
    float power = b.w;
    float4 second = asfloat(params.surface_words[3]);
    b.w = second.w;
    second.w = asfloat(params.surface_words[4].x);
    float4 c = float4(0, 0, second.w, 0);
#else
    float4 radii = asfloat(params.surface_words[1]);
    float4 tint = asfloat(params.surface_words[2]);
    float4 plane = asfloat(params.surface_words[3]);
    float4 a = float4(plane.xyz, tint.w);
    float4 b = asfloat(params.surface_words[4]);
    float4 second = asfloat(params.surface_words[5]);
    float4 extent = asfloat(params.surface_words[6]);
    float4 c = float4(extent.xy, second.w, extent.z);
    bool rounded = params.surface_words[7].x != 0;
    float strength = extent.w;
    float power = plane.w;
#endif
    float3 reticleOffset = asfloat(uint3(params.instance_words[0].zw, params.instance_words[1].x));
    float4 instance = asfloat(uint4(params.instance_words[1].yzw, params.instance_words[2].x));
    float scale = instance.x;
    float innerWidth = b.w * scale;
    float2 outer = bfLensProjection(lens, view, b.xyz + a.xyz, scale * second.w) + 0.5;
    float shift = asfloat(params.instance_words[0].y) * 2.5;
    float2 wrapped = float2((frac((outer.x + shift) * 0.4 + 0.25) - 0.25) * 2.5, outer.y) - 0.5;
    float outerMask = saturate((dot(wrapped, wrapped) - thresholds.w) / (thresholds.z - thresholds.w));
    float2 offset = bfLensProjection(lens, view, b.xyz + second.xyz, innerWidth);
    float radial = saturate((dot(offset, offset) - thresholds.y) / (thresholds.x - thresholds.y));
#else
#ifdef BF_EDGE_RETICLE
    // 1d67a58c %296..326、%483..494、%715..766。圆角和淡出参数跨越两个寄存器。
    float4 plane = asfloat(params.surface_words[1]);
    float4 center = asfloat(params.surface_words[2]);
    float4 extent = asfloat(params.surface_words[3]);
    float power = plane.w;
    float4 a = float4(plane.xyz, center.w);
    float4 b = float4(center.xyz, extent.z);
    float4 c = float4(extent.xy, extent.w, asfloat(params.surface_words[4].x));
    float strength = asfloat(params.surface_words[4].y);
    bool rounded = params.surface_words[4].z != 0;
#else
    float4 tint = asfloat(params.surface_words[1]);
    float power = tint.w;
    float strength = asfloat(params.surface_words[5].x);
    float4 a = asfloat(params.surface_words[2]);
    float4 b = asfloat(params.surface_words[3]);
    float4 c = asfloat(params.surface_words[4]);
    bool rounded = params.surface_words[5].y != 0;
#endif
    float3 reticleOffset = asfloat(params.instance_words[0].yzw);
    float4 radii = asfloat(params.surface_words[0]);
    float4 instance = asfloat(params.instance_words[1]);
    float scale = instance.x;
    float outerWidth = scale * (rounded ? 1 : c.z);
    float innerWidth = b.w * scale;
    float2 outer = bfLensProjection(lens, view, b.xyz + a.xyz, outerWidth) + 0.5;
    float outerMask = saturate(maskMap.SampleBias(maskSampler, outer, mipBias).a);
#endif
    float2 inner = bfLensProjection(lens, view, b.xyz, innerWidth) + 0.5;
    float alpha = maskMap.SampleBias(maskSampler, inner, mipBias).a;
    float innerMask = pow(alpha, power);
#if !defined(BF_RETICLE) || defined(BF_EDGE_RETICLE)
    float2 centered = saturate(outer) - 0.5;
    float edge = 0;
    if (rounded) {
        float2 corners = centered.x > 0 ? radii.xy : radii.zw;
        float radius = (centered.y > 0 ? corners.x : corners.y) * 0.001;
        float2 q = abs(centered) - c.xy * 0.0005 + radius;
        float fade = c.w * 0.001;
        float ramp = saturate((fade - radius + min(max(q.x, q.y), 0) + length(max(q, 0))) / fade);
        edge = ramp * ramp * strength;
    }
#endif
#ifndef BF_RETICLE
#ifdef BF_RADIAL_GLASS
    float opacity = max(edge, saturate(max(max(1 - outerMask, radial), 1 - innerMask)));
#else
    float rim = rounded ? 0 : saturate((length(centered) - 0.2) * 2.49999976);
    float opacity = max(edge, saturate(max(max(1 - outerMask, rim * rim), 1 - innerMask)));
#endif
#endif
    float reduction = saturate(instance.y * 3.00300288);
    float3 dx = ddx_fine(normal), dy = ddy_fine(normal);
    float roughness = sqrt(sqrt(saturate(min(0.18, (dot(dx, dx) + dot(dy, dy)) * 0.159154937))));
    float2 envUV = float2(dot(viewRight.xyz, normal), dot(viewUp.xyz, normal)) * 0.5 + 0.5;
    envUV.y = -envUV.y;
    float3 env = envMap.SampleBias(envSampler, envUV, mipBias).rgb;

#ifdef BF_MAPPED_RETICLE
    float2 ringUV = bfLensProjection(lens, view, b.xyz + (1 - a.w) * a.xyz,
        1.1 * lerp(widths.x, innerWidth, a.w)) + 0.5;
    float2 pattern = ringMap.SampleBias(ringSampler, ringUV, mipBias).ba;
    float3 ring = lerp(0.000541795685, pattern.x, pattern.y) * (1 - outerMask);
    float3 backing = float3(0.000928792579, 0.000773993786, 0.000773993786);
    float keep = 1;
#else
    float r = length(bfLensProjection(lens, view, b.xyz + (1 - a.w) * a.xyz,
        1.1 * lerp(scale * c.z, innerWidth, a.w)));
    float d = 2 * r;
#ifdef BF_RADIAL_GLASS
    float3 ring = lerp(0.022474885.xxx, float3(0.140708491, 0.122597188, 0),
        outerMask * outerMask * outerMask * radial);
    float3 backing = float3(0.0496833362, 0.0396819077, 0.038310729);
    float keep = 1;
#else
    float3 ring = 0.000541795685 * (1 - outerMask);
    float3 backing = float3(0.000928792579, 0.000773993786, 0.000773993786);
    float keep = saturate(1 - edge);
#endif
    if (d >= 0.894 && d <= 0.951) {
        ring = d <= 0.925 ? 0.430000007 - 0.110000014 * saturate(r * 64.5160904 - 28.8386917)
            : (d >= 0.93 && d <= 0.938 ? 0.19 : 0.15);
#ifndef BF_RADIAL_GLASS
        ring *= 1 - outerMask;
#endif
    }
#endif
    float cutoff = saturate(clamp(instance.w, 0.0001, 0.9999) - 0.03);
    // 359cf894 %1189..1215、8956a86f %1279..1305。关闭时不读取动态视图参数。
    float reticleWidth = instance.z;
    if (params.reticle_compensation != 0) {
        float3 state = params.lens_zoom_fovs;
        reticleWidth = (rcp(state.x) * reticleWidth) * (tan(0.5 * state.z) / tan(0.5 * state.y));
    }
    float2 retUV = bfLensProjection(lens, view, b.xyz + reticleOffset, reticleWidth) + 0.5;
    float signedMask = reticleMap.SampleLevel(reticleSampler, retUV, 0).g;
    float3 base = ring * (1 - min(signedMask < cutoff ? 0.0 : 1.0, 0.9));
    float grazing = 1 - saturate(dot(view, normal));
    float g = pow(grazing, 1.2);
    float3 iridescent = float3(0.00421125069 * g, 0.213116735 - 0.212961942 * g, 0.0906546861 + 0.0408162624 * g);
    float3 color = lerp(backing, lerp(base, iridescent, grazing), innerMask);
    color = saturate(color * env * keep * (1 - reduction));
    float3 map = specMap.SampleBias(specSampler, envUV, mipBias).rgb;
    uint sel = params.instance_words[0].x;
    float spec = sel == 1 ? map.g : sel == 2 ? map.b : map.r;
#if defined(BF_RADIAL_GLASS) || defined(BF_MAPPED_RETICLE)
    float coefficient = saturate(alpha * alpha * 0.7 * spec * (1 - reduction));
#else
    float coefficient = saturate(min(0.3 + 0.399999976 * keep, alpha * alpha * 0.7 * spec) * (1 - reduction));
#endif
#ifdef BF_RETICLE
    // 8956a86f %1378..1488。延迟路径直接写入五个附件。
    float3 n = normalize(normal);
    float scalar = saturate(1 - roughness);
    float factor = saturate(dot(n, view));
    float exponent = exp2(-1 - 16 * (1 - scalar) * (1 - scalar));
    BfGBuffer result;
    result.primary = bfPackPrimary(n, scalar);
    result.color = float4(color, saturate(pow(1 + factor, exponent)));
    result.attributes = float4(0, 0, coefficient, 128.0 / 255.0);
    result.radiance = float4(0, 0, 0, 1);
    result.auxiliary = uint4(bfPackOct24(n) | uint2(0, 65280), 255, 0);
    return result;
#else
    return bfGlassOutput(v.world, normalize(normal), view, color, coefficient, 0, 1 - roughness, opacity,
        saturate(tint.xyz), 0);
#endif
}
