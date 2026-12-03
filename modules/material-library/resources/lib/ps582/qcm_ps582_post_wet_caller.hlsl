// Own PS582 bounded post-prefix sentinel/non-rain caller composition.
// requires: qcm_ps582_own_emission, qcm_ps582_initial_carry, qcm_ps582_wet_caller, qcm_ps582_post_wet_frame, qcm_ps582_post_wet_material
// Source-observable finite preview. Not native VS/quad, global/rain, filtering or lighting.
// Each sealed223/215 helper is invoked once along its reached path. No samples,
// derivatives, bind declarations or fabricated success packets in this pure library.
// Runtime snapshots are explicitly authored origin1; successful upstream packets
// retain their real issues/computed fields. Failed values are not consumable.
uint qcm_ps582_pw_authored(qcm_ps582_e_Gate g) {
    uint i = qcm_ps582_e_gate(g);
    if ((g.origin != 1u)) { return i | qcm_ps582_e_ORIGIN; }
    return i;
}

struct qcm_ps582_pw_Upstream {
    qcm_ps582_e_Profile profile;
    qcm_ps582_e_Screen screen;
    qcm_ps582_e_BoolResult class600;
    qcm_ps582_ic_Carry initial_carry;
    qcm_ps582_ic_Frame frame_finish;
    qcm_ps582_wc_Final final_fields;
    qcm_ps582_wc_Response response;
    // Same own key/PS/instance/fragment and authored geometry coordinate system.
    // This scope cannot turn an unsuccessful helper into a source result.
    qcm_ps582_e_Gate same_source_scope;
};
qcm_ps582_pw_Upstream qcm_ps582_pw_Upstream_make(qcm_ps582_e_Profile profile, qcm_ps582_e_Screen screen, qcm_ps582_e_BoolResult class600, qcm_ps582_ic_Carry initial_carry, qcm_ps582_ic_Frame frame_finish, qcm_ps582_wc_Final final_fields, qcm_ps582_wc_Response response, qcm_ps582_e_Gate same_source_scope) { qcm_ps582_pw_Upstream result_struct = {profile, screen, class600, initial_carry, frame_finish, final_fields, response, same_source_scope}; return result_struct; }
struct qcm_ps582_pw_SourceCuts {
    qcm_ps582_e_Word pipeline100;
    qcm_ps582_e_Word pipeline102;
    qcm_ps582_e_Word selected_t24_lane;
    // Exact expected byte address/lane of this authored t24 snapshot.
    uint2 selected_t24_meta;
    qcm_ps582_e_Gate t24_read_scope;
    qcm_ps582_e_Vec2 camera8_zw;
    qcm_ps582_e_Vec3 scene134;
    qcm_ps582_e_Vec3 scene135;
    qcm_ps582_e_Vec3 scene136;
    qcm_ps582_e_Scalar svposition_w105;
    qcm_ps582_frame_Words2 reload3576_xy;
    qcm_ps582_e_Word scene24_x3607;
    qcm_ps582_e_Scalar irradz_x83;
    qcm_ps582_e_Scalar camera5_x577;
    // BYTE t94,space1 word0. Not material R94 and not t65/U32.
    qcm_ps582_e_Word frame_word3623;
    qcm_ps582_e_Word sample106;
    // Two independently qualified original cb2[6] loads; do not alias by default.
    qcm_ps582_e_Vec2 camera6_xy3655;
    qcm_ps582_e_Vec3 camera6_xyz3733;
    qcm_ps582_e_Vec3 scene484_xyz;
    // Authored OBJECT_NORMAL64..66, not Surface.raw_world_normal.
    qcm_ps582_e_Vec3 object_normal64_66;
    qcm_ps582_e_Scalar front_sign203;
    qcm_ps582_e_Vec3 object_position67_69;
    qcm_ps582_e_Gate same_source_scope;
};
qcm_ps582_pw_SourceCuts qcm_ps582_pw_SourceCuts_make(qcm_ps582_e_Word pipeline100, qcm_ps582_e_Word pipeline102, qcm_ps582_e_Word selected_t24_lane, uint2 selected_t24_meta, qcm_ps582_e_Gate t24_read_scope, qcm_ps582_e_Vec2 camera8_zw, qcm_ps582_e_Vec3 scene134, qcm_ps582_e_Vec3 scene135, qcm_ps582_e_Vec3 scene136, qcm_ps582_e_Scalar svposition_w105, qcm_ps582_frame_Words2 reload3576_xy, qcm_ps582_e_Word scene24_x3607, qcm_ps582_e_Scalar irradz_x83, qcm_ps582_e_Scalar camera5_x577, qcm_ps582_e_Word frame_word3623, qcm_ps582_e_Word sample106, qcm_ps582_e_Vec2 camera6_xy3655, qcm_ps582_e_Vec3 camera6_xyz3733, qcm_ps582_e_Vec3 scene484_xyz, qcm_ps582_e_Vec3 object_normal64_66, qcm_ps582_e_Scalar front_sign203, qcm_ps582_e_Vec3 object_position67_69, qcm_ps582_e_Gate same_source_scope) { qcm_ps582_pw_SourceCuts result_struct = {pipeline100, pipeline102, selected_t24_lane, selected_t24_meta, t24_read_scope, camera8_zw, scene134, scene135, scene136, svposition_w105, reload3576_xy, scene24_x3607, irradz_x83, camera5_x577, frame_word3623, sample106, camera6_xy3655, camera6_xyz3733, scene484_xyz, object_normal64_66, front_sign203, object_position67_69, same_source_scope}; return result_struct; }
struct qcm_ps582_pw_Result {
    uint issues; uint computed;
    qcm_ps582_frame_Selected selected;
    qcm_ps582_frame_Position position;
    qcm_ps582_frame_Prefix prefix;
    qcm_ps582_frame_Class class_state;
    qcm_ps582_frame_Field field;
    qcm_ps582_frame_Derivatives derivatives;
    qcm_ps582_post_Result material;
    // Remaining no-global phis retained for a future real rain/global consumer.
    float scalar4848; float scalar4849; float scalar4850;
    float3 object_position4851; float3 object_normal4854;
    float4 literals4857_4860;
    float3 unchanged_emission3537;
};

