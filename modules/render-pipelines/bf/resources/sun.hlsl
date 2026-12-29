// 48066959 %628..802 与 c5eb3c8d %649..817，分块光照中两类表面的共同方向光项。
// 独立观察使用单层方向光阴影，局部点灯不采样阴影，静态环境辐照度在材质响应前写入。
[[vk::binding(5, 0)]] Texture2D<float> bfDepth;
// 原始 RT3 的 W 仍用于覆盖判定。合成后的 W 由混合状态写零。
[[vk::binding(35, 0)]] Texture2D<float4> incidentRadiance;
[[vk::binding(21, 0)]] RWTexture2D<float> visibilityOutput;
[[vk::binding(71, 0), vk::image_format("rg8")]] RWTexture2D<float2> softVisibilityOutput;
[[vk::binding(22, 0)]] Texture2D<float2> sunVisibility;

cbuffer BfGrid : register(b11) {
    uint gridBase : packoffset(c0.x);
    uint gridWidth : packoffset(c0.y);
    float4 transmissionVariance[8] : packoffset(c1);
    float4 transmissionScale[8] : packoffset(c9);
    uint4 transmissionFlags : packoffset(c17);
};

// 9a572223 %110..159。透射启用和自动厚度来自不同的位集。
bool bfTransmissionSurface(float4 surface) {
    uint category = uint(surface.w * 255 + 0.5) & 15;
    return category == 1 || category == 2 || category == 6;
}

float2 bfShadowProfile(float4 surface) {
    uint index = uint(saturate(surface.x) * 255 + 0.5) >> 5;
    uint bit = 1u << index;
    if (!bfTransmissionSurface(surface) || (transmissionFlags.x & bit) == 0) {
        return 0;
    }
    float4 profile = transmissionScale[index];
    return float2(profile.w, (transmissionFlags.y & bit) != 0 ? profile.z : 0);
}


[[vk::binding(70, 0)]] StructuredBuffer<uint> shadowNoise;
[[vk::binding(72, 0)]] Texture2D<uint> shadowStencil;

// 9a572223 %630..649 的 FineX/FineY 取同一像素对。相邻像素沿用当前层的投影。
float3 bfShadowNeighbour(uint2 pixel, uint2 size, uint layer, float3 center) {
    if (any(pixel >= size)) {
        return center;
    }
    float depth = bfDepth.Load(int3(pixel, 0));
    if (depth <= 0) {
        return center;
    }
    float3 clip = float3((pixel + 0.5) / size * float2(2, -2) + float2(-1, 1), depth);
    precise float3 relative = float3(bfUnprojectRow(unprojectX, clip), bfUnprojectRow(unprojectY, clip),
        bfUnprojectRow(unprojectZ, clip)) * rcp(bfUnprojectRow(unprojectW, clip));
    float3 q = layer == 2 ? bfShadowProject(relative + (cameraEye - shadowCenter))
                          : bfInnerProjection(relative, cameraEye, layer);
    if (layer != 0) {
        q.z -= bfShadowProfile(attributes.Load(int3(pixel, 0))).x * shadowDepthScale[layer - 1];
    }
    return q;
}

float2 bfShadowRotate(float2 v, float2 noise) {
    return float2(v.x * noise.y + v.y * noise.x, v.y * noise.y - v.x * noise.x);
}

// 9a572223 %602..744，0130cd7b %235..365。原始 RG16_UNORM 不做单位圆归一化。
float bfSoftShadow(Texture2D<float> map, float3 q, uint layer, uint2 pixel, uint2 size) {
    uint w, h;
    map.GetDimensions(w, h);
    float2 dxSign = 1.0 - 2.0 * (pixel & 1u);
    float3 dx = (bfShadowNeighbour(pixel ^ uint2(1, 0), size, layer, q) - q) * dxSign.x;
    float3 dy = (bfShadowNeighbour(pixel ^ uint2(0, 1), size, layer, q) - q) * dxSign.y;
    float det = dx.x * dy.y - dy.x * dx.y;
    float2 gradient = det != 0 ? saturate(float2(dy.y * dx.z - dy.z * dx.y, dy.z * dx.x - dy.x * dx.z) / det) : 0;
    uint index = (asuint(shadowScale.w) & 63u) * 16384 + (pixel.y & 127u) * 128 + (pixel.x & 127u);
    uint bits = shadowNoise[index];
    float2 noise = float2(bits & 65535u, bits >> 16) * (2.0 / 65535.0) - 1.0;
    float scale = shadowScale[layer] / float(w);
    float search = scale * shadowSamples.w;
    float sum = 0, count = 0;
    [loop] for (uint i = 0; i < uint(shadowSamples.y); ++i) {
        float f = (float(i) + 0.5) / shadowSamples.y;
        float2 delta = bfShadowRotate(shadowDisk[i % 36].xy * search * (f * f), noise);
        int2 texel = clamp(int2(floor((q.xy + delta) * float2(w, h))), int2(0, 0), int2(w, h) - 1);
        float blocker = map.Load(int3(texel, 0));
        if (blocker - q.z >= dot(gradient, delta)) {
            sum += blocker;
            count += 1;
        }
    }
    if (count < 1) {
        return 1;
    }
    float radius = min(max(saturate(scale * shadowSamples.z * (sum / count - q.z)), 2.0 / float(w)), search);
    float visibility = 0;
    [loop] for (uint j = 0; j < uint(shadowSamples.x); ++j) {
        float f = (float(j) + 0.5) / shadowSamples.x;
        float2 delta = bfShadowRotate(shadowDisk[j % 36].xy * (radius * sqrt(f)), noise);
        visibility += map.SampleCmpLevelZero(shadowSampler, q.xy + delta, q.z + dot(gradient, delta));
    }
    return visibility / shadowSamples.x;
}

