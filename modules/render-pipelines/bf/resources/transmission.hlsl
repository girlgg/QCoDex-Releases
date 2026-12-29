struct BfGlassSources {
    [[vk::location(0), vk::index(0)]] float4 radiance : SV_Target0;
    [[vk::location(0), vk::index(1)]] float4 transmission : SV_Target1;
};

// 613ad30..613b3ff 的宽 5 核，矩阵外补零。613b6cc..613b7a8 选择宽度。
// 23e06ae6 %568..675 以相邻四个权重生成每个比较样本的系数。
float bfForwardWeight(uint x, uint y, float4 factors) {
    static const float kernel[49] = {
        0, 0, 0, 0, 0, 0, 0,
        0, 1, 2, 2, 2, 1, 0,
        0, 2, 3, 4, 3, 2, 0,
        0, 2, 4, 5, 4, 2, 0,
        0, 2, 3, 4, 3, 2, 0,
        0, 1, 2, 2, 2, 1, 0,
        0, 0, 0, 0, 0, 0, 0
    };
    uint i = y * 7 + x;
    float4 quad = float4(kernel[i], kernel[i+1], kernel[i+7], kernel[i+8]);
    return dot(quad / 61.0, factors);
}

float bfForwardKernel(Texture2D<float> depthMap, float3 q) {
    uint width, height;
    depthMap.GetDimensions(width, height);
    float2 size = float2(width, height);
    float2 r = q.xy * size - 0.5;
    float2 f = frac(r);
    float4 factors = float4(f.x, 1-f.x, f.x, 1-f.x) * float4(f.yy, 1-f.yy);
    float2 start = floor(r) - 1;
    float visibility = 0;
    [unroll] for (uint y = 0; y < 5; y += 2) {
        [unroll] for (uint x = 0; x < 5; x += 2) {
            float4 weights = float4(bfForwardWeight(x, y, factors), bfForwardWeight(x+1, y, factors),
                bfForwardWeight(x, y+1, factors), bfForwardWeight(x+1, y+1, factors));
            float4 samples = depthMap.GatherCmp(shadowSampler, (start + float2(x, y)) / size, q.z);
            visibility += dot(samples.wzxy, weights);
        }
    }
    return saturate(visibility);
}

float bfForwardVisibility(float3 world) {
    if (shadowLayerCount == 0) {
        return 1;
    }
    float3 inner;
    uint layer = bfInnerShadow(world, 0, 3.0, inner);
    if (layer == 0) {
        return bfForwardKernel(nearShadowDepth, inner);
    }
    if (layer == 1) {
        return bfForwardKernel(middleShadowDepth, inner);
    }
    // %548..553 未对外层 z 使用上界。
    float3 q = bfShadowProject(world - shadowCenter);
    if (min(min(q.x, q.y), min(q.z, 1 - max(q.x, q.y))) <= 1.0 / 65535.0) {
        return 1;
    }
    return bfForwardKernel(shadowDepth, q);
}

float3 bfTransparentLocal(float3 world, float3 normal, float3 view, float3 diffuseColor,
                          float3 f0, float roughness, float nv, float fgY) {
    float3 radiance = 0;
    if (punctualCount != 0 || rectangleCount != 0 || areaSpotCount != 0) {
        float3 relative = world - punctualEye;
        float3 fg = preIntegratedFG.SampleLevel(fgSampler, float2(saturate(nv), fgY), 0).xyz;
        if (punctualCount != 0) {
            float3 localDiffuse, localSpecular;
            radiance += bfLocalDirect(0, 0, 0, 0, relative, normal, view, abs(nv), roughness, diffuseColor, f0, fg.x, 255,
                (BfSkinLayer)0, localDiffuse, localSpecular);
        }
        float3 areaDiffuse = 0, areaSpecular = 0;
        if (areaSpotCount != 0) {
            radiance += bfAreaDirect(true, relative, normal, view, saturate(nv), roughness, diffuseColor, f0, fg, 255,
                (BfSkinLayer)0, areaDiffuse, areaSpecular);
        }
        if (rectangleCount != 0) {
            radiance += bfAreaDirect(false, relative, normal, view, saturate(nv), roughness, diffuseColor, f0, fg, 255,
                (BfSkinLayer)0, areaDiffuse, areaSpecular);
        }
    }
    return radiance;
}

// 两种透明目标共享直接光计算。单目标路径将覆盖率留到输出时作用于完整辐亮度。
float3 bfTransparentLighting(float3 world, float3 normal, float3 view, float3 color, float3 f0, float metal,
    float roughness, float nv, float weight) {
    float3 radiance = 0;
    float nl = saturate(dot(normal, lightDirection));
    if (nl > 0) {
        // %5607..5862。方向光分支，金属输入倍率和输出辐亮度倍率均为一。
        float alpha = max(roughness * roughness, 0.002);
        // 23e06ae6 %833、%910、%5550..5553，云影关闭时只调制太阳入射项。
        float3 incident = (bfForwardVisibility(world) * nl) * energy;
        float3 diffuse = bfSunDiffuse(normal, view, nl, abs(nv), alpha * alpha) * incident;
        float3 specular = bfSunSpecular(normal, view, abs(nv) + 1e-5, alpha * alpha, f0, incident);
        float integral = preIntegratedFG.SampleLevel(fgSampler, float2(saturate(nv), roughness * roughness), 0).x;
        float3 compensation = 1 + (rcp(integral) - 1) * f0;
        radiance = (color * (1 - metal) * diffuse * weight + specular * specularGain * compensation) * 0.318309886;
    }
    // ff4fe106 %5763..5862。权重只乘漫反射，保留材质逐通道透射。
    return radiance + bfTransparentLocal(world, normal, view, color * (1 - metal) * weight,
                                         f0, roughness, nv, roughness * roughness);
}

float3 bfTransparentDisplay(float3 color, float3 normal, float roughness, float3 f0) {
    return materialView == 1 ? color : materialView == 2 ? normal * 0.5 + 0.5 :
        materialView == 3 ? roughness.xxx : f0;
}

// ff4fe106 %5575..5872、535b1256 %5405..5714。保留有色透射和标量透射的区别。
BfGlassSources bfGlassOutput(float3 world, float3 normal, float3 view, float3 color, float coefficient, float metal,
    float scalar, float opacity, float3 tint, float3 emission) {
    float3 f0 = lerp(0.16 * coefficient * coefficient, color, metal);
    float roughness = 1 - scalar;
    float nv = dot(normal, view);
    float weight = max(saturate(opacity), max(f0.x, max(f0.y, f0.z)));
    weight += bfFifthPower(1 - abs(nv)) * (1 - weight);
    BfGlassSources result;
    if (materialView != 0) {
        float3 display = bfTransparentDisplay(color, normal, roughness, f0);
        result.radiance = float4(display, 1);
        result.transmission = float4(0, 0, 0, 1);
        return result;
    }
    float3 radiance = bfTransparentLighting(world, normal, view, color, f0, metal, roughness, nv, weight);
    result.radiance = float4(radiance + emission, 1);
    result.transmission = float4(saturate((1 - weight) * tint), 1);
    return result;
}
