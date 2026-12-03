// requires: qcm_eye_material
// Existing explicit programme calibration; current_direct does not import this library.
qcm_EyeBasis qcm_eye_basis(Surface s) {
    precise float3 d0 = s.model_position - params.eye0_anchor;
    precise float3 d1 = s.model_position - params.eye1_anchor;
    bool second = dot(d1, d1) < dot(d0, d0);
    precise float scale = select(second, params.eye1_scale, params.eye0_scale);
    precise float3 e0 = select(second, params.eye1_axis_u, params.eye0_axis_u) * scale;
    precise float3 e1 = select(second, params.eye1_axis_v, params.eye0_axis_v) * scale;
    precise float3 e2 = select(second, params.eye1_axis_w, params.eye0_axis_w) * scale;
    precise float3 w0 = (mul(frame.model, float4(e0, 0.0))).xyz;
    precise float3 w1 = (mul(frame.model, float4(e1, 0.0))).xyz;
    precise float3 w2 = (mul(frame.model, float4(e2, 0.0))).xyz;
    // Uniform division by |E2| is native, not three independent unit axes.
    // Display normalization cancels in A/B/C; UV scale retains the original
    // model-space length rather than changing with the preview model bounds.
    precise float length_world = max(length(w2), 1e-6);
    return qcm_EyeBasis_make(w0 / length_world, w1 / length_world, w2 / length_world, max(length(e2), 1e-6),
        select(second, params.eye1_pupil_override, params.eye0_pupil_override));
}

qcm_EyeAttributes qcm_eye_evaluate_with_roughness(Surface s, float source_roughness) {
    return qcm_eye_evaluate_with_basis(s, source_roughness, qcm_eye_basis(s));
}

qcm_EyeAttributes qcm_eye_evaluate(Surface s) {
    precise float3 n = s.world_normal * select(s.front_facing, 1.0, -1.0);
    return qcm_eye_evaluate_with_roughness(s, qcm_eye_roughness(n, params.derivative_scale));
}
