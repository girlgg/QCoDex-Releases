// 视锥深度按地图单位计。每个切片保存到其远端为止的累计散射与透射率。
static const uint2 volume_size = uint2(144,96);
uint2 volume_origin(uint layer) {
    return uint2(layer & 15, layer >> 4) * volume_size;
}

#ifdef FF_VOLUME_COMPOSE
[[vk::binding(153,0)]] Texture2D<float4> integrated;
[[vk::binding(154,0)]] SamplerState volume_sampler;
#ifdef FF_MULTISAMPLE
[[vk::binding(116,0)]] Texture2DMS<float2> receiver;
#else
[[vk::binding(116,0)]] Texture2D<float2> receiver;
#endif
float4 volume_plane(float2 coord, uint layer) {
    if (layer == 0) return float4(0,0,0,1);
    float2 uv = (volume_origin(layer-1) + coord) / (volume_size * uint2(16,8));
    return integrated.SampleLevel(volume_sampler,uv,0);
}
float4 ff_volume_resolve(float4 position : SV_Position
#ifdef FF_MULTISAMPLE
    ,uint sample_id : SV_SampleIndex
#endif
) : SV_Target {
    if (frame.environment.w != 0) return 0;
#ifdef FF_MULTISAMPLE
    float2 surface = receiver.Load(int2(position.xy),sample_id);
#else
    float2 surface = receiver.Load(int3(position.xy,0));
#endif
    float scale = length(engine_column4(frame.model,0).xyz);
    float iw = frame.inverse_view_projection[3][2] * surface.x + frame.inverse_view_projection[3][3];
    float depth = surface.y == 0 ? 2176 : rcp(max(1e-8,scale*iw));
    float slice = min(128.0,37.0003 * log2(1 + max(0.0,depth-4) / 217.6));
    float2 coord = clamp(position.xy / frame.viewport.xy * volume_size,0.5,volume_size-0.5);
    uint lo = min(127u,uint(slice));
    float4 medium = lerp(volume_plane(coord,lo),volume_plane(coord,lo+1),slice-lo);
    return float4(medium.rgb,1-medium.a);
}
#else
[[vk::binding(155,0)]] StructuredBuffer<uint> volume_lights;
struct MediumBox {
    float4 center_density, half_extent_fade, axis_x_phase, axis_y, axis_z;
};
[[vk::binding(154,0)]] StructuredBuffer<MediumBox> boxes;
[[vk::binding(153,0),vk::image_format("rgba16f")]] RWTexture2D<float4> integrated;
#ifdef FF_VOLUME_HISTORY
struct VolumeHistory { column_major float4x4 clip; uint4 valid; };
[[vk::binding(145,0)]] ConstantBuffer<VolumeHistory> volume_history;
#endif
#ifdef FF_LOCAL_SHADOWS
[[vk::binding(151,0)]] Texture2D<float> local_depth;
[[vk::binding(115,0)]] SamplerComparisonState volume_compare;

float volume_shadow(uint index, float3 pos) {
    FFLocalProjection p = ff_projections[index];
    if (!p.page) return 1;
    float4 q = mul(p.clip,float4(pos,1));
    if (q.w <= 0 || q.z < 0 || q.z > q.w || any(abs(q.xy) > q.w)) return 1;
    float2 uv = q.xy/q.w * float2(0.5,-0.5) + 0.5;
    float2 coord = (ff_tile(p.page) + clamp(uv,1.0/1024,1023.0/1024)) / ff_layout;
    return local_depth.SampleCmpLevelZero(volume_compare,coord,q.z/q.w + p.bias);
}
#endif

float2 volume_medium(float3 source) {
    float density = 0.0001;
    float moment = density * 0.5;
    uint count, stride;
    boxes.GetDimensions(count,stride);
    for (uint i=0; i<count; ++i) {
        MediumBox box = boxes[i];
        float3 delta = source-box.center_density.xyz;
        float3 p = float3(dot(delta,box.axis_x_phase.xyz),dot(delta,box.axis_y.xyz),dot(delta,box.axis_z.xyz));
        float3 edge = saturate(1 + (abs(p)-box.half_extent_fade.xyz)*box.half_extent_fade.w);
        float weight = saturate(1-length(edge))*box.center_density.w;
        density += weight;
        moment += weight*box.axis_x_phase.w;
    }
    return float2(density,moment/density);
}

