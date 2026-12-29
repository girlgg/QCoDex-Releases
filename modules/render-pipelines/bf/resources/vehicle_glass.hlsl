// 27309814。bab1bf56 + 4c4837b1，独立观察不注入雾、间接光或距离淡出。
struct BfVehicleGlass {
    uint4 surface_words[13];
    uint4 collection_words[33];
    uint4 instance_words[2];
    float2 detail_uv_scale;
    float grime_uv_scale;
    uint draw_flags;
    uint finish_enabled;
    uint glass_layout;
    float finish_uv_scale;
};

[[vk::binding(0,1)]] ConstantBuffer<BfVehicleGlass> params;
[[vk::binding(2,1)]] SamplerState glassSampler;
[[vk::binding(1,1)]] Texture2D<float4> phaseMap;
[[vk::binding(3,1)]] Texture2D<float4> finishMap;
[[vk::binding(5,1)]] Texture2D<float4> dropsMap;
[[vk::binding(7,1)]] Texture2D<float4> grime;
[[vk::binding(9,1)]] Texture2D<float4> maskMap;

struct BfVehicleGlassVertex {
    float3 world : TEXCOORD0;
    float4 uv : TEXCOORD1;
    float3 normal : TEXCOORD2;
    float localY : TEXCOORD3;
    nointerpolation uint record : TEXCOORD4;
    nointerpolation uint selector : TEXCOORD5;
    float4 clip : SV_Position;
};

BfVehicleGlassVertex bfSkinGlass(BfVertex input, uint stride) {
    BfVehicleGlassVertex v;
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    v.record = (firstInstance + index) * stride;
    uint address = v.record + (stride - 68);
    uint base = bfTransformBase(address, false, 0);
    BfSkin skin = bfSkinInputs(address, input.vertex, 10, 12);
    float3 local = bfSkinPosition(address, input.vertex);
    v.world = bfSkinRelative(skin, base, local, 0);
    v.localY = local.y;
    v.normal = bfSkinDirection(skin, base, bfHalf4(bfStreamOffset(address, 2) + input.vertex * 8).xyz);
    v.uv = float4(bfHalf2(streams.Load(bfStreamOffset(address, 4) + input.vertex * 4)),
        bfHalf2(streams.Load(bfStreamOffset(address, 5) + input.vertex * 4)));
    v.selector = streams.Load(bfStreamOffset(address, 15) + input.vertex * 4) & 255;
    precise float3 relative = bfSkinPoint(skin, base, local) - eye;
    v.clip = float4(bfProjectRow(clipX, relative), bfProjectRow(clipY, relative),
        bfProjectRow(clipZ, relative), bfProjectRow(clipW, relative));
    return v;
}

BfVehicleGlassVertex skinVehicleGlass(BfVertex input) {
    return bfSkinGlass(input, 104);
}

// a9791e15 %78..131，直接从 t10、t12 读取四权重，无辅助骨骼地址。
BfVehicleGlassVertex skinCompactGlass(BfVertex input) {
    return bfSkinGlass(input, 100);
}

// 0c2cab0b，部件可见性来自 t10，%2336..2349 在插值前归一化法线。
// 435089ee 和 4c4837b1 的像素阶段有相同的指令与操作数。
BfVehicleGlassVertex bfObjectGlass(BfVertex input, uint slot, bool matrixPart) {
    BfRigidPosition p = bfRigidPosition(input, slot, 100, matrixPart);
    BfVehicleGlassVertex v;
    v.record = p.address - 32;
    v.world = p.world;
    v.localY = p.local.y;
    float3 normal = bfHalf4(bfStreamOffset(p.address, 2) + input.vertex * 8).xyz;
    v.normal = normalize(mul((float3x3)p.rows, normal));
    v.uv = float4(bfHalf2(streams.Load(bfStreamOffset(p.address, 4) + input.vertex * 4)),
        bfHalf2(streams.Load(bfStreamOffset(p.address, 5) + input.vertex * 4)));
    v.selector = streams.Load(bfStreamOffset(p.address, 15) + input.vertex * 4) & 255;
    v.clip = p.clip;
    return v;
}

BfVehicleGlassVertex rigidVehicleGlass(BfVertex input) {
    return bfObjectGlass(input, 10, false);
}

