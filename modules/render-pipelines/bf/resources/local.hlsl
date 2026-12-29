// 48066959 %803..817 和 c5eb3c8d %895..909。端点直接返回，避免对 0 做倒数。
float bfAuxiliaryWeight(uint value, float nl) {
    float amount = float(value) * (1.0 / 255);
    if (value == 0 || value == 255) {
        return amount;
    }
    float factor = saturate(exp2(log2(nl / sqrt(1 - amount)) * (255.0 / value)));
    return factor * factor;
}

// DeferredLightTile 5653eb14 %524..730。无宽度点灯及锥灯的距离偏移为零。
// 仅准备两项都启用、无阴影的静态记录，光型沿用 7591fcca %769..811。
struct BfPunctual {
    float4 position;
    float4 energy;
    float4 axis;
    float4 reference;
    float4 tangent;
};
[[vk::binding(25, 0)]] StructuredBuffer<BfPunctual> punctual;
[[vk::binding(26, 0)]] Texture2DArray<float> profiles;
[[vk::binding(27, 0)]] SamplerState profileSampler;

float bfOpticalResponse(float nv, float nl, float nh) {
    const float a2 = 0.002 * 0.002;
    float visibility = 0.5 / (nl * bfVisibilityRoot(nv, a2) + nv * bfVisibilityRoot(nl, a2));
    float denominator = 1 - nh * nh * (1 - a2);
    return visibility * (a2 / (denominator * denominator));
}

float bfDistributionVisibility(float nv, float nl, float nh, float alpha2) {
    float visibility = 0.5 / (nl * bfVisibilityRoot(nv, alpha2) + nv * bfVisibilityRoot(nl, alpha2));
    float denominator = (alpha2 * nh - nh) * nh + 1;
    return visibility * (alpha2 / (denominator * denominator));
}

// 55e5b133 %242..290、%405..420、%917..1017、%1153..1174 和 3c8ac306 %276..293、%411..426、%1499..1517。
struct BfSkinLayer {
    float3 normal;
    float weight;
    float f0;
    float nv;
    float alpha2;
    float roughness;
    float response;
    float3 compensation;
};

#ifdef BF_DEFERRED
float3 bfSecondaryNormal(uint4 words) {
    float2 oct = float2(words.yx) * (2.0 / 65535.0) - 1;
    float3 n = float3(oct, 1 - abs(oct.x) - abs(oct.y));
    if (n.z < 0) {
        n.xy = (1 - abs(oct.yx)) * float2(oct.x >= 0 ? 1 : -1, oct.y >= 0 ? 1 : -1);
    }
    return normalize(n);
}

BfSkinLayer bfSkinLayer(uint4 words, float3 view, float3 primaryF0, float primaryFg) {
    BfSkinLayer layer = (BfSkinLayer)0;
    layer.weight = float(words.w >> 8) / 255;
    layer.compensation = 1 + (rcp(primaryFg) - 1) * primaryF0;
    if (layer.weight > 0) {
        layer.normal = bfSecondaryNormal(words);
        float f = float(words.w & 255) / 255;
        layer.f0 = 0.16 * f * f * (1 - float(words.z >> 8) / 255);
        float rough = 1 - float(words.z & 255) / 255;
        float nv = dot(layer.normal, view);
        layer.nv = abs(nv) + 1e-5;
        float2 integral = preIntegratedFG.SampleLevel(fgSampler, float2(saturate(nv), rough * rough), 0).xy;
        float fg = integral.x;
        layer.roughness = rough;
        layer.response = lerp(integral.y, integral.x, layer.f0);
        float alpha = max(rough * rough, 0.002);
        layer.alpha2 = alpha * alpha;
        layer.compensation = lerp(layer.compensation, (1 + (rcp(fg) - 1) * layer.f0).xxx, layer.weight);
    }
    return layer;
}
#endif

