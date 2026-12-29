// 27309814 464ee5c0 / 1959f6b1。两行数字从同一横向图集显式取梯度，指针在第二组 UV 中旋转。
struct BfGaugeVertex {
    float3 world : TEXCOORD0;
    float4 uv : TEXCOORD1;
    float3 normal : TEXCOORD2;
    float4 clip : SV_Position;
};

[[vk::binding(0,1)]] cbuffer BfGauges {
    uint4 surface_words;
    uint4 gauge_words;
    uint draw_flags;
#ifdef BF_FLIGHT_GAUGES
    float3 instrument_tint;
#endif
};
#ifdef BF_FLIGHT_GAUGES
[[vk::binding(1,1)]] Texture2D<float4> digits;
[[vk::binding(2,1)]] SamplerState gaugeSampler;
[[vk::binding(3,1)]] Texture2D<float4> rightScale;
[[vk::binding(5,1)]] Texture2D<float4> leftScale;
[[vk::binding(7,1)]] Texture2D<float4> ribbon;
[[vk::binding(9,1)]] Texture2D<float4> compass;
[[vk::binding(10,1)]] SamplerState dialSampler;
[[vk::binding(11,1)]] Texture2D<float4> hands;
[[vk::binding(13,1)]] Texture2D<float4> finishMap;
[[vk::binding(15,1)]] Texture2D<float4> inactiveDial;
[[vk::binding(17,1)]] Texture2D<float4> activeDial;
#else
[[vk::binding(1,1)]] Texture2D<float4> needle;
[[vk::binding(2,1)]] SamplerState gaugeSampler;
[[vk::binding(3,1)]] Texture2D<float4> digits;
[[vk::binding(5,1)]] Texture2D<float4> finishMap;
[[vk::binding(7,1)]] Texture2D<float4> activeDial;
[[vk::binding(9,1)]] Texture2D<float4> inactiveDial;

#endif

BfGaugeVertex skinGauges(BfVertex input) {
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    uint address = bfInstanceAddress(index);
    uint base = bfTransformBase(address, false, 0);
    BfSkin skin = bfSkinInputs(address, input.vertex, 10, 12);
    float3 local = bfSkinPosition(address, input.vertex);
    float3 normal = bfHalf4(bfStreamOffset(address, 2) + input.vertex * 8).xyz;
    BfGaugeVertex result;
    result.world = bfSkinRelative(skin, base, local, 0);
    result.normal = bfSkinDirection(skin, base, normal);
    result.uv = float4(bfHalf2(streams.Load(bfStreamOffset(address, 4) + input.vertex * 4)),
        bfHalf2(streams.Load(bfStreamOffset(address, 5) + input.vertex * 4)));
    precise float3 v = bfSkinPoint(skin, base, local) - eye;
    result.clip = float4(bfProjectRow(clipX, v), bfProjectRow(clipY, v), bfProjectRow(clipZ, v), bfProjectRow(clipW, v));
    return result;
}

float gaugeWindow(float2 uv) {
    return float(all(uv > 0) && all(uv < 1));
}

float2 gaugeRotate(float2 uv, float angle) {
    float s, c;
    sincos(angle, s, c);
    return float2(c * uv.x - s * uv.y, c * uv.y + s * uv.x);
}

#ifndef BF_FLIGHT_GAUGES
float4 gaugeNeedle(float2 uv, float angle) {
    float2 coord = gaugeRotate(uv, angle) * float2(80,4.8) + 0.5;
    float3 rgb = needle.SampleBias(gaugeSampler, coord, mipBias).rgb;
    float mask = gaugeWindow(coord);
    return float4(mask * rgb, min(mask, max(rgb.r, max(rgb.g, rgb.b))));
}

// %126..356，前三位共享十进制循环地址，第四位仅参与可见性。
#endif

float4 gaugeRow(float2 offset, float value, uint columns) {
    float2 cell = offset * float2(52.0833321,35.714283);
    float2 inner = offset * float2(57.8703728,39.6825371);
    float4 edge = float4(3.38888907,2.27777791,1.16666663,0.0555555597);
    float4 scale = float4(1,0.1,0.01,0.001);
    float4 enabled = float4(1, saturate(floor(value - float3(9,99,999))));
    float2 atlas = 0;
    float visible = 0, trim = 0, bounds = 0;
    [unroll]
    for (uint i = 0; i < 4; ++i) {
        float2 uv = cell - float2(3.0 - i,0);
        float inside = gaugeWindow(uv);
        if (i < columns) {
            atlas += inside * (uv + float2(floor(floor(value * scale[i]) + 0.1),0));
        }
        visible = max(visible, enabled[i] * inside);
        float window = gaugeWindow(inner - float2(edge[i],edge.w));
        trim += window;
        if (i < columns) {
            bounds = max(bounds, window);
        }
    }
    return float4(atlas, visible * trim, bounds);
}

