// Registered bounded own PS582 finite source-order preview math and request plans.
// DXBC58220f56cb986849d7ffba03e345a5db5648056ca2cc01b269e54f20568b0f1e.
// Requires unchanged177 qcm_ps582_e_* types, gate/finite/profile/half helpers.
// No texture/buffer reads, derivative calls, bindings, entries or ready defaults.
// Plans are not executed texture producers. Reached Legacy conversions use
// the registered restricted normative integer RTZ producer; native equivalence is unverified.
// requires: qcm_ps582_own_emission, qcm_ps582_legacy_half

struct qcm_ps582_frame_Words2 { uint2 value; qcm_ps582_e_Gate gate; };
qcm_ps582_frame_Words2 qcm_ps582_frame_Words2_make(uint2 value, qcm_ps582_e_Gate gate) { qcm_ps582_frame_Words2 result_struct = {value, gate}; return result_struct; }
struct qcm_ps582_frame_Selection {
    uint issues; uint computed; uint t24_byte_offset; uint t24_lane;
};
struct qcm_ps582_frame_Selected {
    uint issues; uint computed; uint phi155; uint selected165; uint no_descriptor630;
};
struct qcm_ps582_frame_Position {
    uint issues; uint computed; float3 relative274_276_278;
};
struct qcm_ps582_frame_Prefix {
    uint issues; uint computed; uint runtime_prefix_y3600;
    float3 cd3615; float3 side3619;
};
struct qcm_ps582_frame_ClassPlan {
    uint issues; uint computed; uint frame_word3623; uint class627;
    uint sample_required; uint2 texel; uint sample_index;
};
struct qcm_ps582_frame_BaseClass { uint issues; uint computed; uint class627; };
struct qcm_ps582_frame_Class {
    uint issues; uint computed; uint frame_word3623;
    uint class3648; float coverage3649; uint type3650;
};
struct qcm_ps582_frame_FieldPlan {
    uint issues; uint computed; uint field_executed;
    uint height_request; float2 uv3677;
    float coverage3649; uint type3650;
};
struct qcm_ps582_frame_Height {
    uint issues; uint computed; uint field_executed;
    uint rgb_request; float height3690; float2 uv3677;
    float coverage3649; uint type3650;
};
struct qcm_ps582_frame_Rgb {
    uint issues; uint computed; uint field_executed; uint rgb_executed;
    float3 sum3699; float height3690;
    float coverage3649; uint type3650;
};
struct qcm_ps582_frame_Rg {
    uint issues; uint computed; uint field_executed; uint rgb_executed;
    uint packed_rg3705; uint height_conversion_required;
    float height3690; float blue3701; float coverage3649; uint type3650;
};
struct qcm_ps582_frame_Field {
    uint issues; uint computed; uint field_executed; uint invalid3715;
    float coverage3729; uint packed_rg3730; uint packed_bh3731;
};
struct qcm_ps582_frame_Quad {
    // Values are actual DerivCoarse of the exact original sample varyings.
    // A coherent authored semantic quad is origin1, not a recovered shader quad.
    qcm_ps582_e_Vec3 object_dx3739;
    qcm_ps582_e_Vec3 object_dy3742;
    qcm_ps582_e_Vec2 uv_dy3745;
    qcm_ps582_e_Vec2 uv_dx3747;
    qcm_ps582_e_Gate full_quad_scope;
};
qcm_ps582_frame_Quad qcm_ps582_frame_Quad_make(qcm_ps582_e_Vec3 object_dx3739, qcm_ps582_e_Vec3 object_dy3742, qcm_ps582_e_Vec2 uv_dy3745, qcm_ps582_e_Vec2 uv_dx3747, qcm_ps582_e_Gate full_quad_scope) { qcm_ps582_frame_Quad result_struct = {object_dx3739, object_dy3742, uv_dy3745, uv_dx3747, full_quad_scope}; return result_struct; }
struct qcm_ps582_frame_Derivatives {
    uint issues; uint computed; float3 global_position3736;
    float3 object_dx3739; float3 object_dy3742;
    float2 uv_dy3745; float2 uv_dx3747; float2 uv_min3749;
};