// 9a572223 %775..807，跨度和斜率预乘后用归一化坐标求三轴交集。
float bfShadowWeight(float3 q, uint index) {
    float3 a = saturate((1.0 - abs(q * 2.0 - 1.0)) * shadowBlend[index].xyz);
    return min(min(a.x, a.y), a.z);
}

// 9a572223 %161..489。先对每个深度求指数响应，再插值相邻四个 5×5 核。
float bfShadowTransmission(Texture2D<float> map, float3 q, float scale, float thickness) {
    if (thickness <= 0) {
        return 0;
    }
    uint w, h;
    map.GetDimensions(w, h);
    float2 size = float2(w, h);
    float2 at = q.xy * size + 0.5;
    float2 uv = floor(at) / size;
    float2 f = frac(at);
    float factor = (rcp(scale) / thickness) / 3.0;
    static const float kernel[7][7] = {
        {0,0,0,0,0,0,0},
        {0,1,2,2,2,1,0},
        {0,2,3,4,3,2,0},
        {0,2,4,5,4,2,0},
        {0,2,3,4,3,2,0},
        {0,1,2,2,2,1,0},
        {0,0,0,0,0,0,0}
    };
    float4 sum = 0;
    [unroll] for (int y = 0; y < 6; y += 2) {
        [unroll] for (int x = 0; x < 6; x += 2) {
            float4 depths = map.GatherRed(fgSampler, uv + float2(x - 2, y - 2) / size);
            float4 values = exp2(min(0, (q.z - depths.wzxy) * factor));
            [unroll] for (int i = 0; i < 4; ++i) {
                int u = x + (i & 1);
                int v = y + (i >> 1);
                sum += values[i] * float4(kernel[v+1][u+1], kernel[v+1][u], kernel[v][u+1], kernel[v][u]);
            }
        }
    }
    return saturate(lerp(lerp(sum.x, sum.y, f.x), lerp(sum.z, sum.w, f.x), f.y) / 61.0);
}

// RG8 在远、中层混合后分别量化。近层的 0130cd7b 不修正深度，输出 G=0。
float2 bfBlendShadow(Texture2D<float> map, float3 q, uint layer, uint2 pixel, uint2 size,
                     float thickness, float weight, float2 previous, bool reject) {
    float2 sampleValue = float2(reject ? 0 : bfSoftShadow(map, q, layer, pixel, size),
        bfShadowTransmission(map, q, shadowDepthScale[layer - 1], thickness));
    return round(saturate(lerp(previous, sampleValue, weight)) * 255.0) / 255.0;
}

float2 bfSoftCascades(float3 relative, uint2 pixel, uint2 size) {
    float4 surface = attributes.Load(int3(pixel, 0));
    float2 profile = bfShadowProfile(surface);
    // 9a572223 %493..600 和 0130cd7b %107..221。类别豁免独立于透射开关。
    float3 normal = unpackPrimary(primary.Load(int3(pixel, 0)));
    float3 incident = bfDiscDirection(-normalize(relative), normal);
    bool reject = !bfTransmissionSurface(surface) && dot(normal, normalize(incident)) <= 0;
    float3 middle = bfInnerProjection(relative, cameraEye, 1);
    middle.z -= profile.x * shadowDepthScale.x;
    float middleWeight = bfShadowWeight(middle, 0);
    float2 result = float2(1, 0);
    if (middleWeight < 1) {
        float3 outer = bfShadowProject(relative + (cameraEye - shadowCenter));
        outer.z -= profile.x * shadowDepthScale.y;
        float outerWeight = bfShadowWeight(outer, 1);
        if (outerWeight > 0) {
            result = bfBlendShadow(shadowDepth, outer, 2, pixel, size, profile.y, outerWeight, result, reject);
        }
    }
    if (middleWeight > 0) {
        result = bfBlendShadow(middleShadowDepth, middle, 1, pixel, size, profile.y, middleWeight, result, reject);
    }
    // 060D8AA4..060D8ABF、060DA95F..060DA989。4533 的模板比较为 Equal，掩码和参考均为 8。
    if ((shadowStencil.Load(int3(pixel, 0)) & 8u) == 0) {
        return result;
    }
    float3 inner = bfInnerProjection(relative, cameraEye, 0);
    uint w, h;
    nearShadowDepth.GetDimensions(w, h);
    float2 border = 2.0 / float2(w, h);
    if (all(inner.xy >= border) && all(inner.xy <= 1.0 - border) && inner.z >= 0 && inner.z <= 1) {
        result = float2(min(result.x, reject ? 0 : bfSoftShadow(nearShadowDepth, inner, 0, pixel, size)), 0);
    }
    return result;
}

