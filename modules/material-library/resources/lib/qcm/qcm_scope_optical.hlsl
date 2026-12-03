// requires: qcm_oit, qcm_qtangent, qcm_scope_optical_resolve
// PS902b: sample-boundary optical producer. No lighting or BSDF interpretation.
// Resource relocation, native s8 and original vertex interpolation are supplied
// by the source adapter. A missing boundary is not replaced with preview data.
struct qcm_ScopeOpticalMrt {
    float4 color;
    float3 auxiliary;
    float3 chroma;
    bool chroma_written;
    bool discarded;
};
qcm_ScopeOpticalMrt qcm_ScopeOpticalMrt_make(float4 color, float3 auxiliary, float3 chroma, bool chroma_written, bool discarded) {
    qcm_ScopeOpticalMrt result = {color, auxiliary, chroma, chroma_written, discarded};
    return result;
}

// Original VS f431 %455..470; the two projections are independent native
// vertex-produced values (%403/%406 and %445/%448), not ordinary UV1.
float2 qcm_scope_eye_relief_uv(float2 primary_uv, float3 scene365, float2 projection_a, float2 projection_b) {
    precise float2 centered = primary_uv - ((float2)(0.5));
    precise float2 scaled = centered * scene365.z;
    precise float2 a = projection_a * scene365.x;
    precise float2 b = projection_b * scene365.y;
    return float2((a.x + 0.5 - b.x) + scaled.x, (0.5 - a.y + b.y) + scaled.y);
}

// PS97..102 preserves separate cb2[8].x then cb2[7].zw multiplies.
float2 qcm_scope_screen_uv(float2 sv_position, float view8_x, float2 view7_zw) {
    precise float2 scaled = sv_position * view8_x;
    return scaled * view7_zw;
}

// Native Log opcode is log2, followed by -ln(2). Do not substitute opacity,
// clamp the sampled transmittance, or change the original near-one bias.
float qcm_scope_optical_depth(float transmittance) {
    precise float opacity = 1.0 - transmittance;
    precise float biased = 1.0 - opacity * 0.99993896484375;
    return log2(biased) * -0.6931471824645996;
}

qcm_ScopeOpticalMrt qcm_scope_optical_produce(uint scene398_y, float3 scene359_rgb,
    uint scene26_x, float scene27_y, float scene361_x, uint scene466_x,
    float3 primary_sample, float3 relief_sample, float screen_mask_red) {
    bool chroma = (scene466_x & 4u) != 0u;
    if ((scene398_y & 1024u) == 0u) {
        return qcm_ScopeOpticalMrt_make(((float4)(0.0)), ((float3)(0.0)), ((float3)(0.0)), false, true);
    }
    precise float3 tinted = primary_sample * scene359_rgb;
    precise float3 transmittance = tinted * relief_sample;
    bool active = (scene26_x & 3u) != 0u;
    bool screen_mode = (scene26_x & 12u) == 4u;
    bool masked = active && !screen_mode;
    if (active && screen_mode) {
        masked = (1.0 - screen_mask_red) < scene361_x;
    }
    if (masked && scene27_y < 0.0) {
        transmittance = ((float3)(1.0));
    }
    precise float opacity = 1.0 - qcm_oit_luma601(transmittance);
    precise float scalar_depth = qcm_scope_optical_depth(qcm_oit_luma601(transmittance));
    precise float3 chroma_depth = ((float3)(0.0));
    if (chroma) {
        chroma_depth = float3(qcm_scope_optical_depth(transmittance.x),
            qcm_scope_optical_depth(transmittance.y), qcm_scope_optical_depth(transmittance.z));
    }
    // Scalar path original Target2 is undef; its returned zero is only an
    // unused storage value. chroma_written prevents calling it native output.
    return qcm_ScopeOpticalMrt_make(((float4)(0.0)),
        float3(opacity, select(chroma, 0.0, scalar_depth), 0.0), chroma_depth, chroma, false);
}