uint qcm_ps582_frame_scalar_issues(qcm_ps582_e_Scalar x) {
    uint i = qcm_ps582_e_gate(x.gate);
    if ((!qcm_ps582_e_finite(x.value))) { return i | qcm_ps582_e_NONFINITE; }
    return i;
}
uint qcm_ps582_frame_vec2_issues(qcm_ps582_e_Vec2 x) {
    uint i = qcm_ps582_e_gate(x.gate);
    if ((!qcm_ps582_e_finite2(x.value))) { return i | qcm_ps582_e_NONFINITE; }
    return i;
}
uint qcm_ps582_frame_vec3_issues(qcm_ps582_e_Vec3 x) {
    uint i = qcm_ps582_e_gate(x.gate);
    if ((!qcm_ps582_e_finite3(x.value))) { return i | qcm_ps582_e_NONFINITE; }
    return i;
}
uint qcm_ps582_frame_half_word_issues(qcm_ps582_e_Word x) {
    uint i = qcm_ps582_e_gate(x.gate);
    if ((x.value > 65535u)) { return i | qcm_ps582_e_DOMAIN; }
    return i | qcm_ps582_e_half_issues(x.value);
}

// Earlier source118..121/155/165. Plan only the t24 load used by phi155.
// Other loads/prelude of123/132/142 are NOT claimed restored by this projection.
qcm_ps582_frame_Selection qcm_ps582_frame_selection_plan(qcm_ps582_e_Profile profile,
    qcm_ps582_e_Word pipeline100, qcm_ps582_e_Word pipeline102,
    qcm_ps582_e_Gate same_source_scope) {
    qcm_ps582_frame_Selection r = (qcm_ps582_frame_Selection)0;
    r.issues = profile.issues | qcm_ps582_e_gate(same_source_scope)
        | qcm_ps582_e_gate(pipeline100.gate) | qcm_ps582_e_gate(pipeline102.gate);
    if ((profile.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    uint v118 = pipeline100.value & 1u;
    bool v119 = v118 == 0u;
    uint v120 = pipeline102.value << 6u;
    uint v121 = v120 + 786464u; // Original unsigned bit operation/add, no nsw/nuw.
    r.t24_byte_offset = v121;
    r.t24_lane = select(v119, 1u, 0u);
    r.computed = 1u;
    return r;
}
qcm_ps582_frame_Selected qcm_ps582_frame_selection_finish(qcm_ps582_frame_Selection plan,
    qcm_ps582_e_Word selected_t24_lane,
    qcm_ps582_e_Gate same_read_scope) {
    qcm_ps582_frame_Selected r = (qcm_ps582_frame_Selected)0;
    r.issues = plan.issues | qcm_ps582_e_gate(selected_t24_lane.gate)
        | qcm_ps582_e_gate(same_read_scope);
    if ((plan.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    uint v155 = selected_t24_lane.value; // %128 or %137, selected by the plan.
    uint v165 = v155 & 65535u;
    bool v630 = v165 == 65535u;
    r.phi155 = v155; r.selected165 = v165;
    r.no_descriptor630 = select(v630, 1u, 0u);
    r.computed = 1u;
    return r;
}

// Source241..278. Position is scaled-fragment/camera-basis*w reconstruction;
// an engine world/model position is not interchangeable with this endpoint.
qcm_ps582_frame_Position qcm_ps582_frame_relative_position(qcm_ps582_e_Profile profile,
    qcm_ps582_e_Vec2 scaled116_117, qcm_ps582_e_Vec2 camera8_zw,
    qcm_ps582_e_Vec3 scene134, qcm_ps582_e_Vec3 scene135,
    qcm_ps582_e_Vec3 scene136, qcm_ps582_e_Scalar svposition_w105,
    qcm_ps582_e_Gate same_source_scope) {
    qcm_ps582_frame_Position r = (qcm_ps582_frame_Position)0;
    r.issues = profile.issues | qcm_ps582_e_gate(same_source_scope)
        | qcm_ps582_frame_vec2_issues(scaled116_117) | qcm_ps582_frame_vec2_issues(camera8_zw)
        | qcm_ps582_frame_vec3_issues(scene134) | qcm_ps582_frame_vec3_issues(scene135)
        | qcm_ps582_frame_vec3_issues(scene136) | qcm_ps582_frame_scalar_issues(svposition_w105);
    if ((profile.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    precise float v244 = camera8_zw.value.x * scaled116_117.value.x;
    precise float v245 = v244 * 2.0;
    precise float v246 = camera8_zw.value.y * scaled116_117.value.y;
    precise float v247 = v246 * 2.0;
    precise float v248 = 1.0 - v245;
    precise float v249 = 1.0 - v247;
    precise float v254 = scene134.value.x * v248;
    precise float v255 = scene134.value.y * v248;
    precise float v256 = scene134.value.z * v248;
    precise float v261 = scene135.value.x * v249;
    precise float v262 = scene135.value.y * v249;
    precise float v263 = scene135.value.z * v249;
    precise float v268 = scene136.value.x + v254;
    precise float v269 = v268 + v261;
    precise float v270 = scene136.value.y + v255;
    precise float v271 = v270 + v262;
    precise float v272 = scene136.value.z + v256;
    precise float v273 = v272 + v263;
    precise float v274 = v269 * svposition_w105.value;
    precise float v276 = v271 * svposition_w105.value;
    precise float v278 = v273 * svposition_w105.value;
    if ((!qcm_ps582_e_finite2(float2(v244, v245))
        || !qcm_ps582_e_finite2(float2(v246, v247))
        || !qcm_ps582_e_finite2(float2(v248, v249))
        || !qcm_ps582_e_finite3(float3(v254, v255, v256))
        || !qcm_ps582_e_finite3(float3(v261, v262, v263))
        || !qcm_ps582_e_finite3(float3(v268, v270, v272))
        || !qcm_ps582_e_finite3(float3(v269, v271, v273))
        || !qcm_ps582_e_finite3(float3(v274, v276, v278)))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    r.relative274_276_278 = float3(v274, v276, v278);
    r.computed = 1u; return r;
}

qcm_ps582_frame_Prefix qcm_ps582_frame_prefix(qcm_ps582_e_Profile profile,
    qcm_ps582_e_Vec3 cd3563, qcm_ps582_e_Vec3 side3540,
    qcm_ps582_e_Scalar colour3534_red, qcm_ps582_e_Scalar frame2467,
    qcm_ps582_frame_Words2 reload3576_xy, qcm_ps582_e_Word class600,
    qcm_ps582_e_Word scene24_x3607,
    qcm_ps582_e_Gate same_source_scope) {
    qcm_ps582_frame_Prefix r = (qcm_ps582_frame_Prefix)0;
    r.issues = profile.issues | qcm_ps582_e_gate(same_source_scope)
        | qcm_ps582_frame_vec3_issues(cd3563) | qcm_ps582_frame_vec3_issues(side3540)
        | qcm_ps582_frame_scalar_issues(colour3534_red) | qcm_ps582_frame_scalar_issues(frame2467)
        | qcm_ps582_e_gate(reload3576_xy.gate) | qcm_ps582_e_gate(class600.gate)
        | qcm_ps582_e_gate(scene24_x3607.gate);
    if ((profile.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((class600.value > 1u)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    uint v3577 = reload3576_xy.value.x;
    uint v3578 = v3577 & 131072u;
    bool v3579 = v3578 == 0u;
    precise float3 side3597 = side3540.value;
    if ((!v3579)) {
        precise float v3581 = max(cd3563.value.y, cd3563.value.z);
        precise float v3582 = max(cd3563.value.x, v3581);
        bool v3583 = v3582 > 0.0;
        precise float v3589 = 0.0; // Actual3580 predecessor literal, not missing-input fallback.
        if ((v3583)) {
            int v3585 = asint(v3582);
            if ((v3585 < -17624637)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
            int v3586 = 2129859010 - v3585;
            precise float v3587 = asfloat(v3586);
            if ((!qcm_ps582_e_finite(v3587))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
            v3589 = v3587;
        }
        precise float v3590 = cd3563.value.x * side3540.value.x;
        precise float v3591 = cd3563.value.y * side3540.value.y;
        precise float v3592 = cd3563.value.z * side3540.value.z;
        precise float v3593 = v3590 * v3589;
        precise float v3594 = v3591 * v3589;
        precise float v3595 = v3592 * v3589;
        if ((!qcm_ps582_e_finite3(float3(v3590, v3591, v3592))
            || !qcm_ps582_e_finite3(float3(v3593, v3594, v3595)))) {
            r.issues = qcm_ps582_e_NONFINITE; return r;
        }
        side3597 = float3(v3593, v3594, v3595);
    }
    uint v3600 = reload3576_xy.value.y;
    precise float v3601 = colour3534_red.value + frame2467.value;
    precise float3 luma = float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u));
    precise float v3602 = dot(cd3563.value, luma);
    precise float v3603 = select(class600.value == 1u, v3601, cd3563.value.x);
    precise float v3604 = select(class600.value == 1u, v3602, cd3563.value.y);
    precise float v3605 = select(class600.value == 1u, 1.0, cd3563.value.z);
    uint v3607 = scene24_x3607.value;
    uint v3608 = v3607 & 16u;
    bool v3609 = v3608 == 0u;
    precise float3 cd3615 = float3(v3603, v3604, v3605);
    if ((!v3609)) {
        precise float v3611 = max(cd3563.value.x, v3601);
        precise float v3612 = max(cd3563.value.y, v3601);
        precise float v3613 = max(cd3563.value.z, v3601);
        cd3615 = float3(v3611, v3612, v3613);
    }
    precise float v3618 = dot(side3597, luma);
    precise float v3619 = select(class600.value == 1u, v3618, side3597.x);
    precise float v3620 = select(class600.value == 1u, v3618, side3597.y);
    precise float v3621 = select(class600.value == 1u, v3618, side3597.z);
    if ((!qcm_ps582_e_finite(v3601) || !qcm_ps582_e_finite(v3602) || !qcm_ps582_e_finite(v3618))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    r.cd3615 = cd3615; r.side3619 = float3(v3619, v3620, v3621);
    r.runtime_prefix_y3600 = v3600; r.computed = 1u; return r;
}

qcm_ps582_frame_ClassPlan qcm_ps582_frame_class_plan(qcm_ps582_e_Profile profile,
    qcm_ps582_e_Word frame_word3623, qcm_ps582_e_Word class627,
    qcm_ps582_e_Vec2 scaled116_117, qcm_ps582_e_Word sample106,
    qcm_ps582_e_Gate same_source_scope) {
    qcm_ps582_frame_ClassPlan r = (qcm_ps582_frame_ClassPlan)0;
    r.issues = profile.issues | qcm_ps582_e_gate(same_source_scope)
        | qcm_ps582_e_gate(frame_word3623.gate) | qcm_ps582_e_gate(class627.gate);
    if ((profile.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    // Source627 is composed only from bool600 plus64/256, not an arbitrary mask.
    if (((class627.value & 0xfffffebeu) != 0u)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    uint v3623 = frame_word3623.value;
    uint v3624 = v3623 & 229376u;
    bool v3625 = v3624 == 0u;
    r.frame_word3623 = v3623; r.class627 = class627.value;
    if ((v3625)) { r.computed = 1u; return r; }
    r.issues = qcm_ps582_frame_vec2_issues(scaled116_117) | qcm_ps582_e_gate(sample106.gate);
    if ((r.issues != 0u)) { return r; }
    if ((any(scaled116_117.value < ((float2)(0.0)))
        || any(scaled116_117.value >= ((float2)(4294967296.0))))) {
        r.issues = qcm_ps582_e_DOMAIN; return r;
    }
    uint v3627 = uint(scaled116_117.value.x);
    uint v3628 = uint(scaled116_117.value.y);
    uint v3629 = v3627 >> 1u;
    uint v3630 = v3628 >> 1u;
    r.texel = uint2(v3629, v3630); r.sample_index = sample106.value;
    r.sample_required = 1u; r.computed = 1u; return r;
}
// Exact earlier219/576..581/601/627 class producer; no rain/file flag inference.
qcm_ps582_frame_BaseClass qcm_ps582_frame_base_class(qcm_ps582_e_Profile profile,
    qcm_ps582_e_Scalar irradz_x83, qcm_ps582_e_Scalar camera5_x577,
    qcm_ps582_e_Word class600,
    qcm_ps582_e_Gate same_source_scope) {
    qcm_ps582_frame_BaseClass r = (qcm_ps582_frame_BaseClass)0;
    r.issues = profile.issues | qcm_ps582_e_gate(same_source_scope)
        | qcm_ps582_frame_scalar_issues(irradz_x83) | qcm_ps582_frame_scalar_issues(camera5_x577)
        | qcm_ps582_e_gate(class600.gate);
    if ((profile.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((class600.value > 1u)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    bool v219 = irradz_x83.value <= asfloat(0x80000000u);
    bool v578 = camera5_x577.value != 0.0;
    uint v579 = select(v578, 64u, 0u);
    uint v580 = v579 | 256u;
    uint v581 = select(v219, v580, v579);
    uint v601 = class600.value;
    uint v627 = v601 | v581;
    r.class627 = v627; r.computed = 1u; return r;
}
qcm_ps582_frame_Class qcm_ps582_frame_class_finish(qcm_ps582_frame_ClassPlan plan,
    qcm_ps582_e_Scalar t66_r3632,
    qcm_ps582_e_Gate same_ms_read_scope) {
    qcm_ps582_frame_Class r = (qcm_ps582_frame_Class)0;
    r.issues = plan.issues;
    if ((plan.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    r.frame_word3623 = plan.frame_word3623;
    r.class3648 = plan.class627;
    if ((plan.sample_required == 0u)) { r.computed = 1u; return r; }
    r.issues = qcm_ps582_frame_scalar_issues(t66_r3632) | qcm_ps582_e_gate(same_ms_read_scope);
    if ((r.issues != 0u)) { return r; }
    precise float v3633 = t66_r3632.value * 255.0;
    if ((!qcm_ps582_e_finite(v3633))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    if ((v3633 < 0.0 || v3633 >= 4294967296.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    uint v3634 = uint(v3633);
    uint v3635 = v3634 & 7u;
    uint v3636 = v3635 << 2u; // [0,7] proves original nuw/nsw shift.
    uint v3637 = v3636 | plan.class627;
    uint v3638 = v3634 & 5u;
    bool v3639 = v3638 == 1u;
    bool v3640 = v3635 == 5u;
    bool v3641 = v3639 || v3640;
    uint v3642 = select(v3641, 2u, 0u);
    uint v3643 = v3637 | v3642;
    uint v3644 = v3634 & 3u;
    bool v3645 = v3644 == 1u;
    precise float v3646 = select(v3645, 1.0, 0.0);
    r.class3648 = v3643; r.coverage3649 = v3646; r.type3650 = v3635;
    r.computed = 1u; return r;
}

qcm_ps582_frame_FieldPlan qcm_ps582_frame_field_plan(qcm_ps582_frame_Class class_state,
    // Independent cb2[6] reload3654, not later reload3732.
    qcm_ps582_e_Vec2 camera6_xy3655, qcm_ps582_e_Vec2 relative274_276,
    qcm_ps582_e_Vec3 scene484_xyz,
    qcm_ps582_e_Gate same_source_scope) {
    qcm_ps582_frame_FieldPlan r = (qcm_ps582_frame_FieldPlan)0;
    r.issues = class_state.issues;
    if ((class_state.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    r.coverage3649 = class_state.coverage3649; r.type3650 = class_state.type3650;
    uint v3651 = class_state.frame_word3623 & 237632u;
    bool v3652 = v3651 == 0u;
    if ((v3652)) { r.computed = 1u; return r; }
    r.field_executed = 1u;
    r.issues = qcm_ps582_e_gate(same_source_scope) | qcm_ps582_frame_vec2_issues(camera6_xy3655)
        | qcm_ps582_frame_vec2_issues(relative274_276) | qcm_ps582_frame_vec3_issues(scene484_xyz);
    if ((r.issues != 0u)) { return r; }
    precise float v3657 = camera6_xy3655.value.x + relative274_276.value.x;
    precise float v3658 = camera6_xy3655.value.y + relative274_276.value.y;
    precise float v3660 = scene484_xyz.value.z;
    precise float v3661 = v3657 * v3660;
    precise float v3662 = v3658 * v3660;
    precise float v3665 = v3661 + scene484_xyz.value.x;
    precise float v3666 = v3665 + -0.5;
    precise float v3667 = v3662 + scene484_xyz.value.y;
    precise float v3668 = v3667 + -0.5;
    precise float v3669 = abs(v3666);
    precise float v3670 = abs(v3668);
    if ((!qcm_ps582_e_finite2(float2(v3657, v3658))
        || !qcm_ps582_e_finite2(float2(v3661, v3662))
        || !qcm_ps582_e_finite2(float2(v3665, v3667))
        || !qcm_ps582_e_finite2(float2(v3666, v3668)))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    bool v3671 = v3669 < 0.5;
    bool v3672 = v3670 < 0.5;
    bool v3673 = v3671 && v3672;
    bool v3674 = class_state.type3650 != 4u;
    bool v3675 = v3674 && v3673;
    if ((v3675)) {
        precise float v3677 = clamp(v3665, 0.0, 1.0);
        precise float v3678 = clamp(v3667, 0.0, 1.0);
        r.uv3677 = float2(v3677, v3678); r.height_request = 1u;
    }
    r.computed = 1u; return r;
}
qcm_ps582_frame_Height qcm_ps582_frame_field_height(qcm_ps582_frame_FieldPlan plan,
    qcm_ps582_e_Scalar t67_r3680, qcm_ps582_e_Vec2 scene473_zw,
    qcm_ps582_e_Scalar scene196_z3689,
    qcm_ps582_e_Gate same_height_read_scope) {
    qcm_ps582_frame_Height r = (qcm_ps582_frame_Height)0;
    r.issues = plan.issues;
    if ((plan.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    r.field_executed = plan.field_executed; r.uv3677 = plan.uv3677;
    r.coverage3649 = plan.coverage3649; r.type3650 = plan.type3650;
    if ((plan.height_request == 0u)) { r.computed = 1u; return r; }
    r.issues = qcm_ps582_frame_scalar_issues(t67_r3680) | qcm_ps582_e_gate(same_height_read_scope);
    if ((r.issues != 0u)) { return r; }
    bool v3681 = t67_r3680.value > 0.0; // Original UGT coincides only on declared finite domain.
    if ((!v3681)) { r.computed = 1u; return r; }
    r.issues = qcm_ps582_frame_vec2_issues(scene473_zw) | qcm_ps582_frame_scalar_issues(scene196_z3689);
    if ((r.issues != 0u)) { return r; }
    precise float v3685 = scene473_zw.value.x * t67_r3680.value;
    precise float v3687 = v3685 + scene473_zw.value.y;
    precise float v3690 = v3687 - scene196_z3689.value;
    if ((!qcm_ps582_e_finite(v3685) || !qcm_ps582_e_finite(v3687) || !qcm_ps582_e_finite(v3690))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    r.height3690 = v3690; r.rgb_request = 1u; r.computed = 1u; return r;
}
qcm_ps582_frame_Rgb qcm_ps582_frame_field_rgb(qcm_ps582_frame_Height height_state,
    qcm_ps582_e_Vec3 t68_rgb3692, qcm_ps582_e_Vec3 t69_rgb3696,
    qcm_ps582_e_Gate same_rgb_read_scope) {
    qcm_ps582_frame_Rgb r = (qcm_ps582_frame_Rgb)0;
    r.issues = height_state.issues;
    if ((height_state.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    r.field_executed = height_state.field_executed;
    r.coverage3649 = height_state.coverage3649; r.type3650 = height_state.type3650;
    if ((height_state.rgb_request == 0u)) { r.computed = 1u; return r; }
    r.issues = qcm_ps582_frame_vec3_issues(t68_rgb3692) | qcm_ps582_frame_vec3_issues(t69_rgb3696)
        | qcm_ps582_e_gate(same_rgb_read_scope);
    if ((r.issues != 0u)) { return r; }
    precise float v3699 = t69_rgb3696.value.x + t68_rgb3692.value.x;
    precise float v3700 = t69_rgb3696.value.y + t68_rgb3692.value.y;
    precise float v3701 = t69_rgb3696.value.z + t68_rgb3692.value.z;
    if ((!qcm_ps582_e_finite3(float3(v3699, v3700, v3701)))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    r.rgb_executed = 1u; r.sum3699 = float3(v3699, v3700, v3701);
    r.height3690 = height_state.height3690; r.computed = 1u; return r;
}
qcm_ps582_frame_Rg qcm_ps582_frame_field_rg(qcm_ps582_frame_Rgb rgb_state,
    qcm_ps582_e_Gate same_conversion_scope) {
    qcm_ps582_frame_Rg r = (qcm_ps582_frame_Rg)0;
    r.issues = rgb_state.issues;
    if ((rgb_state.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    r.field_executed = rgb_state.field_executed; r.rgb_executed = rgb_state.rgb_executed;
    r.coverage3649 = rgb_state.coverage3649; r.type3650 = rgb_state.type3650;
    if ((rgb_state.rgb_executed == 0u)) { r.computed = 1u; return r; }
    // Source3702 R then3703 G; neither a supplied half word nor a numeric cast.
    qcm_ps582_half_Result half_r3702 = qcm_ps582_half_produce_word(asuint(rgb_state.sum3699.x),
        qcm_ps582_half_Context_make(3702u, same_conversion_scope));
    qcm_ps582_half_Result half_g3703 = qcm_ps582_half_produce_word(asuint(rgb_state.sum3699.y),
        qcm_ps582_half_Context_make(3703u, same_conversion_scope));
    r.issues = half_r3702.issues | half_g3703.issues;
    if ((r.issues != 0u)) { return r; }
    if ((half_r3702.computed != 1u || half_g3703.computed != 1u)) {
        r.issues = qcm_ps582_e_UPSTREAM; return r;
    }
    uint v3702 = half_r3702.result_word;
    uint v3703 = half_g3703.result_word;
    uint v3704 = v3703 << 16u;
    uint v3705 = v3704 | v3702;
    bool v3706 = rgb_state.height3690 > -65280.0;
    r.packed_rg3705 = v3705; r.height_conversion_required = select(v3706, 1u, 0u);
    r.height3690 = rgb_state.height3690; r.blue3701 = rgb_state.sum3699.z;
    r.computed = 1u; return r;
}
qcm_ps582_frame_Field qcm_ps582_frame_field_finish(qcm_ps582_frame_Rg rg_state,
    // Produced height3708 precedes unconditional produced blue3711.
    qcm_ps582_e_Scalar relative278,
    qcm_ps582_e_Gate same_conversion_scope) {
    qcm_ps582_frame_Field r = (qcm_ps582_frame_Field)0;
    r.issues = rg_state.issues;
    if ((rg_state.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    r.field_executed = rg_state.field_executed;
    // Actual3647 predecessor phi3730=0/3731=64504, coverage=3649.
    r.packed_bh3731 = 64504u;
    r.coverage3729 = rg_state.coverage3649;
    if ((rg_state.field_executed == 0u)) { r.computed = 1u; return r; }
    uint v3716 = 0u;
    uint v3717 = 64504u;
    precise float v3724 = 1.0;
    bool v3715 = rg_state.rgb_executed == 0u;
    if ((!v3715)) {
        r.issues = qcm_ps582_e_gate(same_conversion_scope);
        if ((r.issues != 0u)) { return r; }
        uint v3710 = 64504u;
        if ((rg_state.height_conversion_required != 0u)) {
            qcm_ps582_half_Result half_height3708 = qcm_ps582_half_produce_word(asuint(rg_state.height3690),
                qcm_ps582_half_Context_make(3708u, same_conversion_scope));
            r.issues = half_height3708.issues;
            if ((r.issues != 0u)) { return r; }
            if ((half_height3708.computed != 1u)) { r.issues = qcm_ps582_e_UPSTREAM; return r; }
            uint v3708 = half_height3708.result_word;
            v3710 = v3708;
        }
        qcm_ps582_half_Result half_blue3711 = qcm_ps582_half_produce_word(asuint(rg_state.blue3701),
            qcm_ps582_half_Context_make(3711u, same_conversion_scope));
        r.issues = half_blue3711.issues;
        if ((r.issues != 0u)) { return r; }
        if ((half_blue3711.computed != 1u)) { r.issues = qcm_ps582_e_UPSTREAM; return r; }
        uint v3711 = half_blue3711.result_word;
        uint v3712 = v3711 << 16u;
        uint v3713 = v3712 | v3710;
        v3716 = rg_state.packed_rg3705;
        v3717 = v3713;
        uint v3719 = v3717 & 65535u;
        // Narrow normal/signed-zero half domain; no subnormal/native FTZ claim.
        precise float v3720 = qcm_ps582_e_half2(v3719).x;
        r.issues = qcm_ps582_frame_scalar_issues(relative278);
        if ((r.issues != 0u)) { return r; }
        precise float v3721 = v3720 - relative278.value;
        if ((!qcm_ps582_e_finite(v3720) || !qcm_ps582_e_finite(v3721))) {
            r.issues = qcm_ps582_e_NONFINITE; return r;
        }
        precise float v3722 = clamp(v3721, 0.0, 1.0);
        v3724 = v3722;
    }
    precise float v3725 = v3724 * rg_state.coverage3649;
    bool v3726 = rg_state.type3650 == 3u;
    precise float v3727 = select(v3726, 1.0, v3725);
    if ((!qcm_ps582_e_finite(v3725))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    r.invalid3715 = select(v3715, 1u, 0u);
    r.coverage3729 = v3727; r.packed_rg3730 = v3716; r.packed_bh3731 = v3717;
    r.computed = 1u; return r;
}

// Mandatory3732..3750. Callers acquire all ten original coarse derivatives in
// order before ANY varying-failure/discard, including descriptor630/no-rain paths.
// This pure leaf consumes them; it does not claim to generate a valid shader quad.
qcm_ps582_frame_Derivatives qcm_ps582_frame_derivatives(qcm_ps582_e_Profile profile,
    qcm_ps582_e_Vec3 camera6_xyz3733, qcm_ps582_e_Vec3 relative274_276_278,
    qcm_ps582_frame_Quad q,
    qcm_ps582_e_Gate same_source_scope) {
    qcm_ps582_frame_Derivatives r = (qcm_ps582_frame_Derivatives)0;
    r.issues = profile.issues | qcm_ps582_e_gate(same_source_scope)
        | qcm_ps582_frame_vec3_issues(camera6_xyz3733) | qcm_ps582_frame_vec3_issues(relative274_276_278);
    if ((profile.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    precise float v3736 = camera6_xyz3733.value.x + relative274_276_278.value.x;
    precise float v3737 = camera6_xyz3733.value.y + relative274_276_278.value.y;
    precise float v3738 = camera6_xyz3733.value.z + relative274_276_278.value.z;
    if ((!qcm_ps582_e_finite3(float3(v3736, v3737, v3738)))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    r.issues = qcm_ps582_e_gate(q.full_quad_scope)
        | qcm_ps582_frame_vec3_issues(q.object_dx3739) | qcm_ps582_frame_vec3_issues(q.object_dy3742)
        | qcm_ps582_frame_vec2_issues(q.uv_dy3745) | qcm_ps582_frame_vec2_issues(q.uv_dx3747);
    if ((r.issues != 0u)) { return r; }
    precise float v3749 = min(q.uv_dx3747.value.x, q.uv_dy3745.value.x);
    precise float v3750 = min(q.uv_dx3747.value.y, q.uv_dy3745.value.y);
    r.global_position3736 = float3(v3736, v3737, v3738);
    r.object_dx3739 = q.object_dx3739.value; r.object_dy3742 = q.object_dy3742.value;
    r.uv_dy3745 = q.uv_dy3745.value; r.uv_dx3747 = q.uv_dx3747.value;
    r.uv_min3749 = float2(v3749, v3750); r.computed = 1u; return r;
}
