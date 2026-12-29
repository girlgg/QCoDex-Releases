// 38f6307d 与 013202c3 的共同覆盖计算。阴影只有一组 UV，无顶点 Alpha 门控和视图 mip 偏移。
void bfVehicleMask(float3 local, float4 uvSet, float2 fourth, float gate, float2 pixelPosition,
    float4 topValues, float4 sideValues, uint flags, float bias) {
    uint4 config = mask_words[0];
    uint4 layer = mask_words[1];
    uint4 mode = mask_words[2];
    float coverage = 1;
    if (layer.w) {
        float wear;
        if (config.z) {
            wear = tex45.SampleBias(bodySampler, uvSet.xy, bias).r;
            if (mask_words[3].w) {
                wear = float(local.y <= 0);
            }
        } else {
            float2 uv = layer.x ? uvSet.zw : layer.y ? fourth : uvSet.xy;
            wear = tex35.SampleBias(bodySampler, uv, bias).b;
        }
        float2 marks = tex34.SampleBias(bodySampler, float3(uvSet.zw * asfloat(layer.z), int(config.y)), bias).ba;
        float intensity = vehicleOverlay(wear, marks.y);
        float3 axis = any(local != 0) ? normalize(local) : 0;
        float top = max(max(topValues.x,topValues.y), max(topValues.z,topValues.w));
        float side = dot(sideValues,
            saturate(float4(axis.z, -axis.z, axis.x, -axis.x)));
        float amount = saturate(side + top * saturate(axis.y)) * gate;
        float level = clamp(intensity, 0, 0.99);
        if (config.w || flags) {
            level = max(level, intensity);
        }
        float threshold = max(1.01 - amount * (0.5 + 0.5 * saturate(2 * level - 0.5)), 0.05);
        float cut = float(marks.x >= threshold && marks.y >= 0.95);
        float4 sampleColor = tex47.SampleBias(bodySampler, mask_words[3].z ? uvSet.zw : uvSet.xy, bias);
        if (config.y == 1 || config.y == 2) {
            sampleColor *= 1 - cut;
        }
        if (mode.y == 0) {
            coverage = 1 - saturate((sampleColor.g - 0.003 + sampleColor.r + sampleColor.b) * -333.333344);
        } else if (mode.y == 1) {
            coverage = 1 - saturate((sampleColor.a - 0.015) * -66.6666718);
        }
    }
    if (mode.x) {
        static const float thresholds[16] = {1,9,3,11,13,5,15,7,4,12,2,10,16,8,14,6};
        uint2 pixel = uint2(max(0, pixelPosition)) % 4;
        coverage -= thresholds[4 * pixel.x + pixel.y] / 17;
    }
    clip(coverage - asfloat(config.x));
}

#ifdef BF_VEHICLE_SHADOW
void vehicleShadowCoverage(BfVehicleShadowVertex v) {
    bfVehicleMask(v.local, v.uv.xyxy, v.uv, 1, v.clip.xy,
        asfloat(damage_words[1].wyzx), asfloat(uint4(damage_words[2].x,damage_words[0].z,damage_words[0].xw)),
        damage_words[0].y, 0);
}
#endif