void bfResolveShadow(uint3 id, bool cascaded, bool soft) {
    uint width, height;
    bfDepth.GetDimensions(width, height);
    if (id.x >= width || id.y >= height) {
        return;
    }
    float depth = bfDepth.Load(int3(id.xy, 0));
    float visibility = 1;
    if (shadowLayerCount != 0 && depth > 0 && (any(energy != 0) || specularGain != 0)) {
        float2 uv = (id.xy + 0.5) / float2(width, height);
        float3 clip = float3(uv * float2(2, -2) + float2(-1, 1), depth);
        precise float3 relative = float3(bfUnprojectRow(unprojectX, clip), bfUnprojectRow(unprojectY, clip),
            bfUnprojectRow(unprojectZ, clip)) * rcp(bfUnprojectRow(unprojectW, clip));
        if (soft) {
            softVisibilityOutput[id.xy] = bfSoftCascades(relative, id.xy, uint2(width, height));
            return;
        }
        if (cascaded) {
            float3 inner;
            uint layer = bfInnerShadow(relative, cameraEye, 2.0, inner);
            if (layer == 0) {
                visibilityOutput[id.xy] = bfShadowKernel(nearShadowDepth, inner);
                return;
            }
            if (layer == 1) {
                visibilityOutput[id.xy] = bfShadowKernel(middleShadowDepth, inner);
                return;
            }
        }
        float3 p = relative + (cameraEye - shadowCenter);
        float3 q = bfShadowProject(p);
        if (all(q >= 0) && all(q <= 1)) {
            visibility = bfShadowFilter(q);
        }
    }
    if (soft) {
        softVisibilityOutput[id.xy] = float2(1, 0);
    } else {
        visibilityOutput[id.xy] = visibility;
    }
}

[numthreads(8, 8, 1)]
void deferredShadowSoft(uint3 id : SV_DispatchThreadID) {
    bfResolveShadow(id, true, true);
}

[numthreads(8, 8, 1)]
void deferredShadow(uint3 id : SV_DispatchThreadID) {
    bfResolveShadow(id, false, false);
}

[numthreads(8, 8, 1)]
void deferredShadowCascades(uint3 id : SV_DispatchThreadID) {
    bfResolveShadow(id, true, false);
}


[[vk::binding(14, 0)]] Texture2D<uint4> auxiliary;
#ifdef BF_SCATTER
[[vk::binding(33, 0), vk::image_format("r11g11b10f")]] RWTexture2D<float4> scatterInput;
[[vk::binding(34, 0)]] RWTexture2D<float4> scatterSpecular;
#endif
#ifdef BF_CAPTURE_TERMS
[[vk::binding(15, 0)]] RWTexture2D<float4> directSpecular;
[[vk::binding(24, 0)]] RWTexture2D<float4> directOutput;
#endif
#ifdef BF_CAPTURE_LOCAL
[[vk::binding(30, 0)]] RWTexture2D<float4> punctualOutput;
[[vk::binding(32, 0)]] RWTexture2D<float4> areaSpotOutput;
[[vk::binding(31, 0)]] RWTexture2D<float4> rectangularOutput;
#endif
#ifdef BF_SCATTER
[[vk::binding(17, 0), vk::image_format("r11g11b10f")]] RWTexture2D<float4> tileOutput;
#else
[[vk::binding(17, 0)]] RWTexture2D<float4> tileOutput;
#endif

// c5eb3c8d %175..185、473..499、819..890。质量 0 的 81ed193f 将 t31.y 写为零。
float3 bfTransmittedSun(float4 surface, float3 color, float cosine, float2 visibility) {
    uint code = uint(saturate(surface.x) * 255 + 0.5);
    uint index = code >> 5;
    uint bit = 1u << index;
    if ((transmissionFlags.x & bit) == 0) {
        return 0;
    }
    float4 profile = transmissionVariance[index];
    float2 scale = transmissionScale[index].xy;
    float3 variance = profile.xyz * ((code & 31) / 31.0);
    bool automatic = (transmissionFlags.y & bit) != 0;
    float distance = automatic ? surface.y - log2(max(visibility.y, 1e-5)) : scale.x * surface.y;
    float squared = distance * distance;
    float3 pigment = exp2(log2(max(color, 1e-5)) * (8 * squared));
    float3 attenuation = exp2(-squared / (max(variance, 1e-5) * 2) * 1.44269502);
    float t = saturate((cosine - 0.5) * -1.81818175);
    float back = 0.25 * (1 - saturate(cosine)) * t * t * (3 - 2 * t);
    float weight = (automatic ? back : saturate(0.1 - cosine) * visibility.x) * scale.y;
    return saturate(4 - 4 * surface.y) * energy * weight * lerp(attenuation, pigment, profile.w);
}

[[vk::binding(36, 0)]] Texture2D<float4> skySpecular;
#ifdef BF_CAPTURE_TERMS
[[vk::binding(37, 0)]] RWTexture2D<float4> skySpecularOutput;
#endif

#ifdef BF_BOX_REFLECTION
// 60d48e0..49af。前三行是从相机相对空间到盒体的变换，其后是局部偏移、内外边界。
[[vk::binding(38, 0)]] StructuredBuffer<float4> boxLookup;
[[vk::binding(39, 0)]] Texture2D<float4> boxFiltered;
[[vk::binding(40, 0)]] Texture2D<float> localSH;
#ifdef BF_CAPTURE_TERMS
[[vk::binding(41, 0)]] RWTexture2D<float4> boxSpecularOutput;
#endif
#endif

