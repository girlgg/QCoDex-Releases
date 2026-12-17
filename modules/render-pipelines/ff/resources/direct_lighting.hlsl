struct FFVisibility {
    float2 factors;
    float3 indirect;
};
#ifdef FF_BOUNCE
#ifdef FF24
typedef float3 FFIncident;
float3 ff_decode_incident(float3 value) { return value; }
#else
typedef uint FFIncident;
float3 ff_decode_incident(uint value) {
    uint3 mantissa = uint3(value,value>>9,value>>18) & 511u;
    return float3(mantissa) * asfloat(((value>>27)+103u)<<23);
}
#endif
#ifdef FF_MULTISAMPLE
[[vk::binding(145,0)]] Texture2DMS<FFIncident> ff_bounce;
#else
[[vk::binding(145,0)]] Texture2D<FFIncident> ff_bounce;
#endif
#endif
#ifdef FF_MULTISAMPLE
[[vk::binding(117, 0)]] Texture2DMS<float2> ff_visibility;
#else
[[vk::binding(117, 0)]] Texture2D<float2> ff_visibility;
#endif
FFVisibility ff_read_visibility(float4 position, uint sample_id) {
    FFVisibility result = (FFVisibility)0;
#ifdef FF_MULTISAMPLE
    result.factors = ff_visibility.Load(int2(position.xy),sample_id);
#ifdef FF_BOUNCE
    result.indirect = ff_decode_incident(ff_bounce.Load(int2(position.xy),sample_id));
#endif
#else
    result.factors = ff_visibility.Load(int3(position.xy,0));
#ifdef FF_BOUNCE
    result.indirect = ff_decode_incident(ff_bounce.Load(int3(position.xy,0)));
#endif
#endif
#ifndef FF_OCCLUSION
    result.factors.y = 1.0;
#endif
    return result;
}

// 由 FF 视图持有的两对 GGX 方向反射积分，xy 对应 3.4，zw 对应 5。
[[vk::binding(110, 0)]] Texture2D<float4> ff_energy;
[[vk::binding(111, 0)]] SamplerState ff_linear_clamp;

struct FFContributions {
    float3 coefficient;
    float3 residual;
};

float ff_gloss(Surface surface, float roughness) {
    float gloss = saturate(1.0 - roughness);
#ifdef FF24
    return gloss;
#else
    // 使用扰动前的插值法线。静态视图的动态分辨率导数倍率取 1。
    float3 n = normalize(surface.front_facing ? surface.world_normal : -surface.world_normal);
    float3 dn = (abs(ddx_coarse(n)) + abs(ddy_coarse(n))) * 0.35355338;
    float3 tilted = n + dn;
    float cosine = saturate(dot(n, tilted) * rsqrt(max(dot(tilted, tilted), 1.17549435e-38)));
    float r = max(1.0 - gloss, 0.03);
    return 1.0 - sqrt(sqrt(r * r * r * r + 0.013571702 * (1.0 - cosine)));
#endif
}

// 只按本盏原生灯的上传约定选择修正，加入局部灯不能改变参考灯或其他来源的响应。
static const uint ff_common_light = 0;
static const uint ff_quantized_segment = 1;
static const uint ff_float_segment = 2;

float ff_smith_root(float t, float a, uint encoding) {
    float v = a + (1.0 - a) * t * t;
    return encoding == ff_quantized_segment ? asfloat((asint(v) >> 1) + 532487669) : sqrt(v);
}

float ff_specular(float nv, float nl, float nh2, float gloss, float width_ratio, uint encoding) {
#ifdef FF24
    float r = max(1.0 - gloss, 0.01);
#else
    float r = max(1.0 - gloss, 0.03);
#endif
    float a = r * r * r * r;
    float d = (1.0 - nh2) + a * nh2;
    float sv = ff_smith_root(nv, a, encoding);
    float sl = ff_smith_root(nl, a, encoding);
#ifdef FF24
    float denominator = (nv + sv) * (nl + sl);
#else
    float denominator = 2.0 * (nl * sv + nv * sl);
#endif
    float specular = a / max(d * d * denominator, 1.17549435e-38);
    if (encoding == ff_float_segment) {
        specular = min(specular, 65504.0);
    }
    if (width_ratio > 0.0) {
        float w = asfloat(int(float(asint(a)) * 0.74892497 + 267468320.0));
        specular *= w * asfloat(2129859010 - asint(w + 0.37589201 * width_ratio));
    }
    return specular;
}