float3 bfLocalDirect(int3 pixel, uint category, float4 surface, float3 strand, float3 relative, float3 normal,
    float3 view, float nv, float decoded, float3 diffuseColor, float3 f0, float fg, uint auxiliaryByte,
    BfSkinLayer layer, out float3 localDiffuse, out float3 localSpecular) {
    float roughness = max(decoded, 0.04472135955);
    float alpha = max(roughness * roughness, 0.002);
    float alpha2 = alpha * alpha;
    float3 diffuse = 0;
    float3 specular = 0;
    for (uint i = 0; i < punctualCount; ++i) {
        BfPunctual light = punctual[i];
        float3 delta = (light.position.xyz - punctualEye) - relative;
        float d2 = dot(delta, delta);
        float r = d2 * light.position.w;
        if (d2 <= 0 || r >= 1) {
            continue;
        }
        float3 l = delta * rsqrt(d2);
        float cone = saturate(dot(light.axis.xyz, l) * light.axis.w + light.energy.w);
        float window = saturate(1 - r * r) * cone;
        float nl = saturate(dot(normal, l));
        float weight = window * window / max(0.0001, d2) * nl;
        if (weight <= 0) {
            continue;
        }
        if (light.reference.w > 0) {
            float x = dot(-l, light.reference.xyz);
            float y = dot(-l, light.tangent.xyz);
            float u = x == 0 ? (y < 0 ? -0.25 : 0.25) : atan2(y, x) * 0.15915493667;
            float v = dot(-l, light.axis.xyz) * 0.5 + 0.5;
            weight *= profiles.SampleLevel(profileSampler, float3(u, v, light.reference.w - 1), 0);
        }
        // df7ad7c7 %630..654。已支持排列的 RT5.y 高字节为零，附加漫反射项随之为零。
        float3 incident = weight * light.energy.rgb * bfAuxiliaryWeight(auxiliaryByte, nl);
        if (category == 7) {
            diffuse += incident * (1 - decoded * 0.33774835);
            specular += incident * bfStrandSpecular(normal, strand, view, l, log2(max(abs(diffuseColor), 1e-6)));
            continue;
        }
        float3 h = normalize(l + view);
        float lh = saturate(dot(l, h));
        float nh = dot(normal, h);
        float fresnel = bfFifthPower(1 - lh);
        float3 spec = lerp(f0, 1, fresnel) * bfDistributionVisibility(nv + 1e-5, nl, saturate(nh), alpha2);
        float diff = bfDiffuseResponse(lh, abs(nh) + 1e-5, nl, 0.999989986 - nv, alpha2);
#ifdef BF_DEFERRED
        // 99fdd31a %696..737。镜片的第二层共用主法线，固定 alpha 为 0.002。
        if (category == 3 && surface.x > 0) {
            float mix = (0.04 + 0.96 * fresnel) * surface.x;
            float coat = bfOpticalResponse(nv + 1e-5, nl, saturate(nh));
            spec = lerp(spec, coat.xxx, mix);
            diff *= 1 - mix;
        }
        // 3c8ac306 %748..753、%795..833。入射强度和辅助遮挡仍用主法线。
        if (category == 6 && layer.weight > 0) {
            float secondary = lerp(layer.f0, 1, fresnel) * bfDistributionVisibility(layer.nv,
                saturate(dot(layer.normal, l)), saturate(dot(layer.normal, h)), layer.alpha2);
            spec = (1 - layer.weight) * spec + layer.weight * secondary;
        }
        // 2be11586 %768..816。第二层使用本灯方向与同一半角向量。
        if (category == 4 && surface.x > 0) {
            uint4 words = secondLayer.Load(pixel);
            float3 coat = bfPaintNormal(words);
            float rough = max(1 - (words.z >> 8) / 255.0, 0.0447213612);
            float coatAlpha = max(rough * rough, 0.002);
            float mix = (0.04 + 0.96 * fresnel) * surface.x;
            float coatSpec = bfDistributionVisibility(abs(dot(coat, view)) + 1e-5,
                saturate(dot(coat, l)), saturate(dot(coat, h)), coatAlpha * coatAlpha);
            spec = lerp(spec, coatSpec.xxx, mix);
            diff *= 1 - mix;
        }
#endif
        // dc02bae8 %621..668，ad1c74f1 %1038..1080。
        if (category == 5) {
            spec = bfHairSpecular(l, normal, strand, view, alpha, surface.x * 2 - 1, f0, 1);
        }
        diffuse += incident * diff;
        specular += incident * spec;
    }
    localDiffuse = diffuseColor * diffuse * 0.3183098861837907;
    localSpecular = layer.compensation * specular * 0.3183098861837907;
    if (category == 6) {
        return localDiffuse + localSpecular;
    }
    if (category == 7) {
        specular *= exp2(log2(max(abs(diffuseColor), 1e-6)) * 0.4020000100135803);
    }
    return (diffuseColor * diffuse + (1 + (rcp(fg) - 1) * f0) * specular) * 0.3183098861837907;
}

float3 bfFiberLocal(uint category, float3 relative, float3 normal, float3 strand, float3 view,
                    float roughness, float3 diffuse, float3 f0, float encoded) {
    if (punctualCount == 0) {
        return 0;
    }
    float3 axis = category == 7 ? normalize(cross(cross(-view, strand), strand)) : normal;
    float2 uv = float2(saturate(dot(axis, view)), roughness * roughness);
    float fg = preIntegratedFG.SampleLevel(fgSampler, uv, 0).x;
    float3 diffuseTerm, specularTerm;
    return bfLocalDirect(0, category, float4(encoded, 0, 0, 0), strand, relative, normal, view,
        abs(dot(normal, view)), roughness, diffuse, f0, fg, 255, (BfSkinLayer)0, diffuseTerm, specularTerm);
}

