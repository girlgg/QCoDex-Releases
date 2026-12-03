// Private registered own PS582 finite source-order material leaf.
// requires: qcm_ps582_own_emission
// Source: immutable material-ps582-own-emission-wet-next186; source-order arithmetic is ported to HLSL.
// Original native runtime/descriptor/quad and final RT remain unverified.

struct qcm_ps582_w_Profile {
    uint issues; uint computed; uint prefix_x; uint prefix_y;
    // Actual EXEC bit22-clear loop invariant, not selected class198.
    float class2435;
};
struct qcm_ps582_w_Selection {
    uint issues; uint computed; uint index164; uint class198;
};
struct qcm_ps582_w_Normal {
    uint issues; uint computed;
    float3 basis204; float3 bitangent216; float3 normal2699;
    float3 tangent2676; float3 bitangent2679;
};
struct qcm_ps582_w_Eligibility {
    uint issues; uint computed; uint enabled; uint material_mask2749;
    uint index164; float class2435;
};
struct qcm_ps582_w_PositionInput {
    // Own OBJECT_POSITION inputSig14 %67..69 and its same-invocation coarse quad.
    float3 position; float3 coarse_dx; float3 coarse_dy;
    qcm_ps582_e_Gate gate;
};
qcm_ps582_w_PositionInput qcm_ps582_w_PositionInput_make(float3 position, float3 coarse_dx, float3 coarse_dy, qcm_ps582_e_Gate gate) { qcm_ps582_w_PositionInput result_struct = {position, coarse_dx, coarse_dy, gate}; return result_struct; }
struct qcm_ps582_w_Position {
    uint issues; uint computed;
    float3 position; float3 dx_position; float3 dy_position;
};
struct qcm_ps582_w_GridInput {
    // t20space1 record at48*index164: +0 xyz,+16 xyz,+32 xyz and raw +44 word.
    float3 scale2767; float3 offset2772; float3 count2777;
    uint base2781; qcm_ps582_e_Gate gate;
};
qcm_ps582_w_GridInput qcm_ps582_w_GridInput_make(float3 scale2767, float3 offset2772, float3 count2777, uint base2781, qcm_ps582_e_Gate gate) { qcm_ps582_w_GridInput result_struct = {scale2767, offset2772, count2777, base2781, gate}; return result_struct; }
struct qcm_ps582_w_GridPlan {
    uint issues; uint computed; uint needs_t21; uint byte_address2811;
    uint grid_record_address2765;
};
struct qcm_ps582_w_Link {
    uint issues; uint computed; uint node; uint record_index2847;
    uint next2848; uint node_address2844;
};
struct qcm_ps582_w_RecordGeometryInput {
    // All fields belong to the same t23space1 record index2847.
    float4 rows0; float4 rows16; float4 rows32;
    float3 axis48; uint flags60; qcm_ps582_e_Gate gate;
};
qcm_ps582_w_RecordGeometryInput qcm_ps582_w_RecordGeometryInput_make(float4 rows0, float4 rows16, float4 rows32, float3 axis48, uint flags60, qcm_ps582_e_Gate gate) { qcm_ps582_w_RecordGeometryInput result_struct = {rows0, rows16, rows32, axis48, flags60, gate}; return result_struct; }
struct qcm_ps582_w_RecordGeometry {
    uint issues; uint computed; uint accepted3006; uint flags60;
    float3 local2978; float2 dx2994_2996; float2 dy2995_2997;
    float angle3002; float scene246_x;
};
struct qcm_ps582_w_UvInput {
    // t23 +80 xyzw,+96 xy / +112 xyzw,+128 xy.
    float4 matrix80; float2 offset96;
    float4 matrix112; float2 offset128; qcm_ps582_e_Gate gate;
};
qcm_ps582_w_UvInput qcm_ps582_w_UvInput_make(float4 matrix80, float2 offset96, float4 matrix112, float2 offset128, qcm_ps582_e_Gate gate) { qcm_ps582_w_UvInput result_struct = {matrix80, offset96, matrix112, offset128, gate}; return result_struct; }
struct qcm_ps582_w_Uvs {
    uint issues; uint computed;
    float2 uv3010; float2 dx3015; float2 dy3019;
    float2 uv3032; float2 dx3037; float2 dy3041;
};
struct qcm_ps582_w_UvLeaf {
    uint issues; uint computed; float2 uv; float2 dx; float2 dy;
};
struct qcm_ps582_w_FirstMask { uint issues; uint computed; float value3029; };
struct qcm_ps582_w_WeightInput {
    // t23 +136,+140 / +144 xyz / +156 / +204 raw.
    float2 shape136; float3 edge144;
    float branch156; uint packed204; qcm_ps582_e_Gate gate;
};
qcm_ps582_w_WeightInput qcm_ps582_w_WeightInput_make(float2 shape136, float3 edge144, float branch156, uint packed204, qcm_ps582_e_Gate gate) { qcm_ps582_w_WeightInput result_struct = {shape136, edge144, branch156, packed204, gate}; return result_struct; }
struct qcm_ps582_w_Weight {
    uint issues; uint computed; uint updates3108; uint flags60;
    float weight3103;
};
struct qcm_ps582_w_EmissionPlan {
    uint issues; uint computed; uint enabled3401; uint lut3406;
    uint descriptor256; uint descriptor260;
    float2 uv; float2 dx; float2 dy; float row2929;
};
struct qcm_ps582_w_EmissionSamplePlan {
    uint issues; uint computed; uint enabled;
    // sampler9/Grad for ordinary; sampler3/LOD0 for LUT, after sampler11/Grad R.
    uint descriptor; uint sampler_index; uint explicit_lod;
    float2 uv; float2 dx; float2 dy;
};
struct qcm_ps582_w_Palette {
    // t62space1 at112*max(packed204>>24,1)-36 .. -4, nine scalar loads.
    float3 row0; float3 row1; float3 row2;
    qcm_ps582_e_Gate gate;
};
struct qcm_ps582_w_PaletteAddresses {
    uint issues; uint computed; uint required;
    uint scalar3059; uint3 row0; uint3 row1; uint3 row2;
};
struct qcm_ps582_w_SurfaceInputs {
    // Whole executed3108..3390 obligations remain qualified separately.
    // These fields are actual original intermediate phis, not a generic BRDF.
    float3 tint3240; float3 colour3236; float3 normal3294;
    qcm_ps582_e_Gate gate;
};
struct qcm_ps582_w_ProcessedPrefix {
    // Explicit processed own-source cut, NOT a free generic surface.
    // Full executed3108..3390 prefix must be qualified, including non-output operations.
    uint issues; uint computed; qcm_ps582_e_Gate gate;
    float3 tint3240; float3 colour3315; float3 normal3303;
    float coverage_add3372;
};
struct qcm_ps582_w_State {
    uint issues; uint computed; float3 colour; float3 emission;
    float3 normal; float coverage_add;
};
struct qcm_ps582_w_Finish {
    uint issues; uint computed; float3 colour3534; float3 emission3537;
    float3 normal3531; float coverage3544;
};

