// Material-local preparation for the evidenced f586 single-layer LOD0 branch.
// PS DXBC: f586a61011d8aaf14f882caaf8cf9cec6dbd96d5080f800984cc209e3a4e70cc.
// Material: 57f412a04be7ed51; techset: 7c5b347b60d04806.
// These pure helpers declare no resources or shader entry points. They are not
// an active material route, a light/SSS implementation, or a recovered draw.
// The LOD0 suffix bounds the investigated input; it supplies no LOD behavior.
//
// All sample arguments are already sampled linear numerical values. The caller
// owns sampling, view formats, native instance/scene overlays and frame inputs;
// base material RGB does not establish the original instance RGB. Raw words
// below belong only to the FF25 provider. No frame value or physical unit is
// inferred here. Inputs and intermediate arithmetic must be finite. Rsqrt
// arguments must be positive and finite; log2 arguments must be positive and
// finite. Portable exp2/half underflow behavior and invalid input domains have
// not been validated. No epsilon, repaired frame, clamp extension or fallback
// is supplied. Original fast DXIL and WGSL intrinsics do not by themselves
// establish identical device rounding, fusion or exceptional-value behavior.

struct qcm_skin_f586_lod0_NormalFrame {
    float3 signed_raw_geometric_normal;
    float3 signed_raw_tangent;
    float3 signed_raw_bitangent;
    float3 local_normal;
    float3 world_normal;
};
qcm_skin_f586_lod0_NormalFrame qcm_skin_f586_lod0_NormalFrame_make(float3 signed_raw_geometric_normal, float3 signed_raw_tangent, float3 signed_raw_bitangent, float3 local_normal, float3 world_normal) { qcm_skin_f586_lod0_NormalFrame result_struct = {signed_raw_geometric_normal, signed_raw_tangent, signed_raw_bitangent, local_normal, world_normal}; return result_struct; }

struct qcm_skin_f586_lod0_DiffuseF0 {
    float3 diffuse;
    float3 f0;
};
qcm_skin_f586_lod0_DiffuseF0 qcm_skin_f586_lod0_DiffuseF0_make(float3 diffuse, float3 f0) { qcm_skin_f586_lod0_DiffuseF0 result_struct = {diffuse, f0}; return result_struct; }

struct qcm_skin_f586_lod0_SideInputs {
    // Original expression units; their physical interpretation is unproven.
    float3 mean_free_path;
    float thickness;
};
qcm_skin_f586_lod0_SideInputs qcm_skin_f586_lod0_SideInputs_make(float3 mean_free_path, float thickness) { qcm_skin_f586_lod0_SideInputs result_struct = {mean_free_path, thickness}; return result_struct; }

// PS520-535 and PS3582-3620. raw_n/raw_t/raw_tw are the unnormalized
// interpolated VS frame, not a normalized or Gram-Schmidt preview frame.
// normal_xy is the completed local layer-loop XY, including any proven rows.
// r8_y is the original native word; bit12 flips T/B only on a backface.
// The observed record has bit12 clear. Do not reduce raw_tw to its sign.
qcm_skin_f586_lod0_NormalFrame qcm_skin_f586_lod0_normal_frame(float3 raw_n, float3 raw_t, float raw_tw, bool front_facing, uint r8_y, float2 normal_xy) {
    precise float front_sign = select(front_facing, 1.0, -1.0);
    precise float3 signed_n = raw_n * front_sign;

    precise float cross_x = raw_n.y * raw_t.z - raw_n.z * raw_t.y;
    precise float cross_y = raw_n.z * raw_t.x - raw_n.x * raw_t.z;
    precise float cross_z = raw_n.x * raw_t.y - raw_n.y * raw_t.x;
    precise float3 raw_b = float3(cross_x, cross_y, cross_z) * raw_tw;

    precise float xy_squared = dot(normal_xy, normal_xy);
    precise float z_correction = xy_squared * asfloat(0x3f19999au);
    precise float local_z = 1.0 - z_correction;
    precise float3 local_source = float3(normal_xy, local_z);
    precise float inv_local = rsqrt(dot(local_source, local_source));
    precise float3 local_n = float3(inv_local * normal_xy.x, inv_local * normal_xy.y, local_z * inv_local);

    bool flip_tangent = (front_sign < 0.0) && ((r8_y & 4096u) != 0u);
    precise float tangent_sign = select(flip_tangent, -1.0, 1.0);
    precise float3 signed_t = tangent_sign * raw_t;
    precise float3 signed_b = tangent_sign * raw_b;
    precise float3 normal_term = local_n.z * signed_n;
    precise float3 tangent_term = local_n.x * signed_t;
    precise float3 first = tangent_term + normal_term;
    precise float3 bitangent_term = local_n.y * signed_b;
    precise float3 world_source = first + bitangent_term;
    precise float inv_world = rsqrt(dot(world_source, world_source));
    precise float3 world_n = world_source * inv_world;

    return qcm_skin_f586_lod0_NormalFrame_make(
        signed_n, signed_t, signed_b, local_n, world_n);
}

