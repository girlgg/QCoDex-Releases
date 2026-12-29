// 方向光圆盘、可见性和高光。延迟及透明各自在调用点提供入射辐亮度。
cbuffer BfSun : register(b6) {
    float4 unprojectX;
    float4 unprojectY;
    float4 unprojectZ;
    float4 unprojectW;
    float3 sourceDirection;
    float skyExposure;
    float2 disc;
    uint rectangleCount;
    uint areaSpotCount;
    float3 energy;
    float specularGain;
    float3 punctualEye;
    uint punctualCount;
};

static const float3 lightDirection = normalize(sourceDirection);

struct BfSunTerms {
    float4 diffuse;
    float4 specular;
    float4 compensated;
    float3 direct;
};

float3 bfDiscDirection(float3 view, float3 normal) {
    float3 reflected = reflect(-view, normal);
    float projection = dot(reflected, lightDirection);
    if (projection < disc.x) {
        float3 tangent = reflected - projection * lightDirection;
        if (disc.y == 0) {
            return lightDirection;
        }
        return normalize(disc.x * lightDirection + disc.y * normalize(tangent));
    }
    return reflected;
}

float bfSunDiffuse(float3 normal, float3 view, float nl, float nv, float alpha2) {
    float3 h = normalize(lightDirection + view);
    float lh = saturate(dot(lightDirection, h));
    float nh = abs(dot(normal, h)) + 1e-5;
    return bfDiffuseResponse(lh, nh, nl, 0.99999 - nv, alpha2);
}

float3 bfDiscSpecular(float3 direction, float3 normal, float3 view, float nv, float alpha2, float3 f0, float3 incident) {
    float3 h = normalize(direction + view);
    float lh = saturate(dot(direction, h));
    float nh = saturate(dot(normal, h));
    float nl = saturate(dot(normal, direction));
    float3 fresnel = f0 + bfFifthPower(1 - lh) * (1 - f0);
    float visibility = 0.5 / (nv * bfVisibilityRoot(nl, alpha2) + nl * bfVisibilityRoot(nv, alpha2));
    float denominator = (alpha2 * nh - nh) * nh + 1;
    float distribution = alpha2 / (denominator * denominator);
    return (fresnel * incident) * (distribution * visibility);
}

float3 bfSunSpecular(float3 normal, float3 view, float nv, float alpha2, float3 f0, float3 incident) {
    return bfDiscSpecular(bfDiscDirection(view, normal), normal, view, nv, alpha2, f0, incident);
}

[[vk::binding(12, 0)]] Texture2D<float4> preIntegratedFG;
[[vk::binding(13, 0)]] SamplerState fgSampler;

// 48066959 %276..305。单采样视图没有交错偏移，先完成逐行乘加再做齐次除法。
float bfUnprojectRow(float4 row, float3 clip) {
    precise float xy = mad(clip.y, row.y, clip.x * row.x);
    precise float xyz = mad(clip.z, row.z, xy);
    return xyz + row.w;
}

[[vk::binding(18, 0)]] Texture2D<float> shadowDepth;
[[vk::binding(19, 0)]] SamplerComparisonState shadowSampler;
[[vk::binding(68, 0)]] Texture2D<float> nearShadowDepth;
[[vk::binding(69, 0)]] Texture2D<float> middleShadowDepth;
cbuffer BfShadowView : register(b20) {
    float4 shadowSamples : packoffset(c25);
    float4 shadowDisk[36] : packoffset(c27);
    float4 shadowScale : packoffset(c63);
    float4 shadowBlend[2] : packoffset(c64);
    float2 shadowDepthScale : packoffset(c66);
    float4 innerShadowRows[8] : packoffset(c72);
    float4 shadowX : packoffset(c88);
    float4 shadowY : packoffset(c89);
    float4 shadowZ : packoffset(c90);
    float3 shadowCenter : packoffset(c99);
    float shadowLayerCount : packoffset(c99.w);
};

// 相机相对输入先求原点差，前向世界坐标以零为原点。滤波边界按各阶段的 Gather 覆盖范围留出。
float3 bfInnerProjection(float3 relative, float3 origin, uint layer) {
    uint j = layer * 4;
    float3 p = relative + (origin - innerShadowRows[j+3].xyz);
    float3 q = float3(bfUnprojectRow(innerShadowRows[j], p), bfUnprojectRow(innerShadowRows[j+1], p),
        bfUnprojectRow(innerShadowRows[j+2], p));
    q.xy = q.xy * float2(0.5, -0.5) + 0.5;
    return q;
}

uint bfInnerShadow(float3 relative, float3 origin, float footprint, out float3 q) {
    q = 0;
    if (shadowLayerCount > 1) {
        uint w, h;
        nearShadowDepth.GetDimensions(w, h);
        float2 border = footprint / float2(w, h);
        [unroll] for (uint i = 0; i < 2; ++i) {
            q = bfInnerProjection(relative, origin, i);
            if (all(q.xy >= border) && all(q.xy <= 1.0 - border) && q.z >= 0 && q.z <= 1) {
                return i;
            }
        }
    }
    return 2;
}

float3 bfShadowProject(float3 p) {
    float3 q = float3(bfUnprojectRow(shadowX, p), bfUnprojectRow(shadowY, p), bfUnprojectRow(shadowZ, p));
    q.xy = q.xy * float2(0.5, -0.5) + 0.5;
    return q;
}