#ifdef BF_FLIGHT_GAUGES
// 6f6d1379 %29..214。两条滚动刻度、条带、斜纹和旋转盘共用第二组 UV。
float3 flightPanel(float2 uv, float2 panel, float4 values, float3 tint) {
    float3 base = lerp(activeDial.SampleBias(gaugeSampler, uv, mipBias).rgb,
        inactiveDial.SampleBias(gaugeSampler, uv, mipBias).rgb, float(values.z <= 0.3));
    float2 bar = float2(panel.x - 0.875 + values.w * 0.00555555569, (panel.y - 0.225) * 54);
    float x = (panel.x - 0.375) * 5;
    float stripe = (1 - saturate(x*x)) * float(bar.y > 0 && bar.y < 1)
        * ribbon.SampleBias(gaugeSampler, bar, mipBias).r;
    float2 horizontal = (panel.x - float2(0.195, 0.5125)) * 16 + 0.155;
    float2 vertical = ((panel.y + 0.424999952) - 2 * saturate((values.xy + 0.5) * 0.00146520149)) * 0.5 + 0.6;
    float2 left = float2(horizontal.x, vertical.x);
    float2 right = float2(horizontal.y, vertical.y);
    float fade = saturate((panel.y - 0.475000024) * 5 + 1) * 2 - 1;
    float mask = 1 - fade * fade;
    stripe += mask * (gaugeWindow(left) * leftScale.SampleBias(gaugeSampler, left, mipBias).g
        + gaugeWindow(right) * rightScale.SampleBias(gaugeSampler, right, mipBias).r);
    float2 mark = left + float2(-0.5, 0.559706986);
    float dash = round(frac(mark.x * 5 - 0.625 + mark.y * 160));
    float hatch = gaugeWindow(float2(mark.x * 8 - 1, mark.y)) * mask * 0.214041144;
    float2 dial = gaugeRotate(panel - float2(0.375,0.625), values.w * 0.0174532942 + 6.28318548);
    return base + stripe * tint + hatch * float3(1,dash,dash)
        + compass.SampleBias(dialSampler, dial * 4.2 + 0.5, mipBias).rgb;
}

// %215..346。蓝通道共用一次采样，两个窗口的权重相加。
float flightHands(float2 panel, float2 values) {
    float angle = 6.00393295 - (max(values.x * 0.539956808, 40) - 40) * 0.0286234021;
    float2 a = gaugeRotate(panel - 0.875, angle) * float2(80,4.8) + 0.5;
    float2 offset = panel - float2(0.375,0.875);
    float3 phase = 6.28318548 - frac(values.y * float3(0.003281, 0.00003281, 0.0003281)) * 6.28318548;
    float2 b = gaugeRotate(offset, phase.x) * float2(80,4.8) + 0.5;
    float2 c = gaugeRotate(offset, phase.y) * float2(50,4.3) + 0.5;
    float2 d = gaugeRotate(offset, phase.z) * float2(50,4.2) + 0.5;
    float inside = gaugeWindow(a);
    float blue = hands.SampleBias(dialSampler, a * inside, mipBias).b * (inside + gaugeWindow(b));
    float red = hands.SampleBias(dialSampler, c, mipBias).r * gaugeWindow(c);
    float green = hands.SampleBias(dialSampler, d, mipBias).g * gaugeWindow(d);
    return max(blue, max(red,green));
}

BfGBuffer flightGBuffer(BfGaugeVertex input) {
    float4 values = asfloat(gauge_words);
    values.y = max(0, values.y);
    float2 panel = input.uv.zw;
    float3 tint = asfloat(surface_words.xyz);
    float3 base = flightPanel(input.uv.xy, panel, values, tint);
    float hand = flightHands(panel, values.xy);
    // %347..752。中排使用四位，其余各三位。梯度来自原始 UV，裁剪在采样后应用。
    float4 a = gaugeRow(panel - float2(0.827,0.61), values.x, 3);
    float4 b = gaugeRow(panel - float2(0.837,0.36), values.y, 4);
    float4 c = gaugeRow(panel - float2(0.827,0.11), values.w, 3);
    float2 atlas = (a.xy + b.xy + c.xy) * float2(0.1,1);
    float digit = digits.SampleGrad(gaugeSampler, atlas, ddx_coarse(panel), ddy_coarse(panel)).r
        * max(0.02, max(a.z,max(b.z,c.z))) * max(a.w,max(b.w,c.w));
    float3 color = lerp(base, hand + digit * tint, max(hand,digit));
    float4 finish = finishMap.SampleBias(gaugeSampler, input.uv.xy * 1.5, mipBias);
    color = lerp(color, float3(0.374901682,0.343610287,0.25911516), finish.r);
    return bfProjectedOutput(normalize(input.normal), normalize(eye - input.world),
        float4(color,saturate(finish.a)), 0.5, 0, 1, 1);
}
#else
BfGBuffer gaugeGBuffer(BfGaugeVertex input) {
    float4 values = asfloat(gauge_words);
    float2 uv = input.uv.xy;
    float2 panel = input.uv.zw;
    float3 base = lerp(inactiveDial.SampleBias(gaugeSampler, uv, mipBias).rgb,
        activeDial.SampleBias(gaugeSampler, uv, mipBias).rgb, float(values.y > 0.3));
    float4 a = gaugeNeedle(panel - float2(0.625,0.875), 5.23598814 - values.w * 4.1887908);
    float4 b = gaugeNeedle(panel - float2(0.125,0.875), 5.23598814 - values.x * 0.0261799432);
    float4 upper = gaugeRow(panel - float2(0.827,0.61), values.x, 3);
    float4 lower = gaugeRow(panel - float2(0.827,0.11), values.z, 3);
    float2 atlas = (upper.xy + lower.xy) * float2(0.1,1);
    float digit = digits.SampleGrad(gaugeSampler, atlas, ddx(panel), ddy(panel)).r * max(0.02, max(upper.z, lower.z));
    float3 color = lerp(base, a.rgb + b.rgb + digit * asfloat(surface_words.xyz), max(digit, max(a.a,b.a)));
    float4 finish = finishMap.SampleBias(gaugeSampler, uv * 1.5, mipBias);
    color = lerp(color, float3(0.374901682,0.343610287,0.25911516), finish.r);
    return bfProjectedOutput(normalize(input.normal), normalize(eye - input.world),
        float4(color,saturate(finish.a)), 0.5, 0, 1, 1);
}
#endif