struct qcm_ps582_pw_Begin {
    uint issues; uint computed;
    qcm_ps582_frame_Selected selected;
    qcm_ps582_frame_Position position;
    qcm_ps582_frame_Prefix prefix;
    qcm_ps582_frame_ClassPlan class_plan;
};

qcm_ps582_pw_Begin qcm_ps582_pw_begin(qcm_ps582_pw_Upstream u,
    qcm_ps582_pw_SourceCuts x) {
    qcm_ps582_pw_Begin r = (qcm_ps582_pw_Begin)0;
    r.issues = u.profile.issues | u.screen.issues | u.class600.issues
        | u.initial_carry.issues | u.frame_finish.issues | u.final_fields.issues
        | u.response.issues | qcm_ps582_pw_authored(u.same_source_scope)
        | qcm_ps582_pw_authored(x.same_source_scope);
    if ((u.profile.computed != 1u || u.screen.computed != 1u
        || u.class600.computed != 1u || u.initial_carry.computed != 1u
        || u.frame_finish.computed != 1u || u.final_fields.computed != 1u
        || u.response.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    qcm_ps582_e_Gate g = u.same_source_scope;
    qcm_ps582_e_Vec2 scaled = qcm_ps582_e_Vec2_make(u.screen.scaled_xy, g);
    qcm_ps582_e_Word c600 = qcm_ps582_e_Word_make(u.class600.enabled, g);
    r.issues = qcm_ps582_pw_authored(x.pipeline100.gate)
        | qcm_ps582_pw_authored(x.pipeline102.gate)
        | qcm_ps582_pw_authored(x.selected_t24_lane.gate)
        | qcm_ps582_pw_authored(x.t24_read_scope)
        | qcm_ps582_pw_authored(x.camera8_zw.gate)
        | qcm_ps582_pw_authored(x.scene134.gate) | qcm_ps582_pw_authored(x.scene135.gate)
        | qcm_ps582_pw_authored(x.scene136.gate) | qcm_ps582_pw_authored(x.svposition_w105.gate);
    if ((r.issues != 0u)) { return r; }
    // Earlier own source plans. Other early pipeline loads remain outside this
    // projection; neither selected154 nor the material file supplies phi155.
    qcm_ps582_frame_Selection selection_plan = qcm_ps582_frame_selection_plan(u.profile,
        x.pipeline100, x.pipeline102, x.same_source_scope);
    r.issues = selection_plan.issues;
    if ((selection_plan.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((x.selected_t24_meta.x != selection_plan.t24_byte_offset
        || x.selected_t24_meta.y != selection_plan.t24_lane)) {
        r.issues = qcm_ps582_e_UNQUALIFIED; return r;
    }
    r.selected = qcm_ps582_frame_selection_finish(selection_plan,
        x.selected_t24_lane, x.t24_read_scope);
    r.position = qcm_ps582_frame_relative_position(u.profile, scaled,
        x.camera8_zw, x.scene134, x.scene135, x.scene136,
        x.svposition_w105, x.same_source_scope);
    r.issues = r.selected.issues | r.position.issues;
    if ((r.selected.computed != 1u || r.position.computed != 1u)) {
        r.issues = r.issues | qcm_ps582_e_UPSTREAM;
    }
    if ((r.issues != 0u)) { return r; }
    r.issues = qcm_ps582_pw_authored(x.reload3576_xy.gate)
        | qcm_ps582_pw_authored(x.scene24_x3607.gate)
        | qcm_ps582_pw_authored(x.irradz_x83.gate) | qcm_ps582_pw_authored(x.camera5_x577.gate)
        | qcm_ps582_pw_authored(x.frame_word3623.gate);
    if ((r.issues != 0u)) { return r; }
    // Actual current218 producer packets, not editable substitutes for these SSA.
    r.prefix = qcm_ps582_frame_prefix(u.profile,
        qcm_ps582_e_Vec3_make(u.response.cd3563, g),
        qcm_ps582_e_Vec3_make(u.final_fields.mfp3540, g),
        qcm_ps582_e_Scalar_make(u.final_fields.colour3534.x, g),
        qcm_ps582_e_Scalar_make(u.frame_finish.sample2467, g),
        x.reload3576_xy, c600, x.scene24_x3607, x.same_source_scope);
    qcm_ps582_frame_BaseClass base_class = qcm_ps582_frame_base_class(u.profile,
        x.irradz_x83, x.camera5_x577, c600, x.same_source_scope);
    r.issues = r.prefix.issues | base_class.issues;
    if ((r.prefix.computed != 1u || base_class.computed != 1u)) {
        r.issues = r.issues | qcm_ps582_e_UPSTREAM;
    }
    if ((r.issues != 0u)) { return r; }
    r.class_plan = qcm_ps582_frame_class_plan(u.profile, x.frame_word3623,
        qcm_ps582_e_Word_make(base_class.class627, g), scaled, x.sample106,
        x.same_source_scope);
    r.issues = r.class_plan.issues;
    if ((r.class_plan.sample_required != 0u)) {
        r.issues = r.issues | qcm_ps582_pw_authored(x.sample106.gate);
    }
    if ((r.class_plan.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    r.computed = 1u;
    return r;
}

// Between begin and complete, use each unchanged223 function ONCE as documented:
// class_finish -> field_plan -> field_height -> field_rgb -> field_rg -> field_finish
// -> derivatives. Acquire each requested sample/conversion at its plan's boundary.
// Do not run begin twice to recover coordinates and do not prefill result.computed.
// The skeleton does not implement any of those runtime resource producers.
qcm_ps582_pw_Result qcm_ps582_pw_complete(qcm_ps582_pw_Upstream u,
    qcm_ps582_pw_SourceCuts x, qcm_ps582_pw_Begin b,
    qcm_ps582_frame_Class class_state, qcm_ps582_frame_Field field,
    qcm_ps582_frame_Derivatives derivatives) {
    qcm_ps582_pw_Result r = (qcm_ps582_pw_Result)0;
    r.issues = u.profile.issues | u.final_fields.issues | u.response.issues
        | u.initial_carry.issues | b.issues | class_state.issues | field.issues
        | derivatives.issues | qcm_ps582_pw_authored(u.same_source_scope)
        | qcm_ps582_pw_authored(x.same_source_scope);
    if ((u.profile.computed != 1u || u.final_fields.computed != 1u
        || u.response.computed != 1u || u.initial_carry.computed != 1u
        || b.computed != 1u || class_state.computed != 1u
        || field.computed != 1u || derivatives.computed != 1u)) {
        r.issues = r.issues | qcm_ps582_e_UPSTREAM;
    }
    if ((r.issues != 0u)) { return r; }
    qcm_ps582_e_Gate g = u.same_source_scope;
    r.selected = b.selected; r.position = b.position; r.prefix = b.prefix;
    r.class_state = class_state; r.field = field; r.derivatives = derivatives;
    // Source global gate is AFTER the complete frame/quad prelude.
    if ((r.selected.no_descriptor630 != 1u)) {
        r.issues = qcm_ps582_e_UNSUPPORTED; return r;
    }
    r.scalar4848 = u.final_fields.scalar3550;
    r.scalar4849 = u.initial_carry.scalar2433;
    r.scalar4850 = u.initial_carry.scalar2434;
    r.issues = qcm_ps582_pw_authored(x.object_position67_69.gate)
        | qcm_ps582_pw_authored(x.object_normal64_66.gate)
        | qcm_ps582_pw_authored(x.front_sign203.gate)
        | qcm_ps582_frame_vec3_issues(x.object_position67_69)
        | qcm_ps582_frame_vec3_issues(x.object_normal64_66)
        | qcm_ps582_frame_scalar_issues(x.front_sign203);
    if ((r.issues != 0u)) { return r; }
    if ((x.front_sign203.value != 1.0 && x.front_sign203.value != -1.0)) {
        r.issues = qcm_ps582_e_DOMAIN; return r;
    }
    r.object_position4851 = x.object_position67_69.value;
    precise float v279 = x.object_normal64_66.value.x * x.front_sign203.value;
    precise float v280 = x.object_normal64_66.value.y * x.front_sign203.value;
    precise float v281 = x.object_normal64_66.value.z * x.front_sign203.value;
    r.object_normal4854 = float3(v279, v280, v281);
    if ((!qcm_ps582_e_finite3(r.object_normal4854)
        || !qcm_ps582_e_finite(r.scalar4848) || !qcm_ps582_e_finite(r.scalar4849)
        || !qcm_ps582_e_finite(r.scalar4850))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    // Genuine no-global predecessor literals, not frame/rain input defaults.
    r.literals4857_4860 = ((float4)(0.0));
    // selected165=65535 does NOT imply rain is inactive. Use actual field3729.
    if ((r.field.coverage3729 != 0.0)) {
        r.issues = qcm_ps582_e_UNSUPPORTED; return r;
    }
    qcm_ps582_post_Phi phi = qcm_ps582_post_Phi_make(
        qcm_ps582_e_Vec3_make(u.response.f0_3572, g),
        qcm_ps582_e_Vec3_make(r.prefix.cd3615, g),
        qcm_ps582_e_Vec3_make(r.prefix.side3619, g),
        qcm_ps582_e_Vec3_make(u.final_fields.normal3531, g),
        qcm_ps582_e_Scalar_make(u.response.g3575, g),
        qcm_ps582_e_Scalar_make(u.final_fields.ao3546, g),
        qcm_ps582_e_Scalar_make(u.final_fields.values3547.z, g),
        qcm_ps582_e_Scalar_make(u.final_fields.values3547.x, g),
        qcm_ps582_e_Scalar_make(u.final_fields.values3547.y, g),
        qcm_ps582_e_Scalar_make(r.field.coverage3729, g), g);
    // Deliberately unprovided failed packet. Exact reach==0 selects the original
    // non-rain predecessor before any Rain fields are consumed by sealed215.
    qcm_ps582_post_Rain unconsumed_rain = (qcm_ps582_post_Rain)0;
    r.material = qcm_ps582_post_material(u.profile, phi, unconsumed_rain);
    r.issues = r.material.issues;
    if ((r.material.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    r.unchanged_emission3537 = u.final_fields.emission3537;
    r.computed = 1u;
    return r;
}

// Executable pure composition. Unsupported producer requests stop exactly where
// the absent resource is required; no arbitrary sample or half result is supplied.
qcm_ps582_pw_Result qcm_ps582_pw_evaluate(qcm_ps582_pw_Upstream u, qcm_ps582_pw_SourceCuts x,
    qcm_ps582_frame_Quad quad) {
    qcm_ps582_pw_Result r = (qcm_ps582_pw_Result)0;
    qcm_ps582_pw_Begin b = qcm_ps582_pw_begin(u, x);
    r.issues = b.issues;
    if ((b.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    if ((b.class_plan.sample_required != 0u)) {
        r.issues = qcm_ps582_e_UNSUPPORTED; return r; // Original t66 MS request3631.
    }
    qcm_ps582_e_Scalar absent_scalar = (qcm_ps582_e_Scalar)0;
    qcm_ps582_e_Vec2 absent_vec2 = (qcm_ps582_e_Vec2)0;
    qcm_ps582_e_Vec3 absent_vec3 = (qcm_ps582_e_Vec3)0;
    qcm_ps582_e_Word absent_word = (qcm_ps582_e_Word)0;
    qcm_ps582_e_Gate absent_gate = (qcm_ps582_e_Gate)0;
    qcm_ps582_frame_Class class_state = qcm_ps582_frame_class_finish(b.class_plan, absent_scalar, absent_gate);
    if ((class_state.computed != 1u || class_state.issues != 0u)) {
        r.issues = class_state.issues | qcm_ps582_e_UPSTREAM; return r;
    }
    // These endpoints are branch-only: no extra qualification in an inactive field.
    if (((class_state.frame_word3623 & 237632u) != 0u)) {
        r.issues = qcm_ps582_pw_authored(x.camera6_xy3655.gate)
            | qcm_ps582_pw_authored(x.scene484_xyz.gate);
        if ((r.issues != 0u)) { return r; }
    }
    qcm_ps582_e_Gate g = u.same_source_scope;
    qcm_ps582_frame_FieldPlan field_plan = qcm_ps582_frame_field_plan(class_state, x.camera6_xy3655,
        qcm_ps582_e_Vec2_make(b.position.relative274_276_278.xy, g), x.scene484_xyz,
        x.same_source_scope);
    if ((field_plan.computed != 1u || field_plan.issues != 0u)) {
        r.issues = field_plan.issues | qcm_ps582_e_UPSTREAM; return r;
    }
    if ((field_plan.height_request != 0u)) {
        r.issues = qcm_ps582_e_UNSUPPORTED; return r; // Original t67 Array sample3679.
    }
    // Original branch dominance proves these missing packets are never consumed.
    // A field-executed/outside path still executes field_finish coverage multiplication.
    qcm_ps582_frame_Height height = qcm_ps582_frame_field_height(field_plan, absent_scalar,
        absent_vec2, absent_scalar, absent_gate);
    qcm_ps582_frame_Rgb rgb = qcm_ps582_frame_field_rgb(height, absent_vec3, absent_vec3, absent_gate);
    qcm_ps582_frame_Rg rg = qcm_ps582_frame_field_rg(rgb, absent_gate);
    qcm_ps582_frame_Field field = qcm_ps582_frame_field_finish(rg,
        qcm_ps582_e_Scalar_make(b.position.relative274_276_278.z, g), absent_gate);
    r.issues = height.issues | rgb.issues | rg.issues | field.issues;
    if ((height.computed != 1u || rgb.computed != 1u || rg.computed != 1u || field.computed != 1u)) {
        r.issues = r.issues | qcm_ps582_e_UPSTREAM;
    }
    if ((r.issues != 0u)) { return r; }
    r.issues = qcm_ps582_pw_authored(x.camera6_xyz3733.gate)
        | qcm_ps582_pw_authored(quad.full_quad_scope)
        | qcm_ps582_pw_authored(quad.object_dx3739.gate)
        | qcm_ps582_pw_authored(quad.object_dy3742.gate)
        | qcm_ps582_pw_authored(quad.uv_dy3745.gate)
        | qcm_ps582_pw_authored(quad.uv_dx3747.gate);
    if ((r.issues != 0u)) { return r; }
    qcm_ps582_frame_Derivatives derivatives = qcm_ps582_frame_derivatives(u.profile, x.camera6_xyz3733,
        qcm_ps582_e_Vec3_make(b.position.relative274_276_278, g), quad, x.same_source_scope);
    // complete checks selected165 only AFTER the whole supported mandatory frame,
    // then uses real field.coverage3729, not a file flag, to reject an active rain path.
    return qcm_ps582_pw_complete(u, x, b, class_state, field, derivatives);
}