float4 bfCubeTexel(uint face, int2 p, int size, uint sourceKind) {
#ifdef BF_BOX_REFLECTION
    if (sourceKind >= 2) {
        uint index = sourceKind - 2;
        uint2 origin = uint2((index & 1) * 2032, (index >> 1) * 258);
        uint localSlot = (65536 - size * size) * 4 / 3 + p.y * size + p.x;
        return boxFiltered.Load(int3(origin + uint2(localSlot % 2032, face * 43 + localSlot / 2032), 0));
    }
#endif
    return skySpecular.Load(bfSkyAddress(face, p, size));
}

float bfConeAngle(float x) {
    return (1.56722999 - 0.168577 * x) * sqrt(saturate(1 - x));
}

float3 bfConeNormal(float3 n, float3 bent, float angle, float limit) {
    if (angle > limit && angle > 0) {
        return normalize(lerp(n, bent, 1 - saturate(limit / angle)));
    }
    return bent;
}

#ifdef BF_BOX_REFLECTION
// 1aba25d1 %1167..1220。使用卷积方向的余弦核球谐基还原亮度。
float boxIrradiance(float3 d, uint slot) {
    float basis[9] = {0.886227548, -1.023327708 * d.y, 1.023327708 * d.z, -1.023327708 * d.x,
        0.858085215 * d.x * d.y, -0.858085215 * d.y * d.z, 0.743124843 * d.z * d.z - 0.247708291,
        -0.858085215 * d.x * d.z, 0.429042608 * (d.x * d.x - d.y * d.y)};
    float luminance = 0;
    [unroll]
    for (uint i = 0; i < 9; ++i) {
        luminance += basis[i] * localSH.Load(int3(i, slot * 2 + 1, 0));
    }
    return luminance;
}

// 1aba25d1 %1059..1275。返回预乘辐亮度和该槽消耗的覆盖率。
float4 boxReflection(float3 relative, float3 ray, float alpha, float lodAlpha, float3 incident,
    uint secondary, inout float projectionScale, uint base) {
    uint slot = uint(boxLookup[base + 6].w);
    float4 x = boxLookup[base + 0], y = boxLookup[base + 1], z = boxLookup[base + 2];
    float4 offset = boxLookup[base + 3], inner = boxLookup[base + 4], outer = boxLookup[base + 5];
    uint flags = uint(outer.w);
    float3 p = float3(dot(x.xyz, relative) + x.w, dot(y.xyz, relative) + y.w, dot(z.xyz, relative) + z.w);
    float3 lo = max(-inner.xyz - p, 0), hi = max(p - inner.xyz, 0);
    float t = 1 - saturate(sqrt(dot(lo, lo) + dot(hi, hi)) * offset.w);
    float weight = (t * t) * inner.w * (3 - 2 * t);
    if (weight <= 0) {
        return 0;
    }
    float3 d = float3(dot(x.xyz, ray), dot(y.xyz, ray), dot(z.xyz, ray));
    if (flags & 2) {
        float3 exitTime = (select(d > 0, outer.xyz, -outer.xyz) - p) / d;
        float dist = min(exitTime.x, min(exitTime.y, exitTime.z));
        if (secondary == 0 && dist < 0) {
            return 0;
        }
        float3 hit = p - offset.xyz + dist * d;
        // 66e020e3 和 5f2a8ed1 的清漆层不修正级别；b3da310a 的第二层沿用首层距离比。
        if (secondary == 0) {
            float radius = length(hit);
            if (radius <= 0) {
                return 0;
            }
            projectionScale = dist / radius;
        }
        float blend = secondary == 3 ? 0 : smoothstep(0, 1, alpha);
        if (secondary == 0 || secondary == 6) {
            lodAlpha = lerp(lodAlpha * projectionScale, lodAlpha, blend);
        }
        d = lerp(hit, secondary == 6 ? ray : d, blend);
    } else if (secondary == 6) {
        d = ray;
    }
    if (secondary == 0 && !(flags & 2)) {
        projectionScale = 1;
    }
    if (dot(d,d) <= 0) {
        return 0;
    }
    uint face;
    float2 uv = probeCubeUv(d, face);
    float level = min(6.0, log2(1 + 64 * lodAlpha));
    uint size = 256u >> uint(level);
    float4 sampleValue = lerp(cubeBilinear(face, uv, size, slot + 2),
        cubeBilinear(face, uv, max(4u, size >> 1), slot + 2), frac(level));
    if (flags & 4) {
        float brightness = dot(incident * 3.141592741, float3(0.212672904, 0.715152204, 0.072175004));
        float gain = max(0, brightness / max(1e-7, boxIrradiance(normalize(d), slot)));
        sampleValue.rgb *= (flags & 8) ? gain : saturate(gain);
    }
    return weight * sampleValue;
}
#endif