bool ff_short_curve(uint encoding) {
    bool short_curve = false;
#if !defined(FF24) && defined(QCODEX_SHORT_FRESNEL)
    short_curve = encoding != ff_quantized_segment && QCODEX_SHORT_FRESNEL;
#endif
    return short_curve;
}

float3 ff_reflectance(float u, float gloss, float3 f0, bool short_curve) {
    float4 table = ff_energy.SampleLevel(ff_linear_clamp, (float2(u, gloss) * 63.0 + 0.5) / 64.0, 0);
    float2 pair = short_curve ? table.xy : table.zw;
    return f0 * pair.x + pair.y;
}

float ff_diffuse_fraction(float3 reflected) {
    return saturate(1.0 - max(reflected.r, max(reflected.g, reflected.b)));
}

void ff_accumulate(inout FFContributions result, float3 n, float3 v, float3 l, float3 f0,
    float gloss, float3 incident, float projection, float3 specular_l, float width_ratio, uint encoding,
    float3 transmission) {
    float u = dot(n, l);
    // 透过薄片的直射光只进漫反射系数，沿用本光源的衰减和可见性。
    if (u < 0.0 && any(transmission > 0.0)) {
        float back = saturate(-u);
        float3 reflected_back = ff_reflectance(back, gloss, f0, ff_short_curve(encoding));
        result.coefficient += incident * back * ff_diffuse_fraction(reflected_back) * transmission;
    }
    float cosine = projection < 0.0 ? saturate(u) : projection;
    if (cosine <= 0.0) {
        return;
    }
    float3 h = v + l;
    h *= rsqrt(max(dot(h, h), 1.17549435e-38));
    float3 specular_h = v + specular_l;
    specular_h *= rsqrt(max(dot(specular_h, specular_h), 1.17549435e-38));
    float nh = saturate(abs(dot(n, specular_h)));
    float vh = saturate(abs(dot(v, h)));
    float kernel = ff_specular(saturate(dot(n, v)), abs(u), nh * nh, gloss, width_ratio, encoding);
    bool short_curve = ff_short_curve(encoding);
    float power = short_curve ? 3.4 : 5.0;
    // 位近似只在可表示的正数域计算，正视极限直接返回零。
    float exponent = (1.0 - power) * 1065292416.0 + power * float(asint(1.0 - vh));
    float fresnel = saturate(asfloat(int(max(exponent, 0.0))));
    float3 reflected = ff_reflectance(u, gloss, f0, short_curve);
    float energy = ff_diffuse_fraction(reflected);
    float3 weight = incident * cosine;
    float3 diffuse = weight * energy;
    float3 specular = weight * lerp(f0, 1.0.xxx, fresnel) * kernel;
    if (encoding == ff_float_segment) {
        diffuse = min(diffuse, 32255.0);
        specular = min(specular, 32255.0);
    }
    result.coefficient += diffuse;
    result.residual += specular;
}

// 与原程序一致，在来源单位上对正长度平方作一次位近似。
float ff_inverse_length(float3 delta) {
    return asfloat(1597463007 - (asint(dot(delta, delta)) >> 1));
}

