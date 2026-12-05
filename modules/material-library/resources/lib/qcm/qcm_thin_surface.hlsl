// requires: qcm_vbt
// Native PS7af single-layer surface math; namespace qcm_. No GPU resources.
// The provider owns shader/game/build identity and current binding storage.
// C71@364/N72@368/Tx77@388/Side78@392 use layer UV; gate81@396 uses primary UV.
// Native typed metadata: C/Tx/Side/gate sRGB RGB, N linear UNORM; alpha unchanged.
// Original implicit-LOD dynamic s9(C/N), s11(Tx/Side/gate) are caller inputs.
// No SamplerState/live descriptor, scene override or missing sample is fabricated.

struct qcm_ThinSurfaceSupport {
    bool supported;
    uint reasons;
};

struct qcm_ThinSurfaceSamples {
    float4 color;
    float4 normal;
    float3 transmission;
    float4 side;
    float gate;
};
qcm_ThinSurfaceSamples qcm_ThinSurfaceSamples_make(float4 color, float4 normal, float3 transmission, float4 side, float gate) { qcm_ThinSurfaceSamples result_struct = {color, normal, transmission, side, gate}; return result_struct; }

struct qcm_ThinSurfaceAttributes {
    // Layer color before native instance RGB gain/decal/wetness replacements.
    float3 color;
    float encoded_reflectance;
    float smoothness;
    float2 normal_xy;
    float3 world_normal;
    float micro_shadow;
    // Material transmission before view power and enabled scene replacements.
    float3 transmission;
    float layer_coverage;
    float3 emissive;
    float additional_lobe;
    float thin_film;
};

struct qcm_ThinSurfaceEvaluation {
    qcm_ThinSurfaceSupport support;
    qcm_ThinSurfaceAttributes attributes;
};

float qcm_thin_surface_half(uint code) {
    return float2(f16tof32((code & 65535u) & 65535u), f16tof32((code & 65535u) >> 16u)).x;
}

float3 qcm_thin_surface_packed3(uint word) {
    return float3(qcm_thin_surface_half((word << 4u) & 32752u), qcm_thin_surface_half((word >> 7u) & 32752u), qcm_thin_surface_half((word >> 22u) << 5u));
}

/** @brief 已证单层原发光值和输入状态；真实 caller 拥有 UV、条件采样和来源可用性。 */
struct qcm_LocalUnitEmission { float3 value; bool valid; };
/** @brief 只消费显式参数的有序发光核，不声明或读取任何纹理、programme 参数或宏。
 * @param[in] emission_sample 调用方仅在原 flags.bit9 启用时读取的原 R73 RGB。
 * @param[in] emission_resident 该实际采样的来源状态。
 * @note 调用方拥有 bit9 分支；未启用发光时不调用本核，也不读取发光图像。
 */
qcm_LocalUnitEmission qcm_local_unit_emission(uint flags, uint packed_rgb,
    float bit20_scale, float emission_scale, float3 emission_sample, bool uv_valid, bool emission_resident) {
    float3 emission = emission_sample * qcm_thin_surface_packed3(packed_rgb);
    if ((flags & 0x100000u) != 0u) { emission *= bit20_scale; }
    emission = min(emission * emission_scale, 32752.0);
    bool emission_valid = uv_valid && emission_resident
        && all(isfinite(emission_sample)) && all(isfinite(emission));
    qcm_LocalUnitEmission result = {emission, emission_valid};
    return result;
}

float3 qcm_thin_surface_rgb_bytes(uint word) {
    return float3(float(word & 255u), float((word >> 8u) & 255u), float((word >> 16u) & 255u));
}

