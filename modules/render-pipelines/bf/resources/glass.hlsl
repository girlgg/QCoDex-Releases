// 27309814，704af362 的 t0 为 92 字节，+24 起保存变换与软件流地址。
// 独立观察没有体积雾和探针。对应插值的散射、消光和间接光输入均为零。
struct BfGlassParameters {
#if defined(BF_GLASS_LAYER_CLEAR)
    uint4 surface_words[20];
#elif defined(BF_GLASS_LAYER)
    uint4 surface_words[21];
#else
    uint4 surface_words[15];
#endif
    uint4 collection_words[33];
    uint4 instance_words[2];
    float3 glass_color;
    float grime_uv_scale;
    uint draw_flags;
    uint static_surface;
};
[[vk::binding(0, 1)]] ConstantBuffer<BfGlassParameters> params;
[[vk::binding(2, 1)]] SamplerState glassSampler;
#ifdef BF_GLASS_LAYER
[[vk::binding(7, 1)]] Texture2D<float4> glassMask;
[[vk::binding(9, 1)]] Texture2D<float4> phaseMap;
[[vk::binding(11, 1)]] Texture2D<float4> glassDetail;
[[vk::binding(13, 1)]] Texture2D<float4> grime;
#else
[[vk::binding(1, 1)]] Texture2D<float4> glassMask;
[[vk::binding(3, 1)]] Texture2D<float4> phaseMap;
[[vk::binding(5, 1)]] Texture2D<float4> glassDetail;
[[vk::binding(7, 1)]] Texture2D<float4> grime;
#endif
struct BfGlassVertex {
    float4 world : TEXCOORD0;
    float4 uv : TEXCOORD1;
    float3 rowX : TEXCOORD2;
    float3 rowY : TEXCOORD3;
    float3 rowZ : TEXCOORD4;
    nointerpolation uint record : TEXCOORD5;
    nointerpolation uint selector : TEXCOORD6;
#ifdef BF_GLASS_LAYER
    float2 fourth : TEXCOORD7;
    nointerpolation float originY : TEXCOORD8;
#endif
    float4 clip : SV_Position;
};

BfGlassVertex bfGlassVertex(BfVertex input, bool parts, bool partMatrix = false) {
    BfLayeredVertex v = bfLayeredVertex(input, parts, 92, true, 10, partMatrix);
    uint address = (firstInstance + v.instanceIndex) * 92;
    uint packed = streams.Load(bfStreamOffset(address + 24, 9) + input.vertex * 4);
    BfGlassVertex result;
    result.world = float4(v.world, float(packed >> 24) / 255);
    result.uv = v.uv;
    result.rowX = v.rowX;
    result.rowY = v.rowY;
    result.rowZ = v.rowZ;
    result.record = address;
    result.selector = v.indices.x;
#ifdef BF_GLASS_LAYER
    // 6aaf32a9 %2514..2522，t0+52 指向第四组 Half2。
    result.fourth = bfHalf2(streams.Load(bfStreamOffset(address + 24, 7) + input.vertex * 4));
    result.originY = v.origin.y;
#endif
    result.clip = v.clip;
    return result;
}

#ifdef BF_CLEAR_GLASS
// 1f55c518 与 4b5ac9e4 的 92 字节实例在 +24 读取变换。前向与折射共享位置及双 UV。
BfGlassVertex skinClearGlass(BfVertex input) {
    BfGlassVertex result;
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    result.record = (firstInstance + index) * 92;
    uint address = result.record + 24;
    uint base = bfTransformBase(address, false, 0);
    BfSkin skin = bfSkinInputs(address, input.vertex, 10, 12);
    float3 local = bfSkinPosition(address, input.vertex);
    uint narrow = input.vertex * 4;
    uint alpha = streams.Load(bfStreamOffset(address, 9) + narrow) >> 24;
    result.world = float4(bfSkinRelative(skin, base, local, 0), float(alpha) / 255);
    result.uv = float4(bfHalf2(streams.Load(bfStreamOffset(address, 4) + narrow)),
        bfHalf2(streams.Load(bfStreamOffset(address, 5) + narrow)));
    result.selector = streams.Load(bfStreamOffset(address, 15) + narrow) & 255;

    float3 n = bfHalf4(bfStreamOffset(address, 2) + input.vertex * 8).xyz;
    float4 tangent = bfHalf4(bfStreamOffset(address, 3) + input.vertex * 8);
    float3 b = bfSkinDirection(skin, base, tangent.w * cross(n, -tangent.xyz));
    float3 t = bfSkinDirection(skin, base, -tangent.xyz);
    n = bfSkinDirection(skin, base, n);
    result.rowX = float3(t.x, b.x, n.x);
    result.rowY = float3(t.y, b.y, n.y);
    result.rowZ = float3(t.z, b.z, n.z);

    // 4b5ac9e4 %767..794 在四项加权后加实例原点，最后减眼点。
    precise float3 relative = bfSkinPoint(skin, base, local) - eye;
    result.clip = float4(bfProjectRow(clipX, relative), bfProjectRow(clipY, relative),
        bfProjectRow(clipZ, relative), bfProjectRow(clipW, relative));
    return result;
}