// 在当前深度区间按光源所张的角均匀采样。用逆概率密度恢复区间均值。
float3 volume_light(uint index, float3 pos, float3 ray, float g, float width, float jitter) {
    if (!(volume_lights[index>>5] & (1u<<(index&31)))) return 0;
    MapSpotLightGpu light = map_spot_lights[index];
    if (!light.point_parameters.w) return 0;
    float3 segment = light.segment_cone_bias.xyz;
    float3 begin = pos-ray*(jitter*width);
    float3 relative = light.position_inverse_radius.xyz-begin;
    float3 normal = relative-ray*dot(relative,ray);
    float3 lateral = segment-ray*dot(segment,ray);
    float t = clamp(-dot(normal,lateral)/max(1e-12,dot(lateral,lateral)),-1,1);
    float3 target = relative+t*segment+light.direction_cone_scale.xyz*light.radiance_cone_offset.w;
    float center = clamp(dot(target,ray),0,width);
    float distance_to_ray = length(target-ray*center);
    float correction = 1;
    if (distance_to_ray > width*0.001 && distance_to_ray < width*64) {
        float a = -atan(center/distance_to_ray);
        float b = atan((width-center)/distance_to_ray);
        float offset = distance_to_ray*tan(lerp(a,b,jitter));
        pos = begin+ray*(center+offset);
        correction = (b-a)*(distance_to_ray*distance_to_ray+offset*offset)/(distance_to_ray*width);
    }
    float weight;
    float window = scene_map_soft_window(light,pos,weight);
    if (window <= 0) return 0;
    float3 incoming;
    float power = scene_map_soft_radiance(light,pos,incoming);
#ifdef FF_LOCAL_SHADOWS
    power *= volume_shadow(index,pos);
#endif
    float3 delta = light.position_inverse_radius.xyz-pos;
    float along = clamp(dot(-delta,segment)/max(1e-12,dot(segment,segment)),-1,1);
    float3 nearest = delta+segment*along;
    float cosine = dot(ray,nearest)*rsqrt(max(1e-12,dot(nearest,nearest)));
    // 用解析相函数近似有限角宽的 BC4 查表，保留各向同性切片的归一化。
    float d = max(0.001,1+g*g-2*g*cosine);
    float phase = 0.0625*(1-g*g)*rsqrt(d)/d;
    return light.radiance_cone_offset.xyz*(1.5*3.14159265*phase*window*power*correction);
}

float3 volume_incident(float3 pos, float3 ray, float g, uint2 pixel, float width, float jitter) {
    uint count = ff_grid[4], ranges = ff_grid[5];
    float3 sum = 0;
    if (frame.map_environment.y == 0 || frame.map_environment.z == 0 || !count) return sum;
    if (!ranges) {
        for (uint i=0;i<count;++i) sum += volume_light(ff_grid[6+i],pos,ray,g,width,jitter);
        return sum;
    }
    uint3 span = ff_grid_span(pos,pixel,count,ranges);
    if (span.x > span.y) return sum;
    for (uint word=span.x>>5;word<=(span.y>>5);++word) {
        uint mask = ff_grid_mask(span,word);
        while (mask) {
            uint slot = (word<<5)+uint(firstbitlow(mask));
            mask &= mask-1;
            sum += volume_light(ranges==6 ? slot : ff_grid[6+slot],pos,ray,g,width,jitter);
        }
    }
    return sum;
}

[numthreads(8,8,1)]
void ff_volume(uint2 id : SV_DispatchThreadID) {
    float2 uv = (id+0.5)/volume_size;
    uint2 pixel = uint2(uv*frame.viewport.xy);
    float4 world = mul(frame.inverse_view_projection,float4(uv*float2(2,-2)+float2(-1,1),1,1));
    float3 eye = frame.camera_exposure.xyz;
    float3 step_world = (world.xyz-eye*world.w)*length(engine_column4(frame.model,0).xyz);
    float3 ray = normalize(step_world);
    float3 origin = engine_source_position(eye);
    float3 step_source = engine_source_position(eye+step_world)-origin;
    float jitter = 0.5;
#ifdef FF_VOLUME_HISTORY
    jitter = frac(0.5+0.61803399*(volume_history.valid.w%256));
#endif
    float4 accum = float4(0,0,0,1);
    float start = 4;
    for (uint layer=0;layer<128;++layer) {
        float end_depth = 4 + 217.6*(exp2((layer+1)*0.0270268)-1);
        float depth = lerp(start,end_depth,jitter);
        float2 medium = volume_medium(origin+depth*step_source);
        float3 incident = volume_incident(eye+depth*step_world,ray,medium.y,pixel,length(step_world)*(end_depth-start),jitter);
        float trans = exp(-medium.x*(end_depth-start)*length(step_source));
        accum.rgb += accum.a*(1-trans)*incident;
        accum.a *= trans;
        uint2 dest = volume_origin(layer)+id;
        float4 value = accum;
#ifdef FF_VOLUME_HISTORY
        if (volume_history.valid.z) value = lerp(value,integrated[dest],0.95);
#endif
        integrated[dest] = value;
        start = end_depth;
    }
}
#endif
