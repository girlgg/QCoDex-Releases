// 9d88d4a9 / dc21ef1b。静态灯具在 set2 +8 提供颜色、强度，+32 与 +116 选择颜色来源。
#define BF_FIXTURE 1
[[vk::binding(4,1)]] SamplerState surfaceSampler;
void bfFixtureChannels(BfVertex input, uint index, out float3 localPosition, out float3 channel) {
    uint address = bfInstanceAddress(index);
    localPosition = bfHalf4(bfStreamOffset(address, 1) + input.vertex * 8).xyz;
    uint rgb = streams.Load(bfStreamOffset(address, 9) + input.vertex * 4);
    channel = float3((rgb >> uint3(0,8,16)) & 255) / 255;
}

#ifdef BF_LAYER_UV4
#ifdef BF_PART_TRANSFORMS
BfLayeredVertex matrixFixtureUV4(BfVertex input, out float3 localPosition : TEXCOORD9,
    out float3 channel : TEXCOORD10, out float2 fourth : TEXCOORD11, out nointerpolation uint part : TEXCOORD12) {
    BfLayeredVertex v = matrixLayeredUV4(input, fourth, part);
    bfFixtureChannels(input, v.instanceIndex, localPosition, channel);
    return v;
}
#endif
BfLayeredVertex staticFixtureUV4(BfVertex input, out float3 localPosition : TEXCOORD9,
    out float3 channel : TEXCOORD10, out float2 fourth : TEXCOORD11) {
    BfLayeredVertex v = bfFourUV(input, false, fourth);
    bfFixtureChannels(input, v.instanceIndex, localPosition, channel);
    return v;
}

BfLayeredVertex rigidFixtureUV4(BfVertex input, out float3 localPosition : TEXCOORD9,
    out float3 channel : TEXCOORD10, out float2 fourth : TEXCOORD11) {
#ifdef BF_DIRECT_FIXTURE
    // 2ec973fa 仅使用 t4、t5、t7，不访问 t6。
    BfLayeredVertex v = bfLayeredVertex(input, true, 68, true, 10, false, false);
    fourth = bfHalf2(streams.Load(bfStreamOffset(bfInstanceAddress(v.instanceIndex), 7) + input.vertex * 4));
#else
    BfLayeredVertex v = bfFourUV(input, true, fourth);
#endif
    bfFixtureChannels(input, v.instanceIndex, localPosition, channel);
    return v;
}

#ifndef BF_DIRECT_FIXTURE
[[vk::binding(19,1)]] Texture2D<float4> fixtureColorMap;
[[vk::binding(21,1)]] Texture2D<float4> fixtureMask;
[[vk::binding(22,1)]] SamplerState fixtureSampler;
[[vk::binding(23,1)]] Texture2D<float4> fixtureHeight;
#endif
#else
#ifdef BF_PART_TRANSFORMS
// 4b5fa9a2 %85..100。t10 的低半字选择部件，整体变换保留给灯具面积和位置。
BfLayeredVertex matrixFixture(BfVertex input, out float3 localPosition : TEXCOORD9,
    out float3 channel : TEXCOORD10, out nointerpolation uint part : TEXCOORD11) {
    BfLayeredVertex v = bfLayeredVertex(input, true, 68, true, 10, true);
    bfFixtureChannels(input, v.instanceIndex, localPosition, channel);
    uint address = bfInstanceAddress(v.instanceIndex);
    part = streams.Load(bfStreamOffset(address, 10) + input.vertex * 4) & 65535;
    return v;
}
#endif

// 685ebb7e %70..101 以放置变换构造切线基，不读取部件选择流。t9 与 t15 保留。
BfLayeredVertex staticFixture(BfVertex input, out float3 localPosition : TEXCOORD9, out float3 channel : TEXCOORD10) {
    BfLayeredVertex v = bfLayeredVertex(input, false);
    bfFixtureChannels(input, v.instanceIndex, localPosition, channel);
    return v;
}

BfLayeredVertex fixtureVertex(BfVertex input, out float3 localPosition : TEXCOORD9, out float3 channel : TEXCOORD10) {
    BfLayeredVertex v = bfLayeredVertex(input, true);
    bfFixtureChannels(input, v.instanceIndex, localPosition, channel);
    return v;
}

[[vk::binding(13,1)]] Texture2D<float4> fixtureColorMap;
[[vk::binding(15,1)]] Texture2D<float4> fixtureMask;
[[vk::binding(16,1)]] SamplerState fixtureSampler;
[[vk::binding(17,1)]] Texture2D<float4> fixtureHeight;
#endif