// Shared native diffuse/F0 arithmetic node (PS4608-4628 / SSA3743-3758).
// Output projections keep their own origin/domain and response qualifications.
// Intermediate values are retained so a checked caller validates the exact
// arithmetic operands instead of deriving validity from clamped endpoints.
struct qcm_skin_DiffuseF0Node {
    float shifted_s;
    float rgb_weight;
    float scalar_f0;
    float remaining_weight;
    float3 diffuse_source;
    float3 rgb_f0;
    float3 f0_source;
    float3 diffuse;
    float3 f0;
};
qcm_skin_DiffuseF0Node qcm_skin_DiffuseF0Node_make(float shifted_s, float rgb_weight, float scalar_f0, float remaining_weight, float3 diffuse_source, float3 rgb_f0, float3 f0_source, float3 diffuse, float3 f0) { qcm_skin_DiffuseF0Node result_struct = {shifted_s, rgb_weight, scalar_f0, remaining_weight, diffuse_source, rgb_f0, f0_source, diffuse, f0}; return result_struct; }

qcm_skin_DiffuseF0Node qcm_skin_diffuse_f0_node(float3 material_rgb, float s) {
    precise float shifted_s = s + asfloat(0xbdcccccdu);
    precise float saturated_shift = clamp(shifted_s, 0.0, 1.0);
    precise float rgb_weight = saturated_shift * asfloat(0x3f8e38e4u);
    precise float scalar_f0 = min(s, asfloat(0x3dcccccdu));
    precise float remaining_weight = 1.0 - rgb_weight;
    precise float diffuse_weight = clamp(remaining_weight, 0.0, 1.0);
    precise float3 diffuse_source = diffuse_weight * material_rgb;
    precise float3 diffuse = clamp(diffuse_source, ((float3)(0.0)), ((float3)(1.0)));
    precise float3 rgb_f0 = rgb_weight * material_rgb;
    precise float3 f0_source = rgb_f0 + ((float3)(scalar_f0));
    precise float3 f0 = clamp(f0_source, ((float3)(0.0)), ((float3)(1.0)));
    return qcm_skin_DiffuseF0Node_make(shifted_s, rgb_weight, scalar_f0, remaining_weight,
        diffuse_source, rgb_f0, f0_source, diffuse, f0);
}

qcm_skin_f586_lod0_DiffuseF0 qcm_skin_f586_lod0_diffuse_f0(float3 material_rgb, float s) {
    qcm_skin_DiffuseF0Node node = qcm_skin_diffuse_f0_node(material_rgb, s);
    return qcm_skin_f586_lod0_DiffuseF0_make(node.diffuse, node.f0);
}

// PS2147-2152 and PS2643-2673. Only the evidenced side branch is supported:
// r85.x bits14/16/24 set, bits15/17/18 clear, and r8.x bit17 clear.
// side_sample is t78's already sampled linear numerical RGBA at layer UV;
// this signature does not prove the native SamplerState or descriptor view.
// r86_z and r87_z are raw native words, not normalized preview parameters.
// The selected half must be finite and within the caller-established portable
// conversion domain (the observed word yields the normal half value .796875).
// This helper intentionally provides no extra side-lobe or albedo reweight.
qcm_skin_f586_lod0_SideInputs qcm_skin_f586_lod0_side_14_16_24(float4 side_sample, uint r86_z, uint r87_z) {
    uint gain_byte = (r86_z >> 16u) & 255u;
    precise float gain = float(gain_byte) * asfloat(0x3c008081u);
    precise float3 mean_free_path = side_sample.rgb * gain;
    uint thickness_half_bits = (r87_z << 4u) & 32752u;
    precise float thickness_half = float2(f16tof32((thickness_half_bits) & 65535u), f16tof32((thickness_half_bits) >> 16u)).x;
    precise float thickness_source = side_sample.a * thickness_half;
    precise float thickness = max(thickness_source, asfloat(0x3b808081u));
    return qcm_skin_f586_lod0_SideInputs_make(mean_free_path, thickness);
}