// The provider validates the local UV operations. primary_uv and scene_time
// are explicit original/declared preview inputs. Decoded halves must be finite.
// Current scroll/spin are zero, so finite time does not affect the captured UV.
// Atlas, parallax, pretransform, secondary basis and runtime overrides rejected.
float2 qcm_thin_surface_uv(float2 primary_uv, uint4 r85, uint4 r89, float scene_time) {
    precise float3 tile_angle = qcm_thin_surface_packed3(r85.z);
    precise float2 centered_scale = float2(f16tof32((r89.w) & 65535u), f16tof32((r89.w) >> 16u));
    precise float2 offset = float2(f16tof32((r85.w) & 65535u), f16tof32((r85.w) >> 16u));
    precise float2 scroll = float2(f16tof32((r89.z) & 65535u), f16tof32((r89.z) >> 16u));
    precise float spin = qcm_thin_surface_half(r89.y >> 16u);
    precise float2 centered = (primary_uv - ((float2)(0.5))) * centered_scale;
    precise float2 shifted = centered + ((float2)(0.5));
    precise float2 scaled = shifted * tile_angle.xy;
    precise float2 scroll_time = scene_time * scroll;
    precise float2 animated_offset = frac(scroll_time) + offset;
    precise float spin_time = scene_time * spin;
    precise float spin_fraction = frac(spin_time);
    precise float spin_angle = spin_fraction * asfloat(0x40c90fdbu);
    precise float angle = spin_angle + tile_angle.z;
    precise float sin_angle = sin(angle);
    precise float cos_angle = cos(angle);
    precise float negative_sin = asfloat(0x80000000u) - sin_angle;
    precise float x_product = scaled.x * cos_angle;
    precise float y_product = scaled.x * sin_angle;
    precise float2 rotated = float2(mad(negative_sin, scaled.y, x_product), mad(cos_angle, scaled.y, y_product));
    precise float2 final_uv = animated_offset + rotated;
    if ((r85.y & (1u << 30u)) != 0u) {
        return clamp(final_uv, ((float2)(0.0)), ((float2)(1.0)));
    }
    return final_uv;
}

// Basic color branch with an explicit mask. The legacy two-argument entry selects1.
// No remap or native instance tint substitution is supplied.
// Keep subtract/add grouping rather than collapse to tint^2*color.
/** @brief 原 basic tint 数值核；mask 来自具体程序已核的真实采样或其关闭分支 literal1。 */
float3 qcm_thin_surface_color(float3 sampled_color, uint4 r88, float tint_mask) {
    precise float3 tint = qcm_thin_surface_rgb_bytes(r88.x) * asfloat(0x3b808081u);
    precise float3 squared = tint * tint;
    precise float3 delta = squared - ((float3)(1.0));
    precise float3 covered = tint_mask * delta;
    precise float3 gain = covered + ((float3)(1.0));
    return gain * sampled_color;
}

// 旧两参入口的展开运算原序保持；不改变既有调用方的数值域或来源权限。
float3 qcm_thin_surface_color(float3 sampled_color, uint4 r88) {
    return qcm_thin_surface_color(sampled_color,r88,1.0);
}

float qcm_thin_surface_encoded_s(float sampled_alpha, uint4 r86) {
    precise float gain = float(r86.x & 255u);
    precise float bias = float((r86.x >> 8u) & 255u);
    precise float product = sampled_alpha * gain;
    precise float shifted = product + bias;
    return shifted * asfloat(0x3b808080u);
}

// G source scaling differs by one reciprocal bit from tint/transmission bytes.
// Native final no-scene G saturation occurs after the loop, not in this source.
float qcm_thin_surface_smoothness_source(float sampled_red, uint4 r86) {
    precise float gain = float(r86.y & 255u);
    precise float bias = float((r86.y >> 8u) & 255u);
    precise float product = sampled_red * gain;
    precise float shifted = product + bias;
    return shifted * asfloat(0x3b808080u);
}

// Finite sampled GA in [0,1], raw byte strength. This returns normalized oct
// XY only; its oct Z is discarded before the native post-loop Z reconstruction.
float2 qcm_thin_surface_normal_xy(float2 sampled_ga, uint4 r86) {
    precise float strength = float((r86.y >> 16u) & 255u) * asfloat(0x3b808080u);
    precise float2 centered = sampled_ga - ((float2)(0.5));
    precise float2 scaled = centered * strength;
    precise float2 shifted = scaled + ((float2)(0.5));
    precise float2 doubled = shifted * 2.0;
    precise float2 decoded_ga = doubled - ((float2)(1.0));
    precise float x = (decoded_ga.x + decoded_ga.y) * 0.5;
    precise float y = (decoded_ga.x - decoded_ga.y) * 0.5;
    precise float first_z = 1.0 - abs(x);
    precise float z = first_z - abs(y);
    precise float3 local = float3(x, y, z);
    precise float inverse_length = rsqrt(dot(local, local));
    return local.xy * inverse_length;
}

