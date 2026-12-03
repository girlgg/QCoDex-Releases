// requires: qcm_96c5_diffuse
// Own96c5 colorPS F1602..1849; exact m8 raw profile only.
// FLAGS R85.x and EXEC R85.y are distinct original slots.
// Exact EXEC00002000: bit6/8/22/30clear; R90 and parallax are inactive.
// Source-ordered finite preview, not native MUFU/FMA/FTZ/quad equivalence.
// The inactive R90 phi is height-only, NOT a transform fed into color UV.
struct qcm_96c5_ColorUVInputs {
    qcm_96c5_Raw raw;
    float2 texcoords; qcm_96c5_Gate texcoords_gate;
    qcm_96c5_Scalar scene504_w_time;
};
qcm_96c5_ColorUVInputs qcm_96c5_ColorUVInputs_make(qcm_96c5_Raw raw, float2 texcoords, qcm_96c5_Gate texcoords_gate, qcm_96c5_Scalar scene504_w_time) { qcm_96c5_ColorUVInputs result_struct = {raw, texcoords, texcoords_gate, scene504_w_time}; return result_struct; }struct qcm_96c5_ColorUV {
    float2 value; float2 height_value; uint computed; uint issues;
};
qcm_96c5_ColorUV qcm_96c5_ColorUV_make(float2 value, float2 height_value, uint computed, uint issues) { qcm_96c5_ColorUV result_struct = {value, height_value, computed, issues}; return result_struct; }qcm_96c5_ColorUV qcm_96c5_uv_failure(uint issues) {
    return qcm_96c5_ColorUV_make(((float2)(0.0)),((float2)(0.0)),0u,issues);
}
float3 qcm_96c5_uv_packed3(uint word) {
    return float3(float2(f16tof32(((word<<4u)&32752u) & 65535u), f16tof32(((word<<4u)&32752u) >> 16u)).x, float2(f16tof32(((word>>7u)&32752u) & 65535u), f16tof32(((word>>7u)&32752u) >> 16u)).x, float2(f16tof32(((word>>22u)<<5u) & 65535u), f16tof32(((word>>22u)<<5u) >> 16u)).x);
}
qcm_96c5_ColorUV qcm_96c5_color_uv(qcm_96c5_ColorUVInputs p) {
    uint issues = qcm_96c5_raw(p.raw)|qcm_96c5_gate(p.texcoords_gate)|
        qcm_96c5_scalar(p.scene504_w_time);
    if ((issues!=0u)) { return qcm_96c5_uv_failure(issues); }
    if ((!all((asuint(p.texcoords)&((uint2)(0x7f800000u)))!=((uint2)(0x7f800000u))))) {
        return qcm_96c5_uv_failure(qcm_96c5_ISSUE_NONFINITE);
    }
    // F1602..1609 actual bit21-clear identity rows and original TEXCOORDS.
    precise float t0 = p.texcoords.x;
    precise float t1 = p.texcoords.y;
    // %1176 is EXEC R85.y loaded from record+144, NOT FLAGS R85.x.
    // Actual EXEC00002000 bit6clear skips R90; original %1211/%1212 phi=t0/t1.
    // FLAGS bit11clear also skips the only height t75 consumer F1853..1900.
    precise float2 height_uv = float2(t0, t1);
    // F1657..1675 bit22-clear scale/rotation from R85.z, NOT R90.
    precise float3 packed = qcm_96c5_uv_packed3(p.raw.r85.z);
    precise float2 center_scale = float2(f16tof32((p.raw.r89.w) & 65535u), f16tof32((p.raw.r89.w) >> 16u));
    precise float2 scroll = float2(f16tof32((p.raw.r89.z) & 65535u), f16tof32((p.raw.r89.z) >> 16u));
    precise float rotation_speed = float2(f16tof32((p.raw.r89.y) & 65535u), f16tof32((p.raw.r89.y) >> 16u)).y;
    precise float tx_mul = p.scene504_w_time.value*scroll.x;
    precise float tx_fract = frac(tx_mul);
    precise float2 offset = float2(f16tof32((p.raw.r85.w) & 65535u), f16tof32((p.raw.r85.w) >> 16u));
    precise float tx_offset = tx_fract+offset.x; // %760=EXEC bit26clear, original %962=%855.
    precise float ty_mul = p.scene504_w_time.value*scroll.y;
    precise float ty_fract = frac(ty_mul);
    precise float ty_offset = ty_fract+offset.y; // original %963=%857, same proven raw branch.
    precise float spin_mul = p.scene504_w_time.value*rotation_speed;
    precise float spin_fract = frac(spin_mul);
    precise float spin_angle = spin_fract*asfloat(0x40c90fdbu);
    precise float angle = spin_angle+packed.z;
    precise float sa = sin(angle);
    precise float ca = cos(angle);
    precise float neg_sa = -0.0-sa;
    if ((!qcm_96c5_finite(tx_mul) || !qcm_96c5_finite(ty_mul) || !qcm_96c5_finite(spin_mul) ||
        !qcm_96c5_finite(angle))) { return qcm_96c5_uv_failure(qcm_96c5_ISSUE_NONFINITE); }
    // Actual EXEC bit8clear: F1737 jumps directly to1332, not to parallax.
    // %1333/%1334 receive original %1173/%1174. R91 strength is not consumed.
    precise float parallax_x = t0;
    precise float parallax_y = t1;
    // F1786..1799 source ordered center scale, tile scale, rotation and offset.
    precise float x0 = parallax_x+ -0.5;
    precise float y0 = parallax_y+ -0.5;
    precise float x1 = x0*center_scale.x;
    precise float y1 = y0*center_scale.y;
    precise float x2 = x1+0.5;
    precise float y2 = y1+0.5;
    precise float x3 = x2*packed.x;
    precise float y3 = y2*packed.y;
    precise float x4 = x3*ca;
    precise float x5 = mad(neg_sa,y3,x4);
    precise float y4 = x3*sa;
    precise float y5 = mad(ca,y3,y4);
    precise float2 color_uv = float2(tx_offset+x5, ty_offset+y5);
    // Actual byte2/3 of R86.x are1/1; bit30clear. No atlas/SAT branch is taken.
    if ((!all((asuint(color_uv)&((uint2)(0x7f800000u)))!=((uint2)(0x7f800000u))))) {
        return qcm_96c5_uv_failure(qcm_96c5_ISSUE_NONFINITE);
    }
    return qcm_96c5_ColorUV_make(color_uv,height_uv,1u,0u);
}