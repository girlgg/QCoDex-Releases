// 相机预通道的源单位深度。静态视图使用固定的切片与步进相位。
float ff_root(float x) {
    return asfloat((asint(max(0.0, x)) >> 1) + 532487669);
}

float ff_angle(float cosine) {
    float x = saturate(abs(cosine));
    float angle = (1.57079633 - 0.156583 * x) * ff_root(1.0 - x);
    return cosine < 0.0 ? 3.14159265 - angle : angle;
}

#ifndef FF24
// FF25 以有限厚度遮挡物的两个端点投影到半球，重叠扇区只计一次。
uint ff_sectors(float3 offset, float3 v, float angle, float sign_side, float thickness) {
    float distance2 = dot(offset, offset);
    float along = dot(offset, v);
    float2 x = float2(along, along - thickness)
        * rsqrt(max(float2(distance2, distance2 + thickness * (thickness - 2.0 * along)), 1e-10));
    float2 arc = (-0.87266463 - 0.6981317 * x * x) * x + 1.57079633;
    float2 t = saturate(0.5 + (angle + sign_side * arc) * 0.318309886);
    t = t * t * (3.0 - 2.0 * t);
    float width = saturate(sign_side * (t.y - t.x));
    uint count = uint(round(32.0 * width));
    uint first = uint(32.0 * (sign_side > 0.0 ? t.x : t.y));
    return ((1u << (count & 31u)) - 1u) << (first & 31u);
}
#endif

#ifdef FF_BOUNCE
struct BounceView {
    column_major float4x4 previous;
    uint4 valid;
};
[[vk::binding(145,0)]] ConstantBuffer<BounceView> bounce;
[[vk::binding(146,0)]] Texture2D<float4> prior_hdr;
[[vk::binding(147,0)]] Texture2D<float4> prior_depth;
float3 ff_unpack_normal(float packed);

// 更新扇区只计新出现的立体角。由当前深度回投到已提交的线性颜色，拒绝显露区域。
float3 ff_incident(int2 pixel, float2 size, float3 offset, float3 n, inout float throughput) {
    if (bounce.valid.x == 0u) return 0;
#ifdef FF_MULTISAMPLE
    float2 surface = receiver.Load(pixel, 0);
#else
    float2 surface = receiver.Load(int3(pixel,0));
#endif
    if (surface.y == 0) return 0;
    float2 ndc = ((pixel + 0.5)/size - 0.5)*float2(2,-2);
    float4 world = mul(view.inverse_view_projection, float4(ndc, surface.x, 1));
    if (world.w <= 0) return 0;
    float4 prev = mul(bounce.previous, world/world.w);
    if (prev.w <= 0) return 0;
    float2 uv = 0.5 + prev.xy * float2(0.5,-0.5)/prev.w;
    if (any(uv <= 0) || any(uv >= 1)) return 0;
    int3 at = int3(uv*size,0);
    if (abs(prior_depth.Load(at).w-prev.w) > prev.w*0.01) return 0;
    float3 emitter = ff_unpack_normal(surface.y);
    emitter = float3(dot(emitter,normalize(view.view_projection[0].xyz)),
        dot(emitter,normalize(view.view_projection[1].xyz)),dot(emitter,normalize(view.view_projection[3].xyz)));
    float3 radiance = prior_hdr.Load(at).rgb;
#ifdef FF24
    float dist = max(length(offset),1e-5);
    float cosine = dot(emitter,-offset/dist);
    float edge = 0.02 + 0.38*smoothstep(0.5,0.9,dot(n,offset/dist));
    throughput *= smoothstep(-2.0*edge,-edge,cosine);
    float f = 1.0-saturate(cosine);
    return radiance * throughput * (1.0-f*f*saturate(dist*0.0127));
#else
    return radiance * saturate(-16.0 * dot(emitter,offset) / max(dot(abs(emitter),1.0.xxx),1e-6));
#endif
}
#endif