// 48066959 %349..481、%547..624、%890..901、%941..949。
// t9 屏幕遮蔽为一，cb0[43].z 为零，不叠加屏幕反射。t22 取第零个立方图。
float3 bfSkySpecular(int3 pixel, uint category, float4 surface, float3 n, float3 view, float nv, float roughness,
    float3 f0, float2 fg, float ao, uint4 aux, float3 diffuseColor, BfSkinLayer layer,
    float3 relative, float3 incident, out float4 localLight) {
    localLight = 0;
    float alpha = roughness * roughness;
    float3 axis, reflected;
    if (category == 5) {
        // d4d1ea1b %435..491。符号选轴，带符号的量仍参与插值。
        float3 tangent = bfSecondaryNormal(secondLayer.Load(pixel));
        float amount = surface.x * 2 - 1;
        float3 strand = amount >= 0 ? cross(n, tangent) : tangent;
        axis = normalize(lerp(n, cross(cross(-view, strand), strand), amount));
        reflected = reflect(-view, axis);
    } else if (category == 7) {
        // 0d753ac9 %383..409、%469..476。毛束法线同时决定积分坐标。
        float3 strand = bfPaintNormal(secondLayer.Load(pixel));
        axis = normalize(cross(cross(-view, strand), strand));
        reflected = reflect(-view, axis);
        nv = saturate(dot(axis, view));
        fg = preIntegratedFG.SampleLevel(fgSampler, float2(nv, alpha), 0).xy;
    } else {
        float3 bent = probeNormal(bfPackOct24(probeNormal(aux.xy)));
        float angle = bfConeAngle(dot(reflect(-view, n), bent) * 0.5 + 0.5);
        float width = max(alpha, 0.002);
        float cone = exp2(width * width * -3.32192802);
        float spread = bfConeAngle(cone);
        float aperture = sqrt(saturate(1 - ao));
        float3 adjusted = aperture < cone ? bfConeNormal(n, bent, angle, bfConeAngle(aperture) - spread) : bent;
        reflected = reflect(-view, adjusted);
        axis = bfConeNormal(n, bent, angle, 1.56722999 - spread);
    }
    float lodAlpha = alpha * lerp(roughness, 1.0, saturate(2 * nv));
    float3 env = bfSkySample(axis, reflected, alpha, lodAlpha);
    float3 responseMain = (fg.x - fg.y) * f0 + fg.y;
    float3 value = env * responseMain;
    float3 secondSky = 0;
    float3 secondRay = 0;
    float secondAlpha = 0, secondLod = 0, weight = 0;
    float3 compensation = 1 + (rcp(fg.x) - 1) * f0;
    if (category == 3 && surface.x > 0) {
        // 62eba59f %339..344、%644..726。沿用主反射光线，另算固定宽度的锥轴。
        float3 bent = probeNormal(bfPackOct24(probeNormal(aux.xy)));
        float angle = bfConeAngle(dot(reflect(-view, n), bent) * 0.5 + 0.5);
        float3 coat = bfConeNormal(n, bent, angle, 1.56722999 - bfConeAngle(exp2(-3.32192802 * 0.002 * 0.002)));
        weight = (0.04 + 0.96 * bfFifthPower(1 - nv)) * surface.x;
        secondSky = bfSkySample(coat, reflected, 0.002, 0.002);
        secondRay = bfReflectionRay(coat, reflected, 0.002);
        secondAlpha = secondLod = 0.002;
    } else if (category == 4 && surface.x > 0) {
        // c7ded4c5 %408..416、%725..776。涂层以响应乘覆盖率作为混合权重。
        uint4 words = secondLayer.Load(pixel);
        float3 coat = bfPaintNormal(words);
        float rough = max(1 - (words.z >> 8) / 255.0, 0.0447213612);
        float a = rough * rough;
        float2 uv = float2(saturate(dot(coat, view)), a);
        float2 response = preIntegratedFG.SampleLevel(fgSampler, uv, 0).xy;
        weight = lerp(response.y, response.x, 0.04) * surface.x;
        secondSky = bfSkySample(coat, reflect(-view, coat), a, a);
        secondRay = bfReflectionRay(coat, reflect(-view, coat), a);
        secondAlpha = secondLod = a;
    } else if (category == 6 && layer.weight > 0) {
        // 7c8ead74 %744..797、%1153..1168。皮肤第二层先算自身响应，再按覆盖率混合。
        float a = layer.roughness * layer.roughness;
        float3 secondary = bfSkySample(layer.normal, reflect(-view, layer.normal), a, a);
        secondSky = secondary * layer.response;
        weight = layer.weight;
        secondRay = bfReflectionRay(layer.normal, reflect(-view, layer.normal), a);
        secondAlpha = a;
        secondLod = a * lerp(layer.roughness, 1.0, saturate(2 * dot(layer.normal, view)));
        compensation = layer.compensation;
    }
#ifdef BF_BOX_REFLECTION
    // 07c9469b %1271..1295。每个盒的颜色已经预乘，覆盖率只衰减后续贡献。
    float3 mainRay = bfReflectionRay(axis, reflected, alpha);
    float3 primarySum = 0, secondSum = 0;
    float remaining = 1, secondRemaining = 1;
    uint count = uint(boxLookup[0].x);
    [loop]
    for (uint i = 0; i < count; ++i) {
        uint base = 1 + 7 * i;
        float scale = -1;
        float4 mainBox = boxReflection(relative, mainRay, alpha, lodAlpha, incident, 0, scale, base);
        primarySum += remaining * mainBox.rgb;
        float consumed = mainBox.w;
        if (weight > 0 && scale >= 0) {
            float4 second = boxReflection(relative, secondRay, secondAlpha, secondLod, incident, category, scale, base);
            if (category == 6) {
                secondSum += remaining * second.rgb;
                consumed = mainBox.w * (1 - weight) + second.w;
            } else {
                secondSum += secondRemaining * second.rgb;
                secondRemaining *= saturate(1 - second.w);
            }
        }
        remaining *= saturate(1 - consumed);
        if (remaining == 0 && (weight == 0 || category == 6 || secondRemaining == 0)) {
            break;
        }
    }
    value *= remaining;
    secondSky *= category == 6 ? remaining : secondRemaining;
    localLight.rgb = lerp(primarySum * responseMain, category == 6 ? secondSum * layer.response : secondSum, weight);
    localLight.w = 1 - remaining;
#endif
    value = lerp(value, secondSky, weight);
    if (category == 7) {
        float3 pigment = sqrt(max(abs(diffuseColor), 1e-6));
        value *= pigment;
        localLight.rgb *= pigment;
    }
    float visibility = min(baseColor.Load(pixel).a, float(aux.z & 255) / 255);
    localLight.rgb *= (visibility * skyExposure) * compensation;
    return (visibility * value * skyExposure) * compensation;
}