// Original f431 %360..448: source instance axis scales and xyzw quaternion
// are explicit inputs. No generic normal normalization or post-interpolation
// tangent frame is substituted for these original per-vertex operations.
float3 qcm_scope_rotate_scaled(float3 basis, float3 axis_scale, float4 instance_q) {
    precise float3 scaled = basis * axis_scale;
    precise float3 twice_cross = 2.0 * cross(instance_q.xyz, scaled);
    precise float3 first = instance_q.w * twice_cross + scaled;
    return first + cross(instance_q.xyz, twice_cross);
}
float2 qcm_scope_vertex_eye_relief_uv(uint packed_q, float2 primary_uv,
    float3 axis_scale, float4 instance_q, float3 view0_xyz, float3 view1_xyz,
    float3 scene365_xyz) {
    qcm_Qtangent frame = qcm_decode_qtangent(packed_q);
    precise float3 first = qcm_scope_rotate_scaled(frame.tangent.xyz, axis_scale, instance_q);
    precise float3 bitangent = cross(frame.normal, frame.tangent.xyz) * frame.tangent.w;
    precise float3 second = qcm_scope_rotate_scaled(bitangent, axis_scale, instance_q);
    precise float2 projection_a = float2(dot(first, view0_xyz), dot(first, view1_xyz));
    precise float2 projection_b = float2(dot(second, view0_xyz), dot(second, view1_xyz));
    return qcm_scope_eye_relief_uv(primary_uv, scene365_xyz, projection_a, projection_b);
}

// f431 %263..287: each 21-bit lane is an integer source, not an already
// decoded preview POSITION. The deformed source branch is %249..261/288.
float3 qcm_scope_native_local_position(uint3 packed_position, float3 decode_center,
    float decode_extent, bool deformed, float3 deformed_position) {
    if (deformed) {
        return deformed_position;
    }
    precise float3 normalized = float3(packed_position) / 2097151.0;
    precise float3 doubled = normalized * 2.0;
    precise float3 centered = doubled - 1.0;
    precise float3 scaled = centered * decode_extent;
    return decode_center + scaled;
}
// f431 %471..522. Preserve the native position rotation grouping, which
// differs from the equivalent basis-vector grouping in the eye-UV path.
float3 qcm_scope_native_relative_position(float3 local_position, float3 axis_scale,
    float4 instance_q, uint3 translation_bits, uint3 origin_bits) {
    precise float3 scaled = local_position * axis_scale;
    precise float3 twice_cross = cross(instance_q.xyz, scaled) * 2.0;
    precise float3 rotation_w = twice_cross * instance_q.w;
    precise float x = ((twice_cross.z * instance_q.y + scaled.x) + rotation_w.x)
        - twice_cross.y * instance_q.z;
    precise float y = ((scaled.y - twice_cross.z * instance_q.x) + rotation_w.y)
        + twice_cross.x * instance_q.z;
    precise float z = ((rotation_w.z + scaled.z) - twice_cross.x * instance_q.y)
        + twice_cross.y * instance_q.x;
    // Original sub i32 wraps before signed conversion. Keep integer units
    // until the subtraction; converting each large origin to float loses bits.
    int3 relative_integer = asint(translation_bits - origin_bits);
    precise float3 relative_origin = float3(relative_integer) * 0.000244140625;
    return float3(x, y, z) + relative_origin;
}
float qcm_scope_native_project_row(float3 position, float4 row) {
    precise float projected = position.x * row.x;
    projected = mad(position.y, row.y, projected);
    projected = mad(position.z, row.z, projected);
    return projected + row.w;
}
// f431 %535..550: actual cb2[0..3] rows, not product model/view matrices.
float4 qcm_scope_native_clip_position(float3 relative_position,
    float4 view0, float4 view1, float4 view2, float4 view3) {
    return float4(qcm_scope_native_project_row(relative_position, view0),
        qcm_scope_native_project_row(relative_position, view1),
        qcm_scope_native_project_row(relative_position, view2),
        qcm_scope_native_project_row(relative_position, view3));
}

// Four exact numeric u24 lanes carry all 96 translation bits through existing
// float4 instance attributes. Each lane must be an integer in [0,16777215].
uint3 qcm_scope_unpack_translation(float4 encoded) {
    uint4 lanes = uint4(encoded);
    return uint3(lanes.x | ((lanes.y & 255u) << 24u),
        (lanes.y >> 8u) | ((lanes.z & 65535u) << 16u),
        (lanes.z >> 16u) | (lanes.w << 8u));
}