BfGlassVertex skinClearGlassField(BfVertex input) {
    return skinClearGlass(input);
}
#endif

BfGlassVertex rigidGlass(BfVertex input) {
    return bfGlassVertex(input, true);
}

// e5ca1cec 的 t4、t5 对应两组 UV，不取分层玻璃的 t7。
BfGlassVertex matrixGlass(BfVertex input) {
    return bfGlassVertex(input, true, true);
}

// 9ac7c058 %100..137 按 t10 选择部件矩阵，原点另取放置行。
BfGlassVertex matrixGlassLayer(BfVertex input) {
    return bfGlassVertex(input, true, true);
}

// 3a8432f3 和带第四组坐标的 6e514556 保留 t9 和 t15，不读取 t10。
BfGlassVertex staticGlass(BfVertex input) {
    return bfGlassVertex(input, false);
}

// 6e792862 的色表始于 +32，调色开关位于 +264，后续标量从 +268 起跨行排列。
uint4 bfGlassWords(uint index) {
#ifdef BF_GLASS_LAYER
    if (index < 11) {
        uint4 row = params.surface_words[index + 2];
        if (index == 9) {
            row.w = params.surface_words[16].z;
        }
        return row;
    }
#ifdef BF_GLASS_LAYER_CLEAR
    // f1f43865 的标量始于 +268，不读取覆盖控制。
    return params.surface_words[index + 5];
#else
    return uint4(params.surface_words[index + 5].w, params.surface_words[index + 6].xyz);
#endif
#elif defined(BF_CLEAR_GLASS)
    // b23efb25 与 d36df058 省去 +176 起的三项覆盖控制，后续字段前移三个字。
    if (index < 11) {
        return params.surface_words[index];
    }
    return uint4(params.surface_words[index - 1].yzw, params.surface_words[index].x);
#else
    return params.surface_words[index];
#endif
}

float4 bfGlassRow(uint index) {
    return asfloat(bfGlassWords(index));
}

// ff4fe106 %227..412，色表与实例字段由整数开关互斥选择。
float3 bfTransmissionTint(BfGlassVertex input, float3 view, float3 axis, float3 rawAxis, bool front) {
    float3 a = bfGlassWords(12).z != 0 ? bfGlassRow(min(input.selector, 7u)).rgb :
        asfloat(instanceRecords.Load3(input.record));
    float3 b = asfloat(instanceRecords.Load3(input.record + 12));
    float incidence = dot(axis, view);
    float3 tint = lerp(a, b, 1 - saturate(incidence));
    float3 modulation = 1;
    if (bfGlassWords(13).z != 0) {
        float4 transform = bfGlassRow(10);
        float noise = phaseMap.SampleBias(glassSampler, input.uv.xy * 3 * transform.zw + transform.xy, mipBias).r;
        float4 film = bfGlassRow(13);
        float shift = (1 + abs(view.x) * 0.5) * film.w * noise + bfGlassRow(14).x;
        float p = frac((3 - 2 * incidence) * shift + film.y);
        float3 wave = cos((p + float3(0.666666687, 0.333333343, 0)) * 6.28318548);
        float power = bfGlassRow(12).w;
        float f = exp2(log2(1 - saturate(dot(view, rawAxis))) * (power < 0 ? power + 5 : power));
        modulation = 1 + (power < 0 ? 1 - f : f) * (film.x * 0.5 * wave - 0.5);
    }
    float3 mixed = select(tint < 0.5, tint * 2 * modulation, 1 - (1 - tint) * 2 * (1 - modulation));
    tint = lerp(tint, mixed, front ? saturate(incidence) : 0);
    if (bfGlassWords(12).x != 0) {
        tint = lerp(tint, bfGlassRow(8).rgb, input.world.w);
    }
    return saturate(tint);
}

