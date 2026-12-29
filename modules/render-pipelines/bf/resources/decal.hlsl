[[vk::binding(3, 1)]] Texture2D<float4> colorMap;
[[vk::binding(5, 1)]] Texture2D<float4> normalMap;

struct BfDecalParameters {
    uint4 surface_words[9];
    float overlay_opacity;
    uint draw_flags;
    uint static_surface;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfDecalParameters> params;
[[vk::binding(7, 1)]] Texture2D<float4> detailMap;

BfDecalOutput decalGBuffer(BfLayeredVertex v) {
    // 4269d27e %22..127。标量和覆盖分别选择通道。
    float4 c1 = asfloat(params.surface_words[1]);
    float4 c2 = asfloat(params.surface_words[2]);
    float4 c3 = asfloat(params.surface_words[3]);
    float4 c4 = asfloat(params.surface_words[4]);
    uint4 f5 = params.surface_words[5];
    uint4 f6 = params.surface_words[6];
    uint4 f7 = params.surface_words[7];
    float3 c8 = asfloat(params.surface_words[8].xyz);
    float2 uv = (v.uv.xy + c3.xy) * c3.zw;
    float4 base = colorMap.SampleBias(decalSampler, uv, mipBias);
    float4 packed = normalMap.SampleBias(decalSampler, uv, mipBias);
    float4 pattern = detailMap.SampleBias(decalSampler, v.uv.xy * c4.zw, mipBias);
    float3 color = c1.xyz;
    if (!f5.y && f7.x) {
        color *= base.rgb;
    }
    bool separate = params.surface_words[1].w != 0;
    float attribute = c2.w;
    if (!separate && !f5.y && f6.x) {
        attribute *= packed.z;
    }
    float scalar = asfloat(f5.w);
    if (f6.y) {
        scalar *= f5.y ? packed.z : packed.w;
    }
    float3 local = f5.z ? bfProjectedNormal(packed.xy) : float3(0, 0, 1);
    if (f7.z) {
        scalar = lerp(c4.x, c4.y, scalar);
        scalar = lerp(scalar, 2 * pattern.w * scalar, c8.y);
        local.xy += c8.x * (pattern.xy * 2 - 1);
        float amount = asfloat(f7.w);
        float3 overlay = select(color < 0.5, 2 * color * pattern.w, 1 - 2 * (1 - color) * (1 - pattern.w));
        color = lerp(color, overlay, amount);
        color = lerp(color, 2 * c2.rgb * color, amount);
    }

    // %237..297。覆盖曲线只在纹理覆盖启用时计算。
    float opacity = asfloat(f6.w);
    float alpha = opacity;
    if (f6.z) {
        alpha *= separate ? opacityMap.SampleBias(decalSampler, uv, mipBias).x : (f5.y ? packed.w : base.w);
        if (f5.x) {
            alpha = bfProjectedCurve(asfloat(params.surface_words[0]), alpha);
        }
    }
    if (f7.z) {
        float w = lerp(pattern.z, 2 * pattern.z * pattern.z, 1 - alpha);
        float mask = alpha < 0.5 ? 2 * alpha * w : 1 - 2 * (1 - alpha) * (1 - w);
        alpha = lerp(alpha, mask, (1 - alpha) * c8.z) * opacity;
    }
    alpha = saturate(alpha);

    // %298..347。以接收面的主轴投影，混合时保留 RT0.w 和 RT2.xw。
    float3 n = normalize(mul(float3x3(v.rowX, v.rowY, v.rowZ), local));
    uint face;
    float side = bfDecalSide(v.clip.xy, face);
    float2 p = bfDecalProjection(n, face, side);
    float encoded = bfDecalScalar(scalar, side);
    BfDecalOutput result;
    result.primary = float4(p * 0.5 + 0.5, encoded, 1) * alpha;
    result.color = float4(saturate(color), 1) * alpha;
    result.attributes = float4(0, saturate(attribute), saturate(asfloat(f7.y)), 1) * alpha;
    return result;
}

// 87700709 从 +0 取变换。bccef907 的双骨骼表由提供方合并，重定位到同一布局。
BfLayeredVertex skinDecal(BfVertex input) {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = bfInstanceAddress(index);
    uint base = bfTransformBase(address,false,0);
    BfSkin skin = bfSkinInputs(address,input.vertex,10,12);
    float3 local = bfSkinPosition(address,input.vertex);
    float3 normal = bfHalf4(bfStreamOffset(address,2) + input.vertex * 8).xyz;
    float4 tangent = bfHalf4(bfStreamOffset(address,3) + input.vertex * 8);
    float3 t = bfSkinDirection(skin,base,-tangent.xyz);
    float3 b = bfSkinDirection(skin,base,tangent.w * cross(normal, -tangent.xyz));
    float3 n = bfSkinDirection(skin,base,normal);
    BfLayeredVertex v = (BfLayeredVertex)0;
    v.rowX = float3(t.x,b.x,n.x);
    v.rowY = float3(t.y,b.y,n.y);
    v.rowZ = float3(t.z,b.z,n.z);
    v.uv.xy = bfHalf2(streams.Load(bfStreamOffset(address,4) + input.vertex * 4));
    precise float3 delta = bfSkinPoint(skin,base,local) - eye;
    v.clip = float4(bfProjectRow(clipX,delta),bfProjectRow(clipY,delta),bfProjectRow(clipZ,delta),bfProjectRow(clipW,delta));
    return v;
}