// 有限线段的镜面代表点朝反射射线收缩，漫反射方向和菲涅耳半角保持独立。
float3 ff_specular_direction(MapSpotLightGpu light, float3 position, float3 v, float3 n,
    float gloss, float3 fallback, out float ratio) {
    ratio = 0.0;
    float width = max(light.finite_segment.x, light.falloff.y);
    if (width <= 0.0) return fallback;
    float scale = rcp(max(length(engine_column4(frame.model, 0).xyz), 1.17549435e-38));
    float3 delta = (light.position_inverse_radius.xyz - position) * scale;
    float3 axis = light.segment_cone_bias.xyz * scale;
    float3 ray = reflect(-v, n);
    float cosine = dot(axis, ray);
    float divisor = dot(axis, axis) - cosine * cosine;
    if (divisor > 0.0) {
        float t = clamp((dot(ray, delta) * cosine - dot(axis, delta)) / divisor, -1.5, 1.5);
        delta += axis * (t - 0.148148 * t * t * t);
    }
    width *= scale;
    if (dot(delta, delta) <= 0.0) return fallback;
    ratio = width * ff_inverse_length(delta);
    float3 offset = dot(delta, ray) * ray - delta;
    float x = width * ff_inverse_length(offset);
    float blend = x * rsqrt(x * x + 0.125);
#ifndef FF24
    float r = max(1.0 - gloss, 0.03);
    blend = lerp(min(x, 1.0), blend, saturate((r*r - 0.0009) * 50.0));
#endif
    float3 corrected = delta + blend * offset;
    return dot(corrected, corrected) > 0.0 ? normalize(corrected) : fallback;
}

void ff_local(inout FFContributions result, uint index, Surface s, MaterialSurfaceResponse a,
    float3 n, float gloss, float3 transmission) {
    MapSpotLightGpu light = map_spot_lights[index];
    float3 l;
    float attenuation, projected;
    scene_map_spot_light_sample(light, s.world_position, n, l, attenuation, projected);
    if (attenuation > 0.0) {
#ifdef FF_SPOT_SHADOWS
        attenuation *= ff_spot_visibility(index, s.world_position, max(light.finite_segment.x, light.falloff.y));
#endif
        uint encoding = ff_common_light;
        if (light.finite_segment.x > 0.0) {
            encoding = light.point_parameters.y != 0.0 ? ff_quantized_segment : ff_float_segment;
            gloss *= light.finite_segment.w;
            if (encoding == ff_float_segment) attenuation *= 3.14159265;
        }
        float ratio;
        float3 specular_l = ff_specular_direction(light, s.world_position, s.view_dir, n, gloss, l, ratio);
        ff_accumulate(result, n, s.view_dir, l, a.f0, gloss,
            light.radiance_cone_offset.xyz * attenuation, projected, specular_l, ratio, encoding, transmission);
    }
}

#ifdef FF_LIGHT_GRID
[[vk::binding(112, 0)]] StructuredBuffer<uint> ff_grid;
#endif

void ff_local_lights(inout FFContributions result, Surface s, MaterialSurfaceResponse a,
    float3 n, float gloss, uint2 pixel, float3 transmission) {
    uint count = scene_map_spot_light_count();
    if (count == 0) return;
#ifdef FF_LIGHT_GRID
    float3 forward = asfloat(uint3(ff_grid[0], ff_grid[1], ff_grid[2]));
    float depth = dot(s.world_position - frame.camera_exposure.xyz, forward);
    uint bin = uint(clamp(depth * asfloat(ff_grid[3]), 0.0, 8191.0));
    uint range = ff_grid[4 + bin];
    uint first = range >> 16;
    uint last = range & 65535u;
    if (first > last) return;
    uint columns = (frame.viewport.x + 15u) >> 4;
    uint tile = (pixel.y >> 4) * columns + (pixel.x >> 4);
    uint base = 4 + 8192 + tile * ((count + 31u) >> 5);
    // 首尾独立截断，避免移位 32 以及跨字区间多选，保持灯号递增。
    for (uint word = first >> 5; word <= (last >> 5); ++word) {
        uint mask = ff_grid[base + word];
        if (word == (first >> 5)) mask &= 0xffffffffu << (first & 31u);
        if (word == (last >> 5)) mask &= 0xffffffffu >> (31u - (last & 31u));
        while (mask != 0) {
            uint index = (word << 5) + uint(firstbitlow(mask));
            mask &= mask - 1;
            ff_local(result, index, s, a, n, gloss, transmission);
        }
    }
#else
    for (uint index = 0; index < count; ++index) {
        ff_local(result, index, s, a, n, gloss, transmission);
    }
#endif
}