// edd7bc02 %2740..3443。码 5 取两根半轴，矩阵作用于各角点，保留原始绕序。
struct BfAreaLight {
    float4 position;
    float4 u;
    float4 v;
    float4 radiance;
    float4 coneOriginScale;
    float4 coneDirectionBias;
};
[[vk::binding(28, 0)]] StructuredBuffer<BfAreaLight> areaLights;

float bfRectangleIntegral(float3 center, float3 u, float3 v,
    float3 tangent, float3 bitangent, float3 normal, float4 matrix) {
    float3 a = map_area_transform(center - u - v, tangent, bitangent, normal, matrix);
    float3 b = map_area_transform(center + u - v, tangent, bitangent, normal, matrix);
    float3 c = map_area_transform(center + u + v, tangent, bitangent, normal, matrix);
    float3 d = map_area_transform(center - u + v, tangent, bitangent, normal, matrix);
    if (dot(a, cross(b - a, d - a)) < 0) {
        return 0;
    }
    return map_area_rectangle_integral(a, b, c, d);
}

// edd7bc02 %1523..1813、%1840..2132。由两根主轴求投影圆锥的三个根，负根给出球冠方向。
float bfEllipseAngle(float y, float x) {
    return x == 0 ? 0.5235987756 : atan2(y, x) / 3;
}

float bfEllipseIntegral(float3 center, float3 u, float3 v) {
    if (dot(cross(u, v), center) < 1e-5) {
        return 0;
    }
    float a = dot(u, u);
    float b = dot(v, v);
    float c = dot(u, v);
    float2 eigen = float2(a, b);
    float3 e1 = u;
    float3 e2 = v;
    if (abs(c) / sqrt(a * b) > 0.0008) {
        float s = 2 * sqrt(a * b - c * c);
        float plus = sqrt(a + b + s);
        float minus = sqrt(a + b - s);
        float2 r = float2(plus + minus, minus - plus) * 0.5;
        eigen = r * r;
        e1 = a > b ? c * u + (eigen.x - a) * v : c * v + (eigen.x - b) * u;
        e2 = a > b ? c * u + (eigen.y - a) * v : c * v + (eigen.y - b) * u;
    }
    e1 = normalize(e1);
    e2 = normalize(e2);
    float3 axis = cross(e1, e2);
    float z = dot(axis, center);
    if (z < 0) {
        axis = -axis;
        z = -z;
    }
    float2 xy = float2(dot(e1, center), dot(e2, center)) / z;
    float2 ab = z * z / eigen;
    float d = ab.x * ab.y;
    float p = (d * (1 + dot(xy, xy)) - ab.x - ab.y) / 3;
    float q = (1 - dot(1 + xy * xy, ab)) / 3;
    float u0 = p - q * q;
    float u1 = d - p * q;
    float u2 = q * d - p * p;
    float discRoot = sqrt(max(0, 4 * u0 * u2 - u1 * u1));
    float theta = bfEllipseAngle(discRoot, 2 * q * u0 - u1);
    float phi = bfEllipseAngle(d * discRoot, d * u1 - 2 * p * u2);
    float2 t = cos(theta + float2(0, 2.0943951024));
    float2 h = cos(phi + float2(0, 2.0943951024));
    float k = 2 * sqrt(-u0);
    float r0 = k * (k * (t.x + t.y) > 2 * q ? t.x : t.y) - q;
    float j = 2 * sqrt(-u2);
    float f = j * (j * (h.x + h.y) < 2 * p ? h.x : h.y) + p;
    float g = d - f * r0;
    float r1 = -d / f;
    float r2 = (g * p + q * d * r0) / (f * p - g * q);
    float3 roots = r1 < min(r0, r2) ? float3(r2, r1, r0) :
        r0 < min(r1, r2) ? float3(r1, r0, r2) : float3(r1, r2, r0);
    float2 offset = ab * xy / (ab - roots.y);
    float3 direction = normalize(axis + e1 * offset.x + e2 * offset.y);
    float2 extent = sqrt(-roots.y / roots.xz);
    float2 factor = 1 + extent * extent;
    float area = extent.x * extent.y * rsqrt(factor.x * factor.y);
    float2 uv = float2(0.5 + 0.49609375 * direction.z, 0.00390625 + 0.9921875 * area);
    return area * map_area_sample(8192, 128, uv).w;
}

