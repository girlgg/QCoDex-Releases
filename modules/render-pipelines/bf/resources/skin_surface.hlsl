// e9e176c5 与精简深度区段的四权重排列使用不同的索引、权重流。
float4 skinSurfaceDepth(BfVertex input) : SV_Position {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = bfInstanceAddress(index);
    uint base = bfTransformBase(address, false, 0);
    BfSkin skin = bfSkinInputs(address, input.vertex, 10, 12);
    float3 local = bfSkinPosition(address, input.vertex);
    // 31642e5f 在相同表面布局上还读取 t11 与 t13。
    precise float3 worldPosition;
    if (firstWeightsOnly != 0) {
        worldPosition = bfSkinPoint(skin, base, local);
    } else {
        worldPosition = bfEightPoint(skin, bfSkinInputs(address, input.vertex, 11, 13), base, local);
    }
#ifdef BF_CHARACTER_WIND
    // 6927fe85 %39..116、%289..493。风场与 t2 起始的表面流在上传时已分离。
    float3 normal = bfHalf4(bfStreamOffset(address, 2) + input.vertex * 8).xyz;
    uint color = streams.Load(bfStreamOffset(address, 9) + input.vertex * 4);
    // 8997922e 的法线与位置一样使用两组权重。
    float3 direction;
    if (firstWeightsOnly != 0) {
        direction = bfSkinDirection(skin, base, normal);
    } else {
        direction = bfEightNormal(skin, bfSkinInputs(address, input.vertex, 11, 13), base, normal);
    }
    worldPosition += bfCharacterWave(local, direction, color, false);
#endif
    precise float3 relative = worldPosition - eye;
    return float4(bfProjectRow(clipX, relative), bfProjectRow(clipY, relative),
        bfProjectRow(clipZ, relative), bfProjectRow(clipW, relative));
}

#ifdef BF_CHARACTER_MASK
// dcb33511 %15..52。深度与表面使用相同的顶点流，独立读取选择字节。
struct BfMaskedDepth {
    float4 position : SV_Position;
    float4 uv : TEXCOORD0;
    nointerpolation uint selector : TEXCOORD1;
};

BfMaskedDepth maskedCharacterDepth(BfVertex input) {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = bfInstanceAddress(index);
    BfMaskedDepth o;
    o.position = skinSurfaceDepth(input);
    o.uv = float4(bfHalf2(streams.Load(bfStreamOffset(address, 4) + input.vertex * 4)),
        bfHalf2(streams.Load(bfStreamOffset(address, 5) + input.vertex * 4)));
    o.selector = streams.Load(bfStreamOffset(address, 15) + input.vertex * 4) & 255;
    return o;
}

// 4064d696 %7..65。原生 t32..34 已按输入身份核对为表面 t37、38、42。
void maskedCharacterCoverage(BfMaskedDepth i) {
    bfSelectedCoverage(i.selector, i.uv, mask_words[0], asfloat(mask_words[1].x),
        tex37, tex38, tex42, repeatSampler);
}
#endif

// cbb778f6 两帧各自先减视点，光栅位置保持和深度区段一致的运算顺序。
#ifdef BF_CHARACTER_WIND
BfMotionOutput skinWindMotion(BfVertex input) {
#else
BfMotionOutput skinEightMotion(BfVertex input) {
#endif
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = bfInstanceAddress(index);
    uint base = bfTransformBase(address, false, 0);
    uint prior = bfTransformBase(address, true, frameTag);
    BfSkin a = bfSkinInputs(address, input.vertex, 10, 12);
    float3 local = bfSkinPosition(address, input.vertex);
    float3 x, y;
    precise float3 clipPosition;
#ifdef BF_CHARACTER_WIND
    // 9e6a43b2 %179、%492、%773。两帧的法线和风场各自取值。
    uint color = streams.Load(bfStreamOffset(address, 9) + input.vertex * 4);
    float3 normal = bfHalf4(bfStreamOffset(address, 2) + input.vertex * 8).xyz;
    float3 n, lastNormal;
    if (firstWeightsOnly != 0) {
        n = bfSkinDirection(a, base, normal);
        lastNormal = bfSkinDirection(a, prior, normal);
        x = bfSkinRelative(a, base, local, eye);
        y = bfSkinRelative(a, prior, local, previousEye);
        clipPosition = bfSkinPoint(a, base, local);
    } else
#endif
    {
        BfSkin b = bfSkinInputs(address, input.vertex, 11, 13);
        x = bfEightRelative(a, b, base, local, eye);
        y = bfEightRelative(a, b, prior, local, previousEye);
        clipPosition = bfEightPoint(a, b, base, local);
#ifdef BF_CHARACTER_WIND
        n = bfEightNormal(a, b, base, normal);
        lastNormal = bfEightNormal(a, b, prior, normal);
#endif
    }
#ifdef BF_CHARACTER_WIND
    float3 wave = bfCharacterWave(local, n, color, false);
    x += wave;
    y += bfCharacterWave(local, lastNormal, color, true);
    clipPosition += wave;
#endif
    BfMotionOutput o;
    o.current = float3(bfProjectRow(clipX, x), bfProjectRow(clipY, x), bfProjectRow(clipW, x));
    o.previous = float3(bfProjectRow(previousX, y), bfProjectRow(previousY, y), bfProjectRow(previousW, y));
    precise float3 v = clipPosition - eye;
    o.clip = float4(bfProjectRow(clipX, v), bfProjectRow(clipY, v), bfProjectRow(clipZ, v), bfProjectRow(clipW, v));
    return o;
}
