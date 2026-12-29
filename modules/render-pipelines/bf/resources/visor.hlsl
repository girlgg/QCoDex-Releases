// 27309814。8463ac1d %62..167、%3669..3676、%4240..4242。
struct BfVisorParameters {
#ifdef BF_MASKED_GLASS
    uint4 surface_words[3];
    uint4 instance_words[1];
    float3 transmission_color;
    float base_opacity;
    float2 mask_scale;
    float2 uv_scale;
    float gloss;
#elif defined(BF_MARKED_VISOR)
    uint4 surface_words[11];
    float4 region_ba;
    float4 region_rg;
    float3 marking_color;
    float boundary_a;
    float3 pattern_color;
    float boundary_b;
    float3 color_a;
    float weight_b;
    float3 color_b;
    float weight_a;
    float3 grazing_color;
    float transmission_mix;
    float3 transmission_color;
    float grime_uv_scale;
    float base_opacity;
    float grime_strength;
    uint pattern_enabled;
    float rate_ba;
    float rate_rg;
    float fade_start;
    float fade_end;
    float parallax;
    float shift_start;
    float shift_end;
#else
    uint4 surface_words[5];
    float3 color_a;
    float boundary_a;
    float3 color_b;
    float boundary_b;
    float3 grazing_color;
    float weight_b;
    float3 transmission_color;
    float weight_a;
    float transmission_mix;
    float grime_uv_scale;
    float base_opacity;
    float grime_strength;
#endif
    uint draw_flags;
};
[[vk::binding(0,1)]] ConstantBuffer<BfVisorParameters> params;
[[vk::binding(1,1)]] Texture2D<float4> grimeMap;
[[vk::binding(2,1)]] SamplerState visorSampler;

#ifdef BF_MARKED_VISOR
[[vk::binding(3,1)]] Texture2DArray<float4> patternMap;
[[vk::binding(5,1)]] Texture2D<float4> markingMap;
#endif

struct BfVisorVertex {
    float3 world : TEXCOORD0;
    float3 axis : TEXCOORD1;
    float2 uv : TEXCOORD2;
#if defined(BF_MASKED_GLASS) || defined(BF_MARKED_VISOR)
    float2 secondary : TEXCOORD3;
#endif
#ifdef BF_MARKED_VISOR
    float3 tangent : TEXCOORD4;
    float3 bitangent : TEXCOORD5;
#endif
    float4 clip : SV_Position;
};

