#ifdef FF_LOCAL_SHADOWS
[[vk::binding(152,0)]] StructuredBuffer<uint> ff_pages;
float ff_local_page(uint slot, uint2 pixel) {
    uint2 tiles = (frame.viewport.xy + 31u) >> 5;
    uint index = (slot * tiles.y + (pixel.y >> 5)) * tiles.x + (pixel.x >> 5);
    uint page = ff_pages[1 + index];
    if (page <= 2) return float(page) - 1.0;
    uint offset = (pixel.y & 31) * 32 + (pixel.x & 31);
    return float((ff_pages[page + (offset >> 2)] >> (8 * (offset & 3))) & 255) / 255.0;
}
#endif

struct FFVisibility {
    bool paired;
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
    result.paired = true;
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
    float3 transmission, float response_limit, float3 sheen = 0.0) {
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
    float diffuse_response = cosine * energy;
    // FF24 人物 PS %9548–9574、世界 PS %10850–10876。掠射项共享能量余量，合并后再限幅。
    float3 specular_response = cosine * (lerp(f0, 1.0.xxx, fresnel) * kernel + sheen * (energy * fresnel));
    if (response_limit > 0.0) {
        diffuse_response = min(diffuse_response, response_limit);
        specular_response = min(specular_response, response_limit);
    }
    float3 diffuse = incident * diffuse_response;
    float3 specular = incident * specular_response;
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
float3 ff_specular_direction(float3 delta, float3 axis, float width, float3 v, float3 n,
    float gloss, float3 fallback, out float ratio) {
    ratio = 0.0;
    if (width <= 0.0) return fallback;
    float3 ray = reflect(-v, n);
    float cosine = dot(axis, ray);
    float divisor = dot(axis, axis) - cosine * cosine;
    if (divisor > 0.0) {
        float t = clamp((dot(ray, delta) * cosine - dot(axis, delta)) / divisor, -1.5, 1.5);
        delta += axis * (t - 0.148148 * t * t * t);
    }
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

#ifdef FF24
// CL21776036 t11 +20h 是半段向量。PS cddabe29 %10131–10153、%10622–10692。
// 将法线与最近点方向的角平分线投回灯段，独立于阴影页的最近点窗口。
void ff24_segment(inout FFContributions result, MapSpotLightGpu light, Surface s,
    MaterialSurfaceResponse a, float3 n, float gloss, float window) {
    float3 delta = light.position_inverse_radius.xyz - s.world_position;
    float3 axis = light.segment_cone_bias.xyz;
    float width = light.falloff.y;
    float squared = dot(axis, axis);
    float3 nearest = delta - axis * clamp(dot(delta, axis) / squared, -1.0, 1.0);
    float distance = length(nearest);
    if (distance <= 0.0) return;
    float3 incoming = nearest / distance;
    float3 bisector = incoming + n;
    float divisor = dot(incoming, bisector);
    if (divisor <= 0.0) return;
    float3 offset = bisector * (distance / divisor) - delta;
    float3 emitter = delta + axis * clamp(dot(offset, axis) / squared, -1.0, 1.0);
    float inverse = rsqrt(max(dot(emitter, emitter), 1.17549435e-38));
    float3 l = emitter * inverse;
    float cosine = saturate(dot(n, l));
    if (cosine <= 0.0) return;
    float radius = saturate(width * inverse);
    float area = radius * radius;
    float relative = cosine * asfloat(1597463007 - (asint(area) >> 1));
    float arc = saturate((0.5 + 0.5 * relative) * area);
    float projected = relative < 1.0 ? arc * asfloat((asint(arc) >> 1) + 532487669) : area * cosine;
    projected *= saturate(cosine * cosine * asfloat(2129859010 - asint(1.0 - saturate(a.occlusion))));

    // %10693–10748 从最近点沿段求镜面位置。%10870–10888 在乘灯色之前限幅。
    float ratio;
    float3 specular_l = ff_specular_direction(nearest, axis, width, s.view_dir, n, gloss, l, ratio);
    ff_accumulate(result, n, s.view_dir, l, a.f0, gloss, light.radiance_cone_offset.rgb * window,
        projected, specular_l, ratio, ff_quantized_segment, 0.0, width / (width + sqrt(squared)), a.sheen);
}
#endif

void ff_local(inout FFContributions result, uint index, uint slot, uint2 pixel, bool paired, Surface s, MaterialSurfaceResponse a,
    float3 n, float gloss, float3 transmission) {
    MapSpotLightGpu light = map_spot_lights[index];
    float3 l;
    float attenuation, projected;
    float shadow_weight = 1.0;
#ifdef FF_LOCAL_SHADOWS
    float page = paired ? ff_local_page(slot, pixel) : -1.0;
#else
    float page = -1.0;
#endif
#ifdef FF24
    if (light.falloff.y > 0.0 && dot(light.segment_cone_bias.xyz, light.segment_cone_bias.xyz) > 0.0) {
        float window = page >= 0.0 ? page : scene_map_soft_window(light, s.world_position, shadow_weight);
#ifdef FF_SPOT_SHADOWS
        window *= lerp(1.0, ff_spot_visibility(index, s.world_position, light.falloff.y), shadow_weight);
#endif
        if (window > 0.0) {
            ff24_segment(result, light, s, a, n, gloss, window * scene_map_camera_fade(light));
        }
        return;
    }
#endif
    if (page >= 0.0) {
        projected = -1.0;
        attenuation = page * scene_map_soft_radiance(light, s.world_position, l);
    } else {
        scene_map_spot_light_sample(light, s.world_position, n, l, attenuation, projected, shadow_weight);
    }
    if (attenuation > 0.0) {
#ifdef FF_SPOT_SHADOWS
        float visibility = ff_spot_visibility(index, s.world_position, max(light.finite_segment.x, light.falloff.y));
        attenuation *= lerp(1.0, visibility, shadow_weight);
#endif
        uint encoding = ff_common_light;
        if (light.finite_segment.x > 0.0) {
            encoding = light.point_parameters.y != 0.0 ? ff_quantized_segment : ff_float_segment;
            gloss *= light.finite_segment.w;
            if (encoding == ff_float_segment) attenuation *= 3.14159265;
        }
        float ratio;
        float scale = rcp(max(length(engine_column4(frame.model, 0).xyz), 1.17549435e-38));
        float3 specular_l = ff_specular_direction((light.position_inverse_radius.xyz - s.world_position) * scale,
            light.segment_cone_bias.xyz * scale, max(light.finite_segment.x, light.falloff.y) * scale,
            s.view_dir, n, gloss, l, ratio);
        ff_accumulate(result, n, s.view_dir, l, a.f0, gloss,
            light.radiance_cone_offset.xyz * attenuation, projected, specular_l, ratio, encoding, transmission, 0.0);
    }
}


void ff_local_lights(inout FFContributions result, Surface s, MaterialSurfaceResponse a,
    float3 n, float gloss, uint2 pixel, float3 transmission, bool paired) {
#ifdef FF_LOCAL_LIGHT_CONTROL
    if (params.skip_local_lights != 0u) return;
#endif
    uint count = scene_map_spot_light_count();
    if (count == 0) return;
#ifdef FF_LIGHT_GRID
    count = ff_grid[4];
    if (count == 0) return;
    uint ranges = ff_grid[5];
    if (ranges == 0) {
        for (uint i = 0; i < count; ++i) {
            ff_local(result, ff_grid[6 + i], i, pixel, paired, s, a, n, gloss, transmission);
        }
        return;
    }
    uint3 span = ff_grid_span(s.world_position, pixel, count, ranges);
    if (span.x > span.y) return;
    for (uint word = span.x >> 5; word <= (span.y >> 5); ++word) {
        uint mask = ff_grid_mask(span, word);
        while (mask != 0) {
            uint index = (word << 5) + uint(firstbitlow(mask));
            mask &= mask - 1;
            ff_local(result, ranges == 6 ? index : ff_grid[6 + index], index, pixel, paired, s, a, n, gloss, transmission);
        }
    }
#else
    for (uint index = 0; index < count; ++index) {
        ff_local(result, index, index, pixel, paired, s, a, n, gloss, transmission);
    }
#endif
}

// 请求 18 的方向可见性。ambient 分别供漫反射法线和镜面反射向量使用。
struct FFIndirectVisibility {
    float2 ambient;
    float4 moments;
    float limit;
    bool directional;
};

FFIndirectVisibility ff_indirect_visibility(Surface s, float3 n, float ao, float screen) {
    FFIndirectVisibility result = (FFIndirectVisibility)0;
    result.ambient = (ao * screen).xx;
#ifdef FF_MODEL_VISIBILITY
    if (params.self_visibility_components != 0u) {
        float side = s.front_facing ? 1.0 : -1.0;
        float3 g = side * s.world_normal;
        float3 axis = side * s.normal_transforms[1].xyz;
        float len2 = dot(axis, axis);
        axis = len2 > 0.0 ? axis * rsqrt(len2) : 0.0;
        float a = params.self_visibility_components == 5u ? saturate(s.uv_layers[2].y) : 0.0;
        float b = saturate(1.0 - s.uv_layers[2].x);
        // 无屏幕方向矩时，原版上游矩为零。用已有标量作为可见度上限，只收紧常数项。
        float dc = 2.0 * (1.0 - a) * b;
        float3 v = (1.0 - a*a) * b * axis;
        float axial = dot(g, v);
        float visible = saturate(axial);
        float limit = min(visible, saturate(min(ao, screen)));
        float c = 2.0 * dc - 3.0 * axial + (limit - visible);
        float3 l = (6.0 * axial - 3.0 * dc) * g + 1.5 * (v - axial * g);
        result.moments = float4(l, c);
        result.limit = limit;
        result.directional = true;
        float z = dot(g, l);
        float constant_term = 0.5 * c + 0.1787923127412796 * z;
        float3 linear_term = (0.5 * c + 0.064208984375 * z) * g + 0.4236653745174408 * l;
        result.ambient = saturate(constant_term + float2(dot(linear_term, n), dot(linear_term, reflect(-s.view_dir, n))));
    }
#endif
    return result;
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

#ifdef FF24
// PS 5340 %5626–5662 / 5590 %8750–8784。三图和顶点接口仅在轴向分母上不同。
float3 ff24_receiver_weight(float3 ray, float3 g, float3 highlight, float weight, float axial, float3 albedo) {
    float d = 0.5 * dot(ray, g);
    return (0.5 + d) * weight + saturate(dot(ray, highlight)) * ((1.0 - weight) / axial)
        + (0.5 - d) * albedo;
}

// 1816 PS 7029 %9601–9774。每个颜色通道有独立的主轴，不能由亮度主轴替代。
float3 ff24_directional_channel(float4 sh, float3 n, float3 reflected) {
    const float dc = max(sh.x, 0.0);
    const float squared = dot(sh.yzw, sh.yzw);
    const float base = dc * 0.2820948;
    if (squared == 0 || dc == 0) return base.xxx;
    const float3 axis = float3(-sh.w, -sh.y, sh.z) * rsqrt(squared);
    const float ratio = min(1.71473, sqrt(squared) / dc);
    const float span = max(ratio, 1.29904);
    const float k = span * 1.15470 - 1.0;
    const float power = saturate(ratio * 0.769800) * dc * (1.0 - k*k) / (3.54491 - span * 2.04665);
    const float first = power * 0.943575;
    const float second = power * (0.418668 * span - 0.362577);
    const float2 angle = float2(dot(axis, n), dot(axis, reflected));
    const float2 even = base + second * (0.946175 * angle * angle - 0.315392);
    const float2 odd = first * 0.488603 * angle;
    return max(0.0, float3(even.x + odd.x, even.x - odd.x, even.y + odd.y));
}

// %9775–9824。普通视图 b3[34].x 限制腔内反射的颜色反馈。
float3 ff24_cavity(float3 albedo, float visibility) {
    float3 denominator = 1.0 - min(albedo, 0.85) * (1.0 - visibility);
    return visibility * asfloat(2129859010 - asint(denominator));
}

#ifdef FF_SPECULAR_VISIBILITY
[[vk::binding(156,0)]] Texture3D<float> ff_gtso;
// %9586–9598、%9903–9913、%10394–10412，普通视图 b3[283].zw。
float ff24_probe_fraction(float ao, float gloss, float nv, float3 response) {
    float cone = asfloat((asint(1.0 - ao) >> 1) + 532487669);
    float rough = max(1.0 - gloss, 0.01);
    float square = rough * rough;
    float gate = ff_gtso.SampleLevel(map_reflection_sampler, float3(cone, square * square, nv), 0);
    float peak = max(response.r, max(response.g, response.b));
    return saturate(gate - saturate(2.0 - 10.0 * gloss * (1.0 + peak)));
}
#endif
#endif

// 光照体索引与表面光照贴图哨兵互斥。直接世界的顶点照度已经做过体积混合。
void ff_scene_indirect(inout FFContributions result, Surface s, MaterialSurfaceResponse a,
    float3 n, float gloss, float3 response, float3 transmission, bool thin, uint2 pixel, bool paired, FFIndirectVisibility self) {
    float3 back = 0.0;
    float3 g = normalize(s.front_facing ? s.world_normal : -s.world_normal);
    float3 baked;
    float3 reflected = 0.0;
    float3 diffuse_visibility = self.ambient.xxx;
    float3 specular_visibility = self.ambient.yyy;
    float probe_fraction = 1.0;
#ifdef FF_VERTEX_SKY
    float4 vertex_light = s.vertex_irradiance;
#ifdef FF24
    // 三图接收面不使用直连世界的通用顶点天空结果。
    if (s.baked_sample == 0x80000000u) {
        vertex_light = 0.0;
    }
#endif
    float4 receiver_light = vertex_light;
#ifdef QCODEX_VERTEX_SH
    if (params.irradiance_interface == 2u && scene_baked_sample_available(s.baked_sample)) {
#ifdef FF24
        const float3 normal = ff_source_vector(n);
        const float3 ray = ff_source_vector(reflect(-s.view_dir, n));
        float3x3 directional = transpose(float3x3(
            ff24_directional_channel(s.vertex_irradiance, normal, ray),
            ff24_directional_channel(s.irradiance_highlight, normal, ray),
            ff24_directional_channel(s.irradiance_blue, normal, ray)));
        baked = directional[0];
        back = directional[1];
        reflected = directional[2];
        float3 dc = float3(s.vertex_irradiance.x, s.irradiance_highlight.x, s.irradiance_blue.x);
        receiver_light = float4(max(dc, 0.0) * 0.2820948, 1.0);
#else
        float4 red = s.vertex_irradiance;
        red.x = abs(red.x);
        baked = ff_sh_response(float3x4(red, s.irradiance_highlight, s.irradiance_blue), 1.0,
            ff_source_vector(n), ff_source_vector(reflect(-s.view_dir, n)), reflected, back);
#endif
        vertex_light = float4(baked, 1.0);
#ifndef FF24
        receiver_light = vertex_light;
#endif
    } else
#endif
    if (vertex_light.w > 0.0) {
        baked = vertex_light.rgb;
#ifdef FF24
        const float3 h = s.irradiance_highlight.xyz;
        const float3 axis = dot(h,h) > 0.0 ? normalize(h) : g;
        const float weight = s.irradiance_highlight.w;
        const float axial = max(dot(axis,g), 0.05);
        reflected = baked * ff24_receiver_weight(reflect(-s.view_dir,n), g, axis, weight, axial, a.diffuse);
        baked *= ff24_receiver_weight(n, g, axis, weight, axial, a.diffuse);
        vertex_light.rgb = baked;
#else
        // 498a45 %3743–3778。先修正插值后沿几何法线的投影。
        const float3 v = s.irradiance_highlight.xyz;
        const float d = dot(v, g);
        const float3 projected = v + (saturate(d) - d) * g;
        const float3 r = reflect(-s.view_dir, n);
        float2 axial = max(0.0, float2(dot(projected,n), dot(projected,r)));
        float2 w = (0.5 + 0.5*saturate(float2(dot(g,n), dot(g,r)))) * (1.0 - saturate(d)) + axial;
        if (self.directional) {
            // IRRADZ 的无方向部分与高光方向分别求可见性，零向量没有轴向能量。
            float3 axis = projected * rsqrt(max(dot(projected, projected), 1e-20));
            float along = saturate(dot(self.moments.xyz, axis) + self.moments.w);
            float gain = min(along, 1.0 - saturate(d) * (1.0 - self.limit));
            w = self.ambient * (1.0 - saturate(d)) + gain * axial;
            diffuse_visibility = 1.0;
            specular_visibility = 1.0;
        }
        reflected = baked * w.y;
        baked *= w.x;
#endif
    } else
#endif
#if defined(FF24) && defined(FF_VERTEX_SKY)
    if (s.baked_sample == 0x80000000u && (uint(frame.map_environment.w) & 2u) != 0u) {
        const SceneLightmap lm = scene_read_lightmap(s.lightmap_uv, g, s.world_tangent);
        receiver_light = float4(lm.lighting, 1.0);
        baked = lm.lighting * ff24_receiver_weight(n, g, lm.direction, lm.weight, lm.axial, a.diffuse);
        reflected = lm.lighting * ff24_receiver_weight(reflect(-s.view_dir,n), g,
            lm.direction, lm.weight, lm.axial, a.diffuse);
    } else
#elif !defined(FF24)
    if (scene_baked_sample_available(s.baked_sample)) {
        baked = ff_volume_response(s, g, n, reflected);
    } else
#endif
    {
        baked = scene_baked_irradiance(s.baked_sample, s.world_position, n)
            + scene_surface_lightmap_irradiance(s.baked_sample, s.lightmap_uv, n, g, s.world_tangent);
    }
#if defined(FF24) && defined(FF_VERTEX_SKY)
    if (receiver_light.w > 0.0) {
        float ao = saturate(a.occlusion);
        diffuse_visibility = ff24_cavity(a.diffuse, ao);
        specular_visibility = ff24_cavity(a.f0, ao);
#ifdef FF_SPECULAR_VISIBILITY
        probe_fraction = ff24_probe_fraction(ao, gloss, saturate(dot(n,s.view_dir)), response);
#endif
    }
#endif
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
        if (self.directional) {
            diffuse *= diffuse_visibility;
            diffuse_visibility = 1.0;
            front *= self.ambient.x;
        }
        diffuse = lerp(front * frame.map_environment_gain.y, diffuse, receiver_mix);
        back = lerp(sky_back * frame.map_environment_gain.y, back, receiver_mix);
    }
#ifdef FF_VERTEX_SKY
    if (vertex_light.w > 0.0 && frame.map_environment_gain.z > 0.0 && map_sky_irradiance[0].direct_world != 0u) {
        diffuse = vertex_light.rgb;
    }
    float remaining, travel;
    float3 local_probe = scene_opaque_probe_radiance(s.world_position, reflect(-s.view_dir, n),
        gloss, receiver_light, remaining, travel);
#ifdef FF_SSR
    float4 screen = ff_screen_reflection(s.world_position,reflect(-s.view_dir,n),gloss,response,pixel,paired,travel);
    // 普通表面从整个间接镜面分量分配份额。玻璃只替换探针，不改变消光。
    if (paired) {
        result.residual += screen.rgb * response * screen.a;
        local_probe *= 1-screen.a;
        reflected *= 1-screen.a;
    } else {
        local_probe = lerp(local_probe,screen.rgb,screen.a);
    }
#endif
    result.residual += local_probe * response * probe_fraction;
#ifdef FF24
    // 7029 对已加权的空间探针总和只分配一次份额。没有可见性体时按盒覆盖补低频。
#ifdef FF_SPECULAR_VISIBILITY
    reflected *= 1.0 - probe_fraction;
#else
    reflected *= remaining;
#endif
#endif
#endif
    // 自带 GGX 积分的图集只应用一次响应，线性探针在上方由 FF 查表。
    float uncovered;
    result.residual += scene_map_reflection(s.world_position, n, g, s.view_dir, saturate(1.0 - gloss),
        a.f0, s.baked_sample, baked, uncovered);
    result.residual += reflected * response * uncovered * specular_visibility;
    result.coefficient += (diffuse * diffuse_visibility + back * transmission) * ff_diffuse_fraction(response);
}
#endif

FFContributions ff_lighting_with_response(Surface s, MaterialSurfaceResponse a, uint2 pixel,
    FFVisibility visibility, float3 response, float3 transmission, bool thin) {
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
                -1.0, l, 0.0, ff_common_light, transmission, 0.0);
        }
        ff_local_lights(result, s, a, n, gloss, pixel, transmission, visibility.paired);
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
#ifdef FF24
    a.occlusion = min(a.occlusion, ambient_visibility);
    ambient_visibility = 1.0;
#endif
    FFIndirectVisibility self = ff_indirect_visibility(s, n, a.occlusion, ambient_visibility);
    result.coefficient += visibility.indirect * ff_diffuse_fraction(response);
#ifdef FF_IRRADIANCE
    ff_scene_indirect(result, s, a, n, gloss, response, transmission, thin, pixel, visibility.paired, self);
#endif
    if (frame.environment.y > 0.0 && (frame.viewport.w & 256u) == 0u) {
        float3 radiance = scene_specular_environment(reflect(-s.view_dir, n), saturate(1.0 - gloss));
        result.coefficient += (sh_irradiance(n) * self.ambient.x + sh_irradiance(-n) * transmission)
            * ff_diffuse_fraction(response) * frame.environment.y * frame.diffuse_sh[0].w;
        result.residual += radiance * response * frame.environment.y * frame.diffuse_sh[1].w * (self.directional ? self.ambient.y : 1.0);
    }
    if (mode == 9.0) result.residual = 0.0;
    if (mode == 10.0) result.coefficient = 0.0;
    return result;
}

FFContributions ff_lighting(Surface s, MaterialSurfaceResponse a, uint2 pixel, FFVisibility visibility,
    float3 transmission = 0.0, bool thin = false) {
    float nv = saturate(dot(normalize(a.normal), s.view_dir));
    float3 response = ff_reflectance(nv, ff_gloss(s, a.roughness), a.f0, ff_short_curve(ff_common_light));
    return ff_lighting_with_response(s, a, pixel, visibility, response, transmission, thin);
}