// 73952c1a %94..119 从 t10 取三行变换的索引，%295..301 在变换后加放置平移。
BfVehicleGlassVertex matrixVehicleGlass(BfVertex input) {
    return bfObjectGlass(input, 10, true);
}

BfVehicleGlassVertex staticVehicleGlass(BfVertex input) {
    return bfObjectGlass(input, 0, false);
}

struct BfVehicleGlassField {
    float4 clip : SV_Position;
    float4 uv : TEXCOORD0;
    float projectedW : TEXCOORD1;
    nointerpolation uint record : TEXCOORD2;
};

// 5c75a431 %365..395 和 %1616..1640。插值 W 在蒙皮前减去眼点，光栅位置在蒙皮后减。
BfVehicleGlassField bfVehicleField(BfVertex input, uint stride) {
    BfVehicleGlassField v;
    uint index = useInstanceAttribute != 0 ? input.attribute : input.instance;
    v.record = (firstInstance + index) * stride;
    uint address = v.record + stride - 68;
    uint base = bfTransformBase(address, false, 0);
    BfSkin skin = bfSkinInputs(address, input.vertex, 10, 12);
    float3 local = bfSkinPosition(address, input.vertex);
    v.uv = float4(bfHalf2(streams.Load(bfStreamOffset(address, 4) + input.vertex * 4)),
        bfHalf2(streams.Load(bfStreamOffset(address, 5) + input.vertex * 4)));
    v.projectedW = bfProjectRow(clipW, bfSkinRelative(skin, base, local, eye)) * projectionScale.z;
    precise float3 relative = bfSkinPoint(skin, base, local) - eye;
    v.clip = float4(bfProjectRow(clipX, relative), bfProjectRow(clipY, relative),
        bfProjectRow(clipZ, relative), bfProjectRow(clipW, relative));
    return v;
}

BfVehicleGlassField vehicleGlassField(BfVertex input) {
    return bfVehicleField(input, 104);
}

// 541815f0、1eb35db6、5fe66f3e 的变换地址位于 +32。预览将绘制投影和缩放取自同一相机。
BfVehicleGlassField compactGlassField(BfVertex input) {
    return bfVehicleField(input, 100);
}

// a3d6b91c %153..161 和 9d474498 %136..141 先减眼点。fa7a02e9 %159..164 先应用部件可见性。
BfVehicleGlassField bfObjectField(BfVertex input, uint slot, bool matrixPart) {
    BfRigidPosition p = bfRigidPosition(input, slot, 100, matrixPart);
    BfVehicleGlassField v;
    v.record = p.address - 32;
    v.uv = float4(bfHalf2(streams.Load(bfStreamOffset(p.address, 4) + input.vertex * 4)),
        bfHalf2(streams.Load(bfStreamOffset(p.address, 5) + input.vertex * 4)));
    precise float3 relative = bfRelative(p.rows, p.local, eye);
    if (matrixPart) {
        relative += transforms[bfTransformBase(p.address, false, 0) + 1].xyz;
    } else if (slot != 0) {
        relative = p.world - eye;
    }
    v.projectedW = bfProjectRow(clipW, relative) * projectionScale.z;
    v.clip = p.clip;
    return v;
}

BfVehicleGlassField matrixVehicleField(BfVertex input) {
    return bfObjectField(input, 10, true);
}

BfVehicleGlassField rigidVehicleField(BfVertex input) {
    return bfObjectField(input, 10, false);
}

BfVehicleGlassField staticVehicleField(BfVertex input) {
    return bfObjectField(input, 0, false);
}

// 9bcd9831 %16..80。可见度取独立视图的 1，偏移只取正分量，中心值按覆盖率预乘。
float4 vehicleGlassDistortion(BfVehicleGlassField v) : SV_Target0 {
    float3 finish = finishMap.Sample(glassSampler, v.uv.zw * asfloat(params.surface_words[11].z)).rgb;
    float enabled = float(instanceRecords.Load(v.record + 16) != 0);
    float dirt = grime.Sample(glassSampler, v.uv.xy * asfloat(params.surface_words[12].x)).g;
    float mask = maskMap.Sample(glassSampler, v.uv.xy).r;
    float alpha = saturate(max(max(dirt * 0.125, mask), finish.b * enabled));
    float2 delta = max(0, (finish.rg - 0.5) * 0.01 * enabled);
    float2 offset = 0.5 * (projectionScale.xy * delta / v.projectedW);
    offset = clamp(offset, -distortionPack.xy, distortionPack.xy);
    return float4(offset * distortionPack.zw + 0.5 * alpha, 0, alpha);
}

