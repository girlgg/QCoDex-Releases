// d5348142 %969..1040、e896f9e8 %987..1058、aa81de77 的两帧风场。
// 地址字已按本次绘制映射到观察器的唯一风场，当前与上一帧各占一行。
[[vk::binding(18, 0)]] StructuredBuffer<float4> characterWinds : register(t1);

float3 bfCharacterWave(float3 local, float3 normal, uint color, bool previous) {
    float4 wind = characterWinds[previous ? 1 : 0];
    float3 d = float3(wind.x, 0.000001, wind.z);
    float speed = length(d);
    float3 direction = normalize(d);
    float2 channels = float2(color & 255, (color >> 8) & 255) / 255;
    precise float time = wind.w + channels.y * 1.57079637 * 2;
    precise float a = length(local - float3(0, 1.6, 0)) * 20 - time * 30 + sin(local.x * 15);
    precise float b = length(local - float3(0, 1.75, 0)) * 40 - time * 45 + sin(local.x * 20);
    float weight = saturate((dot(normal, direction) + 1) / 1.8);
    float wave = max(sin(a), sin(b)) * 0.5 + 0.5;
    return (normal + direction) * 0.015 * (speed * weight * weight * (3 - 2 * weight) * channels.x * wave);
}

float4 skinWindDepth(BfVertex input) : SV_Position {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = bfInstanceAddress(index);
    uint base = bfTransformBase(address, false, 0);
    float3 local = bfSkinPosition(address, input.vertex);
    float3 n;
    uint color;
    precise float3 worldPosition;
    if (firstWeightsOnly != 0) {
        // f32b7afb %39..118、%358..359。风场单独绑定，紧密索引已合并两张骨骼表。
#ifdef BF_DRAW_VIEW
        // 9e5021f8 保留第二组流位置，颜色和法线在第 6、7 槽。
        const uint weightSlot = 4, colorSlot = 6;
#else
        const uint weightSlot = 3, colorSlot = 4;
#endif
        BfSkin skin = bfSkinInputs(address, input.vertex, 2, weightSlot);
        n = bfSkinDirection(skin, base, bfHalf4(bfStreamOffset(address, colorSlot + 1) + input.vertex * 8).xyz);
        color = streams.Load(bfStreamOffset(address, colorSlot) + input.vertex * 4);
        worldPosition = bfSkinPoint(skin, base, local);
    } else {
        BfSkin a = bfSkinInputs(address, input.vertex, 2, 4);
        BfSkin b = bfSkinInputs(address, input.vertex, 3, 5);
        n = bfEightNormal(a, b, base, bfHalf4(bfStreamOffset(address, 7) + input.vertex * 8).xyz);
        color = streams.Load(bfStreamOffset(address, 6) + input.vertex * 4);
        worldPosition = bfEightPoint(a, b, base, local);
    }
    precise float3 v = worldPosition + bfCharacterWave(local, n, color, false) - eye;
    return float4(bfProjectRow(clipX, v), bfProjectRow(clipY, v), bfProjectRow(clipZ, v), bfProjectRow(clipW, v));
}
