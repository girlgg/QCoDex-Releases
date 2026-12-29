// BF 圆形景深。输入为全分辨率的线性场景色及有符号弥散圈。
// 5d905824 分离远近景，022f17c0 / 7e307deb 与 88448b8c / 013db9ea 分轴滤波。
[[vk::binding(0, 0)]] SamplerState linearClamp;
[[vk::binding(1, 0)]] Texture2D<float4> source;
[[vk::binding(2, 0)]] Texture2D<float4> imaginary;
[[vk::binding(3, 0)]] Texture2D<float> radius;
[[vk::binding(4, 0)]] Texture2D<float> nearMask;
[[vk::binding(5, 0)]] Texture2D<float2> coverage;
[[vk::binding(6, 0)]] Texture2D<float4> farColor;
[[vk::binding(7, 0)]] Texture2D<float4> nearColor;
[[vk::binding(8, 0)]] Texture2D<float> signedCoc;
[[vk::binding(9, 0)]] cbuffer CircularFilter {
    float4 weights[17];
};
[[vk::binding(10, 0)]] SamplerState pointClamp;

struct Vertex {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

Vertex circularVertex(uint id : SV_VertexID) {
    Vertex v;
    v.uv = float2(id == 1 ? 2 : 0, id == 2 ? 2 : 0);
    v.position = float4(v.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return v;
}

struct Layers {
    float4 farLayer : SV_Target0;
    float4 nearLayer : SV_Target1;
    float farRadius : SV_Target2;
    float nearRadius : SV_Target3;
};

float4 weightedLayer(float4 red, float4 green, float4 blue, float4 mask) {
    float4 w = mask * 0.25;
    return float4(dot(red, w), dot(green, w), dot(blue, w), dot(w, 1.0.xxxx));
}

Layers splitLayers(Vertex v) {
    float4 red = source.GatherRed(pointClamp, v.uv);
    float4 green = source.GatherGreen(pointClamp, v.uv);
    float4 blue = source.GatherBlue(pointClamp, v.uv);
    float4 coc = signedCoc.GatherRed(pointClamp, v.uv);
    Layers result;
    result.farLayer = weightedLayer(red, green, blue, saturate(coc));
    result.nearLayer = weightedLayer(red, green, blue, saturate(-coc));
    result.farRadius = sqrt(result.farLayer.a);
    result.nearRadius = sqrt(result.nearLayer.a);
    return result;
}

float2 radiusTexel() {
    uint w, h;
    radius.GetDimensions(w, h);
    return 1.0 / float2(w, h);
}

// ce15812e / f5cd557b。邻点半径小于中心值时不参与扩展。
float spreadRadius(float2 uv, float2 axis) {
    float center = radius.SampleLevel(linearClamp, uv, 0);
    center *= center;
    float sum = center;
    float mass = 1;
    [unroll]
    for (int i = 1; i < 8; ++i) {
        float2 pair = float2(radius.SampleLevel(linearClamp, uv + i * axis, 0),
                             radius.SampleLevel(linearClamp, uv - i * axis, 0));
        pair *= pair;
        float2 weight = saturate(pair) * float2(pair.x >= center, pair.y >= center) * float(center * 8.5 >= i);
        sum += dot(weight, pair);
        mass += weight.x + weight.y;
    }
    return sqrt(sum / mass);
}

float spreadHorizontal(Vertex v) : SV_Target0 {
    return spreadRadius(v.uv, float2(radiusTexel().x, 0));
}

float spreadVertical(Vertex v) : SV_Target0 {
    return spreadRadius(v.uv, float2(0, radiusTexel().y));
}

// 0f322efc。四分之一分辨率，用原始半分辨率纹素间距扫描前景覆盖。
float nearMaximum(Vertex v) : SV_Target0 {
    float2 texel = radiusTexel();
    float4 peak = 0;
    [unroll]
    for (int y = 0; y < 5; ++y) {
        [unroll]
        for (int x = 0; x < 5; ++x) {
            float2 offset = (-16.0 + float2(x, y) * 7.9200006) * texel;
            float4 taps = radius.GatherRed(pointClamp, v.uv + offset);
            peak = max(peak, taps * taps);
        }
    }
    return sqrt(max(max(peak.x, peak.y), max(peak.z, peak.w)));
}

struct Vertical {
    float4 realPart : SV_Target0;
    float4 imagPart : SV_Target1;
};
struct NearVertical {
    float4 realPart : SV_Target0;
    float4 imagPart : SV_Target1;
    float3 mask : SV_Target2;
};
struct NearHorizontal {
    float4 color : SV_Target0;
    float mask : SV_Target1;
};

float normalization(float mass) {
    return 33.0 / min(mass + 0.001, 33.0);
}

// 采样步长由中心半径决定。偏移太小时仍执行 33 次累加，重用首个加权值。
NearVertical verticalPass(float2 uv, bool foreground) {
    float center = radius.SampleLevel(linearClamp, uv, 0);
    float stepY = center * center * radiusTexel().y;
    float4 realPart = 0, imagPart = 0, color = 0;
    float2 mask = 0;
    float sampleMask = 0, mass = 0, weight = 0;
    [loop]
    for (int i = -16; i <= 16; ++i) {
        if (i == -16 || 16.0 * stepY >= 1e-5) {
            float2 at = uv + float2(0, i * stepY);
            color = source.SampleLevel(linearClamp, at, 0);
            float r = radius.SampleLevel(linearClamp, at, 0);
            weight = r * r;
            if (foreground) {
                float m = nearMask.SampleLevel(linearClamp, at, 0);
                sampleMask = m * m;
            }
        }
        color *= weight;
        sampleMask *= weight;
        float2 k = weights[abs(i)].xy;
        realPart += k.x * color;
        imagPart += k.y * color;
        mask += k * sampleMask;
        mass += weight;
    }
    float scale = normalization(mass);
    NearVertical result;
    result.realPart = realPart * scale;
    result.imagPart = imagPart * scale;
    result.mask = float3(mask * scale, 0);
    return result;
}

Vertical farVertical(Vertex v) {
    NearVertical filtered = verticalPass(v.uv, false);
    Vertical result;
    result.realPart = filtered.realPart;
    result.imagPart = filtered.imagPart;
    return result;
}

NearVertical nearVertical(Vertex v) {
    return verticalPass(v.uv, true);
}

NearHorizontal horizontalPass(float2 uv, bool foreground) {
    float center = radius.SampleLevel(linearClamp, uv, 0);
    float stepX = center * center * radiusTexel().x;
    float4 realPart = 0, imagPart = 0, a = 0, b = 0;
    float2 mask = 0, sampleMask = 0;
    float mass = 0, weight = 0;
    [loop]
    for (int i = -16; i <= 16; ++i) {
        if (i == -16 || 16.0 * stepX >= 1e-5) {
            float2 at = uv + float2(i * stepX, 0);
            a = source.SampleLevel(linearClamp, at, 0);
            b = imaginary.SampleLevel(linearClamp, at, 0);
            float r = radius.SampleLevel(linearClamp, at, 0);
            weight = foreground ? r : r * r;
            if (foreground) {
                sampleMask = coverage.SampleLevel(linearClamp, at, 0);
            }
        }
        float2 k = weights[abs(i)].xy;
        realPart += (k.x * a - k.y * b) * weight;
        imagPart += (k.x * b + k.y * a) * weight;
        mask += float2(dot(float2(k.x, -k.y), sampleMask), dot(k.yx, sampleMask)) * weight;
        mass += weight;
    }
    float scale = normalization(mass);
    NearHorizontal result;
    result.color = scale * (0.767583 * realPart + 1.862321 * imagPart);
    result.mask = sqrt(max(0, scale * dot(mask, float2(0.767583, 1.862321))));
    return result;
}

float4 farHorizontal(Vertex v) : SV_Target0 {
    return horizontalPass(v.uv, false).color;
}

NearHorizontal nearHorizontal(Vertex v) {
    return horizontalPass(v.uv, true);
}

// 8acc0f5a。先按正弥散圈合成远景，再覆盖近景。此排列使用单次远景采样。
float4 composite(Vertex v) : SV_Target0 {
    float3 base = source.SampleLevel(linearClamp, v.uv, 0).rgb;
    float farCoc = saturate(signedCoc.SampleLevel(linearClamp, v.uv, 0));
    float nearCoc = nearMask.SampleLevel(linearClamp, v.uv, 0);
    float4 back = farColor.SampleLevel(linearClamp, v.uv, 0);
    float4 front = nearColor.SampleLevel(linearClamp, v.uv, 0);
    float3 color = lerp(base, back.rgb / (saturate(back.a) + 0.0001), saturate(farCoc * farCoc * 20.0));
    return float4(lerp(color, front.rgb / (saturate(front.a) + 0.0001), saturate(nearCoc * nearCoc * 10.0)), 1);
}
