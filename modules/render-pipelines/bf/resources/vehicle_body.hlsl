// cab4cfa7，取表面实例中同源的损伤字段。
void vehicleCoverage(BfVehicleVertex v) {
    uint p = v.address;
    bfVehicleMask(v.local, v.uv, v.markings.zw, float(v.channels.a <= 0.5), v.clip.xy,
        float4(vehicleScalar(p,488), vehicleScalar(p,480), vehicleScalar(p,484), vehicleScalar(p,476)),
        float4(vehicleScalar(p,564), vehicleScalar(p,336), vehicleScalar(p,20), vehicleScalar(p,376)),
        instanceRecords.Load(p + 52), mipBias);
}

// 60d7f3f2 %65..702。R 的四段阈值选择无固定步长的实例字段，A 决定正反两组颜色。
BfGBuffer vehicleBody(BfVehicleVertex v) {
    uint p = v.address;
    uint region = v.channels.x < 0.625 ? 0 : v.channels.x < 0.75 ? 1 : v.channels.x < 0.875 ? 2 : 3;
    bool first = v.channels.a > 0.5;
    float secondary = first ? 0 : 1;
    uint4 location = region == 0 ? uint4(540,160,248,152) : region == 1 ? uint4(364,212,512,116)
        : region == 2 ? uint4(368,532,144,560) : uint4(340,556,140,320);
    uint4 colors = region == 0 ? uint4(220,616,296,656) : region == 1 ? uint4(124,592,644,92)
        : region == 2 ? uint4(352,604,172,8) : uint4(284,580,324,516);
    uint4 levels = region == 0 ? uint4(496,388,276,628) : region == 1 ? uint4(208,108,256,32)
        : region == 2 ? uint4(528,76,272,264) : uint4(216,104,168,164);
    uint gainAt = uint4(372,504,380,232)[region];
    float2 uv = v.uv.xy;
    float2 base = surface_words[23].y ? v.uv.zw : uv;
    float2 detail = v.uv.zw * asfloat(surface_words[18].yz);
    float4 albedo = tex47.SampleBias(bodySampler, base, mipBias);
    float4 nmt = tex46.SampleBias(bodySampler, base, mipBias);
    float4 pattern = tex4.SampleBias(bodySampler, detail * vehicleScalar(p,156), mipBias);
    bool activeRegion = instanceRecords.Load(p + location.x) != 0;
    float enabled = float(activeRegion && all(vehicleColor(p,196) == 0));
    float gain = vehicleScalar(p, location.w);
    float amount = vehicleScalar(p, location.z);
    float3 color = lerp(albedo.rgb, (gain * albedo.b).xxx, saturate(nmt.a * 50) * float(gain >= 0.001) * enabled);
    bool metalPattern = instanceRecords.Load(p + 344) != 0;
    bool glossPattern = instanceRecords.Load(p + 84) != 0;
    float alpha = metalPattern || glossPattern ? 1 : pattern.a;
    float threshold = vehicleScalar(p, location.y) * 1.96;
    float lo = saturate(threshold - 0.981);
    float w = saturate((nmt.a - lo) / (saturate(threshold + 0.0199999809) - lo));
    float coverage = saturate(enabled * w * float(amount <= 0.99));
    color = lerp(color, pattern.rgb, coverage * saturate(alpha));
    float mask = saturate(float(nmt.a > 0) * amount * enabled * w);
    color = lerp(color, vehicleColor(p,first ? colors.x : colors.y), mask);

    uint index = min(v.selector, 7u);
    bool grain = v.selector < 2 && surface_words[index].x != 0;
    float2 tiled = detail * asfloat(surface_words[index + 8].x);
    float4 a = tex44.SampleBias(bodySampler, tiled, mipBias);
    float4 b = tex43.SampleBias(bodySampler, tiled, mipBias);
    float4 textureLayer = v.selector == 0 ? a : b;
    if (grain) {
        color *= 2 * textureLayer.b;
    }
    float4 control = tex45.SampleBias(bodySampler, uv, mipBias);
    if (surface_words[23].z) {
        float4 edges = float4(asfloat(surface_words[22].yzw), asfloat(surface_words[23].x));
        control.rgb = 1 - float3(float(v.local.y > 0), smoothstep(edges.x, edges.z, v.local.y),
            smoothstep(edges.y, edges.w, v.local.y));
    }
    float width = vehicleScalar(p,136);
    float green = abs(width) > 1.52587891e-5 ? saturate((control.g - 1 + width) / width) : 0;
    bool gated = instanceRecords.Load(p + 308) != 0;
    float red = vehicleRamp(control.r, vehicleScalar(p,24)) * (first ? vehicleScalar(p,activeRegion ? gainAt : 28) : 1);
    if (gated) {
        red *= w * float(activeRegion);
    }
    bool tint = surface_words[18].w == 0;
    if (tint) {
        float3 rgb = activeRegion ? vehicleColor(p, first ? colors.z : colors.w) : vehicleColor(p, first ? 36 : 632);
        color = lerp(lerp(color, vehicleColor(p,544), green), rgb, red);
    }
    float metal = lerp(nmt.b, vehicleScalar(p,80) * (metalPattern ? pattern.a : 1), saturate(alpha) * coverage);
    float m = vehicleScalar(p, first ? levels.w : levels.z);
    metal = lerp(metal, first ? m : saturate(2 * m - 1 + nmt.b), mask);
    if (tint) {
        metal = saturate(metal + red * (activeRegion && gated ? float(m >= 0.01) : secondary));
    }
    float gloss = lerp(albedo.a, vehicleOverlay(albedo.a, vehicleScalar(p,56) * (glossPattern ? pattern.a : 1)), coverage * alpha);
    float g = vehicleScalar(p, first ? levels.y : levels.x);
    g += (g * albedo.a - g) * 0.1 * saturate(g * 2 - 1);
    gloss = lerp(gloss, vehicleOverlay(gloss, g), mask);
    if (grain) {
        gloss *= 2 * textureLayer.a;
    }
    if (tint) {
        gloss = lerp(lerp(gloss, vehicleScalar(p,0), green), vehicleScalar(p,first ? 88 : 268), red);
    }

    // %703..949，三张标记按顶点蓝通道互斥选择。
    if (instanceRecords.Load(p + 252) && all(v.markings.xy >= 0) && all(v.markings.xy <= 1) && v.channels.z < 0.875) {
        uint slot = v.channels.z < 0.625 ? 0 : v.channels.z < 0.75 ? 1 : 2;
        if (instanceRecords.Load(p + uint3(280,396,536)[slot])) {
            float4 decal = slot == 0 ? tex3.SampleBias(bodySampler, v.markings.xy, mipBias)
                : slot == 1 ? tex2.SampleBias(bodySampler, v.markings.xy, mipBias)
                            : tex36.SampleBias(bodySampler, v.markings.xy, mipBias);
            float level = slot == 0 ? vehicleScalar(p,120) : slot == 1 ? vehicleScalar(p,572) : asfloat(surface_words[20].x);
            color = lerp(color, decal.rgb, decal.a);
            metal *= 1 - decal.a;
            gloss = lerp(gloss, vehicleOverlay(gloss, level), decal.a);
        }
    }
    float2 wearUV = surface_words[19].y ? v.uv.zw : surface_words[19].z ? v.markings.zw : uv;
    float wearBase = tint ? tex35.SampleBias(bodySampler, wearUV, mipBias).b : control.r;
    uint material = surface_words[18].x;
    float4 wear = tex34.SampleBias(bodySampler, float3(v.uv.zw * asfloat(surface_words[19].w), asint(material)), mipBias);

    // %969..1164，按原始局部方向和命中侧计算漆面损耗。
    float3 axis = all(v.local == 0) ? 0 : normalize(v.local);
    float4 directional = float4(vehicleScalar(p,564), vehicleScalar(p,336), vehicleScalar(p,20), vehicleScalar(p,376));
    float top = max(max(vehicleScalar(p,488),vehicleScalar(p,480)),max(vehicleScalar(p,484),vehicleScalar(p,476)));
    float damage = saturate(dot(directional, saturate(float4(axis.z,-axis.z,axis.x,-axis.x))) + top * saturate(axis.y));
    bool uniformWear = instanceRecords.Load(p + 52) == 0 || surface_words[19].x != 0;
    float level = vehicleOverlay(wearBase, wear.a);
    float amountAtPoint = uniformWear ? 1 : damage;
    level = uniformWear ? max(level, saturate(min(level, 0.99))) : saturate(min(level, 0.99));
    float edge = 1 - saturate(amountAtPoint) * (uniformWear ? 0.5 : 0.45);
    float patch = smoothstep(edge, saturate(edge + 0.4), level);
    float dark = smoothstep(0,1,2 * (level - (1 - amountAtPoint) * (1 - amountAtPoint)));
    float chip = float(wear.b >= max(1.01 - damage * secondary * (0.5 + 0.5 * saturate(2 * level - 0.5)), 0.05));
    float hole = chip * float(wear.a >= 0.95);
    bool special = material == 2;
    color = lerp(color, 0.0264245067, dark);
    float3 paint = float3(0.0732389539,0.0680541247,0.063473925) +
        secondary * (special ? float3(0.0760681331,0.0923490375,0.00479836017) : float3(0.157013804,0.160928547,0.150023609));
    color = lerp(color, paint * (0.7 * wear.a + 0.3), patch);
    color = lerp(color, special ? float3(0.0321820527,0.0322215259,0.0308567565) : 0.201055944, chip);
    float ao = lerp(control.a, saturate(control.a - 0.5), chip * float(wear.a >= 0.9));
    float2 micro = grain ? 0.421875 + 0.15625 * saturate(textureLayer.rg) : 0.5;
    micro = lerp(micro, wear.rg * 2 * micro, max(chip,saturate(patch * 4)) * (float(wear.b < 0.05) + chip));
    metal = min(1, metal * (1 - dark) + (special ? 0 : chip));
    gloss = saturate(lerp(gloss, gloss * saturate(wear.a - 0.5 * hole), min(1, patch + dark + chip)) +
        (special ? -0.1 : 0.3) * chip);
    float coefficient = 0.5;

    // %1165..1547，沉积、湿润、滴水与流动分别影响各通道。
    if (surface_words[20].y != 0) {
        float source = min(control.b, 0.95);
        float height = asfloat(surface_words[21].x) + max(v.local.y, 0);
        float low = 1 - saturate(source);
        uint mode = surface_words[21].y;
        float extent = mode == 0 ? height * low : mode == 1 ? 1 - saturate(dot(v.local.yz,v.local.yz) * 4.44444466)
            : mode == 2 ? height : mode == 3 ? asfloat(surface_words[21].x) + low : 0;
        float wet = saturate(1 - smoothstep(0,1,(extent + 0.1 - vehicleScalar(p,4)) * 10));
        bool rain = collection_words[0].y != 0;
        float film = max(float(rain), wet);
        float3 background = asfloat(collection_words[6].yzw);
        float3 deposit = lerp(bfGlobalTint(collection_words[3].xyz), background, max(vehicleScalar(p,392),film));
        float noise = tex37.SampleBias(bodySampler, detail * 2, mipBias).r;
        float load = vehicleScalar(p,48);
        float facing = surface_words[20].z ?
            (ao * 0.25 - 0.125) * (max(max(directional.x,directional.y),max(directional.z,directional.w)) + load) * saturate(v.normalY) : 0;
        float dirt = max(facing, saturate(source + 0.5 * (1 - ao)) * load) * noise;
        color = lerp(color, deposit, dirt);
        float4 smear = tex38.SampleBias(bodySampler, detail * asfloat(collection_words[7].w), mipBias);
        float spread = vehicleOverlay(source, smear.a);
        float thick = float(spread > 1 - 0.972500026 * vehicleScalar(p,148));
        float thin = float(spread > 1 - 0.985 * vehicleScalar(p,148));
        color = lerp(color, (2 - thick) * (0.5 + smear.b) * background, thin);
        float dust = vehicleRamp(saturate(noise * noise * noise) * v.normalY, vehicleScalar(p,316));
        color = lerp(color, asfloat(collection_words[15].xyz), dust);
        float3 stains = lerp(float3(0.02842604,0.0307134446,0), asfloat(collection_words[16].xyz), saturate(2 * smear.a - 1));
        float stain = vehicleScalar(p,404);
        if (smear.a > 1 - 0.5 * stain) {
            color = stains;
        }
        float wetMask = tex40.SampleBias(bodySampler, detail * 4.8, mipBias).r;
        float wetArea = vehicleRamp(wetMask, film);
        float4 drops = tex39.SampleBias(bodySampler, detail * 32, mipBias);
        float pulse = rain ? 1 - saturate(frac(drops.b + phase * 0.1) * 6 - 1) : float(drops.b >= 1.01 - wet * 0.25);
        float up = normalize(float3(v.rowX.z,v.rowY.z,v.rowZ.z)).y;
        float expose = 1 - abs(clamp(up,-1,0));
        float droplets = saturate(drops.a * 1.2 - 0.1) * float(ao >= 0.572) * pulse * expose;
        float4 flowMap = tex41.SampleBias(bodySampler, detail * 8, mipBias);
        float flow = 0;
        if (surface_words[20].w) {
            // 独立视图的流动时钟与其他材质动画同取帧时间。
            float f = 1 - frac(flowMap.b * 0.955739975 - phase * 0.15);
            flow = saturate((0.100000024 - up) * 9.99999809) * expose * (flowMap.a - saturate(4 * f - 1) * flowMap.a) * film;
        }
        float water = saturate(max(max(wetArea,droplets),flow));
        color = lerp(color, color * (asfloat(collection_words[0].w) + 0.2), water);
        micro = lerp(micro, smear.rg, thick);
        if (smear.a > 1 - 0.25 * stain) {
            micro = 1 - smear.rg;
        }
        micro = lerp(lerp(micro, drops.rg, droplets), flowMap.rg, flow);
        metal *= 1 - thick;
        coefficient = lerp(0.5 - 0.143622726 * thick, 0.356, water);
        gloss = lerp(gloss * (1 - dirt), 0.65 + (1 + thick) * smear.b * 0.15, thin) * (1 - dust);
        gloss = saturate(max(max(lerp(gloss, saturate(wetMask * 0.1 + 0.9), wetArea), droplets), flow));
        ao = lerp(ao, smear.b, thick);
    }

    // %1558..2194，覆盖与法线梯度共同决定最终 G-Buffer。
    float4 raw = material == 1 || material == 2 ? albedo * (1 - hole) : albedo;
    float cut = surface_words[22].x == 0 ? saturate((0.003 - raw.r - raw.g - raw.b) * 333.333344)
        : surface_words[22].x == 1 ? saturate((0.015 - raw.a) * 66.6666718) : 0;
    float3 n = mul(float3x3(v.rowX,v.rowY,v.rowZ), bfProjectedNormal(nmt.rg));
    n = bfThirdNormal(v.world, v.uv.zw, n, bfProjectedNormal(micro));
    float3 unit = normalize(n);
    float3 dx = ddx_fine(unit), dy = ddy_fine(unit);
    float variance = min((dot(dx, dx) + dot(dy, dy)) * 0.159154937, 0.18);
    float roughness = 1 - saturate(gloss * (1 - cut));
    float square = roughness * roughness;
    float scalar = 1 - sqrt(sqrt(saturate(square * square + variance)));
    BfGBuffer result = bfProjectedOutput(n, normalize(eye - v.world), float4(color * (1 - cut), scalar), coefficient,
        metal * (1 - cut), saturate(ao * (1 - cut)), 1);
#ifdef BF_LIGHTMAP
    // 514fb725 %2284..2304、%2484..2489。准备阶段只发布无损且未启用动态发光的实例。
    if (v.lightmap.w > 0) {
        result.radiance = float4(bfSingleDirection(v.lightmapUV, v.lightmap, n) * characterLight.w, 0);
    }
#endif
    return result;
}
