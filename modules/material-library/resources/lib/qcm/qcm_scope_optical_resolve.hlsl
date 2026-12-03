// requires: qcm_oit
// SP PS66d3, verified original DXBC SHA256 66d3a4eb...240450e5.
// Source-selected frame registers remain explicit; no scene reconstruction
// field is replaced by a preview default.
struct qcm_ScopeResolveFrame {
    uint scene468_y;
    uint scene466_x;
    uint4 scene475;
    uint4 scene476;
    uint4 scene478;
    uint4 scene479;
    float scene481_w;
    float4 scene86;
    float scene37_y;
};
struct qcm_ScopeResolveGrid {
    uint2 pixel;
    uint2 expanded_pixel;
    uint2 reconstruction_pixel;
    float2 fraction;
};
float qcm_scope_resolve_depth(float encoded, float scene37_y) {
    if (encoded < -1.0) {
        return abs(rcp(mad(encoded, asfloat(0xb77d7504u), asfloat(0x3c28a432u))));
    }
    return abs(mad(encoded, scene37_y, scene37_y));
}
qcm_ScopeResolveGrid qcm_scope_resolve_grid(uint2 pixel, uint sample_index,
    qcm_ScopeResolveFrame f, Texture2D<float4> depth, SamplerState depth_sampler) {
    qcm_ScopeResolveGrid grid = (qcm_ScopeResolveGrid)0;
    uint shifted_sample = sample_index;
    if (f.scene468_y != 0u) {
        pixel >>= f.scene468_y & 31u;
        shifted_sample >>= f.scene468_y & 31u;
    }
    grid.pixel = pixel;
    grid.expanded_pixel = uint2((pixel.x << 1u) | (sample_index & 1u),
        (pixel.y << 1u) + (sample_index >> 1u));
    if (f.scene475.x == 0u) {
        return grid;
    }
    precise float2 position;
    if (f.scene478.x != 0u) {
        precise float2 expanded = float2(grid.expanded_pixel);
        precise float2 uv = f.scene86.zw * (expanded + 0.5);
        precise float center_depth = qcm_scope_resolve_depth(
            depth.SampleLevel(depth_sampler, uv, 0.0).r, f.scene37_y);
        precise float2 coarse_size = f.scene86.xy * 0.25;
        precise float2 coarse_uv = f.scene86.zw * (expanded - 1.5);
        precise float2 base = floor(coarse_size * coarse_uv) * (f.scene86.zw * 4.0)
            + f.scene86.zw * 2.0;
        precise float2 next = base + f.scene86.zw * 4.0;
        precise float depth_a = qcm_scope_resolve_depth(
            depth.SampleLevel(depth_sampler, base, 2.0).r, f.scene37_y);
        precise float depth_b = qcm_scope_resolve_depth(
            depth.SampleLevel(depth_sampler, float2(next.x, base.y), 2.0).r, f.scene37_y);
        precise float depth_c = qcm_scope_resolve_depth(
            depth.SampleLevel(depth_sampler, float2(base.x, next.y), 2.0).r, f.scene37_y);
        precise float depth_d = qcm_scope_resolve_depth(
            depth.SampleLevel(depth_sampler, next, 2.0).r, f.scene37_y);
        precise float delta_c = abs(depth_c - center_depth);
        precise float delta_d = abs(depth_d - center_depth);
        precise float delta_b = abs(depth_b - center_depth);
        precise float delta_a = abs(depth_a - center_depth);
        precise float min_cd = min(delta_c, delta_d);
        precise float min_cdb = min(min_cd, delta_b);
        bool d_before_c = delta_d < delta_c;
        bool b_before_cd = delta_b < min_cd;
        bool a_before_cdb = delta_a < min_cdb;
        precise float2 nearest;
        nearest.x = a_before_cdb ? base.x : ((b_before_cd || d_before_c) ? next.x : base.x);
        nearest.y = (b_before_cd || a_before_cdb) ? base.y : next.y;
        precise float max_delta = max(max(delta_c, max(delta_d, delta_b)), delta_a);
        precise float max_depth = max(max(depth_c, max(depth_d, depth_b)), depth_a);
        precise float2 selected_uv = (max_delta / max_depth) > 0.15 ? nearest : uv;
        precise float divisor = 4.0;
        if (f.scene481_w != 0.0) {
            divisor = f.scene479.w != 0u ? 4.0 : 2.0;
        }
        position = (f.scene86.xy / divisor) * selected_uv - 0.5;
    } else {
        uint exponent = 2u;
        if (f.scene481_w != 0.0) {
            exponent = f.scene479.w != 0u ? 2u : 1u;
        }
        uint2 expanded_shifted = uint2((pixel.x << 1u) | (shifted_sample & 1u),
            (pixel.y << 1u) + (shifted_sample >> 1u));
        position = (float2(expanded_shifted) + 0.5) / float(1u << exponent) - 0.5;
    }
    precise float2 lower = floor(position);
    grid.fraction = position - lower;
    uint2 offset = uint2(f.scene478.w == 0u ? (f.scene475.y << 1u) : 0u,
        f.scene476.x << 1u);
    grid.reconstruction_pixel = uint2(lower) + offset;
    return grid;
}
// %343..369 and both identical colour/chroma copies: retain the two
// horizontal differences followed by the original vertical difference sum.
float3 qcm_scope_resolve_bilinear(float3 a, float3 b, float3 c, float3 d, float2 fraction) {
    precise float3 first = (b - a) * fraction.x + a;
    precise float3 second_difference = (c - first) + (d - c) * fraction.x;
    return second_difference * fraction.y + first;
}
uint qcm_scope_resolve_sample(uint2 expanded_pixel) {
    return ((expanded_pixel.y << 1u) & 2u) | (expanded_pixel.x & 1u);
}
float3 qcm_scope_resolve_load(Texture2DMS<float4> source,
    uint2 expanded_pixel, uint2 minimum, uint2 maximum) {
    uint2 pixel = min(max(expanded_pixel >> 1u, minimum), maximum);
    return source.Load(int2(pixel), qcm_scope_resolve_sample(expanded_pixel)).rgb;
}
float3 qcm_scope_resolve_reconstruct(Texture2DMS<float4> direct_source,
    Texture2DMS<float4> alternate_source, bool alternate_allowed,
    qcm_ScopeResolveGrid grid, uint sample_index, qcm_ScopeResolveFrame f) {
    precise float3 value = ((float3)(0.0));
    if (f.scene475.x == 0u || (f.scene479.x & 1u) != 0u) {
        value = direct_source.Load(int2(grid.pixel), sample_index).rgb;
    }
    if (f.scene475.x == 0u || f.scene476.w != 0u) {
        return value;
    }
    bool alternate = alternate_allowed && f.scene478.w != 0u;
    uint offset_x = f.scene478.w == 0u ? f.scene475.y : 0u;
    if (f.scene475.w == 0u) {
        if ((f.scene479.x & 2u) == 0u) {
            return value;
        }
        uint2 minimum = uint2(offset_x, f.scene476.x);
        uint2 maximum = minimum + (uint2(f.scene86.xy) >> 3u) - 1u;
        uint2 pixel = grid.reconstruction_pixel;
        precise float3 a;
        precise float3 b;
        precise float3 c;
        precise float3 d;
        if (alternate) {
            a = qcm_scope_resolve_load(alternate_source, pixel, minimum, maximum);
            b = qcm_scope_resolve_load(alternate_source, pixel + uint2(1u, 0u), minimum, maximum);
            c = qcm_scope_resolve_load(alternate_source, pixel + uint2(0u, 1u), minimum, maximum);
            d = qcm_scope_resolve_load(alternate_source, pixel + 1u, minimum, maximum);
        } else {
            a = qcm_scope_resolve_load(direct_source, pixel, minimum, maximum);
            b = qcm_scope_resolve_load(direct_source, pixel + uint2(1u, 0u), minimum, maximum);
            c = qcm_scope_resolve_load(direct_source, pixel + uint2(0u, 1u), minimum, maximum);
            d = qcm_scope_resolve_load(direct_source, pixel + 1u, minimum, maximum);
        }
        return value + qcm_scope_resolve_bilinear(a, b, c, d, grid.fraction);
    }
    for (uint level = 0u; level < 3u; ++level) {
        if ((f.scene479.x & (1u << (level + 1u))) == 0u) {
            continue;
        }
        uint2 expanded = grid.expanded_pixel >> (level + 2u);
        uint2 pixel = (expanded >> 1u) + uint2(offset_x, f.scene476[level]);
        uint source_sample = qcm_scope_resolve_sample(expanded);
        precise float3 contribution;
        if (alternate) {
            contribution = alternate_source.Load(int2(pixel), source_sample).rgb;
        } else {
            contribution = direct_source.Load(int2(pixel), source_sample).rgb;
        }
        value = contribution + value;
    }
    return value;
}
qcm_OitResolve qcm_scope_optical_resolve(uint2 pixel, uint sample_index,
    qcm_ScopeResolveFrame f, Texture2DMS<float4> color,
    Texture2DMS<float4> auxiliary, Texture2DMS<float4> chroma,
    Texture2D<float4> depth, Texture2DMS<float4> alternate_color,
    Texture2DMS<float4> alternate_auxiliary, SamplerState depth_sampler) {
    qcm_ScopeResolveGrid grid = qcm_scope_resolve_grid(pixel, sample_index, f, depth, depth_sampler);
    precise float3 resolved_auxiliary = qcm_scope_resolve_reconstruct(auxiliary,
        alternate_auxiliary, true, grid, sample_index, f);
    precise float3 resolved_chroma = ((float3)(0.0));
    if ((f.scene466_x & 4u) != 0u) {
        resolved_chroma = qcm_scope_resolve_reconstruct(chroma, chroma, false, grid, sample_index, f);
    }
    precise float3 resolved_color = qcm_scope_resolve_reconstruct(color,
        alternate_color, true, grid, sample_index, f);
    return qcm_oit_resolve(resolved_color, resolved_auxiliary, resolved_chroma,
        (f.scene466_x & 4u) != 0u, (f.scene466_x & 16u) != 0u);
}