// Explicit original SCEONDARY_NORMAL rows. The bounded current branch uses
// (1,0)/(0,1); enabling secondary inputs needs a separately supported adapter.
// These rows are independent of texture UV angle/scale.
float2 qcm_thin_surface_rotate_normal_xy(float2 decoded_xy, float4 basis_rows) {
    return float2(dot(decoded_xy, basis_rows.xy), dot(decoded_xy, basis_rows.zw));
}

float3 qcm_thin_surface_local_normal(float2 layer_xy) {
    precise float squared_xy = dot(layer_xy, layer_xy);
    precise float correction = squared_xy * asfloat(0x3f19999au);
    precise float z = 1.0 - correction;
    precise float3 local = float3(layer_xy, z);
    precise float inverse_length = rsqrt(dot(local, local));
    return float3(inverse_length * layer_xy, z * inverse_length);
}

// Original unnormalized PS interpolants. Do not normalize/Gram-Schmidt N/T/B
// first, or replace raw_tangent_w by sign(w). Front sign affects N always;
// only c8.y bit12 flips T/B on back faces (current c8.y bit12 is clear).
float3 qcm_thin_surface_world_normal_source(float3 local, float3 raw_normal, float3 raw_tangent, float raw_tangent_w, bool front_facing, uint c8y) {
    precise float front_sign = select(front_facing, 1.0, -1.0);
    precise float3 signed_geo = raw_normal * front_sign;
    precise float cross_x = raw_normal.y * raw_tangent.z - raw_normal.z * raw_tangent.y;
    precise float cross_y = raw_normal.z * raw_tangent.x - raw_normal.x * raw_tangent.z;
    precise float cross_z = raw_normal.x * raw_tangent.y - raw_normal.y * raw_tangent.x;
    precise float3 raw_bitangent = float3(cross_x, cross_y, cross_z) * raw_tangent_w;
    bool flip_back_tangent = !front_facing && (c8y & 4096u) != 0u;
    precise float tangent_sign = select(flip_back_tangent, -1.0, 1.0);
    precise float3 tangent = tangent_sign * raw_tangent;
    precise float3 bitangent = tangent_sign * raw_bitangent;
    precise float3 geometric_term = local.z * signed_geo;
    precise float3 tangent_term = local.x * tangent;
    precise float3 first = tangent_term + geometric_term;
    precise float3 bitangent_term = local.y * bitangent;
    return first + bitangent_term;
}

// Native view-independent Q source. Authored RGB gains may contain zero channels.
// The downstream transport evaluates nonnegative bases with a finite positive exponent.
float3 qcm_thin_surface_transmission_source(float3 sampled_transmission, uint4 r87) {
    precise float3 bytes = qcm_thin_surface_rgb_bytes(r87.x) * asfloat(0x3b808081u);
    precise float3 squared = bytes * bytes;
    return squared * sampled_transmission;
}

float qcm_thin_surface_transmission_exponent(float sampled_side_alpha, uint4 r85, uint4 r87, uint c8y) {
    precise float3 packed = qcm_thin_surface_packed3(r87.z);
    precise float thickness = asfloat(0x3b808081u);
    if ((r85.x & (1u << 14u)) != 0u) {
        precise float scaled = sampled_side_alpha * packed.x;
        thickness = max(scaled, asfloat(0x3b808081u));
    }
    bool use_thickness = (c8y & (1u << 22u)) != 0u;
    precise float power = select(use_thickness, thickness, 1.0);
    return power * packed.y;
}