BfGlassSources vehicleGlassForward(BfVehicleGlassVertex v) {
    float3 view = normalize(eye - v.world);
    float3 axis = normalize(v.normal);
    float4 transform = asfloat(params.surface_words[8]);
    float4 detail = asfloat(params.surface_words[9]);
    float4 film = asfloat(params.surface_words[10]);
    float4 surface = asfloat(params.surface_words[11]);
    // %132..295。未归一化的插值列仅用于角度幂，色相和透射使用单位法线。
    float incidence = dot(axis, view);
    float power = pow(1 - saturate(dot(v.normal,view)), detail.w < 0 ? detail.w + 5 : detail.w);
    float fade = detail.w < 0 ? 1 - power : power;
    float3 reflection = 0.04;
    if (params.surface_words[10].z) {
        float noise = phaseMap.SampleBias(glassSampler, v.uv.xy * 3 * transform.zw + transform.xy, mipBias).r;
        float offset = (abs(view.x) * 0.5 + 1) * film.w * noise + surface.x;
        float cycle = frac((3 - 2 * incidence) * offset + film.y);
        reflection += fade * (0.46 + film.x * 0.5 * cos((cycle + float3(2.0/3,1.0/3,0)) * 6.28318548));
    }
    float3 color = reflection * (1 - saturate(1 - detail.z * 10));
    float3 tint = params.surface_words[11].y ? asfloat(params.surface_words[min(v.selector,7u)].xyz)
        : asfloat(instanceRecords.Load3(v.record + 4));
    bool enabled = instanceRecords.Load(v.record + 16) != 0;
    float3 finish = finishMap.SampleBias(glassSampler, v.uv.zw * surface.z, mipBias).rgb;
    float amount = enabled ? finish.b : 0;
    color = lerp(color, lerp(tint, reflection, detail.z * 0.8 * (params.surface_words[10].z ? fade : 0)), amount);
    float2 dirt = grime.SampleBias(glassSampler, v.uv.xy * asfloat(params.surface_words[12].x), mipBias).rg;
    float mask = maskMap.SampleBias(glassSampler, v.uv.xy, mipBias).r;
    float coverage = max(max(dirt.r,dirt.g),mask);
    color = lerp(color, float3(0.195116103,0.178867504,0.130082175), coverage);

    // %316..492。雨滴时间与局部高度阈值两种分支共享导数基。
    float3 neutral = float3(0.5,0.5,1);
    float4 drops = dropsMap.SampleBias(glassSampler, v.uv.zw * 32 * detail.xy, mipBias);
    float level = max(v.localY,0) + 0.1 + surface.w - asfloat(instanceRecords.Load(v.record));
    float wet = 1 - smoothstep(0,1,level * 10);
    float pulse = params.collection_words[0].y ? 1 - saturate(frac(drops.b + phase * 0.1) * 6 - 1)
        : float(drops.b >= 1.01 - wet * 0.25);
    float3 local = lerp(enabled ? finish : neutral, drops.rgb,
        pulse * saturate(drops.a * 1.2 - 0.1) * saturate(1 + axis.y));
    local = 2 * lerp(local, neutral, 0.619) - 1;
    float3 normal = normalize(bfDerivativeNormal(ddx_coarse(v.world), ddy_coarse(v.world),
        ddx_coarse(v.uv.zw), ddy_coarse(v.uv.zw), axis, local));
    float metal = saturate(detail.z * (1 - coverage));
    float scalar = saturate(saturate(1 - coverage * 0.7) * (1 - amount));
    float opacity = max(max(dirt.g * 0.125,mask),amount);
    float3 transmission = lerp(asfloat(instanceRecords.Load3(v.record + 20)), tint, saturate(incidence));
    return bfGlassOutput(v.world,normal,view,saturate(color),0.5,metal,scalar,opacity,saturate(transmission),0);
}
