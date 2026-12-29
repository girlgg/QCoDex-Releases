// 由工作台观察和方向光共同读取原生附件，不改变材质的输出布局。
[[vk::binding(0, 0)]] Texture2D<float4> primary;
[[vk::binding(1, 0)]] Texture2D<float4> baseColor;
[[vk::binding(2, 0)]] Texture2D<float4> radiance;
[[vk::binding(3, 0)]] Texture2D<float4> attributes;
[[vk::binding(16, 0)]] Texture2D<float4> tileLighting;
cbuffer BfInspection : register(b4) {
    float selection : packoffset(c96.x);
    float3 cameraEye : packoffset(c99);
};

float4 inspectVertex(uint id : SV_VertexID) : SV_Position {
    return float4((id == 1 ? 3 : -1), (id == 2 ? 3 : -1), 0, 1);
}

float3 unpackPrimary(float4 packed) {
    float2 v = packed.xy * 2 - 1;
    uint face = min(5u, 2 * uint(packed.w * 3 + 0.5) + uint(packed.z > 0.5));
    float sign = (face & 1) ? -1 : 1;
    float dominant = sign * sqrt(saturate(1 - dot(v, v)));
    uint axis = face >> 1;
    if (axis == 2) {
        return float3(sign * v.x, -v.y, dominant);
    }
    if (axis == 1) {
        return float3(v.x, dominant, sign * v.y);
    }
    return float3(dominant, -v.y, -sign * v.x);
}

// 48066959 %87..94、c5eb3c8d %88..95。反解 RT0 的偏置和半区缩放。
float bfRoughness(float encoded) {
    return saturate(1 - (abs(encoded - 0.5) - 0.0014662756584584713) * 2.007843255996704);
}

// 48066959 %134..137、%232..243；c5eb3c8d %135..138、%236..238、%311..313。
// 低四位区分类别。双面分层写 241，风场布料写 225，二者均不以 RT2.y 混合底色。
[[vk::binding(23, 0)]] Texture2D<uint4> secondLayer;

// CS 8267 %242..301。RT5 的每对半字高位在前。
float3 bfPaintNormal(uint4 words) {
    uint data = (words.z << 16) | words.w;
    uint face = min(words.y & 7, 5u);
    float2 v = float2(data & 4095, (data >> 12) & 4095) * 0.00034535132 - 0.707106769;
    float sign = (face & 1) ? -1 : 1;
    float h = sign * sqrt(saturate(1 - dot(v, v)));
    if (face >= 4) {
        return float3(sign * v.x, -v.y, h);
    }
    if (face >= 2) {
        return float3(v.x, h, sign * v.y);
    }
    return float3(h, -v.y, -sign * v.x);
}

float3 bfReflectance(float3 color, float4 surface, int3 pixel) {
    uint category = uint(surface.w * 255 + 0.5) & 15;
    float reflection = (surface.z * surface.z) * 0.16;
    if (category == 3) {
        float level = (1 - surface.x) * surface.z;
        return lerp(0.16 * level * level, color, surface.y);
    }
    if (category == 4) {
        uint4 words = secondLayer.Load(pixel);
        float3 tint = float3((words.y >> 8) & 255, words.x & 255, words.x >> 8) / 255.0;
        float level = (1 - surface.x) * surface.z;
        return lerp(0.16 * level * level, tint * tint, surface.y);
    }
    if (category == 0 || category == 5 || category == 7) {
        return lerp(reflection.xxx, color, surface.y);
    }
    return reflection.xxx;
}

float4 inspectPixel(float4 position : SV_Position) : SV_Target {
    int3 pixel = int3(position.xy, 0);
    // 单方向光照图排列写目标 3.w = 0，但目标 2.w 有原生材质标记。
    if (radiance.Load(pixel).w == 0 && attributes.Load(pixel).w == 0) {
        discard;
    }
    float3 rgb = baseColor.Load(pixel).rgb;
    if (selection == 0) {
        rgb = tileLighting.Load(pixel).rgb;
    } else if (selection == 2) {
        rgb = unpackPrimary(primary.Load(pixel)) * 0.5 + 0.5;
    } else if (selection == 3) {
        rgb = bfRoughness(primary.Load(pixel).z).xxx;
    } else if (selection == 4) {
        float4 surface = attributes.Load(pixel);
        uint category = uint(surface.w * 255 + 0.5) & 15;
        if (category > 7) {
            discard;
        }
        rgb = bfReflectance(rgb, surface, pixel);
    }
    return float4(rgb, 1);
}