BfSunTerms sunTerms(int3 pixel, float4 surface, float2 uv, out float3 materialTerm, out float3 scatterLight) {
    scatterLight = 0;
    BfSunTerms result;
    result.diffuse = result.specular = result.compensated = float4(0, 0, 0, 1);
    result.direct = 0;
    float4 packed = primary.Load(pixel);
    float3 normal = unpackPrimary(packed);
    float nl = saturate(dot(normal, lightDirection));
    float3 clip = float3(uv * float2(2, -2) + float2(-1, 1), bfDepth.Load(pixel));
    precise float3 relative = float3(bfUnprojectRow(unprojectX, clip), bfUnprojectRow(unprojectY, clip),
        bfUnprojectRow(unprojectZ, clip)) * rcp(bfUnprojectRow(unprojectW, clip));
    float3 view = normalize(-relative);
    float viewDot = dot(normal, view);
    float nv = abs(viewDot);
    float decoded = bfRoughness(packed.z);
    float3 color = baseColor.Load(pixel).rgb;
    uint category = uint(surface.w * 255 + 0.5) & 15;
    float3 diffuseColor = category == 0 || category == 3 || category == 4 || category == 5 || category == 7 ? (1 - surface.y) * color : color;
    float2 coord = float2(saturate(viewDot), decoded * decoded);
    float3 integral = preIntegratedFG.SampleLevel(fgSampler, coord, 0).xyz;

    // 48066959 %349..360、%482..546、%866..882，c5eb3c8d %952..968，c7ded4c5 %1083..1099。
    // cb1[0].x 位 5 关闭。有探针时读取按目标透明度合成后的槽 3，屏幕遮蔽输入和两项辐射倍率取一。
    uint4 aux = auxiliary.Load(pixel);
    float ao = min(aux.y >> 8, aux.z & 255) * (1.0 / 255);
    float3 a = diffuseColor * 2.04040003 - 0.332399994;
    float3 b = 0.641700029 - diffuseColor * 4.79510021;
    float3 c = diffuseColor * 2.75519991 + 0.690299988;
    float3 bounce = saturate(((a * ao + b) * ao + c) * ao);
    // 750033ee %238..258、7c8ead74 %306..326。分光时仅把光照乘色换成白色，
    // 环境反弹与透射色素仍使用原始底色。次轮从 G1 重新读取像素颜色。
    float3 lightingColor = diffuseColor;
#ifdef BF_SCATTER
    uint profileIndex = uint(surface.x * 255 + 0.5) >> 5;
    if ((category == 2 || category == 6) && (transmissionFlags.z & (1u << profileIndex))) {
        lightingColor = 1;
    }
#endif
    materialTerm = (integral.z * lightingColor) * incidentRadiance.Load(pixel).rgb * bounce;
    float3 f0 = bfReflectance(color, surface, pixel);
    BfSkinLayer layer = (BfSkinLayer)0;
    // 918d7cef %236..258。未启用白色覆盖时保留 RT1，沿用单层镜面补偿。
    if (category == 2) {
        layer.compensation = 1 + (rcp(integral.x) - 1) * f0;
    } else if (category == 6) {
        layer = bfSkinLayer(secondLayer.Load(pixel), view, f0, integral.x);
    }
    float3 skyLight = 0;
    float3 distantLight = 0;
    float4 boxLight = 0;
    if (skyExposure > 0) {
        distantLight = bfSkySpecular(pixel, category, surface, normal, view, coord.x, decoded, f0, integral.xy,
            ao, aux, diffuseColor, layer, relative,
            incidentRadiance.Load(pixel).rgb * lerp(ao.xxx, bounce, 0.5) * (100 / skyExposure), boxLight);
        skyLight = distantLight + boxLight.rgb;
#ifdef BF_SCATTER
        if (category != 2 && category != 6) {
            materialTerm += skyLight;
        }
#else
        materialTerm += skyLight;
#endif
    }
#ifdef BF_CAPTURE_TERMS
    skySpecularOutput[pixel.xy] = float4(distantLight, skyExposure > 0 ? 1 : 0);
#ifdef BF_BOX_REFLECTION
    boxSpecularOutput[pixel.xy] = boxLight;
#endif
#endif
    if (category == 7) {
        float3 strand = bfPaintNormal(secondLayer.Load(pixel));
        float3 local = bfFiberLocal(7, relative, normal, strand, view, decoded, diffuseColor, f0, 0);
#ifdef BF_CAPTURE_LOCAL
        punctualOutput[pixel.xy] = float4(local, 1);
        areaSpotOutput[pixel.xy] = rectangularOutput[pixel.xy] = float4(0, 0, 0, 1);
#endif
        result = bfLashSun(normal, strand, view, diffuseColor, f0, decoded, sunVisibility.Load(pixel).x);
        result.direct += local;
        return result;
    }
    if (nl > 0) {
        float roughness = max(decoded, 0.04472135955);
        float alpha = max(roughness * roughness, 0.002);
        float3 incident = (nl * sunVisibility.Load(pixel).x) * energy;
        result.diffuse.rgb = bfSunDiffuse(normal, view, nl, nv, alpha * alpha) * incident;
        if (category == 5) {
            float3 tangent = bfSecondaryNormal(secondLayer.Load(pixel));
            result.specular.rgb = bfHairSpecular(bfDiscDirection(view, normal), normal, tangent, view, alpha, surface.x * 2 - 1, f0, incident);
        } else {
            result.specular.rgb = bfSunSpecular(normal, view, nv + 1e-5, alpha * alpha, f0, incident);
        }
        // 62eba59f %896..935。镜面和漫反射的半角分别使用圆盘方向和原始方向。
        if (category == 3 && surface.x > 0) {
            float3 direction = bfDiscDirection(view, normal);
            float3 h = normalize(direction + view);
            float mix = surface.x * (0.04 + 0.96 * bfFifthPower(1 - saturate(dot(direction, h))));
            float coat = bfOpticalResponse(nv + 1e-5, saturate(dot(normal, direction)), saturate(dot(normal, h)));
            result.specular.rgb = lerp(result.specular.rgb, incident * coat, mix);
            float cosine = saturate(dot(lightDirection, normalize(lightDirection + view)));
            result.diffuse.rgb *= 1 - surface.x * (0.04 + 0.96 * bfFifthPower(1 - cosine));
        }
        // c7ded4c5 %798..836、%951..1012。第二层复用第一层反射方向选出的太阳圆盘采样点。
        if (category == 4 && surface.x > 0) {
            uint4 words = secondLayer.Load(pixel);
            float3 coat = bfPaintNormal(words);
            float rough = max(1 - (words.z >> 8) / 255.0, 0.0447213612);
            float coatAlpha = max(rough * rough, 0.002);
            float a2 = coatAlpha * coatAlpha;
            float3 direction = bfDiscDirection(view, normal);
            float3 halfVector = normalize(direction + view);
            float coatLight = saturate(dot(coat, direction));
            float coatView = abs(dot(coat, view)) + 1e-5;
            float coatHalf = saturate(dot(coat, halfVector));
            float fresnel = 0.04 + 0.96 * bfFifthPower(1 - saturate(dot(direction, halfVector)));
            float visibility = 0.5 / (coatLight * bfVisibilityRoot(coatView, a2) +
                coatView * bfVisibilityRoot(coatLight, a2));
            float denominator = (a2 * coatHalf - coatHalf) * coatHalf + 1;
            result.specular.rgb = lerp(result.specular.rgb,
                incident * visibility * (a2 / (denominator * denominator)), surface.x * fresnel);
            float cosine = saturate(dot(lightDirection, normalize(lightDirection + view)));
            result.diffuse.rgb *= 1 - surface.x * (0.04 + 0.96 * bfFifthPower(1 - cosine));
        }
        float3 compensation = (1 + (rcp(integral.x) - 1) * f0) * 0.3183098861837907;
        if (category == 6 && layer.weight > 0) {
            float3 secondary = bfDiscSpecular(bfDiscDirection(view, normal), layer.normal, view,
                layer.nv, layer.alpha2, layer.f0.xxx, incident);
            result.specular.rgb = lerp(result.specular.rgb, secondary, layer.weight);
            compensation = layer.compensation * 0.3183098861837907;
        }
        float weight = bfAuxiliaryWeight(aux.z & 255, nl);
        result.compensated.rgb = compensation * ((result.specular.rgb * weight) * specularGain);
        // 48066959 %228..231、%818..820、%848..853，c5eb3c8d %910..912、%940..945。
        float3 diffuse = (lightingColor * 0.3183098861837907) * (weight * result.diffuse.rgb);
        scatterLight = diffuse;
        result.direct = diffuse + result.compensated.rgb;
    }
    if (category == 1 || category == 2 || category == 6) {
        float3 transmitted = bfTransmittedSun(surface, color, dot(normal, lightDirection), sunVisibility.Load(pixel));
        result.diffuse.rgb += transmitted;
        float3 transmission = (lightingColor * 0.3183098861837907) * (bfAuxiliaryWeight(aux.z & 255, nl) * transmitted);
        scatterLight += transmission;
        result.direct += transmission;
    }
    float3 punctualLight = 0;
    float3 rectangularLight = 0;
    float3 localDiffuse = 0;
    float3 localSpecular = 0;
    if (punctualCount != 0) {
        float3 tangent = category == 5 ? bfSecondaryNormal(secondLayer.Load(pixel)) : 0;
        punctualLight = bfLocalDirect(pixel, category, surface, tangent, relative, normal, view, nv, decoded, lightingColor,
            f0, integral.x, aux.z & 255, layer, localDiffuse, localSpecular);
        scatterLight += localDiffuse;
    }
    if (category != 5 && rectangleCount != 0) {
        rectangularLight = bfAreaDirect(false, relative, normal, view, saturate(viewDot), decoded, lightingColor,
            f0, integral, aux.z & 255, layer, scatterLight, localSpecular);
    }
    float3 areaSpotLight = 0;
    if (category != 5 && areaSpotCount != 0) {
        areaSpotLight = bfAreaDirect(true, relative, normal, view, saturate(viewDot), decoded, lightingColor,
            f0, integral, aux.z & 255, layer, scatterLight, localSpecular);
    }
#ifdef BF_SCATTER
    if (category == 2 || category == 6) {
        float4 preserved = float4(result.compensated.rgb + localSpecular + skyLight, 0);
        scatterSpecular[pixel.xy] = preserved;
        tileOutput[pixel.xy] = preserved;
    }
#endif
    result.direct += punctualLight;
    result.direct += areaSpotLight;
    result.direct += rectangularLight;
#ifdef BF_CAPTURE_LOCAL
    punctualOutput[pixel.xy] = float4(punctualLight, 1);
    areaSpotOutput[pixel.xy] = float4(areaSpotLight, 1);
    rectangularOutput[pixel.xy] = float4(rectangularLight, 1);
#endif
    return result;
}