#ifdef FF_IRRADIANCE
#ifdef FF_VERTEX_SKY
#ifdef QCODEX_VERTEX_SH
// 有效性与照度独立，黑色探针是合法的。缺样时沿用天空路径。
uint scene_dynamic_sample(uint index, float3 world) {
    if (!scene_baked_sample_available(index)) return 0u;
    const float3 uv = scene_baked_sample_uv(map_baked_samples[index], engine_source_position(world));
    return map_baked_lighting.SampleLevel(map_baked_sampler, uv, 0.0).a >= 0.999 ? index : 0u;
}

// VS 8a793b，三个 float4 的顺序为 DC、−y、z、−x。通过成对签名选择。
bool material_vertex_sh(float3 world, uint index, out float4 red, out float4 green, out float4 blue) {
    red = green = blue = 0.0;
    if (params.irradiance_interface != 2u || !scene_baked_sample_available(index)) {
        return false;
    }
    const float3 uv = scene_baked_sample_uv(map_baked_samples[index], engine_source_position(world));
    const float3 low = map_baked_lighting.SampleLevel(map_baked_sampler, uv, 0.0).rgb * frame.map_environment_gain.y;
    const SceneFirstBands b = scene_first_bands(uv * float3(0.5, 1.0 / 3.0, 1.0), low);
    red = float4(low.r, b.y1.r, b.z1.r, b.x1.r);
    green = float4(low.g, b.y1.g, b.z1.g, b.x1.g);
    blue = float4(low.b, b.y1.b, b.z1.b, b.x1.b);
    return true;
}

#endif
bool material_uses_vertex_sky_irradiance() {
#ifdef QCODEX_VERTEX_SH
    if (params.irradiance_interface == 1u) {
        return true;
    }
#endif
    return frame.map_environment_gain.z > 0.0 && map_sky_irradiance[0].direct_world != 0u;
}
#endif

// 9a8b3e %9546–9999。当前材质只提供标量 AO，取无遮挡半球的可见性矩 (1,0,0,0)。
// 两个方向共享六页和几何法线投影，反射向量只用于未被局部探针覆盖的部分。
float3 ff_source_vector(float3 v) {
    return normalize(float3(dot(v, engine_column4(frame.model, 0).xyz),
        dot(v, engine_column4(frame.model, 1).xyz), dot(v, engine_column4(frame.model, 2).xyz)));
}

// 08ebdc 的插值系数与 f90b88 的天空系数共用主轴重建。天空一阶项尚未去卷积。
float3 ff_sh_response(float3x4 bands, float first_scale, float3 n, float3 rdir,
    out float3 reflected, out float3 back) {
    const float4 r = bands[0], g = bands[1], b = bands[2];
    const float3 dc = float3(r.x, g.x, b.x);
    const float3x3 first = float3x3(-r.w, -r.y, r.z, -g.w, -g.y, g.z, -b.w, -b.y, b.z) * first_scale;
    const float3 direction = mul(float3(0.2126, 0.7152, 0.0722), first);
    const float squared = dot(direction, direction);
    if (squared == 0.0) {
        reflected = dc * 0.282094806433;
        back = reflected;
        return reflected;
    }
    const float3 axis = direction * rsqrt(squared);
    const float3 ratio = min(1.732050776482, abs(mul(first, axis)) / select(dc > 0.0, dc, 1.0.xxx));
    const float3 second = 0.25 * dc * ratio * (0.6 * ratio + 0.08);
    const float2 angle = float2(dot(axis, n), dot(axis, rdir));
    const float2 y20 = 0.946174681187 * angle * angle - 0.31539157033;
    reflected = max(0.0, 0.282094806433 * dc + 0.32573501269 * mul(first, rdir) + second * y20.y);
    // 反向辐照度只反转奇数阶项。
    float3 even = 0.282094806433 * dc + second * y20.x;
    float3 odd = 0.32573501269 * mul(first, n);
    back = max(0.0, even - odd);
    return max(0.0, even + odd);
}