float3 qcm_thin_surface_transmission(float3 base, float exponent) {
    // The caller qualifies a nonnegative base and strictly positive exponent.
    // Keep the zero limit explicit; do not rely on backend log2(0) behaviour.
    bool3 zero = base==float3(0.0,0.0,0.0);
    precise float3 safe = select(zero,float3(1.0,1.0,1.0),base);
    precise float3 logarithm = log2(safe);
    precise float3 powered = exponent * logarithm;
    return select(zero,float3(0.0,0.0,0.0),max(exp2(powered),((float3)(0.0))));
}

// final_normal/final_transmission are AFTER all enabled scene replacements;
// original_view is the normalized original/equivalent surface-to-camera ray.
// This library depends on the existing pure qcm_vbt angular helper.
float3 qcm_thin_surface_angular_transmission(float3 final_transmission, float3 final_normal, float3 original_view, uint c8y) {
    precise float nv = clamp(dot(final_normal, original_view), 0.0, 1.0);
    return qcm_vbt_angular_transmission(final_transmission, nv, c8y);
}

float qcm_thin_surface_layer_coverage(float sampled_gate_red, float color_x) {
    return sampled_gate_red * color_x;
}

// All samples/geometry/colors are explicit finite inputs; sampled UNORM/alpha
// channels in [0,1]. UV/sample validation and native identities belong to the
// entry. Rejected results must never be drawn; zero-init is not a fallback.
// Final instance/depth coverage, RGB gain, decals/wetness and native lighting
// remain separate downstream inputs. This returns one material-local surface.
qcm_ThinSurfaceEvaluation qcm_thin_surface_evaluate(uint4 c8, uint4 r85, uint4 r86, uint4 r87, uint4 r88, qcm_ThinSurfaceSamples samples, float3 raw_normal, float3 raw_tangent, float raw_tangent_w, bool front_facing, float color_x) {
    qcm_ThinSurfaceEvaluation result = (qcm_ThinSurfaceEvaluation)0;
    // The provider validates declared operations and current packet operands.
    // GPU support covers only the actual numeric geometry/sample domain.
    result.support.supported = true;
    precise float2 decoded_xy = qcm_thin_surface_normal_xy(float2(samples.normal.g, samples.normal.a), r86);
    precise float2 layer_xy = qcm_thin_surface_rotate_normal_xy(decoded_xy, float4(1.0, 0.0, 0.0, 1.0));
    precise float3 local_normal = qcm_thin_surface_local_normal(layer_xy);
    precise float3 world_source = qcm_thin_surface_world_normal_source(local_normal, raw_normal, raw_tangent, raw_tangent_w, front_facing, c8.y);
    precise float squared_world = dot(world_source, world_source);
    if (squared_world <= 0.0) {
        result.support.reasons |= 128u;
        result.support.supported = false;
        return result;
    }
    precise float3 transmission_base = qcm_thin_surface_transmission_source(samples.transmission, r87);
    precise float transmission_exponent = qcm_thin_surface_transmission_exponent(samples.side.a, r85, r87, c8.y);
    if (any(transmission_base <= ((float3)(0.0))) || transmission_exponent < 0.0) {
        result.support.reasons |= 256u;
        result.support.supported = false;
        return result;
    }
    result.attributes.color = qcm_thin_surface_color(samples.color.rgb, r88);
    result.attributes.encoded_reflectance = qcm_thin_surface_encoded_s(samples.color.a, r86);
    precise float smoothness_source = qcm_thin_surface_smoothness_source(samples.normal.r, r86);
    result.attributes.smoothness = clamp(smoothness_source, 0.0, 1.0);
    result.attributes.normal_xy = layer_xy;
    result.attributes.world_normal = world_source * rsqrt(squared_world);
    result.attributes.micro_shadow = samples.normal.b;
    result.attributes.transmission = qcm_thin_surface_transmission(transmission_base, transmission_exponent);
    precise float coverage_scalar = select(((r85.x >> 4u) & 7u) == 5u, 1.0, color_x);
    result.attributes.layer_coverage = qcm_thin_surface_layer_coverage(samples.gate, coverage_scalar);
    // The declared local output does not implement emission, side or film.
    // Shared input validation rejects their live consumers before publication.
    result.attributes.emissive = ((float3)(0.0));
    result.attributes.additional_lobe = 0.0;
    result.attributes.thin_film = 0.0;
    return result;
}
