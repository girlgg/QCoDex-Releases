float4 ff_sun_position(float3 world) {
    if (ff_sun.light.x == 0u) {
        return float4(0, 0, -1, 1);
    }
    return mul(ff_sun.clip, float4(world, 1.0));
}

float4 ff_sun_vertex(VertexInput input) : SV_Position {
    return ff_sun_position(engine_vertex_values(input).world_position);
}

#ifdef FF_TRANSMITTER
struct FFTransmission {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

FFTransmission ff_transmission_vertex(VertexInput input) {
    VertexOutput v = engine_vertex_values(input);
    FFTransmission output;
    output.position = ff_sun_position(v.world_position);
    output.uv = slot_primary_uv(v.uv);
    return output;
}

float4 ff_transmission_coefficients(FFTransmission input) : SV_Target0 {
    float3 value = sample_transmission(input.uv).rgb * params.transmission_tint;
    float t = dot(value, (1.0 / 3.0).xxx);
    float optical = -log(1.0 - (1.0 - t) * (1.0 - 1.0 / 16384.0));
    float angle = (1.0 - 1.0 / 65536.0 - max(0.0, input.position.z)) * 1.57079633;
    return optical * cos(angle * float4(1,3,5,7));
}
#endif

#ifdef FF_SLOT_COVERAGE
struct FFSunMask {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float weight : TEXCOORD1;
    float4 projected : TEXCOORD2;
};

FFSunMask ff_sun_mask_vertex(VertexInput input, bool weighted) {
    VertexOutput v = engine_vertex_values(input);
    FFSunMask output;
    output.position = ff_sun_position(v.world_position);
#ifdef FF24
    output.uv = v.uv;
#else
    output.uv = slot_primary_uv(v.uv);
#endif
    output.projected = output.position;
    output.weight = weighted ? v.color.a : 1.0;
    return output;
}

FFSunMask ff_sun_weighted(VertexInput input) {
    return ff_sun_mask_vertex(input, true);
}

FFSunMask ff_sun_unit(VertexInput input) {
    return ff_sun_mask_vertex(input, false);
}

// 固定阈值路径。最终等值也丢弃，不能以 clip(差值) 代替。
static const float ff_sun_cutoff = 128.0 / 255.0;
float2 ff_shadow_uv(float2 uv) {
    int2 offset = int2(ff_sun.sample_phase & 3u, (ff_sun.sample_phase >> 2u) & 3u) - 1;
    return uv + ff_sun.width_scale * (offset.x * ddx_fine(uv) + offset.y * ddy_fine(uv));
}

void ff_sun_test(float mask, float weight, float threshold) {
    if (!(mask * weight > threshold)) {
        discard;
    }
}

void ff_sun_threshold(FFSunMask input) {
    float red = sample_coverage(slot_primary_uv(input.uv)).r;
    ff_sun_test(float(red >= ff_sun_cutoff), input.weight, ff_sun_cutoff);
}

void ff_sun_footprint(FFSunMask input) {
    float width = engine_uv_footprint(input.uv) * ff_sun.width_scale;
    float red = sample_coverage(ff_shadow_uv(input.uv)).r;
    ff_sun_test(slot_footprint_mask(red, width), input.weight, ff_sun_cutoff);
}

void ff_sun_dimension_gain(FFSunMask input) {
    float red = sample_coverage(ff_shadow_uv(input.uv)).r;
    float threshold = ff_sun_cutoff;
    if (ff_sun.dither != 0u && input.projected.w > 0.0) {
        float2 p = (input.projected.xy / input.projected.w * float2(0.5, -0.5) + 0.5) * ff_sun.extent;
        threshold = ff_mask_threshold(p);
    }
    ff_sun_test(float(red * ff_mask_gain(input.uv, ff_sun.mip_factor) > ff_sun_cutoff), input.weight, threshold);
}

void ff_sun_clamped_dimension_gain(FFSunMask input) {
    input.uv = saturate(input.uv);
    ff_sun_dimension_gain(input);
}
#endif