float3 bfFixtureEmission(float3 localPosition, float3 channel, float4 uv, float3 tangentView,
    float3 origin, uint instanceIndex, float4 source, uint4 alternate, uint4 words[13]) {
    uint base = bfTransformBase(bfInstanceAddress(instanceIndex), false, 0);
#ifdef BF_PART_TRANSFORMS
    // 4312679f %165..183 的放置轴从第二行起，部件矩阵只参与表面旋转。
    float3x3 rows = (float3x3)bfObject(base + 1);
#else
    float3x3 rows = (float3x3)bfObject(base);
#endif
    float3 x = rows._m00_m10_m20;
    float3 y = rows._m01_m11_m21;
    float3 z = rows._m02_m12_m22;
    float3 scale = float3(length(x), length(y), length(z));
    float3 relative = eye - origin;
    float4 p19 = asfloat(words[0]);
    float4 p20 = asfloat(words[1]);
    float4 p21 = asfloat(words[2]);
    float4 p22 = asfloat(words[3]);
    float4 p23 = asfloat(words[4]);
    float4 p24 = asfloat(words[5]);
    float4 p25 = asfloat(words[6]);
    float4 p27 = asfloat(words[8]);
    float4 p29 = asfloat(words[10]);
    float4 p30 = asfloat(words[11]);
    float response = 0;
    switch (words[10].w) {
    case 0: {
        // %756..914，红通道视差，绿通道始终取未偏移的遮罩。
        float2 coord = words[6].x ? uv.zw : uv.xy;
        float2 mask = fixtureMask.SampleBias(fixtureSampler, coord, mipBias).xy;
        if (words[3].x) {
            float height = p27.x;
            float span = p21.x - p20.x;
            if (words[7].x && abs(span) > 0.0000152587890625) {
                height *= 1 - saturate((length(relative) - p20.x) / span);
            }
            int steps = clamp(int(8 - 2 * abs(tangentView.z)), 2, 32);
            float dz = rcp(float(steps - 1));
            float2 stepUV = dz * height * float2(-tangentView.x, tangentView.y) / tangentView.z;
            float2 dx = ddx(coord), dy = ddy(coord);
            float2 offset = 0;
            float level = 1;
            float previous = 1;
            [loop]
            for (int i = 0; i < steps; ++i) {
                float sampleHeight = fixtureHeight.SampleGrad(surfaceSampler, coord + offset, dx, dy).x;
                if (sampleHeight > level || i == steps - 1) {
                    float difference = previous - (level + dz);
                    offset = offset - stepUV + (difference / (difference + level - sampleHeight)) * stepUV;
                    break;
                }
                previous = sampleHeight;
                level -= dz;
                offset += stepUV;
            }
            float2 at = coord + offset;
            mask.x = fixtureMask.SampleBias(fixtureSampler, words[4].x ? saturate(at) : at, mipBias).x;
        }
        response = mask.x * (1 - mask.y) * exp2(log2(1 - saturate(tangentView.z)) * p24.x);
        break;
    }
    case 1: {
        // %915..975，只有第一项在除法之前饱和距离平方。
        float3 a = localPosition - p21.yzw;
        float3 b = localPosition - p20.yzw;
        float3 c = localPosition - p19.yzw;
        float gain = 0.02 * p29.x;
        float sum = gain / saturate(dot(a,a)) + gain / dot(b,b) + gain / dot(c,c);
        float factor = 1 - exp2(log2(1 - saturate(tangentView.z)) * p24.x);
        float t = saturate((0.1 + factor * sum) * 0.909090877);
        response = saturate(t * t * (3 - 2 * t));
        break;
    }
    case 2: {
        // %976..1232，镜像放置翻转第一轴，再在局部空间投射到圆角灯罩。
        float3 v = relative / scale;
        float3 camera = float3(dot(v,normalize(x)) * (dot(cross(x,y),z) < 0 ? -1 : 1),
            dot(v,normalize(y)),dot(v,normalize(z)));
        float3 delta = camera - p23.yzw;
        float3 direction = localPosition - camera;
        direction = any(direction != 0) ? normalize(direction) : 0;
        float3 radial = any(delta != 0) ? normalize(abs(delta)) : 0;
        float3 inverse = rcp(abs(p24.yzw));
        float3 normal = -direction * lerp(inverse, 1, 0.8 * max(radial.x,max(radial.y,radial.z)));
        float3 start = delta * inverse;
        float3 ray = direction * inverse;
        float distance = -dot(start,normal) / dot(ray,normal);
        float3 q = start + distance * ray;
        float edge = max(0, length(max(0, abs(q) - 1 + p29.z)) - p29.z);
        float3 count = floor(p22.yzw);
        if (any(count > 1)) {
            float3 cell = (frac((q + 1) * 0.5 * count) - 0.5) * 2 / count;
            float3 size = lerp(1, p25.yzw, float3(count > 1));
            float inner = max(0, length(max(0, abs(cell / size) - size / count + p29.z)) - p29.z);
            edge = edge / min(abs(size.x),min(abs(size.y),abs(size.z))) + inner;
        }
        response = distance < 0 ? 0 : 0.0001 / max(0.0001, edge * edge / p29.y);
        break;
    }
    }
    // %1236..1278，纹理优先于实体常量，强度不随颜色来源切换。
    if (alternate.w == 2) {
        float4 texel = fixtureColorMap.SampleBias(surfaceSampler, words[0].x ? uv.xy : uv.zw, mipBias);
        source.rgb = texel.rgb * (texel.a * texel.a);
    } else if (alternate.w == 1) {
        source.rgb = asfloat(alternate.xyz);
    }
    float2 extent = words[12].x ? p27.yz : p27.yz * scale.y;
    float intensity = source.w / max(0.00001, 3.14159274 * extent.x * extent.y);
    float gain = words[11].x ? max(p30.y * channel.x, max(p30.w * channel.y, p30.z * channel.z)) : p30.y;
    return response * source.rgb * intensity * gain;
}
