// Bounded native first100 World/F0 local loops. Activation, UV, normal frames,
// weights and Side retain their own admitted source contracts. Global lighting,
// lightmaps, decals and runtime overrides keep the original preview omissions.
struct MapLayer { float3 rgb; float s; float g; float2 xy; float o; float3 e; };
MapLayer map_layer_make(float3 rgb, float s, float g, float2 xy, float o, float3 e) {
    MapLayer result = {rgb, s, g, xy, o, e}; return result;
}
bool map_layer_bit(uint word, uint bit) { return ((word >> bit) & 1u) != 0u; }
float map_layer_byte(uint word, uint lane) { return float((word >> (lane * 8u)) & 255u) * 0.003921568859368563; }
float2 map_layer_half2(uint word) { return float2(f16tof32(word & 65535u), f16tof32(word >> 16u)); }
float3 map_layer_packed3(uint word) {
    return float3(f16tof32((word << 4u) & 32752u), f16tof32((word >> 7u) & 32752u),
        f16tof32(((word >> 22u) << 5u) & 65535u));
}
bool map_layer_active(uint4 words) {
    // Raw OR, independently of the other programs' execution-bit13 activation.
    return (words.x | words.y) != 0u;
}
MapLayer map_layer_local(uint4 words, uint4 r86, uint4 r87, uint4 r88, uint4 r89,
    float4 color, float4 normal, float4 tint_mask, float4 emission) {
    uint flags = words.x;
    float3 rgb = 1.0, emissive = 0.0;
    float reflectance = 0.035614367574453354, smoothness = 0.3499999940395355, occlusion = 1.0;
    float2 xy = 0.0;
    float mask = map_layer_bit(flags, 12u) ? tint_mask.r : 1.0;
    float3 tint = float3(map_layer_byte(r88.x, 0u), map_layer_byte(r88.x, 1u), map_layer_byte(r88.x, 2u));
    float3 reference = float3(map_layer_byte(r88.y, 0u), map_layer_byte(r88.y, 1u), map_layer_byte(r88.y, 2u));
    float3 slope = float3(map_layer_half2(r88.z), map_layer_half2(r88.w).x);
    if (map_layer_bit(flags, 7u)) {
        float s = (color.a * float(r86.x & 255u) + float((r86.x >> 8u) & 255u)) * 0.003921568393707275;
        if (map_layer_bit(flags, 29u)) {
            float3 remapped = saturate((qcm_native_approx_sqrt(color.rgb) - reference) * slope + tint);
            rgb = color.rgb + (remapped * remapped - color.rgb) * mask;
            float delta = (float(r88.x >> 24u) - float(r88.y >> 24u)) * 0.003921568859368563;
            reflectance = s + (saturate(s + delta) - s) * mask;
        } else if (map_layer_bit(flags, 31u)) {
            float3 q = 0.5 + (sqrt(tint) - 0.5) * mask;
            float3 root = sqrt(color.rgb);
            float3 value = ((1.0 - 2.0 * q) * root + 2.0 * q) * root;
            rgb = value * value; reflectance = s;
        } else {
            rgb = (1.0 + (tint * tint - 1.0) * mask) * color.rgb; reflectance = s;
        }
    } else { rgb = 1.0; reflectance = 0.035614367574453354; }
    if (map_layer_bit(flags, 8u)) {
        float g = (normal.r * float(r86.y & 255u) + float((r86.y >> 8u) & 255u)) * 0.003921568393707275;
        smoothness = g;
        if (map_layer_bit(flags, 30u)) {
            float remapped = saturate((g - map_layer_half2(r89.x).y) * map_layer_half2(r89.x).x + map_layer_half2(r89.y).x);
            smoothness = g + (remapped - g) * mask;
        }
        float strength = float((r86.y >> 16u) & 255u) * 0.003921568393707275;
        float u = (0.5 + (normal.g - 0.5) * strength) * 2.0 - 1.0;
        float v = (0.5 + (normal.a - 0.5) * strength) * 2.0 - 1.0;
        float x = (u + v) * 0.5, y = (u - v) * 0.5;
        float3 n = float3(x, y, 1.0 - abs(x) - abs(y));
        xy = n.xy * rsqrt(dot(n, n)); occlusion = normal.b;
    } else { smoothness = 0.3499999940395355; xy = 0.0; occlusion = 1.0; }
    if (map_layer_bit(flags, 9u)) emissive = emission.rgb * map_layer_packed3(r87.y);
    else emissive = 0.0;
    return map_layer_make(rgb, reflectance, smoothness, xy, occlusion, emissive);
}
float map_layer_g_fit(float g, float previous) {
    float sum = g + previous, square = g * g + previous * previous, product = g * previous;
    precise float numerator = -0.5378680229187012 - 0.2197120040655136 * product
        + 1.2011669874191284 * sum - 0.6588339805603027 * square;
    precise float denominator = 1.0 - 0.9708290100097656 * product
        - 0.10325700044631958 * sum + 0.2540990114212036 * square;
    return saturate(numerator / denominator);
}
MapLayer map_layer_blend(MapLayer previous, MapLayer current, uint flags, float weight) {
    float3 rgb = previous.rgb;
    float reflectance = previous.s, smoothness = previous.g, occlusion = previous.o;
    float2 xy = previous.xy;
    float color_weight = map_layer_bit(flags, 7u) ? weight : 0.0;
    uint mode = flags & 3u;
    if (mode == 0u) {
        rgb = previous.rgb + (current.rgb - previous.rgb) * color_weight;
        reflectance = previous.s + (current.s - previous.s) * color_weight;
    } else if (mode == 1u) rgb = (1.0 + (current.rgb - 1.0) * color_weight) * previous.rgb;
    else if (mode == 2u) {
        float3 q = 0.5 + (sqrt(current.rgb) - 0.5) * color_weight;
        rgb = ((1.0 - 2.0 * q) * previous.rgb + 2.0 * q) * previous.rgb;
    }
    // RGB mode3 still executes aux. Later emission remains outside this contract.
    bool normal_enabled = map_layer_bit(flags, 8u);
    float normal_weight = normal_enabled && map_layer_bit(flags, 25u) ? weight : 0.0;
    float occlusion_weight = normal_enabled && map_layer_bit(flags, 26u) ? weight : 0.0;
    float smoothness_weight = normal_enabled && map_layer_bit(flags, 27u) ? weight : 0.0;
    uint aux = (flags >> 2u) & 3u;
    if (aux == 0u) {
        xy = previous.xy + (current.xy - previous.xy) * normal_weight;
        occlusion = previous.o + (current.o - previous.o) * occlusion_weight;
        smoothness = previous.g + (current.g - previous.g) * smoothness_weight;
    } else if (aux == 1u) {
        xy = previous.xy + current.xy * normal_weight;
        occlusion = previous.o + (min(previous.o, current.o) - previous.o) * occlusion_weight;
        smoothness = previous.g + (map_layer_g_fit(current.g, previous.g) - previous.g) * smoothness_weight;
    } else if (aux == 2u) {
        xy = previous.xy + current.xy * normal_weight;
        occlusion = previous.o + (min(previous.o, current.o) - previous.o) * occlusion_weight;
        smoothness = previous.g + (current.g - previous.g) * smoothness_weight;
    }
    return map_layer_make(rgb, reflectance, smoothness, xy, occlusion, previous.e);
}
float first100_bits_pow(float x, float exponent) {
    precise float value = (float(asint(x)) - 1065292416.0) * exponent + 1065292416.0;
    return asfloat(int(value));
}
float first100_bits_reciprocal(float x) { return asfloat(2129859010 - asint(x)); }
float first100_height_weight(float height, float initial, uint shape_word) {
    float scale = f16tof32((shape_word << 4u) & 32752u), exponent = f16tof32((shape_word >> 7u) & 32752u);
    float complement = max(1.0 - initial, 0.00000011899999918796311);
    float low = saturate(complement - first100_bits_pow(initial, exponent) * scale);
    float high = saturate(complement + first100_bits_pow(complement, exponent) * scale);
    return saturate((height - low) * first100_bits_reciprocal(high - low));
}
float first100_initial_weight(uint flags, uint layer, float gate, float4 vertex_color, bool uses_vertex_color, uint color_mask) {
    float value = 1.0;
    if (uses_vertex_color) {
        uint selector = (flags >> 4u) & 7u;
        if (selector == 4u) selector = layer;
        switch (selector) {
        case 0u: if ((color_mask & 1u) != 0u) value = vertex_color.r; break;
        case 1u: if ((color_mask & 2u) != 0u) value = vertex_color.g; break;
        case 2u: if ((color_mask & 4u) != 0u) value = vertex_color.b; break;
        case 3u: if ((color_mask & 8u) != 0u) value = vertex_color.a; break;
        default: break;
        }
    }
    return value * gate;
}
float first100_reference_volume_weight(uint flags, float initial) {
    // The original scene Texture3D chain is unresolved. Retain the admitted,
    // noneditable authored reference rather than inventing a scene producer.
    if (map_layer_bit(flags, 28u)) return initial * params.reference_volume_gate;
    return initial;
}
float first100_weight(uint flags, float initial, float height, float mask, uint shape_word) {
    float weight = initial;
    if (map_layer_bit(flags, 11u)) weight = first100_height_weight(height, initial, shape_word);
    if (map_layer_bit(flags, 10u))
        weight *= map_layer_bit(flags, 23u) ? (mask > 0.501960813999176 ? 1.0 : 0.0) : mask;
    return weight;
}
MapLayer map_world_normal_frame(MapLayer a, float4 frame) {
    return map_layer_make(a.rgb, a.s, a.g, float2(dot(a.xy, frame.xy), dot(a.xy, frame.zw)), a.o, a.e);
}
SurfaceLitSide world_side_layer_local(float3 rgb, uint4 words, uint4 r86, uint4 r87,
    uint4 r90, uint4 r93, float4 sampled_side) {
    SurfaceLitSide side = surface_lit_side_defaults();
    side.presence = map_layer_bit(words.y, 17u) ? 1.0 : 0.0;
    // 14-only RGB stays latent for later17 additive blends; MFP16 and
    // execution21 remain outside this admitted source contract.
    if ((words.x & 0x74000u) != 0u) {
        float red = map_layer_bit(words.x, 24u) ? 1.0 : sampled_side.r;
        float blue = map_layer_bit(words.x, 24u) ? 1.0 : sampled_side.b;
        float luminance = dot(rgb, float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023));
        float3 normalized_rgb = 1.0;
        if (luminance > 0.00000011899999918796311) {
            float reciprocal = 1.0 / luminance;
            normalized_rgb = saturate(reciprocal * rgb);
        }
        float3 colour = map_layer_packed3(r93.y);
        side.rgb = colour + (normalized_rgb - colour) * map_layer_byte(r87.x, 3u);
        if (map_layer_bit(words.x, 17u)) {
            side.amount = map_layer_byte(r86.z, 3u) * red; side.shape = map_layer_half2(r90.w).x;
        }
        if (map_layer_bit(words.x, 18u)) side.retro_gain = blue * f16tof32(((r86.w >> 22u) << 5u) & 65535u);
    }
    return side;
}
SurfaceLitSide world_side_layer_blend(SurfaceLitSide previous, SurfaceLitSide current, uint flags, float weight) {
    SurfaceLitSide side = previous;
    float colour_weight = map_layer_bit(flags, 7u) ? weight : 0.0;
    if ((flags & 3u) == 0u) side.presence = previous.presence + (current.presence - previous.presence) * colour_weight;
    float side_weight = map_layer_bit(flags, 17u) ? weight : 0.0, gain_weight = map_layer_bit(flags, 18u) ? weight : 0.0;
    uint aux = (flags >> 2u) & 3u;
    if (aux == 0u) {
        side.shape = previous.shape + (current.shape - previous.shape) * side_weight;
        side.rgb = previous.rgb + (current.rgb - previous.rgb) * side_weight;
        side.amount = previous.amount + (current.amount - previous.amount) * side_weight;
        side.retro_gain = previous.retro_gain + (current.retro_gain - previous.retro_gain) * gain_weight;
    } else if (aux == 1u || aux == 2u) {
        side.shape = previous.shape + (current.shape - previous.shape) * side_weight;
        side.rgb = previous.rgb + current.rgb * side_weight;
        side.amount = previous.amount + current.amount * side_weight;
        side.retro_gain = previous.retro_gain + current.retro_gain * gain_weight;
    }
    // Aux3 preserves aux; RGBmode0 can still change presence.
    side.angular_diffuse_enabled = false; return side;
}
SurfaceLitAttributes evaluate_material(Surface s) {
    MapLayer accumulator = map_layer_make(float3(0, 0, 0), 0.0, 0.0, float2(0, 0), 0.0, float3(0, 0, 0));
    SurfaceLitSide side = surface_lit_side_defaults();
    float2 gate_uv = params.gate_uv_source == 1u ? s.uv_layers[0] : float2(0, 0);
    // Active base ignores gate/height/mask for these local material lanes.
    if (map_layer_active(params.l0_words)) {
        float2 uv = s.uv_layers[0] * params.l0_uv.xy + params.l0_uv.zw;
        accumulator = map_layer_local(params.l0_words, params.l0_r86, params.l0_r87,
            params.l0_r88, params.l0_r89, sample_l0_color(uv), sample_l0_normal(uv), sample_l0_tint_mask(uv), sample_l0_emissive(uv));
        if (params.side_enabled == 1u)
            side = world_side_layer_local(accumulator.rgb, params.l0_words, params.l0_r86, params.l0_r87, params.l0_r90, params.l0_r93, sample_l0_side(uv));
    }
    if (params.layer_count > 1.5 && map_layer_active(params.l1_words)) {
        float2 uv = s.uv_layers[1] * params.l1_uv.xy + params.l1_uv.zw;
        float initial = first100_initial_weight(params.l1_words.x, 1u, sample_l1_gate(gate_uv).r, s.color, params.uses_vertex_color == 1u, params.vertex_color_mask);
        float weight = first100_weight(params.l1_words.x, first100_reference_volume_weight(params.l1_words.x, initial),
            sample_l1_height(uv).r, sample_l1_mask(uv).r, params.l1_r86.w);
        // Implicit samples precede the varying weight branch.
        MapLayer current = map_world_normal_frame(map_layer_local(params.l1_words, params.l1_r86, params.l1_r87, params.l1_r88, params.l1_r89,
            sample_l1_color(uv), sample_l1_normal(uv), sample_l1_tint_mask(uv), float4(0, 0, 0, 0)), s.normal_transforms[0]);
        SurfaceLitSide current_side = world_side_layer_local(current.rgb, params.l1_words, params.l1_r86, params.l1_r87, params.l1_r90, params.l1_r93, sample_l1_side(uv));
        if (weight >= 0.003921568859368563) {
            accumulator = map_layer_blend(accumulator, current, params.l1_words.x, weight);
            if (params.side_enabled == 1u)
                side = world_side_layer_blend(side, current_side, params.l1_words.x, weight);
        }
    }
    if (params.layer_count > 2.5 && map_layer_active(params.l2_words)) {
        float2 uv = s.uv_layers[2] * params.l2_uv.xy + params.l2_uv.zw;
        float initial = first100_initial_weight(params.l2_words.x, 2u, sample_l2_gate(gate_uv).r, s.color, params.uses_vertex_color == 1u, params.vertex_color_mask);
        float weight = first100_weight(params.l2_words.x, first100_reference_volume_weight(params.l2_words.x, initial),
            sample_l2_height(uv).r, sample_l2_mask(uv).r, params.l2_r86.w);
        // Implicit samples precede the varying weight branch.
        MapLayer current = map_world_normal_frame(map_layer_local(params.l2_words, params.l2_r86, params.l2_r87, params.l2_r88, params.l2_r89,
            sample_l2_color(uv), sample_l2_normal(uv), sample_l2_tint_mask(uv), float4(0, 0, 0, 0)), s.normal_transforms[1]);
        SurfaceLitSide current_side = world_side_layer_local(current.rgb, params.l2_words, params.l2_r86, params.l2_r87, params.l2_r90, params.l2_r93, sample_l2_side(uv));
        if (weight >= 0.003921568859368563) {
            accumulator = map_layer_blend(accumulator, current, params.l2_words.x, weight);
            if (params.side_enabled == 1u)
                side = world_side_layer_blend(side, current_side, params.l2_words.x, weight);
        }
    }
    if (params.layer_count > 3.5 && map_layer_active(params.l3_words)) {
        float2 uv = s.uv_layers[3] * params.l3_uv.xy + params.l3_uv.zw;
        float initial = first100_initial_weight(params.l3_words.x, 3u, sample_l3_gate(gate_uv).r, s.color, params.uses_vertex_color == 1u, params.vertex_color_mask);
        float weight = first100_weight(params.l3_words.x, first100_reference_volume_weight(params.l3_words.x, initial),
            sample_l3_height(uv).r, sample_l3_mask(uv).r, params.l3_r86.w);
        // Implicit samples precede the varying weight branch.
        MapLayer current = map_world_normal_frame(map_layer_local(params.l3_words, params.l3_r86, params.l3_r87, params.l3_r88, params.l3_r89,
            sample_l3_color(uv), sample_l3_normal(uv), sample_l3_tint_mask(uv), float4(0, 0, 0, 0)), s.normal_transforms[2]);
        if (weight >= 0.003921568859368563) {
            accumulator = map_layer_blend(accumulator, current, params.l3_words.x, weight);
        }
    }
    // Fourth-layer Side and later emission are not supplied by the old contract.
    float z = 1.0 - 0.6000000238418579 * dot(accumulator.xy, accumulator.xy);
    float normal_sign = 1.0, tangent_sign = 1.0;
    if (params.face_policy == 1u) {
        normal_sign = s.front_facing ? 1.0 : -1.0;
        if (!s.front_facing && map_layer_bit(params.prefix_words.y, 12u)) tangent_sign = -1.0;
    } else if (params.face_policy == 2u) {
        normal_sign = s.front_facing ? 1.0 : -1.0; tangent_sign = normal_sign;
        if (!s.front_facing && map_layer_bit(params.prefix_words.y, 12u)) tangent_sign = -tangent_sign;
    }
    float3 normal = mat_apply_normal(s, normalize(float3(accumulator.xy * tangent_sign, z * normal_sign)), 1.0);
    SurfaceLitAttributes a = (SurfaceLitAttributes)0;
    a.albedo = accumulator.rgb; a.reflectance = accumulator.s; a.smoothness = accumulator.g;
    a.normal = normal; a.material_valid = true; a.occlusion = accumulator.o; a.emissive = accumulator.e;
    a.opacity = 1.0; a.coverage = 1.0; a.side = side; return a;
}
uint evaluate_coverage(Surface s) {
    // RawR, RawR*COLOR.x or derivative-smoothedR*COLOR.x prepass classes.
    uint kind = uint(params.coverage_kind);
    if (kind == 0u) return 0xffffffffu;
    float2 uv = s.uv_layers[0] * params.l0_uv.xy + params.l0_uv.zw;
    float2 dx = ddx_fine(uv) * params.coverage_derivative_scale;
    float2 dy = ddy_fine(uv) * params.coverage_derivative_scale;
    float2 scaled_x = dx * params.coverage_width, scaled_y = dy * params.coverage_width;
    float width = sqrt(max(dot(scaled_x, scaled_x), dot(scaled_y, scaled_y)));
    float scalar = 1.0;
    if (kind >= 2u && (params.l0_words.x & 112u) != 80u) scalar = s.color.x;
    uint count = max(frame.light_count.z, 1u), mask = 0u;
    for (uint i = 0u; i < min(count, 4u); ++i) {
        float2 offset = engine_sample_offset(count, i);
        float2 sample_uv = uv + offset.x * dx + offset.y * dy;
        float value = sample_l0_coverage_mask(sample_uv).r;
        float coverage = value;
        if (kind == 3u) {
            // No invented derivative-width floor.
            float q = saturate((width - 0.0625 + 0.125 * value) / (2.0 * width));
            coverage = saturate(q * q * (3.0 - 2.0 * q));
        }
        if (coverage * scalar > 0.5019608139991751) mask |= 1u << i;
    }
    return mask;
}