float3 ff_volume_response(Surface s, float3 geometric, float3 normal, out float3 reflected) {
    const float3 uv = scene_baked_sample_uv(map_baked_samples[s.baked_sample], engine_source_position(s.world_position));
    const float3 low = map_baked_lighting.SampleLevel(map_baked_sampler, uv, 0.0).rgb * frame.map_environment_gain.y;
    const float3 base = uv * float3(0.5, 1.0 / 3.0, 1.0);
    const SceneFirstBands b = scene_first_bands(base, 1.0.xxx);
    const SceneQuadraticBands q = scene_quadratic_bands(base);
    const float3 g = ff_source_vector(geometric);
    const float3 n = ff_source_vector(normal);
    const float3 r = ff_source_vector(reflect(-s.view_dir, normal));
    const float3x3 first_order = transpose(float3x3(-b.x1, -b.y1, b.z1)) * 0.57735026919;
    const float3 d = mul(first_order, g);
    const float3 m0 = b.m0 * 0.4472135955;
    const float3x3 qg = transpose(float3x3(
        q.diagonal*g.x + q.xy*g.y - q.xz*g.z,
        q.xy*g.x - q.diagonal*g.y - q.yz*g.z,
        -q.xz*g.x - q.yz*g.y + 2.0*m0*g.z));
    const float3 proj = mul(qg, g);
    const float3 axial = 1.5 * proj - m0;
    const float3 constant = 0.141047403216 + 0.151309147477*d - 0.077135294676*axial;
    const float3 along = 0.141047403216 + 0.412880450487*d + 0.253444552422*axial;
    const float3x3 gradient = 0.358541369438*first_order + 0.363637804985*qg;
    const float3 correction = along - mul(gradient, g);
    reflected = low * max(0.0, constant + mul(gradient, r) + correction * dot(g,r));
    return low * max(0.0, constant + mul(gradient, n) + correction * dot(g,n));
}

// 光照体索引与表面光照贴图哨兵互斥。直接世界的顶点照度已经做过体积混合。
void ff_scene_indirect(inout FFContributions result, Surface s, MaterialSurfaceResponse a,
    float3 n, float gloss, float3 response, float3 transmission, bool thin) {
    float3 back = 0.0;
    float3 g = normalize(s.front_facing ? s.world_normal : -s.world_normal);
    float3 baked;
    float3 reflected = 0.0;
#ifdef FF_VERTEX_SKY
    float4 vertex_light = s.vertex_irradiance;
#ifdef QCODEX_VERTEX_SH
    if (params.irradiance_interface == 2u && scene_baked_sample_available(s.baked_sample)) {
        float4 red = s.vertex_irradiance;
        red.x = abs(red.x);
        baked = ff_sh_response(float3x4(red, s.irradiance_highlight, s.irradiance_blue), 1.0,
            ff_source_vector(n), ff_source_vector(reflect(-s.view_dir, n)), reflected, back);
        vertex_light = float4(baked, 1.0);
    } else
#endif
    if (vertex_light.w > 0.0) {
        baked = vertex_light.rgb;
#ifndef FF24
        // 498a45 %3743–3778。先修正插值后沿几何法线的投影。
        const float3 v = s.irradiance_highlight.xyz;
        const float d = dot(v, g);
        const float3 projected = v + (saturate(d) - d) * g;
        const float3 r = reflect(-s.view_dir, n);
        const float2 w = (0.5 + 0.5*saturate(float2(dot(g,n), dot(g,r)))) * (1.0 - saturate(d))
            + max(0.0, float2(dot(projected,n), dot(projected,r)));
        reflected = baked * w.y;
        baked *= w.x;
#endif
    } else
#endif
#ifndef FF24
    if (scene_baked_sample_available(s.baked_sample)) {
        baked = ff_volume_response(s, g, n, reflected);
    } else
#endif
    {
        baked = scene_baked_irradiance(s.baked_sample, s.world_position, n)
            + scene_surface_lightmap_irradiance(s.baked_sample, s.lightmap_uv, n, g, s.world_tangent);
    }
    float3x4 sky;
    float receiver_mix;
    float3 diffuse = scene_sky_bands(s.world_position, n, baked,
        s.baked_sample != 0x80000000u, s.baked_sample, sky, receiver_mix);
    if (receiver_mix < 1.0) {
        const float3 normal = ff_source_vector(n);
        float3 front;
        float3 sky_back = 0.0;
        if (thin) {
            float3 unused;
            front = ff_sh_response(sky, 1.5, normal, normal, unused, sky_back);
        } else {
            const float3 geometric = ff_source_vector(g);
            [unroll] for (uint channel = 0; channel < 3; ++channel) {
                front[channel] = scene_sky_directional_irradiance(sky[channel], geometric, normal, 1.0);
            }
        }
        diffuse = lerp(front * frame.map_environment_gain.y, diffuse, receiver_mix);
        back = lerp(sky_back * frame.map_environment_gain.y, back, receiver_mix);
    }
#ifdef FF_VERTEX_SKY
    if (vertex_light.w > 0.0 && frame.map_environment_gain.z > 0.0 && map_sky_irradiance[0].direct_world != 0u) {
        diffuse = vertex_light.rgb;
    }
    result.residual += scene_opaque_probe_radiance(s.world_position, reflect(-s.view_dir, n),
        gloss, vertex_light) * response;
#endif
    // 自带 GGX 积分的图集只应用一次响应，线性探针在上方由 FF 查表。
    float uncovered;
    result.residual += scene_map_reflection(s.world_position, n, g, s.view_dir, saturate(1.0 - gloss),
        a.f0, s.baked_sample, baked, uncovered);
    result.residual += reflected * response * uncovered * a.occlusion;
    result.coefficient += (diffuse * a.occlusion + back * transmission) * ff_diffuse_fraction(response);
}
#endif