// PS4663-4717, only r8.y bit22 clear. diffuse is PS3752-3754; MFP and
// thickness are the completed PS3786-3788/PS2582 inputs. The observed one-layer
// branch preserves the local side values; no native runtime values are defaulted.
// The RGB output is an opaque skin scattering/lighting input, not surface
// opacity, an IOR, a SceneComposite transmission or a completed SSS consumer.
// Keep the source max(MFP,2^-14) and two separate exp2 terms; do not substitute
// a generic Beer function. The caller owns exponent-domain/underflow validation.
float3 qcm_skin_f586_lod0_burley_bit22_clear(float3 diffuse, float3 mean_free_path, float thickness) {
    precise float3 a = diffuse + ((float3)(asfloat(0xbea8f5c3u)));
    precise float3 a2 = a * a;
    precise float3 a4 = a2 * a2;
    precise float3 a100 = a4 * 100.0;
    precise float3 shape = a100 + ((float3)(3.5));
    precise float3 denominator = max(mean_free_path, ((float3)(asfloat(0x38800000u))));
    precise float3 q = shape / denominator;
    precise float e0 = thickness * asfloat(0xbfb8aa3bu);
    precise float3 first = exp2(q * e0) * 0.25;
    precise float e1 = thickness * asfloat(0xbef6384fu);
    precise float3 second = exp2(q * e1) * 0.75;
    return second + first;
}

// PS4629 and PS4743. This is the ordinary .8 smoothness lane before any
// explicit runtime overlay. It is distinct from PS4744-4745's 1.46 lane and
// from the filtered roughness below; neither is silently substituted here.
float qcm_skin_f586_lod0_smoothness_08(float g) {
    precise float saturated_g = clamp(g, 0.0, 1.0);
    return saturated_g * asfloat(0x3f4ccccdu);
}

// PS520-523 and PS7584-7588. This normalized signed geometric N is the
// derivative operand, not the final material normal. A zero-length raw N is
// outside the contract. The caller takes coarse derivatives of this exact
// field under its fragment stage's valid derivative/uniformity conditions.
float3 qcm_skin_f586_lod0_geometric_normal(float3 raw_n, bool front_facing) {
    precise float front_sign = select(front_facing, 1.0, -1.0);
    precise float3 signed_n = raw_n * front_sign;
    precise float inv_geometric = rsqrt(dot(signed_n, signed_n));
    return inv_geometric * signed_n;
}

// PS6882-6884 and PS7589-7624. smoothness_lane is PS5684: use the .8 lane
// only when explicitly establishing the absence of native runtime overlays.
// geometric_n must come from the helper above. derivative_x/y are explicit
// coarse derivatives of that same field, not material-normal/UV derivatives.
// cb2_9_z is the original runtime derivative-scale input; no value is inferred.
// The original max(filtered4,0) is retained. A zero/negative/nonfinite log2
// input or nonpositive perturbed norm is outside the portable contract; there
// is no epsilon, filtered-normal substitute or numeric-domain extension.
float qcm_skin_f586_lod0_filtered_roughness(float smoothness_lane, float3 geometric_n, float3 derivative_x, float3 derivative_y, float cb2_9_z) {
    precise float r_source = 1.0 - smoothness_lane;
    precise float r = max(r_source, asfloat(0x3cf5c28fu));
    precise float alpha = r * r;
    precise float derivative_scale = cb2_9_z * asfloat(0x3eb504f3u);
    // The original SSA adds abs(DerivCoarseY) before abs(DerivCoarseX).
    precise float3 derivative_sum = abs(derivative_y) + abs(derivative_x);
    precise float3 derivative_offset = derivative_sum * derivative_scale;
    precise float3 perturbed_source = derivative_offset + geometric_n;
    precise float inv_perturbed = rsqrt(dot(perturbed_source, perturbed_source));
    precise float3 perturbed_n = float3(inv_perturbed * perturbed_source.x, perturbed_source.y * inv_perturbed, perturbed_source.z * inv_perturbed);
    precise float alignment = dot(perturbed_n, geometric_n);
    precise float delta = alignment + -1.0;
    precise float r4 = alpha * alpha;
    precise float correction = delta * asfloat(0x3c5e5bd8u);
    precise float filtered_source = r4 - correction;
    precise float filtered4 = max(filtered_source, 0.0);
    precise float filtered_log = log2(filtered4);
    precise float fourth_log = filtered_log * 0.25;
    return exp2(fourth_log);
}