BfGlassSources glassForward(BfGlassVertex input, bool front : SV_IsFrontFace) {
    float3 view = normalize(eye - input.world.xyz);
    float3x3 frame = float3x3(input.rowX, input.rowY, input.rowZ);
    float3 rawAxis = float3(input.rowX.z, input.rowY.z, input.rowZ.z);
    float3 axis = normalize(rawAxis);
    float3 tint = bfTransmissionTint(input, view, axis, rawAxis, front);
    float4 scales = bfGlassRow(14);
    float3 detail = glassDetail.SampleBias(glassSampler, input.uv.zw * scales.y, mipBias).xyz;
    float3 dirt = grime.SampleBias(glassSampler, input.uv.xy * scales.w, mipBias).xyz;
    float mask = glassMask.SampleBias(glassSampler, input.uv.xy, mipBias).x;
    float useDetail = bfGlassWords(12).y != 0 || input.uv.w <= 0 ? 1 : 0;
    float3 color = lerp((useDetail * detail.z).xxx, bfGlassRow(9).rgb, 1 - (1 - dirt.y) * (1 - dirt.y));
    float metal = (1 - max(dirt.x, mask)) * scales.z;
    float4 controls = bfGlassRow(11);
    float scalar = controls.w - dirt.y + (dirt.y - detail.z) * useDetail;
    float opacity = lerp(dirt.y * 0.125, detail.z, useDetail);

    float2 xy = detail.xy * 2 - 1;
    float3 mapped = mul(frame, float3(xy, sqrt(saturate(1 - xy.y * xy.y - xy.x * xy.x))));
    mapped = lerp(axis, mapped, useDetail);
    // f1f43865 %212..231、%676..683 直接传入表面层，透射取 %231。
#if !defined(BF_GLASS_LAYER_CLEAR) && !defined(BF_CLEAR_GLASS)
    // %413..504。两个覆盖项按原顺序调色，较大的一项同时控制标量和法线偏移。
    float cube = dirt.z * dirt.z * dirt.z;
    float value = saturate(lerp(mask, mask * cube, controls.y));
    float edge = (1 - controls.z) * 1.5;
    float low = saturate(edge - 0.5);
    float high = saturate(edge + 0.534999967);
    float t = saturate((value - low) / (high - low));
    float first = t * t * (3 - 2 * t);
    float dy = axis.y - 0.8;
    float slope = saturate(dy * dy * 0.6 * dy + 0.986666679);
    float second = saturate((slope - 1 + controls.x) / controls.x) * dirt.z * saturate((controls.x + 0.6) * 0.714285672);
    float factor = 0.25 + 0.75 * cube;
    color = lerp(color, asfloat(params.collection_words[12].xyz) * factor, first);
    color = lerp(color, asfloat(params.collection_words[11].yzw) * factor, second);
    float coverage = max(first, second);
    scalar -= coverage * scalar;
    opacity = max(coverage, opacity);
    float3 local = mul(mapped, frame);
    local.xy += coverage * float2(-1.5 * ddx_coarse(coverage), 1.5 * ddy_coarse(coverage));
    mapped = mul(frame, local);
#endif
    float coefficient = 0.5;
#ifdef BF_GLASS_LAYER
    // 6e792862 %540..806。两条遮罩路由在此排列都取一，%543 为反相后的输入。
    bfApplySurfaceLayer(asfloat(params.surface_words[0]), asfloat(params.surface_words[1]),
        asfloat(uint2(params.surface_words[10].w, params.surface_words[11].w)),
        asfloat(params.surface_words[13]), asfloat(params.surface_words[14]),
        asfloat(params.surface_words[15]), asfloat(params.surface_words[16]),
        params.collection_words, glassSampler, input.world.xyz, input.world.y - input.originY,
        input.fourth, axis, 1, 1, color, scalar, coefficient, metal, mapped);
#endif
    // adbd42ad %579..584 在归一化前翻转背面。
    float3 normal = normalize(!front && (params.draw_flags & 4) == 0 ? -mapped : mapped);
    bfHeightFactors(params.collection_words[0], params.collection_words[1], bfGlassWords(9).w != 0,
        input.world.y, metal, color, coefficient, scalar);
    normal = normalize(normal);
    color = saturate(color);
    metal = saturate(metal);
    return bfGlassOutput(input.world.xyz, normal, view, color, coefficient, metal, scalar, opacity, tint, 0);
}

#if defined(BF_CLEAR_GLASS) || defined(BF_GLASS_LAYER_CLEAR)
// fb8c4b52 %15..32、%38..52。零偏移的折射层按覆盖率衰减先前的场，独立视图距离可见度取一。
float4 clearGlassDistortion(BfGlassVertex input) : SV_Target0 {
    float detail = glassDetail.Sample(glassSampler, input.uv.zw * bfGlassRow(14).y).z;
    float dirt = grime.Sample(glassSampler, input.uv.xy * bfGlassRow(14).w).y;
    bool useDetail = bfGlassWords(12).y != 0 || input.uv.w <= 0;
    float alpha = saturate(useDetail ? detail : 0.125 * dirt);
    return float4(0.5 * alpha, 0.5 * alpha, 0, alpha);
}
#endif
