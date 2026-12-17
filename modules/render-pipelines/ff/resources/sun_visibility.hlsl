// FF25 普通表面接触修正。按像素步长选择深度级别，只降低已有太阳可见性。
#ifdef FF_SUN_CONTACT
[[vk::binding(119, 0)]] Texture2D<float> ff_depth_half;
[[vk::binding(120, 0)]] Texture2D<float> ff_depth_quarter;

float ff_contact(float visibility, float3 world, float3 normal, float2 size) {
    if (visibility < 1.0 / 16384.0) return visibility;
    float3 light = normalize(ff_sun.clip[2].xyz);
    if (dot(normal, light) <= 0.0) return visibility;
    float scale = ff_unit_scale();
    float4 start = mul(view.view_projection, float4(world, 1));
    // 正交视图没有透视倒深度变化，不能套用这条路径。
    if (start.w <= 0.0 || scale <= 0.0 || view.inverse_view_projection[3][2] == 0.0) return visibility;
    const float range = 4.0;
    const float stride = 8.0;
    const float thickness = 1.0;
    float2 extent;
    extent.x = length(view.view_projection[0].xyz);
    extent.y = length(view.view_projection[1].xyz);
    float2 reach = range * scale * 0.5 * size * extent / start.w;
    float fade = saturate(min(reach.x, reach.y) / stride - 1.0);
    if (fade == 0.0) return visibility;
    float4 delta = mul(view.view_projection, float4(light * scale, 0));
    float near_w = rcp(view.inverse_view_projection[3][2] + view.inverse_view_projection[3][3]);
    float distance = range;
    if (start.w + delta.w * range < near_w && delta.w < 0.0) {
        distance = max(0.0, (near_w - start.w) / delta.w);
    }
    float4 end = start + delta * distance;
    if (end.w <= 0.0) return visibility;
    float2 uv = saturate(start.xy / start.w * float2(0.5, -0.5) + 0.5);
    float2 span = end.xy / end.w * float2(0.5, -0.5) + 0.5 - uv;
    float2 boundary = select(span < 0.0, uv, 1.0 - uv) / max(abs(span), 1e-8);
    float clip = saturate(min(boundary.x, boundary.y));
    span *= clip;
    float inverse = scale / start.w;
    float slope = (scale / end.w - inverse) * clip;
    float2 length_px = abs(span) * size;
    float count = min(max(length_px.x, length_px.y), max(reach.x, reach.y));
    if (count <= 1.0) return visibility;
    float step_scale = 1.0;
    float progress = 0.0;
    // 静态视图使用区间中点，不引入帧噪声。
    [loop] for (uint i = 0; i <= 4001; ++i) {
        uint level = uint(min(2.0, floor(progress * (1.0 / 32.0) / step_scale)));
        step_scale = float(1u << level);
        float step_size = step_scale * stride;
        float t = min(254.0 / 255.0, (progress + 0.5 * step_size) / count);
        float advance = t + 1.0 / count;
        float2 location = uv + span * advance;
        if (any(location < 0.0) || any(location >= 1.0)) break;
        int2 pixel = int2(location * size);
        float depth;
        if (level == 0) depth = ff_depth_input.Load(int3(pixel, 0));
        else if (level == 1) depth = ff_depth_half.Load(int3(pixel >> 1, 0));
        else depth = ff_depth_quarter.Load(int3(pixel >> 2, 0));
        float predicted = inverse + slope * advance;
        if (predicted <= 0.0) break;
        float difference = rcp(predicted) - depth * 1.004;
        if (depth > 0.0 && difference > 0.0 && difference - thickness <= step_scale) {
            float falloff = 1.0 - (1.0 - t) * (1.0 - difference * predicted);
            float candidate = saturate((4.0 * falloff - 1.0) / 3.0);
            return lerp(visibility, min(visibility, candidate), fade);
        }
        if (t >= 254.0 / 255.0) break;
        progress += step_size;
    }
    return visibility;
}
#endif

#ifdef FF_BOUNCE
#ifdef FF24
typedef float3 FFIncident;
float3 ff_encode_incident(float3 radiance) { return radiance; }
#else
// FF25 扇区积分后先截断到 9 位尾数，三个分量共用 5 位指数。
typedef uint FFIncident;
uint ff_encode_incident(float3 radiance) {
    float3 value = clamp(radiance,0.0,65408.0);
    float largest = max(max(value.x,value.y),max(value.z,exp2(-16.0)));
    uint exponent = (asuint(largest)+16384u)>>23;
    uint3 mantissa = uint3(value * asfloat(0x83000000u - (exponent<<23))) & 511u;
    return ((exponent-111u)<<27) | (mantissa.z<<18) | (mantissa.y<<9) | mantissa.x;
}
#endif
#endif

struct FFScreenResult {
    float2 visibility : SV_Target0;
#ifdef FF_BOUNCE
    FFIncident indirect : SV_Target1;
#endif
};
#ifdef FF_MULTISAMPLE
FFScreenResult ff_sun_screen(float4 position : SV_Position, uint sample_id : SV_SampleIndex) {
    uint width, height, samples;
    receiver.GetDimensions(width, height, samples);
    float2 surface = receiver.Load(int2(position.xy), sample_id);
#else
FFScreenResult ff_sun_screen(float4 position : SV_Position) {
    uint width, height;
    receiver.GetDimensions(width, height);
    float2 surface = receiver.Load(int3(position.xy, 0));
#endif
    FFScreenResult output = (FFScreenResult)0;
    output.visibility = 1.0;
    if (surface.y == 0.0) return output;
    float2 ndc = position.xy / float2(width, height) * float2(2, -2) + float2(-1, 1);
    float4 world = mul(view.inverse_view_projection, float4(ndc, surface.x, 1));
    if (world.w == 0.0) return output;
    float3 location = world.xyz / world.w;
    float visibility = ff_sun_visibility(location, surface.y);
#ifdef QCODEX_PROJECTED_SUN
    float3 x = transpose(view.model)[0].xyz;
    float3 y = transpose(view.model)[1].xyz;
    float3 z = transpose(view.model)[2].xyz;
    float3x3 adjugate = float3x3(cross(y, z), cross(z, x), cross(x, y));
    float determinant = dot(x, adjugate[0]);
    if (ff_sun.light.x != 0u && visibility > 0.0 && abs(determinant) > 1e-20) {
        float3 source = mul(adjugate, location - transpose(view.model)[3].xyz) / determinant;
        float3 direction = normalize(mul(adjugate, ff_sun.clip[2].xyz) / determinant);
        float2 uv;
        float depth;
        if (projected_sun_coordinates(source, direction, uv, depth)) {
            visibility *= float(projected_sun_sample(uv, depth).x <= depth);
        }
    }
#endif
#ifdef FF_SUN_CONTACT
    if (ff_sun.light.x != 0u) visibility = ff_contact(visibility, location, ff_unpack_normal(surface.y), float2(width, height));
#endif
    output.visibility.x = visibility;
#ifdef FF_OCCLUSION
    float3 indirect;
    output.visibility.y = ff_occlusion(position.xy, float2(width, height), ff_view_distance(surface),
        ff_unpack_normal(surface.y), indirect);
#ifdef FF_BOUNCE
    output.indirect = ff_encode_incident(indirect);
#endif
#endif
    return output;
}