// 8263 / 8264 的 t39 坐标列表、t16 细分块掩码和 RT2 像素类别。
// 本分支每项仅有一个 8×8 分块，不需要在更大的块内再次解交错。
[[vk::binding(7, 0)]] StructuredBuffer<uint> fineMasks;
[[vk::binding(8, 0)]] StructuredBuffer<uint> lightGrid;
#ifdef BF_CAPTURE_TERMS
[[vk::binding(9, 0)]] RWTexture2D<float4> diffuseTerms;
[[vk::binding(10, 0)]] RWTexture2D<float4> specularTerms;
#endif
void lightTile(uint index, uint2 lane, uint category) {
    // 无光源且无探针的视图没有逆投影。仅有探针时仍需求积分项。
    if (all(unprojectW == 0)) {
        return;
    }
    uint coordinate = lightGrid[gridBase + index];
    uint2 tile = uint2(coordinate >> 16, coordinate & 65535);
    if ((fineMasks[tile.y * gridWidth + tile.x] & (1u << category)) == 0) {
        return;
    }
    uint2 pixel = (tile << 3) + lane;
    uint width, height;
    primary.GetDimensions(width, height);
    if (pixel.x >= width || pixel.y >= height) {
        return;
    }
    int3 location = int3(pixel, 0);
    float4 surface = attributes.Load(location);
    if ((uint(surface.w * 255 + 0.5) & 15) != category ||
        (surface.w == 0 && radiance.Load(location).w == 0)) {
        return;
    }
    float3 materialTerm, scatterLight;
    BfSunTerms terms = sunTerms(location, surface, (float2(pixel) + 0.5) / float2(width, height), materialTerm, scatterLight);
#ifdef BF_SCATTER
    if (category == 2 || category == 6) {
        scatterInput[pixel] = float4(scatterLight + materialTerm, 0);
    } else
#endif
    {
        tileOutput[pixel] = float4(terms.direct + materialTerm, 1);
    }
#ifdef BF_CAPTURE_TERMS
    directSpecular[pixel] = terms.compensated;
    directOutput[pixel] = float4(terms.direct, 1);
    diffuseTerms[pixel] = terms.diffuse;
    specularTerms[pixel] = terms.specular;
#endif
}