// DeferredShadow 14cd057e %103..194。四个比较块覆盖相邻四个 3×3 核。
float bfShadowKernel(Texture2D<float> depthMap, float3 q) {
    uint w, h;
    depthMap.GetDimensions(w, h);
    float2 size = float2(w, h);
    float2 t = q.xy * size + 0.5;
    float2 at = floor(t);
    float2 f = t - at;
    float4 a = depthMap.GatherCmp(shadowSampler, (at + float2(-1,-1)) / size, q.z);
    float4 b = depthMap.GatherCmp(shadowSampler, (at + float2( 1,-1)) / size, q.z);
    float4 c = depthMap.GatherCmp(shadowSampler, (at + float2(-1, 1)) / size, q.z);
    float4 d = depthMap.GatherCmp(shadowSampler, (at + float2( 1, 1)) / size, q.z);
    float x = f.x;
    float top = (1-x)*a.w + (2-x)*a.z + (3-x)*a.y + (2-2*x)*a.x + (1+x)*b.w +
        (2+x)*b.x + (2-x)*c.z + (1-x)*c.w + (1+x)*d.w + x*(2*b.y + b.z + d.z);
    float lower = (1-x)*a.x + (2-x)*a.y + (1+x)*b.x + (2-x)*c.y + (1-x)*c.x +
        (3-x)*c.z + (2-2*x)*c.w + (1+x)*d.x + (2+x)*d.w + x*(d.y + b.y + 2*d.z);
    return saturate(lerp(top, lower, f.y) * (1.0 / 15.0));
}

float bfShadowFilter(float3 q) {
    return bfShadowKernel(shadowDepth, q);
}

// 27309814，f7a4a38a %671..789 和 46e0312e %5034..5350。沿两条偏移后的纤维方向求纵向分布。
float bfStrandLobe(float3 t, float3 x, float3 y, float k) {
    float a = dot(t, x);
    float b = dot(t, y);
    float z = sqrt(saturate(1 - a * a)) * sqrt(saturate(1 - b * b));
    return exp2(k * (z - a * b)) * rsqrt(saturate(6.283185307 * z + 1e-5));
}

// df7ad7c7 %579..726、46e0312e %1035..1148。同一响应分别使用灯心方向或太阳圆盘方向。
float3 bfStrandSpecular(float3 normal, float3 strand, float3 view, float3 x, float3 pigment) {
    float fresnel = min(0.2, 0.0465 + 0.9535 * bfFifthPower(1 - saturate(dot(x, normalize(x + view)))));
    // 51f9ef2d 的 RT2.x 固定为零，RT5.x 高字节为 102。
    const float b = 0.1308997124;
    const float w = 1 / (b * b);
    const float k = w * 1.442695041;
    float first = (b * w / (exp2(k) - exp2(-k))) * bfStrandLobe(normalize(strand - normal * 0.07), x, view, k);
    float second = 0.02247062139 * bfStrandLobe(normalize(strand + normal * 0.07), x, view, 6.569482803);
    return (saturate(dot(normal, x)) * 0.4 * fresnel) *
        (first + 10 * exp2(pigment * 0.49799996614456177) * second);
}

BfSunTerms bfLashSun(float3 normal, float3 strand, float3 view, float3 diffuse, float3 f0,
                     float roughness, float visibility) {
    BfSunTerms result;
    result.diffuse = result.specular = result.compensated = float4(0, 0, 0, 1);
    result.direct = 0;
    float nl = saturate(dot(normal, lightDirection));
    if (nl > 0) {
        float3 hairNormal = normalize(cross(cross(-view, strand), strand));
        float3 x = bfDiscDirection(view, hairNormal);
        float2 uv = float2(saturate(dot(hairNormal, view)), roughness * roughness);
        float fg = preIntegratedFG.SampleLevel(fgSampler, uv, 0).x;
        float3 pigment = log2(max(abs(diffuse), 1e-6));
        float3 incident = (nl * visibility) * energy;
        result.diffuse.rgb = (1 - max(roughness, 0.04472136) * 0.33774835) * incident;
        result.specular.rgb = incident * bfStrandSpecular(normal, strand, view, x, pigment);
        result.compensated.rgb = result.specular.rgb * specularGain * (1 + (rcp(fg) - 1) * f0) *
            (0.318309886 * exp2(pigment * 0.4020000100135803));
        result.direct = diffuse * 0.318309886 * result.diffuse.rgb + result.compensated.rgb;
    }
    return result;
}

// bcf8b4f0 %675..721、ad1c74f1 %5290..5338。切线与副切线方向使用不同的分布宽度。
float3 bfHairSpecular(float3 l, float3 n, float3 t, float3 view, float alpha, float amount, float3 f0, float3 incident) {
    float3 h = normalize(view + l);
    float3 b = cross(n, t);
    float a = clamp(amount, -0.97, 0.97);
    float p = alpha * (1 + a);
    float q = alpha * (1 - a);
    float nv = abs(dot(n, view)) + 1e-5;
    float nl = saturate(dot(n, l));
    float gv = length(float3(p * dot(t, view), q * dot(b, view), nv));
    float gl = length(float3(p * dot(t, l), q * dot(b, l), nl));
    float visibility = 0.5 / max(nl * gv + nv * gl, 1.17549435e-38);
    float pq = p * q;
    float3 v = float3(q * dot(t, h), p * dot(b, h), pq * saturate(dot(n, h)));
    float s = dot(v, v);
    float distribution = s == 0 ? 1 : (pq * pq * pq) / (s * s);
    float3 fresnel = f0 + bfFifthPower(1 - saturate(dot(l, h))) * (1 - f0);
    return fresnel * incident * (distribution * visibility);
}