FFContributions ff_lighting(Surface s, MaterialSurfaceResponse a, uint2 pixel, FFVisibility visibility,
    float3 transmission = 0.0, bool thin = false) {
    FFContributions result;
    result.coefficient = 0.0;
    result.residual = 0.0;
    float3 n = normalize(a.normal);
    float gloss = ff_gloss(s, a.roughness);
    float mode = frame.environment.w;
    if (mode != 9.0 && mode != 10.0) {
        result.residual = a.emission;
        for (uint i = 0; i < frame.light_count.x; ++i) {
            LightGpu light = lights[i];
            float3 l;
            float attenuation;
            scene_light_sample(light, s.world_position, l, attenuation);
            if (ff_sun.light.x == i + 1u) {
                attenuation *= visibility.factors.x;
            }
            ff_accumulate(result, n, s.view_dir, l, a.f0, gloss, light.radiance.xyz * attenuation,
                -1.0, l, 0.0, ff_common_light, transmission);
        }
        ff_local_lights(result, s, a, n, gloss, pixel, transmission);
    }
    // 参考环境与直接光分开。自发光只在循环外计入一次。
    float ambient_visibility = visibility.factors.y;
#ifndef FF24
    if (thin) {
        // 请求 18。预览按正反面选取静态实例系数，和屏幕可见度取小，避免重复压暗。
        float self_visibility = 1.0 - (s.front_facing ? s.uv_layers[2].x : s.uv_layers[2].y);
        ambient_visibility = min(ambient_visibility, saturate(self_visibility));
    }
#endif
    a.occlusion *= ambient_visibility;
    float3 response = ff_reflectance(saturate(dot(n, s.view_dir)), gloss, a.f0, ff_short_curve(ff_common_light));
    result.coefficient += visibility.indirect * ff_diffuse_fraction(response);
#ifdef FF_IRRADIANCE
    ff_scene_indirect(result, s, a, n, gloss, response, transmission, thin);
#endif
    if (frame.environment.y > 0.0 && (frame.viewport.w & 256u) == 0u) {
        float3 radiance = scene_specular_environment(reflect(-s.view_dir, n), saturate(1.0 - gloss));
        result.coefficient += (sh_irradiance(n) * a.occlusion + sh_irradiance(-n) * transmission)
            * ff_diffuse_fraction(response) * frame.environment.y;
        result.residual += radiance * response * frame.environment.y;
    }
    if (mode == 9.0) result.residual = 0.0;
    if (mode == 10.0) result.coefficient = 0.0;
    return result;
}
