// OceanCompose 6d8a51c9。主视图的室外投影按各层采样边界选取，不含远景阴影缓存和云层遮罩。
#ifndef BF_OCEAN_COMPOSE
[[vk::binding(0, 0)]] Texture2D<float> oceanDepth;
#endif
[[vk::binding(1, 0)]] Texture2D<float4> oceanNormals;
[[vk::binding(2, 0)]] Texture2D<float4> oceanRays;
[[vk::binding(3, 0)]] RWTexture2D<float4> oceanSunSpecular;
[[vk::binding(4, 0)]] RWTexture2D<float4> oceanSunDiffuse;

// 合成与逐项捕获共用同一乘加顺序，防止细小方向差异改变低粗糙度圆盘高光。
float3 oceanSunRelative(uint2 pixel, uint2 size, float depth) {
    float2 uv = (float2(pixel) + 0.5) / float2(size);
    float3 clip = float3(uv * float2(2, -2) + float2(-1, 1), depth);
    precise float3 relative = float3(bfUnprojectRow(unprojectX, clip), bfUnprojectRow(unprojectY, clip),
        bfUnprojectRow(unprojectZ, clip)) / bfUnprojectRow(unprojectW, clip);
    return relative;
}

float oceanSunVisibility(float3 relative) {
    if (shadowLayerCount == 0) {
        return 1;
    }
    float3 inner;
    uint layer = bfInnerShadow(relative, punctualEye, 2.0, inner);
    if (layer == 0) {
        return bfShadowKernel(nearShadowDepth, inner);
    }
    if (layer == 1) {
        return bfShadowKernel(middleShadowDepth, inner);
    }
    float3 q = bfShadowProject(relative + (punctualEye - shadowCenter));
    // %1606..1623 不检查 z 上界。84c0d1a 的室外海面核宽 3 经 627566a..56ab 进入 c180。
    if (min(min(q.x, q.y), min(q.z, 1 - max(q.x, q.y))) <= 1.0 / 65535.0) {
        return 1;
    }
    return bfShadowFilter(q);
}

void oceanSun(float3 relative, float4 nr, float3 ray, out float4 spec, out float4 scattering) {
    float3 view = -normalize(relative);
    float shadow = oceanSunVisibility(relative);
    float nl = saturate(dot(nr.xyz, lightDirection));
    float nv = abs(dot(nr.xyz, view));
    float3 diffuse = 0;
    float3 specular = 0;
    // %2106..2256。圆盘高光的 Fresnel 使用固定 0.0256。漫射项使用光源中心。
    if (nl > 0) {
        float roughness = max(nr.w, 0.04472136125);
        float alpha = max(roughness * roughness, 0.002);
        float3 incident = energy * (nl * shadow);
        diffuse = bfSunDiffuse(nr.xyz, view, nl, nv, alpha * alpha) * incident;
        specular = bfSunSpecular(nr.xyz, view, nv + 1e-5, alpha * alpha, 0.02560000122, incident);
    }
    // %2264..2301。c52.w 和 c51.w 分别取构造配置 +50、+40。探针项另算。
    float cosine = dot(-lightDirection, ray);
    float g = 0.3;
    float phase = (1 - g * g) * 0.07957746834 / pow(max(1 + g * g - 2 * cosine * g, 0), 1.5);
    spec = float4(specular * specularGain * 0.3183098733, shadow);
    scattering = float4(diffuse * (1 + 0.4 * (shadow - 1)) * phase, phase);
}

[numthreads(8, 8, 1)]
void evaluateOceanSun(uint3 id : SV_DispatchThreadID) {
    uint width, height;
    oceanDepth.GetDimensions(width, height);
    uint2 pixel = id.xy;
    if (any(pixel >= uint2(width, height))) {
        return;
    }
    float4 nr = oceanNormals.Load(int3(pixel, 0));
    if (!any(nr.xyz)) {
        oceanSunSpecular[pixel] = 0;
        oceanSunDiffuse[pixel] = 0;
        return;
    }
    float3 relative = oceanSunRelative(pixel, uint2(width, height), oceanDepth.Load(int3(pixel, 0)));
    float4 specular, diffuse;
    oceanSun(relative, nr, oceanRays.Load(int3(pixel, 0)).xyz, specular, diffuse);
    oceanSunSpecular[pixel] = specular;
    oceanSunDiffuse[pixel] = diffuse;
}