#ifdef BF_MASKED_GLASS
BfVisorVertex skinMaskedGlass(BfVertex input) {
#elif defined(BF_MARKED_VISOR)
BfVisorVertex skinMarkedVisor(BfVertex input) {
#else
BfVisorVertex skinVisor(BfVertex input) {
#endif
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint at = bfInstanceAddress(index);
    uint base = bfTransformBase(at, false, 0);
    BfSkin skin = bfSkinInputs(at, input.vertex, 10, 12);
    float3 local = bfSkinPosition(at, input.vertex);
    BfVisorVertex v;
    // 8f5f180a 输出 4 的三行是世界坐标分量，第三列为 %4246..4248。
    float3 n = bfHalf4(bfStreamOffset(at, 2) + input.vertex * 8).xyz;
#ifdef BF_MARKED_VISOR
    float4 t = bfHalf4(bfStreamOffset(at, 3) + input.vertex * 8);
#endif
    precise float3 position;
#ifndef BF_MASKED_GLASS
    // 835e1786 与 f742ba8d 的第二组关节和权重在 t11、t13。
    if (firstWeightsOnly == 0) {
        BfSkin second = bfSkinInputs(at, input.vertex, 11, 13);
        position = bfEightPoint(skin, second, base, local);
        v.world = bfEightRelative(skin, second, base, local, 0);
        v.axis = bfEightNormal(skin, second, base, n);
#ifdef BF_MARKED_VISOR
        v.tangent = bfEightNormal(skin, second, base, -t.xyz);
        v.bitangent = bfEightNormal(skin, second, base, t.w * cross(n, -t.xyz));
#endif
    } else
#endif
    {
        position = bfSkinPoint(skin, base, local);
        v.world = bfSkinRelative(skin, base, local, 0);
        v.axis = bfSkinDirection(skin, base, n);
#ifdef BF_MARKED_VISOR
        v.tangent = bfSkinDirection(skin, base, -t.xyz);
        v.bitangent = bfSkinDirection(skin, base, t.w * cross(n, -t.xyz));
#endif
    }
    v.uv = bfHalf2(streams.Load(bfStreamOffset(at, 4) + input.vertex * 4));
#if defined(BF_MASKED_GLASS) || defined(BF_MARKED_VISOR)
    v.secondary = bfHalf2(streams.Load(bfStreamOffset(at, 5) + input.vertex * 4));
#endif
    precise float3 relative = position - eye;
    v.clip = float4(bfProjectRow(clipX, relative), bfProjectRow(clipY, relative),
        bfProjectRow(clipZ, relative), bfProjectRow(clipW, relative));
    return v;
}

#ifdef BF_MASKED_GLASS
// 572842fd、de077ff9 %140..181、%2667..2690。实例颜色来自 +72，阈值宽度来自 +0。
BfGlassSources maskedGlassForward(BfVisorVertex v) {
    float4 tint = asfloat(params.surface_words[0]);
    float4 scale = asfloat(params.surface_words[1]);
    float4 mask = asfloat(params.instance_words[0]);
    float2 uv = (v.uv + v.secondary) * scale.zw * scale.xy;
    float value = grimeMap.SampleBias(visorSampler, uv, mipBias).r;
    float gate = saturate((value - 1 + mask.x) / mask.x);
    float gloss = saturate(asfloat(params.surface_words[2].x) * (1 - gate));
    return bfGlassOutput(v.world, normalize(v.axis), normalize(eye - v.world), saturate(gate * mask.yzw),
        0, 0, gloss, max(tint.w, gate), saturate(tint.xyz), 0);
}
#else
#ifdef BF_MARKED_VISOR
// bf157622 %2694..2802。标记取负 U 半区，图案另用两组矩形和独立的数组层。
float3 bfVisorMarking(BfVisorVertex v, float3 view, float cosine) {
    float4 a = asfloat(params.surface_words[2]);
    float4 b = asfloat(params.surface_words[3]);
    float value = markingMap.SampleBias(visorSampler, v.secondary, mipBias).r;
    float3 marking = a.rgb * (v.secondary.x < 0 ? value : 0);
    if (params.surface_words[8].z == 0) {
        return marking;
    }
    float4 anim = asfloat(params.surface_words[9]);
    float2 shift = asfloat(params.surface_words[10].xy);
    float2 offset = float2(-dot(view, v.tangent), dot(view, v.bitangent)) * anim.w;
    float4 rectBA = asfloat(params.surface_words[0]);
    float4 rectRG = asfloat(params.surface_words[1]);
    float2 rgUV = (v.secondary - rectRG.xy) / rectRG.zw + offset;
    float2 baUV = (v.secondary - rectBA.xy) / rectBA.zw + offset;
    float2 rg = patternMap.SampleBias(visorSampler, float3(rgUV, ceil(sin(anim.x * phase))), mipBias).rg;
    float2 ba = patternMap.SampleBias(visorSampler,
        float3(baUV, ceil(sin(asfloat(params.surface_words[8].w) * phase))), mipBias).ba;
    float fade = saturate((abs(cosine) - anim.y) / (anim.z - anim.y));
    float ratio = 1 - saturate((abs(cosine) - shift.x) / (shift.y - shift.x));
    float mask = (ba.x + rg.x + ((ba.y - ba.x) + (rg.y - rg.x)) * ratio) * fade;
    return lerp(marking, b.rgb, mask);
}

BfGlassSources markedVisorForward(BfVisorVertex v) {
    float4 a = asfloat(params.surface_words[4]);
    float4 b = asfloat(params.surface_words[5]);
    float4 edge = asfloat(params.surface_words[6]);
    float4 transmission = asfloat(params.surface_words[7]);
    float4 controls = float4(edge.w, transmission.w, asfloat(params.surface_words[8].xy));
    a.w = asfloat(params.surface_words[2].w);
    b.w = asfloat(params.surface_words[3].w);
    float gradient = bfVisorGradient(a, b, float4(edge.rgb, asfloat(params.surface_words[4].w)),
        asfloat(params.surface_words[5].w), v.uv.y);
#else
// f1375e71 cb1[0..4]。%114..136 的纵向渐变允许反向，端点重合取起始权重。
BfGlassSources visorForward(BfVisorVertex v) {
    float4 a = asfloat(params.surface_words[0]);
    float4 b = asfloat(params.surface_words[1]);
    float4 edge = asfloat(params.surface_words[2]);
    float4 transmission = asfloat(params.surface_words[3]);
    float4 controls = asfloat(params.surface_words[4]);
    float gradient = bfVisorGradient(a, b, edge, transmission.w, v.uv.y);
#endif
    // %137..205、%2687..2728。污渍同时降低光滑度并提高不透明度。
    float3 view = normalize(eye - v.world);
    float3 axis = normalize(v.axis);
    float3 color = bfVisorColor(a.rgb, b.rgb, edge.rgb, gradient, axis, view);
    float grime = controls.w * grimeMap.SampleBias(visorSampler, controls.y * v.uv, mipBias).r;
    float smoothness = saturate(0.95 - 0.95 * grime);
    float3 tint = saturate(lerp(transmission.rgb, gradient.xxx, controls.x));
    float3 emission = 0;
#ifdef BF_MARKED_VISOR
    // %2845..2853。加法项受面罩颜色调制，不乘透射权重。
    emission = bfVisorMarking(v, view, dot(axis, view)) * color;
#endif
    return bfGlassOutput(v.world, normalize(axis), view, color, 0.9, 0, smoothness,
        saturate(controls.z + grime), tint, emission);
}
#endif
