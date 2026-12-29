// feb64705、8db8c372。t0+4 起为变换地址和流表，静态响应系数由实例准备阶段提取。
[[vk::binding(0, 1)]] cbuffer BfMeniscus {
    uint4 surface_words[2];
    uint response_word;
    float3 film_tint;
    float film_gloss;
    float film_weight;
    uint draw_flags;
    uint blur_word;
};
[[vk::binding(1, 1)]] Texture2D<float4> filmMap;
[[vk::binding(2, 1)]] SamplerState filmSampler;

struct BfFilmVertex {
    float3 world : TEXCOORD0;
    float2 uv : TEXCOORD1;
    float3 rowX : TEXCOORD2;
    float3 rowY : TEXCOORD3;
    float3 rowZ : TEXCOORD4;
    float4 clip : SV_Position;
};

BfFilmVertex skinMeniscus(BfVertex input) {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint at = bfInstanceAddress(index);
    uint base = bfTransformBase(at, false, 0);
    BfSkin skin = bfSkinInputs(at, input.vertex, 7, 9);
    float3 local = bfSkinPosition(at, input.vertex);
    BfFilmVertex o;
    uint offset = input.vertex * 8;
    o.world = bfSkinRelative(skin, base, local, 0);
    precise float3 v = bfSkinPoint(skin, base, local) - eye;
    o.clip = float4(bfProjectRow(clipX, v), bfProjectRow(clipY, v), bfProjectRow(clipZ, v), bfProjectRow(clipW, v));
    o.uv = asfloat(streams.Load2(bfStreamOffset(at, 5) + offset));
    float3 t = bfSkinDirection(skin, base, -bfHalf4(bfStreamOffset(at, 3) + offset).xyz);
    float3 b = bfSkinDirection(skin, base, bfHalf4(bfStreamOffset(at, 4) + offset).xyz);
    float3 n = bfSkinDirection(skin, base, bfHalf4(bfStreamOffset(at, 2) + offset).xyz);
    o.rowX = float3(t.x, b.x, n.x);
    o.rowY = float3(t.y, b.y, n.y);
    o.rowZ = float3(t.z, b.z, n.z);
    return o;
}

float4 meniscusForward(BfFilmVertex v) : SV_Target0 {
    // %115..216。B 同时参与高光和最终加法权重，A 调制漫反射。
    float4 film = filmMap.SampleBias(filmSampler, v.uv, mipBias);
    float2 xy = film.rg * 2 - 1;
    float3 normal = normalize(mul(float3x3(v.rowX, v.rowY, v.rowZ),
                                  float3(xy, sqrt(saturate(1 - xy.y * xy.y - xy.x * xy.x)))));
    float3 dx = ddx_fine(normal);
    float3 dy = ddy_fine(normal);
    float variance = min(1, (dot(dx, dx) + dot(dy, dy)) * 0.15915494);
    float a = 1 - saturate(asfloat(surface_words[0].w));
    float roughness = sqrt(sqrt(saturate(variance + a * a * a * a)));
    float3 color = saturate(asfloat(surface_words[0].xyz) * film.a);
    float response = saturate(asfloat(response_word) * film.b);
    float3 f0 = 0.16 * response * response;
    if (materialView != 0) {
        return float4(bfTransparentDisplay(color, normal, roughness, f0), 0);
    }
    // %4135..4302。当前视图无间接光，太阳仅贡献漫反射，局部光另含镜面。
    float3 view = normalize(eye - v.world);
    float nv = dot(normal, view);
    float nl = saturate(dot(normal, lightDirection));
    float3 radiance = bfTransparentLocal(v.world, normal, view, color, f0,
                                         max(roughness, 0.04472136125), nv, roughness * roughness);
    if (nl > 0) {
        float alpha = max(roughness * roughness, 0.002);
        radiance += color * bfSunDiffuse(normal, view, nl, abs(nv), alpha * alpha) *
                    (bfForwardVisibility(v.world) * nl * 0.318309886) * energy;
    }
    return float4(radiance * saturate(asfloat(surface_words[1].x) * film.b), 0);
}

// c8e74f62、438dc772。与普通透明共享几何，+0 从模糊排列的独立 set2 取得。
float4 meniscusBlurVertex(BfVertex input, out float2 uv : TEXCOORD0) : SV_Position {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint at = bfInstanceAddress(index);
    uint base = bfTransformBase(at, false, 0);
    BfSkin skin = bfSkinInputs(at, input.vertex, 7, 9);
    precise float3 v = bfSkinPoint(skin, base, bfSkinPosition(at, input.vertex)) - eye;
    uv = asfloat(streams.Load2(bfStreamOffset(at, 5) + input.vertex * 8));
    return float4(bfProjectRow(clipX, v), bfProjectRow(clipY, v), bfProjectRow(clipZ, v), bfProjectRow(clipW, v));
}

float2 meniscusBlur(float2 uv : TEXCOORD0) : SV_Target0 {
    return float2(saturate(filmMap.Sample(filmSampler, uv).a + 0.2), asfloat(blur_word));
}