float ff_occlusion(float2 position, float2 size, float depth, float3 normal, out float3 indirect) {
    indirect = 0.0;
    if (depth <= 0.0 || view.inverse_view_projection[3][2] == 0.0) return 1.0;
    float2 proj = float2(length(view.view_projection[0].xyz), length(view.view_projection[1].xyz));
    float3 n = float3(dot(normal, normalize(view.view_projection[0].xyz)),
        dot(normal, normalize(view.view_projection[1].xyz)), dot(normal, normalize(view.view_projection[3].xyz)));
    float2 uv = position / size;
    float2 xy = (uv * 2.0 - 1.0) * float2(1,-1) / proj;
    float3 center = float3(xy, 1.0) * depth;
    float3 v = normalize(-center);
    if (dot(n, v) < 0.0) n = -n;
    float visible = 0.0, total = 0.0;
    [loop] for (uint slice = 0; slice < 2; ++slice) {
        float phi = (float(slice) + 0.5) * 1.57079633;
        float2 axis = float2(cos(phi), sin(phi));
        float3 plane = normalize(cross(float3(axis, 0), v));
        float3 projected = n - plane * dot(n, plane);
        float weight = length(projected);
        if (weight < 1e-5) continue;
        float cosine = clamp(dot(projected, v) / weight, -1.0, 1.0);
#ifdef FF24
        cosine = max(cosine, 0.0);
        float2 horizons = 0.0;
#else
        uint occupied = 0;
#endif
        float orientation = sign(dot(projected, cross(plane, v)));
        float angle = orientation * ff_angle(cosine);
        float sine = orientation * ff_root(1.0 - cosine * cosine);
        total += weight * (cosine + angle * sine);
        float2 direction = axis * float2(1, -1);
        float2 reach = min(0.1, 0.5 * proj * 50.0 / depth);
        [unroll] for (uint side = 0; side < 2; ++side) {
            float throughput = 1.0;
            float polarity = side == 0 ? 1.0 : -1.0;
#ifdef FF24
            float best = polarity * sine;
            float previous = 200.0;
#endif
            [loop] for (uint step = 0; step < 2; ++step) {
                float t = (float(step) + 0.5) * 0.5;
                float2 at = uv + polarity * direction * (1.0 / size + reach * t * t);
                if (any(at <= 0.0) || any(at >= 1.0)) break;
                float z = ff_depth_input.Load(int3(at * size, 0));
                if (z <= 0.0) continue;
                float3 p = float3((at * 2.0 - 1.0) * float2(1,-1) / proj, 1.0) * z;
                float3 offset = p - center;
#ifdef FF24
                float length2 = dot(offset, offset);
                float distance = ff_root(length2);
                float fade = lerp(saturate(2.0 - 0.02 * distance), saturate(1.33333333 - distance / 150.0),
                    saturate(0.02 * z - 1.0));
                float candidate = (dot(offset, v) * rsqrt(max(length2, 1e-10)) + 1.0) * fade - 1.0;
                float elevation = -dot(offset, n);
                if (candidate > best) previous = elevation;
                float correction = 2.0 * saturate((elevation - previous) * 0.1 - 0.5)
                    * saturate(1.0 - elevation * 0.2);
                float prior = best - correction;
#ifdef FF_BOUNCE
                if (candidate > prior) {
                    float2 h = clamp(float2(candidate,prior), -1.0, 1.0);
                    float2 t = h*sqrt(saturate(1.0-h*h))-acos(h);
                    float arc = 0.5*weight*(cosine*(h.x*h.x-h.y*h.y) + polarity*sine*(t.x-t.y));
                    indirect += max(arc,0.0)*ff_incident(int2(at*size), size, offset, n, throughput);
                }
#endif
                best = max(candidate, prior);
#else
                offset.z += 0.0025 * depth;
                uint mask = ff_sectors(offset, v, angle, polarity, 1.0);
#ifdef FF_BOUNCE
                uint added = countbits(mask & ~occupied);
                if (added != 0u) {
                    indirect += (float(added)/32.0) * weight * (cosine + angle*sine)
                        * ff_incident(int2(at*size), size, offset, n, throughput);
                }
#endif
                occupied |= mask;
#endif
            }
#ifdef FF24
            horizons[side] = angle + clamp(-polarity * ff_angle(best) - angle, -1.57079633, 1.57079633);
#endif
        }
#ifdef FF24
        float2 integral = cosine + 2.0 * horizons * sine - cos(2.0 * horizons - angle);
        visible += 0.25 * weight * (integral.x + integral.y);
#else
        visible += weight * (cosine + angle * sine) * (1.0 - float(countbits(occupied)) / 32.0);
#endif
    }
    indirect = total > 0.0 ? min(indirect/total, 65408.0) : 0.0;
    return total > 0.0 ? saturate(visible / total) : 1.0;
}