// Native E-prefix branch plus actual wet controls. File count is not runtime count.
qcm_ps582_w_Profile qcm_ps582_w_profile(qcm_ps582_e_ProfileInput p) {
    qcm_ps582_w_Profile r = (qcm_ps582_w_Profile)0;
    qcm_ps582_e_Profile own = qcm_ps582_e_profile(p);
    r.issues = own.issues;
    if ((own.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    // This implementation carries the bit22-clear class prelude. Other modes
    // need their own producer rather than a captured default or literal class.
    if (((p.flags_exec.y & 4194304u) != 0u)) {
        r.issues = qcm_ps582_e_UNSUPPORTED; return r;
    }
    r.prefix_x = p.c8.x;
    r.prefix_y = p.c8.y;
    // F1057/F1375..1377/F1588/F3057/F3092: bit22-clear never replaces initial0.
    r.class2435 = 0.0;
    r.computed = 1u;
    return r;
}

// F414..501 caller supplies the selected154 carrier and same-context176 word.
// F506..508 U32->F32->U32 is exact because low8 is0..255.
qcm_ps582_w_Selection qcm_ps582_w_selection(qcm_ps582_w_Profile p, qcm_ps582_e_Word selected154,
    qcm_ps582_e_Word selected176) {
    qcm_ps582_w_Selection r = (qcm_ps582_w_Selection)0;
    r.issues = p.issues | qcm_ps582_e_gate(selected154.gate) | qcm_ps582_e_gate(selected176.gate);
    if ((p.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    r.index164 = selected154.value & 65535u;
    precise float class199 = float(selected176.value & 255u);
    r.class198 = uint(class199);
    r.computed = 1u;
    return r;
}

// F509..524 basis and F3404..3442 mandatory normal, before outer wet branch.
qcm_ps582_w_Normal qcm_ps582_w_normal(qcm_ps582_w_Profile p, qcm_ps582_e_Vec2 local2409,
    qcm_ps582_e_Vec3 input_normal90, qcm_ps582_e_Vec4 input_tangent86,
    qcm_ps582_e_Word front59) {
    qcm_ps582_w_Normal r = (qcm_ps582_w_Normal)0;
    r.issues = p.issues | qcm_ps582_e_gate(local2409.gate)
        | qcm_ps582_e_gate(input_normal90.gate) | qcm_ps582_e_gate(input_tangent86.gate)
        | qcm_ps582_e_gate(front59.gate);
    if ((p.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((front59.value > 1u)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    precise float2 xy = local2409.value;
    precise float3 n = input_normal90.value;
    precise float4 t = input_tangent86.value;
    if ((!qcm_ps582_e_finite2(xy) || !qcm_ps582_e_finite3(n) || !qcm_ps582_e_finite4(t))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    precise float sign203 = select(front59.value != 0u, 1.0, -1.0);
    precise float3 basis204 = n * sign203;
    precise float p207 = n.y * t.z; precise float p208 = n.z * t.y; precise float p209 = p207 - p208;
    precise float p210 = n.z * t.x; precise float p211 = n.x * t.z; precise float p212 = p210 - p211;
    precise float p213 = n.x * t.y; precise float p214 = n.y * t.x; precise float p215 = p213 - p214;
    precise float3 bitangent216 = float3(p209, p212, p215) * t.w;
    if ((!qcm_ps582_e_finite3(basis204) || !qcm_ps582_e_finite3(bitangent216)
        || !qcm_ps582_e_finite3(float3(p207, p210, p213))
        || !qcm_ps582_e_finite3(float3(p208, p211, p214))
        || !qcm_ps582_e_finite3(float3(p209, p212, p215)))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    precise float n2663 = dot(xy, xy);
    precise float n2664 = n2663 * asfloat(0x3f19999au);
    precise float n2665 = 1.0 - n2664;
    precise float n2666 = dot(float3(xy, n2665), float3(xy, n2665));
    if ((!qcm_ps582_e_finite(n2663) || !qcm_ps582_e_finite(n2664)
        || !qcm_ps582_e_finite(n2665) || !qcm_ps582_e_finite(n2666))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    if ((n2666 <= 0.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    precise float n2667 = rsqrt(n2666);
    precise float n2668 = n2667 * xy.x; precise float n2669 = n2667 * xy.y; precise float n2670 = n2665 * n2667;
    bool flip2674 = sign203 < 0.0 && (p.prefix_y & 4096u) != 0u;
    precise float sign2675 = select(flip2674, -1.0, 1.0);
    precise float3 t2676 = sign2675 * t.xyz;
    precise float3 b2679 = sign2675 * bitangent216;
    precise float3 v2682 = n2670 * basis204;
    precise float3 v2685 = n2668 * t2676;
    precise float3 v2688 = v2685 + v2682;
    precise float3 v2691 = n2669 * b2679;
    precise float3 v2694 = v2688 + v2691;
    precise float n2697 = dot(v2694, v2694);
    if ((!qcm_ps582_e_finite(n2667) || !qcm_ps582_e_finite3(float3(n2668, n2669, n2670))
        || !qcm_ps582_e_finite3(t2676) || !qcm_ps582_e_finite3(b2679)
        || !qcm_ps582_e_finite3(v2682) || !qcm_ps582_e_finite3(v2685)
        || !qcm_ps582_e_finite3(v2688) || !qcm_ps582_e_finite3(v2691)
        || !qcm_ps582_e_finite3(v2694) || !qcm_ps582_e_finite(n2697))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    if ((n2697 <= 0.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    precise float n2698 = rsqrt(n2697);
    precise float3 normal2699 = v2694 * n2698;
    if ((!qcm_ps582_e_finite(n2698) || !qcm_ps582_e_finite3(normal2699))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    r.basis204 = basis204; r.bitangent216 = bitangent216; r.normal2699 = normal2699;
    r.tangent2676 = t2676; r.bitangent2679 = b2679;
    r.computed = 1u;
    return r;
}

// F3443..3515. Actual bit29/30 are both CLEAR, not unknown switches.
// camera5.x and scene248.z still execute before true OR. Material+120/t18 is inactive.
qcm_ps582_w_Eligibility qcm_ps582_w_eligibility(qcm_ps582_w_Profile p, qcm_ps582_w_Selection s,
    qcm_ps582_w_Normal normal, qcm_ps582_e_Scalar camera5_x,
    qcm_ps582_e_Word scene248_z) {
    qcm_ps582_w_Eligibility r = (qcm_ps582_w_Eligibility)0;
    r.issues = p.issues | s.issues | normal.issues | qcm_ps582_e_gate(camera5_x.gate)
        | qcm_ps582_e_gate(scene248_z.gate);
    if ((p.computed != 1u || s.computed != 1u || normal.computed != 1u)) {
        r.issues = r.issues | qcm_ps582_e_UPSTREAM;
    }
    if ((r.issues != 0u)) { return r; }
    if ((!qcm_ps582_e_finite(camera5_x.value))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    bool camera2707 = camera5_x.value != 0.0;
    bool scene2710 = scene248_z.value != 0u;
    bool joint2711 = camera2707 && scene2710;
    bool selected2712 = s.index164 != 65535u;
    bool material2744 = true; // Original bit30-clear phi; NOT a ready default.
    bool combined2746 = joint2711 || material2744;
    r.enabled = select(selected2712 && combined2746, 1u, 0u);
    r.material_mask2749 = select(material2744, 1u, 0u);
    r.index164 = s.index164; r.class2435 = p.class2435;
    r.computed = 1u;
    return r;
}

// F3516..3527: only active outer branch obtains the original coarse derivatives.
qcm_ps582_w_Position qcm_ps582_w_position(qcm_ps582_w_Eligibility e,
    qcm_ps582_w_PositionInput p) {
    qcm_ps582_w_Position r = (qcm_ps582_w_Position)0;
    r.issues = e.issues;
    if ((e.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((e.enabled != 1u)) { r.issues = qcm_ps582_e_UNSUPPORTED; return r; }
    r.issues = qcm_ps582_e_gate(p.gate);
    if ((r.issues != 0u)) { return r; }
    if ((!qcm_ps582_e_finite3(p.position) || !qcm_ps582_e_finite3(p.coarse_dx)
        || !qcm_ps582_e_finite3(p.coarse_dy))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float3 dx2759 = p.coarse_dx + p.position;
    precise float3 dy2762 = p.coarse_dy + p.position;
    if ((!qcm_ps582_e_finite3(dx2759) || !qcm_ps582_e_finite3(dy2762))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    r.position = p.position; r.dx_position = dx2759; r.dy_position = dy2762;
    r.computed = 1u; return r;
}

// F3528..3583. No positive-count assumption, clamping repair or implicit empty packet.
qcm_ps582_w_GridPlan qcm_ps582_w_grid(qcm_ps582_w_Eligibility e, qcm_ps582_w_Position p,
    qcm_ps582_w_GridInput g) {
    qcm_ps582_w_GridPlan r = (qcm_ps582_w_GridPlan)0;
    r.issues = e.issues | p.issues | qcm_ps582_e_gate(g.gate);
    if ((e.computed != 1u || p.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((e.enabled != 1u || e.index164 >= 65535u)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    if ((!qcm_ps582_e_finite3(g.scale2767) || !qcm_ps582_e_finite3(g.offset2772)
        || !qcm_ps582_e_finite3(g.count2777))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float3 v2782 = g.scale2767 * p.position;
    precise float3 v2785 = v2782 - g.offset2772;
    if ((!qcm_ps582_e_finite3(v2782) || !qcm_ps582_e_finite3(v2785))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    precise float3 v2788 = clamp(v2785, ((float3)(0.0)), ((float3)(1.0))); // Original SAT only.
    precise float3 v2791 = v2788 * g.count2777;
    precise float3 v2794 = g.count2777 + ((float3)(-1.0));
    if ((!qcm_ps582_e_finite3(v2791) || !qcm_ps582_e_finite3(v2794))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    precise float3 v2797 = floor(v2791);
    precise float3 v2800 = min(v2797, v2794);
    precise float v2803 = v2800.z * g.count2777.y;
    precise float v2804 = v2803 + v2800.y;
    precise float v2805 = v2804 * g.count2777.x;
    precise float v2806 = v2805 + v2800.x;
    if ((!qcm_ps582_e_finite3(v2797) || !qcm_ps582_e_finite3(v2800)
        || !qcm_ps582_e_finite4(float4(v2803, v2804, v2805, v2806)))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    if ((v2806 < -2147483648.0 || v2806 >= 2147483648.0)) {
        r.issues = qcm_ps582_e_DOMAIN; return r;
    }
    int integer2807 = int(v2806);
    int base2781 = asint(g.base2781);
    if (((base2781 > 0 && integer2807 > 2147483647 - base2781)
        || (base2781 < 0 && integer2807 < (-2147483647 - 1) - base2781))) {
        r.issues = qcm_ps582_e_DOMAIN; return r;
    }
    int integer2808 = integer2807 + base2781; // Original add nsw.
    r.grid_record_address2765 = e.index164 * 48u;
    if ((integer2808 > -1)) {
        // Original shl nsw of a nonnegative signed integer.
        if ((integer2808 > 536870911)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
        r.byte_address2811 = uint(integer2808) << 2u;
        r.needs_t21 = 1u;
    }
    r.computed = 1u; return r;
}

// F3584..3587; needs_t21==0 selects original literal0, not a failed read fallback.
qcm_ps582_w_Link qcm_ps582_w_start(qcm_ps582_w_GridPlan g, qcm_ps582_e_Word t21_word2813) {
    qcm_ps582_w_Link r = (qcm_ps582_w_Link)0;
    r.issues = g.issues;
    if ((g.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    uint packet2815 = 0u;
    if ((g.needs_t21 == 1u)) {
        r.issues = qcm_ps582_e_gate(t21_word2813.gate);
        if ((r.issues != 0u)) { return r; }
        packet2815 = t21_word2813.value;
    }
    r.node = packet2815 >> 16u;
    r.node_address2844 = r.node << 2u;
    r.computed = 1u; return r;
}

// F3614..3620: caller reads t22space1 at4*node from previous qualified link.
qcm_ps582_w_Link qcm_ps582_w_link(qcm_ps582_w_Link previous, qcm_ps582_e_Word t22_word2846) {
    qcm_ps582_w_Link r = (qcm_ps582_w_Link)0;
    r.issues = previous.issues;
    if ((previous.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((previous.node == 0u || previous.node > 65535u)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    r.issues = qcm_ps582_e_gate(t22_word2846.gate);
    if ((r.issues != 0u)) { return r; }
    r.node = previous.node; r.node_address2844 = previous.node << 2u;
    r.record_index2847 = t22_word2846.value & 65535u;
    r.next2848 = t22_word2846.value >> 16u;
    r.computed = 1u; return r;
}

// F3735..3737 loop continues to raw next2848, even after a rejected record.
qcm_ps582_w_Link qcm_ps582_w_next(qcm_ps582_w_Link previous) {
    qcm_ps582_w_Link r = (qcm_ps582_w_Link)0;
    r.issues = previous.issues;
    if ((previous.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((previous.next2848 > 65535u)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    r.node = previous.next2848; r.node_address2844 = r.node << 2u;
    r.computed = 1u; return r;
}

// F3740..3783. Matrix/Dot/derivative and angle execute even when the record fails.
qcm_ps582_w_RecordGeometry qcm_ps582_w_record_geometry(qcm_ps582_w_Eligibility e, qcm_ps582_w_Position p,
    qcm_ps582_w_Normal n, qcm_ps582_w_RecordGeometryInput g,
    qcm_ps582_e_Vec2 scene246_xz) {
    qcm_ps582_w_RecordGeometry r = (qcm_ps582_w_RecordGeometry)0;
    r.issues = e.issues | p.issues | n.issues | qcm_ps582_e_gate(g.gate)
        | qcm_ps582_e_gate(scene246_xz.gate);
    if ((e.computed != 1u || p.computed != 1u || n.computed != 1u)) {
        r.issues = r.issues | qcm_ps582_e_UPSTREAM;
    }
    if ((r.issues != 0u)) { return r; }
    if ((!qcm_ps582_e_finite4(g.rows0) || !qcm_ps582_e_finite4(g.rows16)
        || !qcm_ps582_e_finite4(g.rows32) || !qcm_ps582_e_finite3(g.axis48)
        || !qcm_ps582_e_finite2(scene246_xz.value))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float4 pos4 = float4(p.position, 1.0);
    precise float x2978 = dot(g.rows0, pos4); precise float y2979 = dot(g.rows16, pos4); precise float z2980 = dot(g.rows32, pos4);
    precise float x2982 = abs(floor(x2978)); precise float y2984 = abs(floor(y2979)); precise float z2985 = abs(z2980);
    precise float z2986 = floor(z2985); precise float s2987 = y2984 + x2982; precise float s2988 = s2987 + z2986;
    precise float x2990 = dot(g.rows0, float4(p.dx_position, 1.0));
    precise float y2991 = dot(g.rows16, float4(p.dx_position, 1.0));
    precise float x2992 = dot(g.rows0, float4(p.dy_position, 1.0));
    precise float y2993 = dot(g.rows16, float4(p.dy_position, 1.0));
    precise float2 dx = float2(x2990 - x2978, y2991 - y2979);
    precise float2 dy = float2(x2992 - x2978, y2993 - y2979);
    precise float angle2998 = dot(g.axis48, n.basis204);
    precise float angle3001 = scene246_xz.value.y + angle2998;
    if ((!qcm_ps582_e_finite3(float3(x2978, y2979, z2980))
        || !qcm_ps582_e_finite3(float3(x2982, y2984, z2985))
        || !qcm_ps582_e_finite3(float3(z2986, s2987, s2988))
        || !qcm_ps582_e_finite4(float4(x2990, y2991, x2992, y2993))
        || !qcm_ps582_e_finite2(dx) || !qcm_ps582_e_finite2(dy)
        || !qcm_ps582_e_finite(angle2998) || !qcm_ps582_e_finite(angle3001))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    precise float angle3002 = clamp(angle3001, 0.0, 1.0);
    bool blocked2961 = e.class2435 == 1.0 && (g.flags60 & 4194304u) != 0u;
    r.accepted3006 = select(s2988 == 0.0 && angle3002 > scene246_xz.value.x && !blocked2961, 1u, 0u);
    r.local2978 = float3(x2978, y2979, z2980);
    r.dx2994_2996 = dx; r.dy2995_2997 = dy;
    r.angle3002 = angle3002; r.scene246_x = scene246_xz.value.x; r.flags60 = g.flags60;
    r.computed = 1u; return r;
}

// Own affine expression shared by the two source-identical groups, not another shader.
// F3785..3798 and F3807..3820. Explicit FMad nodes do not claim native fusion.
qcm_ps582_w_UvLeaf qcm_ps582_w_uv_transform(qcm_ps582_w_RecordGeometry g,
    float4 uv_matrix, float2 offset, qcm_ps582_e_Gate scope) {
    qcm_ps582_w_UvLeaf r = (qcm_ps582_w_UvLeaf)0;
    r.issues = g.issues;
    if ((g.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((g.accepted3006 != 1u)) { r.issues = qcm_ps582_e_UNSUPPORTED; return r; }
    r.issues = qcm_ps582_e_gate(scope);
    if ((r.issues != 0u)) { return r; }
    if ((!qcm_ps582_e_finite4(uv_matrix) || !qcm_ps582_e_finite2(offset))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    precise float2 first_mul = g.local2978.x * uv_matrix.xz;
    precise float2 first_mad = mad(uv_matrix.yw, ((float2)(g.local2978.y)), first_mul);
    precise float2 first_uv = first_mad + offset;
    precise float2 first_dx_mul = g.dx2994_2996.x * uv_matrix.xz;
    precise float2 first_dx = mad(uv_matrix.yw, ((float2)(g.dx2994_2996.y)), first_dx_mul);
    precise float2 first_dy_mul = g.dy2995_2997.x * uv_matrix.xz;
    precise float2 first_dy = mad(uv_matrix.yw, ((float2)(g.dy2995_2997.y)), first_dy_mul);
    if ((!qcm_ps582_e_finite2(first_mul) || !qcm_ps582_e_finite2(first_mad)
        || !qcm_ps582_e_finite2(first_uv) || !qcm_ps582_e_finite2(first_dx_mul)
        || !qcm_ps582_e_finite2(first_dx) || !qcm_ps582_e_finite2(first_dy_mul)
        || !qcm_ps582_e_finite2(first_dy))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.uv = first_uv; r.dx = first_dx; r.dy = first_dy;
    r.computed = 1u; return r;
}

qcm_ps582_w_UvLeaf qcm_ps582_w_uv_first(qcm_ps582_w_RecordGeometry g, qcm_ps582_w_UvInput u) {
    return qcm_ps582_w_uv_transform(g,u.matrix80,u.offset96,u.gate);
}

// F3802..3806: after the first plan, caller samples descriptor2859/s11 Grad R once.
qcm_ps582_w_FirstMask qcm_ps582_w_first_mask(qcm_ps582_w_UvLeaf u, qcm_ps582_e_Vec2 mask_affine104,
    qcm_ps582_e_Scalar sample3026) {
    qcm_ps582_w_FirstMask r = (qcm_ps582_w_FirstMask)0;
    r.issues = u.issues | qcm_ps582_e_gate(mask_affine104.gate) | qcm_ps582_e_gate(sample3026.gate);
    if ((u.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((!qcm_ps582_e_finite2(mask_affine104.value) || !qcm_ps582_e_finite(sample3026.value))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    precise float v3027 = sample3026.value * mask_affine104.value.x;
    precise float v3028 = v3027 + mask_affine104.value.y;
    if ((!qcm_ps582_e_finite(v3027) || !qcm_ps582_e_finite(v3028))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    r.value3029 = clamp(v3028,0.0,1.0); r.computed = 1u; return r;
}

// Original second UV follows the first sample+affine SAT; no eager second plan is required.
qcm_ps582_w_UvLeaf qcm_ps582_w_uv_second(qcm_ps582_w_RecordGeometry g, qcm_ps582_w_UvInput u,
    qcm_ps582_w_FirstMask first_mask) {
    qcm_ps582_w_UvLeaf failed = (qcm_ps582_w_UvLeaf)0;
    failed.issues = first_mask.issues;
    if ((first_mask.computed != 1u)) { failed.issues = failed.issues | qcm_ps582_e_UPSTREAM; }
    if ((failed.issues != 0u)) { return failed; }
    return qcm_ps582_w_uv_transform(g,u.matrix112,u.offset128,u.gate);
}

qcm_ps582_w_Uvs qcm_ps582_w_uvs(qcm_ps582_w_UvLeaf first, qcm_ps582_w_UvLeaf second) {
    qcm_ps582_w_Uvs r = (qcm_ps582_w_Uvs)0;
    r.issues = first.issues | second.issues;
    if ((first.computed != 1u || second.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    r.uv3010 = first.uv; r.dx3015 = first.dx; r.dy3019 = first.dy;
    r.uv3032 = second.uv; r.dx3037 = second.dx; r.dy3041 = second.dy;
    r.computed = 1u; return r;
}

// F3833..3837/F4262..4291: packed204 high byte is0..255; offsets remain76..28556.
// Scalar is sampled before weight, nine rows only on enabled-E/bit25 at the later node.
qcm_ps582_w_PaletteAddresses qcm_ps582_w_palette_addresses(qcm_ps582_w_RecordGeometry g,
    qcm_ps582_w_Uvs u, qcm_ps582_w_WeightInput p) {
    qcm_ps582_w_PaletteAddresses r = (qcm_ps582_w_PaletteAddresses)0;
    r.issues = g.issues | u.issues | qcm_ps582_e_gate(p.gate);
    if ((g.computed != 1u || u.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if (((g.flags60 & 33554432u) != 0u)) {
        uint index3057 = max(p.packed204 >> 24u,1u);
        uint base3058 = index3057 * 112u;
        r.required = 1u; r.scalar3059 = base3058 - 40u;
        r.row0 = uint3(base3058-36u, base3058-32u, base3058-28u);
        r.row1 = uint3(base3058-24u, base3058-20u, base3058-16u);
        r.row2 = uint3(base3058-12u, base3058-8u, base3058-4u);
    }
    r.computed = 1u; return r;
}

// F3825..3893. Actual samples must use the same returned plan, resource and s11.
qcm_ps582_w_Weight qcm_ps582_w_weight(qcm_ps582_w_RecordGeometry g, qcm_ps582_w_Uvs u,
    qcm_ps582_w_WeightInput p, qcm_ps582_w_FirstMask first_mask,
    qcm_ps582_e_Scalar mask3047, qcm_ps582_e_Scalar palette3061,
    qcm_ps582_e_Scalar scene246_y, qcm_ps582_e_Scalar scene244_x) {
    qcm_ps582_w_Weight r = (qcm_ps582_w_Weight)0;
    r.issues = g.issues | u.issues | first_mask.issues | qcm_ps582_e_gate(p.gate)
        | qcm_ps582_e_gate(mask3047.gate)
        | qcm_ps582_e_gate(scene246_y.gate) | qcm_ps582_e_gate(scene244_x.gate);
    if ((g.computed != 1u || u.computed != 1u || first_mask.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((!qcm_ps582_e_finite2(p.shape136)
        || !qcm_ps582_e_finite3(p.edge144)
        || !qcm_ps582_e_finite(first_mask.value3029) || !qcm_ps582_e_finite(mask3047.value)
        || !qcm_ps582_e_finite(scene246_y.value) || !qcm_ps582_e_finite(scene244_x.value))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    if (((g.flags60 & 8192u) != 0u && !qcm_ps582_e_finite(p.branch156))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    precise float v3029 = first_mask.value3029;
    precise float v3051 = select(mask3047.value > asfloat(0x3f008081u), 1.0, 0.0);
    precise float v3052 = select((g.flags60 & 1024u) != 0u, v3051, mask3047.value);
    precise float v3065 = v3052;
    if (((g.flags60 & 33554432u) != 0u)) {
        r.issues = qcm_ps582_e_gate(palette3061.gate);
        if ((r.issues != 0u)) { return r; }
        if ((!qcm_ps582_e_finite(palette3061.value))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3062 = palette3061.value * v3052;
        if ((!qcm_ps582_e_finite(v3062))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        v3065 = clamp(v3062, 0.0, 1.0);
    }
    bool branch3067 = (g.flags60 & 8192u) != 0u;
    precise float v3068 = select(branch3067, p.branch156, 1.0);
    precise float v3069 = g.local2978.x * 2.0; precise float v3070 = v3069 + -1.0;
    precise float v3071 = abs(v3070); precise float v3072 = v3071 * p.edge144.x; precise float v3073 = v3072 - p.edge144.x;
    precise float v3075 = g.local2978.y * 2.0; precise float v3076 = v3075 + -1.0;
    precise float v3077 = abs(v3076); precise float v3078 = v3077 * p.edge144.y; precise float v3079 = v3078 - p.edge144.y;
    precise float v3081 = abs(g.local2978.z) * p.edge144.z; precise float v3082 = v3081 - p.edge144.z;
    if ((!qcm_ps582_e_finite4(float4(v3069, v3070, v3071, v3072))
        || !qcm_ps582_e_finite(v3073) || !qcm_ps582_e_finite4(float4(v3075, v3076, v3077, v3078))
        || !qcm_ps582_e_finite(v3079) || !qcm_ps582_e_finite2(float2(v3081, v3082)))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    precise float v3074 = clamp(v3073,0.0,1.0); precise float v3080 = clamp(v3079,0.0,1.0); precise float v3083 = clamp(v3082,0.0,1.0);
    precise float v3084 = v3029 * v3068; precise float v3085 = v3084 * v3065;
    precise float v3086 = v3085 * v3074; precise float v3087 = v3086 * v3080; precise float v3088 = v3087 * v3083;
    // Original reload's x is the exact same cb3[246].x already used by geometry.
    precise float v3092 = g.angle3002 - g.scene246_x; precise float v3093 = v3092 * scene246_y.value;
    if ((!qcm_ps582_e_finite4(float4(v3084, v3085, v3086, v3087)) || !qcm_ps582_e_finite(v3088)
        || !qcm_ps582_e_finite2(float2(v3092, v3093)))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float v3094 = clamp(v3093,0.0,1.0);
    // Both arithmetic alternatives execute before the bit7 select.
    precise float v3095 = v3088 * p.shape136.y;
    precise float v3096 = v3088 + p.shape136.y; precise float v3097 = v3096 * p.shape136.x; precise float v3098 = v3097 - p.shape136.x;
    if ((!qcm_ps582_e_finite4(float4(v3095, v3096, v3097, v3098)))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    precise float v3099 = clamp(v3098,0.0,1.0);
    precise float v3102 = select((g.flags60 & 128u) != 0u, v3099, v3095);
    precise float v3103 = v3102 * v3094;
    if ((!qcm_ps582_e_finite(v3103))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.updates3108 = select(v3103 > scene244_x.value && !branch3067, 1u, 0u);
    r.weight3103 = v3103; r.flags60 = g.flags60;
    r.computed = 1u; return r;
}

// F4208..4234. Descriptor indices are original t23 words, not material resource73.
qcm_ps582_w_EmissionPlan qcm_ps582_w_emission_plan(qcm_ps582_w_Weight w, qcm_ps582_w_Uvs u,
    qcm_ps582_e_Word descriptor256, qcm_ps582_e_Word descriptor260,
    qcm_ps582_e_Scalar row268) {
    qcm_ps582_w_EmissionPlan r = (qcm_ps582_w_EmissionPlan)0;
    r.issues = w.issues | u.issues;
    if ((w.computed != 1u || u.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((w.updates3108 != 1u)) { r.issues = qcm_ps582_e_UNSUPPORTED; return r; }
    r.uv = u.uv3032; r.dx = u.dx3037; r.dy = u.dy3041;
    if (((w.flags60 & 16u) == 0u)) { r.computed = 1u; return r; }
    r.issues = qcm_ps582_e_gate(descriptor256.gate);
    if ((r.issues != 0u)) { return r; }
    r.enabled3401 = 1u; r.descriptor256 = descriptor256.value;
    if (((w.flags60 & 256u) != 0u)) {
        r.issues = qcm_ps582_e_gate(descriptor260.gate) | qcm_ps582_e_gate(row268.gate);
        if ((r.issues != 0u)) { return r; }
        if ((!qcm_ps582_e_finite(row268.value))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        r.lut3406 = 1u; r.descriptor260 = descriptor260.value; r.row2929 = row268.value;
    }
    r.computed = 1u; return r;
}

// F4221..4234: on LUT path caller first samples descriptor260/s11 Grad at plan.uv.
qcm_ps582_w_EmissionSamplePlan qcm_ps582_w_emission_sample_plan(qcm_ps582_w_EmissionPlan p,
    qcm_ps582_e_Scalar driver3410) {
    qcm_ps582_w_EmissionSamplePlan r = (qcm_ps582_w_EmissionSamplePlan)0;
    r.issues = p.issues;
    if ((p.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((p.enabled3401 != 1u)) { r.computed = 1u; return r; }
    r.enabled = 1u; r.descriptor = p.descriptor256;
    if ((p.lut3406 == 1u)) {
        r.issues = qcm_ps582_e_gate(driver3410.gate);
        if ((r.issues != 0u)) { return r; }
        if ((!qcm_ps582_e_finite(driver3410.value))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        r.uv = float2(driver3410.value, p.row2929);
        r.sampler_index = 3u; r.explicit_lod = 1u;
    } else {
        r.uv = p.uv; r.dx = p.dx; r.dy = p.dy; r.sampler_index = 9u;
    }
    r.computed = 1u; return r;
}

// F4065..4114/F4176..4177 necessary C/N/coverage phi updates.
// This is not a replacement for original3108..3390 material/normal/other-field execution.
qcm_ps582_w_ProcessedPrefix qcm_ps582_w_surface_phi(qcm_ps582_w_State current, qcm_ps582_w_Weight w,
    qcm_ps582_w_SurfaceInputs surface,
    qcm_ps582_e_Gate executed_prefix) {
    qcm_ps582_w_ProcessedPrefix r = (qcm_ps582_w_ProcessedPrefix)0;
    r.issues = current.issues | w.issues | qcm_ps582_e_gate(surface.gate)
        | qcm_ps582_e_gate(executed_prefix);
    if ((current.computed != 1u || w.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((w.updates3108 != 1u)) { r.issues = qcm_ps582_e_UNSUPPORTED; return r; }
    if ((!qcm_ps582_e_finite3(surface.tint3240) || !qcm_ps582_e_finite3(surface.colour3236)
        || !qcm_ps582_e_finite3(surface.normal3294) || !qcm_ps582_e_finite(w.weight3103))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    precise float v3275 = select((w.flags60 & 8u) != 0u, 1.0, 0.0);
    precise float v3276 = w.weight3103 * v3275;
    precise float3 v3297 = surface.normal3294 - current.normal;
    precise float3 v3300 = v3297 * v3276;
    precise float3 v3303 = v3300 + current.normal;
    precise float v3307 = select((w.flags60 & 4u) != 0u, 1.0, 0.0);
    precise float v3308 = w.weight3103 * v3307;
    precise float3 v3309 = surface.colour3236 - current.colour;
    precise float3 v3312 = v3309 * v3308;
    precise float3 v3315 = v3312 + current.colour;
    // %3371/%3372 are after the intervening mandatory material operations.
    precise float v3371 = w.weight3103 + current.coverage_add;
    if ((!qcm_ps582_e_finite(v3276) || !qcm_ps582_e_finite3(v3297)
        || !qcm_ps582_e_finite3(v3300) || !qcm_ps582_e_finite3(v3303)
        || !qcm_ps582_e_finite(v3308) || !qcm_ps582_e_finite3(v3309)
        || !qcm_ps582_e_finite3(v3312) || !qcm_ps582_e_finite3(v3315)
        || !qcm_ps582_e_finite(v3371))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.colour3315 = v3315; r.normal3303 = v3303;
    r.coverage_add3372 = clamp(v3371,0.0,1.0); // Original SAT.
    r.tint3240 = surface.tint3240; r.gate = executed_prefix;
    r.computed = 1u; return r;
}

// F4238..4310. Prefix qualification is mandatory even when flag4 turns target E to0.
qcm_ps582_e_RgbResult qcm_ps582_w_emission_target(qcm_ps582_w_Weight w, qcm_ps582_w_EmissionSamplePlan p,
    qcm_ps582_w_ProcessedPrefix prefix, qcm_ps582_e_Vec3 sample3421,
    qcm_ps582_e_Scalar scale264, qcm_ps582_e_Scalar scene4_x,
    qcm_ps582_w_Palette palette, qcm_ps582_e_Scalar scene30_x) {
    qcm_ps582_e_RgbResult r = (qcm_ps582_e_RgbResult)0;
    r.issues = w.issues | p.issues | prefix.issues | qcm_ps582_e_gate(prefix.gate);
    if ((w.computed != 1u || p.computed != 1u || prefix.computed != 1u)) {
        r.issues = r.issues | qcm_ps582_e_UPSTREAM;
    }
    if ((r.issues != 0u)) { return r; }
    if ((w.updates3108 != 1u)) { r.issues = qcm_ps582_e_UNSUPPORTED; return r; }
    if ((!qcm_ps582_e_finite3(prefix.tint3240) || !qcm_ps582_e_finite3(prefix.colour3315)
        || !qcm_ps582_e_finite3(prefix.normal3303) || !qcm_ps582_e_finite(prefix.coverage_add3372))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    if ((p.enabled != 1u)) {
        // Original F4311..4316 literal0 target, still followed by subtract/mul/add blend.
        r.computed = 1u; return r;
    }
    r.issues = qcm_ps582_e_gate(sample3421.gate) | qcm_ps582_e_gate(scale264.gate);
    if ((r.issues != 0u)) { return r; }
    if ((!qcm_ps582_e_finite3(sample3421.value) || !qcm_ps582_e_finite(scale264.value))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    precise float3 v3424 = sample3421.value * prefix.tint3240;
    precise float v3433 = 1.0;
    if (((w.flags60 & 16384u) != 0u)) {
        r.issues = qcm_ps582_e_gate(scene4_x.gate);
        if ((r.issues != 0u)) { return r; }
        if ((!qcm_ps582_e_finite(scene4_x.value))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        v3433 = scene4_x.value;
    }
    precise float v3434 = v3433 * scale264.value;
    precise float3 v3435 = v3424 * v3434;
    if ((!qcm_ps582_e_finite3(v3424) || !qcm_ps582_e_finite(v3434) || !qcm_ps582_e_finite3(v3435))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    precise float3 v3476 = v3435;
    if (((w.flags60 & 33554432u) != 0u)) {
        r.issues = qcm_ps582_e_gate(palette.gate);
        if ((r.issues != 0u)) { return r; }
        if ((!qcm_ps582_e_finite3(palette.row0) || !qcm_ps582_e_finite3(palette.row1)
            || !qcm_ps582_e_finite3(palette.row2))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        precise float v3469 = dot(v3435,palette.row0); precise float v3471 = dot(v3435,palette.row1); precise float v3473 = dot(v3435,palette.row2);
        if ((!qcm_ps582_e_finite3(float3(v3469, v3471, v3473)))) {
            r.issues = qcm_ps582_e_NONFINITE; return r;
        }
        v3476 = max(((float3)(0.0)),float3(v3469, v3471, v3473)); // Original FMax0.
    }
    r.issues = qcm_ps582_e_gate(scene30_x.gate);
    if ((r.issues != 0u)) { return r; }
    if ((!qcm_ps582_e_finite(scene30_x.value))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float3 v3481 = scene30_x.value * v3476;
    if ((!qcm_ps582_e_finite3(v3481))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.rgb = v3481; r.computed = 1u; return r;
}

// Qualified base state uses own177 C2643/E2660 and the mandatory2699 normal.
// coverage2424 belongs to the same actual runtime-count1 first-body path (literal1).
qcm_ps582_w_State qcm_ps582_w_initial(qcm_ps582_w_Profile p, qcm_ps582_e_PairResult finished177,
    qcm_ps582_w_Normal n, qcm_ps582_e_Word runtime663,
    qcm_ps582_e_Scalar coverage2424) {
    qcm_ps582_w_State r = (qcm_ps582_w_State)0;
    r.issues = p.issues | finished177.issues | n.issues | qcm_ps582_e_gate(runtime663.gate)
        | qcm_ps582_e_gate(coverage2424.gate);
    if ((p.computed != 1u || finished177.computed != 1u || n.computed != 1u)) {
        r.issues = r.issues | qcm_ps582_e_UPSTREAM;
    }
    if ((r.issues != 0u)) { return r; }
    if ((runtime663.value != 1u)) { r.issues = qcm_ps582_e_UNSUPPORTED; return r; }
    if ((!qcm_ps582_e_finite3(finished177.rgb) || !qcm_ps582_e_finite3(finished177.emission)
        || !qcm_ps582_e_finite(coverage2424.value))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    if ((coverage2424.value != 1.0)) { r.issues = qcm_ps582_e_PROFILE; return r; }
    r.colour = finished177.rgb; r.emission = finished177.emission; r.normal = n.normal2699;
    r.coverage_add = 0.0; // Original first loop %2833 initial literal0.
    r.computed = 1u; return r;
}

// F3713..3737 preserves all attributes on either record geometry/weight rejection.
// Accepted3108 consumes the own processed prefix, then original E subtract/mul/add.
qcm_ps582_w_State qcm_ps582_w_record_apply(qcm_ps582_w_State current, qcm_ps582_w_RecordGeometry g,
    qcm_ps582_w_Weight w, qcm_ps582_w_ProcessedPrefix prefix,
    qcm_ps582_e_RgbResult emission_target) {
    qcm_ps582_w_State r = (qcm_ps582_w_State)0;
    r.issues = current.issues | g.issues;
    if ((current.computed != 1u || g.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((g.accepted3006 != 1u)) { return current; }
    r.issues = r.issues | w.issues;
    if ((w.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((w.updates3108 != 1u)) { return current; }
    r.issues = r.issues | prefix.issues | emission_target.issues | qcm_ps582_e_gate(prefix.gate);
    if ((prefix.computed != 1u || emission_target.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((!qcm_ps582_e_finite3(prefix.colour3315) || !qcm_ps582_e_finite3(prefix.normal3303)
        || !qcm_ps582_e_finite(prefix.coverage_add3372) || !qcm_ps582_e_finite3(emission_target.rgb))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    precise float3 v3488 = emission_target.rgb - current.emission;
    precise float3 v3491 = v3488 * w.weight3103;
    precise float3 v3494 = v3491 + current.emission;
    if ((!qcm_ps582_e_finite3(v3488) || !qcm_ps582_e_finite3(v3491) || !qcm_ps582_e_finite3(v3494))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    r.colour = prefix.colour3315; r.normal = prefix.normal3303;
    r.coverage_add = prefix.coverage_add3372; r.emission = v3494;
    r.computed = 1u; return r;
}

// F4330..4389. Caller must first close the entire original linked list (next==0).
// Gatefalse does NOT require/list-consume a processed state; active empty list still normalizes.
qcm_ps582_w_Finish qcm_ps582_w_finish(qcm_ps582_w_Eligibility e, qcm_ps582_w_State initial,
    qcm_ps582_w_State list_state, qcm_ps582_e_Word list_completed,
    qcm_ps582_e_Scalar coverage2424) {
    qcm_ps582_w_Finish r = (qcm_ps582_w_Finish)0;
    r.issues = e.issues | initial.issues | qcm_ps582_e_gate(coverage2424.gate);
    if ((e.computed != 1u || initial.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((!qcm_ps582_e_finite(coverage2424.value))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    if ((coverage2424.value != 1.0)) { r.issues = qcm_ps582_e_PROFILE; return r; }
    if ((e.enabled != 1u)) {
        r.colour3534 = initial.colour; r.emission3537 = initial.emission;
        r.normal3531 = initial.normal; r.coverage3544 = coverage2424.value;
        r.computed = 1u; return r;
    }
    r.issues = list_state.issues | qcm_ps582_e_gate(list_completed.gate);
    if ((list_state.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((list_completed.value != 1u)) { r.issues = qcm_ps582_e_UNSUPPORTED; return r; }
    if ((!qcm_ps582_e_finite3(list_state.normal) || !qcm_ps582_e_finite3(list_state.colour)
        || !qcm_ps582_e_finite3(list_state.emission) || !qcm_ps582_e_finite(list_state.coverage_add))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    precise float v3522 = dot(list_state.normal,list_state.normal);
    if ((!qcm_ps582_e_finite(v3522))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    if ((v3522 <= 0.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    precise float v3523 = rsqrt(v3522); precise float3 v3524 = v3523 * list_state.normal;
    if ((!qcm_ps582_e_finite(v3523) || !qcm_ps582_e_finite3(v3524))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    r.normal3531 = v3524; r.emission3537 = list_state.emission;
    if ((e.class2435 == 1.0)) {
        r.colour3534 = initial.colour; r.coverage3544 = coverage2424.value;
    } else {
        precise float v3528 = list_state.coverage_add + coverage2424.value;
        if ((!qcm_ps582_e_finite(v3528))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
        r.colour3534 = list_state.colour;
        r.coverage3544 = clamp(v3528,0.0,1.0); // Original SAT, no additional repair.
    }
    r.computed = 1u; return r;
}