float bfAreaIntegral(bool spot, float3 center, float3 u, float3 v,
    float3 tangent, float3 bitangent, float3 normal, float4 matrix) {
    if (!spot) {
        return bfRectangleIntegral(center, u, v, tangent, bitangent, normal, matrix);
    }
    // %1436..1501。来源提供两根有向半轴，先按原始三角构造中心和变换前的两根轴。
    float3 a = center + u - v;
    float3 b = center + u + v;
    float3 c = center - u + v;
    return bfEllipseIntegral(
        map_area_transform(0.5 * (a + c), tangent, bitangent, normal, matrix),
        map_area_transform(0.5 * (b - c), tangent, bitangent, normal, matrix),
        map_area_transform(0.5 * (b - a), tangent, bitangent, normal, matrix));
}

float3 bfAreaDirect(bool spot, float3 relative, float3 normal, float3 view, float nv, float decoded,
    float3 diffuseColor, float3 f0, float3 fg, uint auxiliaryByte, BfSkinLayer layer,
    inout float3 scatterLight, inout float3 preserved) {
    float3 tangent = normalize(view - nv * normal);
    float3 bitangent = cross(normal, tangent);
    float2 uv = saturate(float2(max(decoded, 0.0447213612), sqrt(1 - nv)) * 0.984375 + 0.0078125);
    float4 diffuseMatrix = map_area_sample(4096, 64, uv);
    float4 specularMatrix = map_area_sample(0, 64, uv);
    // feacb29b %420..435、%476..511。第二套 LTC 用绝对视角余弦，FG 仍用饱和值。
    float3 secondTangent = 0, secondBitangent = 0;
    float4 secondMatrix = 0;
    if (layer.weight > 0) {
        float cosine = abs(dot(layer.normal, view));
        secondTangent = normalize(view - cosine * layer.normal);
        secondBitangent = cross(layer.normal, secondTangent);
        float2 coord = float2(max(layer.roughness, 0.0447213612), sqrt(1 - saturate(cosine)));
        secondMatrix = map_area_sample(0, 64, saturate(coord * 0.984375 + 0.0078125));
    }
    float3 diffuse = 0;
    float3 specular = 0;
    uint count = spot ? areaSpotCount : rectangleCount;
    for (uint i = 0; i < count; ++i) {
        BfAreaLight light = areaLights[(spot ? 0 : areaSpotCount) + i];
        float3 delta = (light.position.xyz - punctualEye) - relative;
        float r = dot(delta, delta) * light.position.w;
        if (r >= 1) {
            continue;
        }
        float radial = saturate(1 - r * r);
        if (spot) {
            float3 origin = (light.coneOriginScale.xyz - punctualEye) - relative;
            radial *= saturate(dot(normalize(origin), light.coneDirectionBias.xyz) *
                light.coneOriginScale.w + light.coneDirectionBias.w);
            if (radial <= 0) {
                continue;
            }
        }
        float weight = bfAuxiliaryWeight(auxiliaryByte, saturate(dot(normal, normalize(delta))));
        float3 incident = light.radiance.rgb * 3.14159274 * (radial * radial) * weight;
        if (light.u.w != 0) {
            diffuse += incident * bfAreaIntegral(spot, delta, light.u.xyz, light.v.xyz, tangent, bitangent,
                normal, diffuseMatrix) * fg.z;
        }
        if (light.v.w != 0) {
            float3 response = bfAreaIntegral(spot, delta, light.u.xyz, light.v.xyz, tangent, bitangent,
                normal, specularMatrix) * lerp(fg.y, fg.x, f0);
            // feacb29b %3107..3119、%3908..3924、%4972..4984。
            if (layer.weight > 0) {
                float second = bfAreaIntegral(spot, delta, light.u.xyz, light.v.xyz,
                    secondTangent, secondBitangent, layer.normal, secondMatrix);
                response = (1 - layer.weight) * response + layer.response * layer.weight * second;
            }
            specular += incident * response;
        }
    }
    if (layer.weight > 0) {
        float3 splitDiffuse = diffuseColor * diffuse * 0.3183098861837907;
        float3 splitSpecular = layer.compensation * specular * 0.3183098861837907;
        scatterLight += splitDiffuse;
        preserved += splitSpecular;
        return splitDiffuse + splitSpecular;
    }
    scatterLight += diffuseColor * diffuse * 0.3183098861837907;
    preserved += (1 + (rcp(fg.x) - 1) * f0) * specular * 0.3183098861837907;
    return (diffuseColor * diffuse + (1 + (rcp(fg.x) - 1) * f0) * specular) * 0.3183098861837907;
}
