// 同一条记录的光照和散射共用一个独立 8×8 区域，禁止滤到邻接粒子。
[[vk::binding(200,0)]] ByteAddressBuffer quadRecords;
[[vk::binding(201,0)]] StructuredBuffer<float4> quadDC;
#ifdef QUAD_NORMAL
[[vk::binding(202,0)]] Texture2DArray<float4> quadInput;
[[vk::binding(203,0),vk::image_format("rgba16f")]] RWTexture2DArray<float4> quadOutput;
#else
[[vk::binding(202,0)]] Texture2D<float4> quadInput;
[[vk::binding(203,0),vk::image_format("rgba16f")]] RWTexture2D<float4> quadOutput;
#endif
[[vk::binding(204,0),vk::image_format("rgba16f")]] RWTexture2DArray<float4> quadMedium;

uint2 quadOrigin(uint index) {
    uint tile = quadRecords.Load(index * 60 + 48);
    return uint2((tile >> 13) & 8191u, tile & 8191u);
}
// 带法线时输出三个颜色通道的一阶系数，像素阶段再以真实法线求值。
#ifdef QUAD_NORMAL
typedef float3x4 QuadLight;
QuadLight quadProject(float3 value, float3 incoming) {
    float4 band = float4(0.886227, float3(-incoming.y, incoming.z, -incoming.x) * 1.53499);
    return float3x4(value.r * band, value.g * band, value.b * band);
}
#else
typedef float3 QuadLight;
QuadLight quadProject(float3 value, float3 incoming) {
    return value * 0.7853981634;
}
#endif
#ifdef FF_LIGHT_GRID
QuadLight quadLocal(uint index, float3 pos) {
    MapSpotLightGpu light = map_spot_lights[index];
    float weight;
    float window = scene_map_soft_window(light,pos,weight);
    if (window <= 0) return (QuadLight)0;
    float3 incoming;
    float power = scene_map_soft_radiance(light,pos,incoming);
    return quadProject(light.radiance_cone_offset.xyz * (window * power), incoming);
}
QuadLight quadLocalLights(float3 pos, uint2 pixel) {
    uint count = ff_grid[4], ranges = ff_grid[5];
    QuadLight sum = (QuadLight)0;
    if (!frame.map_environment.y || !frame.map_environment.z || !count) return sum;
    if (!ranges) {
        for (uint i=0;i<count;++i) sum += quadLocal(ff_grid[6+i],pos);
        return sum;
    }
    uint3 span = ff_grid_span(pos,pixel,count,ranges);
    if (span.x > span.y) return sum;
    for (uint word=span.x>>5;word<=(span.y>>5);++word) {
        uint mask = ff_grid_mask(span,word);
        while (mask) {
            uint slot = (word<<5)+uint(firstbitlow(mask));
            mask &= mask-1;
            sum += quadLocal(ranges==6 ? slot : ff_grid[6+slot],pos);
        }
    }
    return sum;
}
#endif
[numthreads(1,8,8)]
void quadLight(uint3 id : SV_DispatchThreadID) {
    uint2 at = quadOrigin(id.x) + id.yz;
    float3 center = asfloat(quadRecords.Load3(id.x * 60));
    float3 samplePoint = quad_point(center, quadRecords.Load4(id.x * 60 + 16), float2(id.yz)/7,
                                    mul(frame.view_projection,frame.model));
    float3 world = mul(frame.model,float4(samplePoint,1)).xyz;
    float3 normal = float3(0,0,1);
#ifdef QUAD_NORMAL
    normal = normalize(frame.camera_exposure.xyz - world);
    float3x4 skyDirection = (float3x4)0;
#endif
    float4 indirect = quadDC[id.x];
    if (!indirect.w && frame.map_environment_gain.z > 0) {
        if (map_sky_irradiance[0].direct_world) {
            float4 highlight;
            scene_vertex_sky_irradiance(world, normal, 0u, indirect, highlight);
        } else {
            float3x4 sky;
            float receiverMix;
            float3 receiver = scene_sky_bands(world, normal, 0, true, 0u, sky, receiverMix);
#ifdef QUAD_NORMAL
            skyDirection = sky * (0.886227 * frame.map_environment_gain.y * (1 - receiverMix));
            skyDirection[0].x = skyDirection[1].x = skyDirection[2].x = 0;
#endif
            float3 diffuse = max(0, mul(sky, float4(0.282095,0,0,0))) * (0.886227 * frame.map_environment_gain.y);
            indirect.rgb = lerp(diffuse, receiver, receiverMix);
        }
    }
    QuadLight direct = (QuadLight)0;
    for (uint i=0;i<frame.light_count.x;++i) {
        float3 direction;
        float attenuation;
        scene_light_sample(lights[i],world,direction,attenuation);
        direct += quadProject(lights[i].radiance.xyz * attenuation, direction);
    }
#ifdef FF_LIGHT_GRID
    float4 clip = mul(frame.view_projection,float4(world,1));
    float2 uv = saturate(clip.xy/max(1e-8,clip.w) * float2(0.5,-0.5) + 0.5);
    direct += quadLocalLights(world,uint2(min(uv * frame.viewport.xy,frame.viewport.xy - 1)));
#endif
#ifdef QUAD_NORMAL
    // 普通漫反射的一阶带缩放为 2/3。探针 DC 已求值，不重复投影。
    [unroll] for (uint c=0; c<3; ++c) {
        float4 coefficients = direct[c] + skyDirection[c];
        coefficients.x += indirect[c] / 0.282095;
        coefficients.yzw *= 2.0/3.0;
        quadOutput[uint3(at,c)] = coefficients;
    }
#else
    quadOutput[at] = float4(max(0, indirect.rgb + direct),1);
#endif
    // 无参与介质时，进散射为零，透射为一。
    quadMedium[uint3(at,0)] = 0;
    quadMedium[uint3(at,1)] = 1;
}
void quadFilter(uint3 id, int2 axis) {
    int2 origin = int2(quadOrigin(id.x));
#ifdef QUAD_NORMAL
    [unroll] for (uint c=0; c<3; ++c) {
        float4 sum = 0;
        float weight = 0;
        [unroll] for (int i=-1; i<=1; ++i) {
            int2 at = origin + clamp(int2(id.yz) + axis * i, 0, 7);
            float4 bands = quadInput.Load(int4(at,c,0));
            float w = rcp(1 + max(max(bands.x,bands.y),max(bands.z,bands.w)));
            sum += w * bands;
            weight += w;
        }
        quadOutput[uint3(origin + int2(id.yz),c)] = sum / weight;
    }
#else
    float3 sum = 0;
    float weight = 0;
    [unroll] for (int i=-1; i<=1; ++i) {
        int2 at = origin + clamp(int2(id.yz) + axis * i, 0, 7);
        float3 rgb = quadInput.Load(int3(at,0)).rgb;
        float w = rcp(1 + max(rgb.x,max(rgb.y,rgb.z)));
        sum += w * rgb;
        weight += w;
    }
    quadOutput[origin + int2(id.yz)] = float4(sum / weight, 1);
#endif
}
[numthreads(1,8,8)]
void scatterX(uint3 id : SV_DispatchThreadID) {
    quadFilter(id,int2(1,0));
}
[numthreads(1,8,8)]
void scatterY(uint3 id : SV_DispatchThreadID) {
    quadFilter(id,int2(0,1));
}
