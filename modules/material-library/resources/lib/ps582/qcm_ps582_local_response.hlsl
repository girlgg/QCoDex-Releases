// Own PS582 bounded RGB Cd/F0 response, original F4389--4409. These are
// sampled C/S carriers; no post-weather producer, lights or Target0/1 is recovered.
struct qcm_Ps582LocalResponse { float3 cd; float3 f0; uint computed; uint issues; };
bool qcm_ps582_lr_finite(float value) { return (asuint(value) & 0x7fffffffu) < 0x7f800000u; }
qcm_Ps582LocalResponse qcm_ps582_local_response(float3 c, float s, uint3 input_gate) {
    qcm_Ps582LocalResponse result = (qcm_Ps582LocalResponse)0;
    uint issues = 0u;
    if (input_gate.x != 1u) issues |= 1u;
    if (input_gate.y != 1u) issues |= 2u;
    if (input_gate.z != 1u) issues |= 8u;
    if (!qcm_ps582_lr_finite(c.x) || !qcm_ps582_lr_finite(c.y)
        || !qcm_ps582_lr_finite(c.z) || !qcm_ps582_lr_finite(s)) issues |= 4u;
    if (issues != 0u) { result.issues = issues; return result; }
    // Exact F32 literals and source operation order, independently per RGB lane.
    precise float v3554 = s + -0.10000000149011612;
    precise float v3555 = clamp(v3554, 0.0, 1.0);
    precise float v3556 = v3555 * 1.1111111640930176;
    precise float v3557 = min(s, 0.10000000149011612);
    precise float v3558 = 1.0 - v3556;
    precise float v3559 = clamp(v3558, 0.0, 1.0);
    precise float v3560 = v3559 * c.x;
    precise float v3561 = v3559 * c.y;
    precise float v3562 = v3559 * c.z;
    precise float v3563 = clamp(v3560, 0.0, 1.0);
    precise float v3564 = clamp(v3561, 0.0, 1.0);
    precise float v3565 = clamp(v3562, 0.0, 1.0);
    precise float v3566 = v3556 * c.x;
    precise float v3567 = v3556 * c.y;
    precise float v3568 = v3556 * c.z;
    precise float v3569 = v3566 + v3557;
    precise float v3570 = v3567 + v3557;
    precise float v3571 = v3568 + v3557;
    precise float v3572 = clamp(v3569, 0.0, 1.0);
    precise float v3573 = clamp(v3570, 0.0, 1.0);
    precise float v3574 = clamp(v3571, 0.0, 1.0);
    if (!qcm_ps582_lr_finite(v3566) || !qcm_ps582_lr_finite(v3567)
        || !qcm_ps582_lr_finite(v3568) || !qcm_ps582_lr_finite(v3569)
        || !qcm_ps582_lr_finite(v3570) || !qcm_ps582_lr_finite(v3571)) {
        result.issues = 4u; return result;
    }
    result.cd = float3(v3563, v3564, v3565); result.f0 = float3(v3572, v3573, v3574);
    result.computed = 1u; return result;
}