[numthreads(8, 8, 1)]
void lightCategory0(uint3 group : SV_GroupID, uint3 lane : SV_GroupThreadID) {
    lightTile(group.x, lane.xy, 0);
}

[numthreads(8, 8, 1)]
void lightCategory1(uint3 group : SV_GroupID, uint3 lane : SV_GroupThreadID) {
    lightTile(group.x, lane.xy, 1);
}

[numthreads(8, 8, 1)]
void lightCategory2(uint3 group : SV_GroupID, uint3 lane : SV_GroupThreadID) {
    lightTile(group.x, lane.xy, 2);
}

[numthreads(8, 8, 1)]
void lightCategory3(uint3 group : SV_GroupID, uint3 lane : SV_GroupThreadID) {
    lightTile(group.x, lane.xy, 3);
}

[numthreads(8, 8, 1)]
void lightCategory4(uint3 group : SV_GroupID, uint3 lane : SV_GroupThreadID) {
    lightTile(group.x, lane.xy, 4);
}

[numthreads(8, 8, 1)]
void lightCategory5(uint3 group : SV_GroupID, uint3 lane : SV_GroupThreadID) {
    lightTile(group.x, lane.xy, 5);
}

[numthreads(8, 8, 1)]
void lightCategory6(uint3 group : SV_GroupID, uint3 lane : SV_GroupThreadID) {
    lightTile(group.x, lane.xy, 6);
}

[numthreads(8, 8, 1)]
void lightCategory7(uint3 group : SV_GroupID, uint3 lane : SV_GroupThreadID) {
    lightTile(group.x, lane.xy, 7);
}
