// Native FF25 dense VBT material math; namespace qcm_. No GPU resources.
// ef4395 prepass -> f9d0 scalar / 79f33 RGB prefix -> 7af terminal K / e0c4.
// Callers own grids, atomics, clears, typed stores, sampling and pass ordering.
// This bounded dense port requires N >= 4 and N % 4 == 0. The native builder
// also expresses N=1/2; its allocation/OOB behavior is not reproduced here.
// Scalar/RGB resource mode must agree with the integration callback and bit5.

struct qcm_VbtDeposit {
    bool enabled;
    uint b0;
    uint b1;
    uint2 groups;
    uint2 shifts;
    uint v0;
    uint v1;
    uint combined;
    bool same_group;
};

struct qcm_VbtScalarPrefix {
    float running;
    uint first_cutoff;
};
qcm_VbtScalarPrefix qcm_VbtScalarPrefix_make(float running, uint first_cutoff) { qcm_VbtScalarPrefix result_struct = {running, first_cutoff}; return result_struct; }

struct qcm_VbtRgbPrefix {
    float3 running;
    uint first_cutoff;
};
qcm_VbtRgbPrefix qcm_VbtRgbPrefix_make(float3 running, uint first_cutoff) { qcm_VbtRgbPrefix result_struct = {running, first_cutoff}; return result_struct; }

struct qcm_VbtSampleCoordinates {
    float2 uv;
    float z;
};

struct qcm_VbtE0Grid {
    uint2 integral_pixel;
    uint2 depth_load_pixel;
};

// Original ef4395 PS7030-7085 frame override, with all upstream values explicit.
// coefficients23/24/25 are the original finite cb3 register values; media and
// parameter inputs are final native upstream results, not material defaults.
struct qcm_VbtPreAlphaOverride {
    uint classification_word;
    uint c8x;
    float4 coefficients23;
    float4 coefficients24;
    float4 coefficients25;
    float media_response;
    float parameter1976;
    float parameter2823;
    float parameter2824;
    float parameter2825;
};

float qcm_vbt_saturate(float value) {
    return clamp(value, 0.0, 1.0);
}

float3 qcm_vbt_saturate_rgb(float3 value) {
    return clamp(value, ((float3)(0.0)), ((float3)(1.0)));
}

// Host validation still owns allocation size and supported bin-count bounds.
// bit8 set selects the native sparse algorithm, which this library omits.
bool qcm_vbt_dense_configuration(uint n, uint flags451) {
    return n >= 4u && (n & 3u) == 0u && (flags451 & 256u) == 0u;
}

// Depth and ABC must share the declared original/preview units and projection.
// Require finite operands and depth*ABC.x+ABC.y > 0. Orthographic clip w=1
// cannot supply view distance; no SV_Position convention is guessed here.
float qcm_vbt_log_depth(float depth, float3 abc) {
    precise float product = abc.x * depth;
    precise float shifted = product + abc.y;
    precise float logarithm = log2(shifted);
    return qcm_vbt_saturate(abc.z * logarithm);
}

// nv is the original saturated dot(final mapped normal, original view), [0,1].
// Positive finite transmission gives a defined angular log in WGSL. Zero/log
// boundary behavior is inherited from the source expression, not regularized.
float3 qcm_vbt_angular_transmission(float3 transmission, float nv, uint c8y) {
    if ((c8y & (1u << 22u)) == 0u) {
        return transmission;
    }
    precise float inverse_nv = 1.0 / max(nv, asfloat(0x3a83126fu));
    precise float3 logarithm = log2(transmission);
    precise float3 exponent = logarithm * inverse_nv;
    return max(exp2(exponent), ((float3)(0.0)));
}

// coverage is c_pre, [0,1], before the optional frame override. a_pre differs
// from a_lit: no environment specEnergy/h/F0 term belongs in this expression.
// bit20 bypass avoids evaluating angular transmission, as in ef4395.
float qcm_vbt_prepass_alpha(float coverage, float3 transmission, float nv, uint c8y, uint c8z) {
    precise float3 first = ((float3)(1.0));
    if ((c8z & (1u << 20u)) == 0u) {
        precise float3 angular = qcm_vbt_angular_transmission(transmission, nv, c8y);
        precise float3 covered = (angular - ((float3)(1.0))) * coverage;
        first = covered + ((float3)(1.0));
    }
    precise float3 covered_again = (first - ((float3)(1.0))) * coverage;
    precise float3 second = covered_again + ((float3)(1.0));
    return 1.0 - dot(second, ((float3)(asfloat(0x3eaaaaabu))));
}

float qcm_vbt_prepass_alpha_override(float alpha, float nv, qcm_VbtPreAlphaOverride inputs) {
    if ((inputs.classification_word & 1u) == 0u) {
        return alpha;
    }
    precise float media_adjusted = inputs.coefficients25.z * (inputs.media_response - 1.0) + 1.0;
    precise float nv_loss = inputs.coefficients24.y * (1.0 - nv);
    precise float material_sum = inputs.coefficients24.w * inputs.parameter1976 + inputs.parameter2823;
    precise float material_term = material_sum * inputs.parameter2825;
    precise float extra_term = qcm_vbt_saturate(1.0 - inputs.parameter2825) * inputs.coefficients23.w;
    precise float negated_loss = asfloat(0x80000000u) - nv_loss;
    precise float shifted = negated_loss - inputs.coefficients23.y;
    precise float with_extra = shifted + extra_term;
    precise float x = (with_extra + material_term) * inputs.coefficients23.z;
    precise float distance_term = (max(x, 0.0) - inputs.coefficients25.x) * media_adjusted;
    uint selector = (inputs.c8x >> 7u) & 7u;
    precise float selected_alpha = inputs.parameter2824;
    if (selector == 1u) {
        selected_alpha = 1.0;
    } else if (selector == 2u) {
        selected_alpha = 0.0;
    }
    precise float blend_depth = inputs.coefficients25.x - inputs.coefficients25.y + distance_term;
    precise float blend = qcm_vbt_saturate(blend_depth * 10.0);
    return blend * (selected_alpha - alpha) + alpha;
}

// alpha is the finite [0,1] prepass opacity AFTER any frame override.
bool qcm_vbt_prepass_contributes(float alpha) {
    return max(alpha, max(alpha, alpha)) >= asfloat(0x33d6bf95u);
}

float qcm_vbt_optical_depth(float alpha) {
    precise float weighted_alpha = dot(((float3)(alpha)), float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    precise float regularized = weighted_alpha * asfloat(0x3f7ffc00u);
    precise float logarithm = log2(1.0 - regularized);
    return qcm_vbt_saturate(logarithm * asfloat(0xbe001725u));
}

// normalized_depth must be the saturated log depth [0,1]; validated N is
// exactly representable as float. Two half-up conversions precede lane packing.
qcm_VbtDeposit qcm_vbt_deposit_optical(float optical, float normalized_depth, uint n, bool enabled) {
    qcm_VbtDeposit result = (qcm_VbtDeposit)0;
    result.enabled = enabled;
    if (!result.enabled) {
        return result;
    }
    precise float f = float(n) * normalized_depth;
    precise float t = frac(f);
    result.b0 = min(uint(f), n - 1u);
    result.b1 = min(uint(f + 1.0), n - 1u);
    precise float optical255 = optical * 255.0;
    uint q0 = uint((1.0 - t) * optical255 + 0.5) & 255u;
    uint q1 = uint(t * optical255 + 0.5) & 255u;
    result.groups = uint2(result.b0 >> 2u, result.b1 >> 2u);
    result.shifts = uint2((result.b0 << 3u) & 24u, (result.b1 << 3u) & 24u);
    result.v0 = q0 << result.shifts.x;
    result.v1 = q1 << result.shifts.y;
    result.same_group = result.groups.x == result.groups.y;
    result.combined = result.v0 | select(result.same_group, result.v1, 0u);
    return result;
}

qcm_VbtDeposit qcm_vbt_prepass_deposit(float alpha, float normalized_depth, uint n) {
    bool enabled = qcm_vbt_prepass_contributes(alpha);
    if (!enabled) { return (qcm_VbtDeposit)0; }
    return qcm_vbt_deposit_optical(qcm_vbt_optical_depth(alpha),normalized_depth,n,true);
}

/** @brief 自身 RGB 准备在标量体积模式的实际消费者；直接对 RGB 求亮度，仅做一次原正则化。
 * @note 彩色体积的逐通道槽另有布局与前缀程序；本入口不以标量缓冲模拟彩色体积。
 */
qcm_VbtDeposit qcm_vbt_prepass_deposit_rgb_scalar(float3 opacity, float normalized_depth, uint n) {
    bool enabled = max(opacity.r,max(opacity.g,opacity.b)) >= asfloat(0x33d6bf95u);
    if (!enabled) { return (qcm_VbtDeposit)0; }
    precise float weighted = dot(opacity,
        float3(asfloat(0x3e59b3d0u),asfloat(0x3f371759u),asfloat(0x3d93dd98u)));
    precise float logarithm = log2(1.0 - weighted * asfloat(0x3f7ffc00u));
    precise float optical = saturate(logarithm * asfloat(0xbe001725u));
    return qcm_vbt_deposit_optical(optical,normalized_depth,n,true);
}

// Caller atomicAdd(group0,combined) returns old0. Only distinct groups perform
// atomicAdd(group1,v1), returning old1. Preserve wrapping whole-word addition,
// including carries; this helper receives OLD words, never the updated words.
// Return N means no atomicMin; disabled deposits must perform no atomicAdd.
uint qcm_vbt_overflow_candidate(qcm_VbtDeposit deposit, uint old0, uint old1, uint n) {
    if (!deposit.enabled) {
        return n;
    }
    uint sum0 = ((old0 >> deposit.shifts.x) & 255u) + ((deposit.v0 >> deposit.shifts.x) & 255u);
    uint selected_old1 = select(deposit.same_group, old0, old1);
    uint sum1 = ((selected_old1 >> deposit.shifts.y) & 255u) + ((deposit.v1 >> deposit.shifts.y) & 255u);
    bool overflow = ((sum1 | sum0) & 256u) != 0u;
    if (overflow) {
        return select(sum0 > 255u, deposit.b0, deposit.b1);
    }
    return n;
}

// lane is 0..3, after the caller loads the original packed scalar group.
uint qcm_vbt_packed_lane(uint word, uint lane) {
    return (word >> (lane << 3u)) & 255u;
}

// byte is 0..255; bin is 0..N-1. Overflow cutoff is inclusive at this bin.
float qcm_vbt_prefix_increment(uint byte, uint overflow_cutoff, uint bin) {
    if (overflow_cutoff > bin) {
        return qcm_vbt_saturate(float(byte) * asfloat(0x3b808081u));
    }
    return 1.0;
}

qcm_VbtScalarPrefix qcm_vbt_scalar_prefix_begin(uint n) {
    return qcm_VbtScalarPrefix_make(0.0, n);
}

qcm_VbtRgbPrefix qcm_vbt_rgb_prefix_begin(uint n) {
    return qcm_VbtRgbPrefix_make(((float3)(0.0)), n);
}

// Store next.running AFTER this step into R8_UNORM. Retain the unsaturated
// float local state for the next step; never feed the typed stored value back.
qcm_VbtScalarPrefix qcm_vbt_scalar_prefix_step(qcm_VbtScalarPrefix previous, uint byte, uint overflow_cutoff, uint bin) {
    precise float increment = qcm_vbt_prefix_increment(byte, overflow_cutoff, bin);
    qcm_VbtScalarPrefix next = (qcm_VbtScalarPrefix)0;
    next.running = increment + previous.running;
    next.first_cutoff = previous.first_cutoff;
    if (next.running >= 1.0) {
        next.first_cutoff = min(previous.first_cutoff, bin);
    }
    return next;
}

// rgb_word is loaded from packed layer (N>>2)+bin; cutoff xyzw is scalar/R/G/B.
// Native ef4395 contributes scalar only. RGB producers/cutoffs remain explicit.
qcm_VbtRgbPrefix qcm_vbt_rgb_prefix_step(qcm_VbtRgbPrefix previous, uint scalar_byte, uint rgb_word, uint4 overflow_cutoffs, uint bin) {
    precise float scalar_increment = qcm_vbt_prefix_increment(scalar_byte, overflow_cutoffs.x, bin);
    precise float3 temporary = previous.running + ((float3)(scalar_increment));
    precise float3 rgb_increment = float3(qcm_vbt_prefix_increment(rgb_word & 255u, overflow_cutoffs.y, bin), qcm_vbt_prefix_increment((rgb_word >> 8u) & 255u, overflow_cutoffs.z, bin), qcm_vbt_prefix_increment((rgb_word >> 16u) & 255u, overflow_cutoffs.w, bin));
    qcm_VbtRgbPrefix next = (qcm_VbtRgbPrefix)0;
    next.running = temporary + rgb_increment;
    next.first_cutoff = previous.first_cutoff;
    if (all(next.running >= ((float3)(1.0)))) {
        next.first_cutoff = min(previous.first_cutoff, bin);
    }
    return next;
}

// Store into RGBA8_UNORM without changing the local prefix state. Native A=R.
float4 qcm_vbt_rgb_prefix_store_value(qcm_VbtRgbPrefix state) {
    return float4(state.running, state.running.x);
}

// Store into R8_UNORM. Empty first_cutoff=N returns >1 and typed storage clamps
// it to 1. No manual half-code tie conversion is inferred from TextureStore.
float qcm_vbt_cutoff_depth(uint first_cutoff, uint n) {
    return (float(first_cutoff) + 0.5) / float(n);
}

// sv_xy*raster_scale must be finite, nonnegative and representable as uint.
// This is native prepass/7af grid mapping, without sample-count normalization.
uint2 qcm_vbt_raster_pixel(float2 sv_xy, float raster_scale) {
    return ((uint2)(sv_xy * raster_scale));
}

// inv_extent is the positive finite reciprocal extent of the actual integral
// XY grid. pixel, N and normalized_depth must describe that same volume.
// z is deliberately unsaturated after subtracting 1.5/N; s5 clamps at sampling.
qcm_VbtSampleCoordinates qcm_vbt_sample_coordinates(uint2 pixel, float normalized_depth, uint n, float2 inv_extent) {
    qcm_VbtSampleCoordinates result = (qcm_VbtSampleCoordinates)0;
    result.uv = inv_extent * (((float2)(pixel)) + ((float2)(0.5)));
    result.z = normalized_depth - 1.5 / float(n);
    return result;
}

// sampled_integral is actual linear-clamp LOD0 t97 RGB from the R8/RGBA8
// quantized 3D volume. N/sample_z are those used to obtain that sample.
float3 qcm_vbt_tau_front(float3 sampled_integral, float sample_z, uint n) {
    precise float3 exponent = sampled_integral * asfloat(0xc0ffd1beu);
    precise float3 exponential = exp2(exponent);
    precise float3 shifted = exponential + ((float3)(asfloat(0xbb808081u)));
    precise float3 tau = qcm_vbt_saturate_rgb(shifted * asfloat(0x3f808102u));
    precise float scaled_depth = float(n) * sample_z;
    precise float front_depth = scaled_depth - 0.25;
    precise float first_saturate = qcm_vbt_saturate(asfloat(0x80000000u) - front_depth);
    precise float front_weight = qcm_vbt_saturate(first_saturate * 4.0);
    return front_weight * (((float3)(1.0)) - tau) + tau;
}

// classification_word/depth are final 7af %4236/%4239. Their producer uses
// t94 entry bits, t65 raw water depth, t66 MSAA water mask and a base word;
// neither that entry gate nor the base word can be inferred from material c8.
bool qcm_vbt_water_enabled(float native_pixel_depth, uint classification_word, float classification_depth, uint flags451) {
    uint classification = (classification_word >> 2u) & 7u;
    bool eligible = (classification == 1u || classification == 2u) && native_pixel_depth > classification_depth;
    return eligible && (flags451 & 192u) != 0u;
}

float3 qcm_vbt_terminal_channels(float3 tau_front, uint flags451) {
    if ((flags451 & 32u) != 0u) {
        return tau_front;
    }
    return ((float3)(tau_front.x));
}

// sampled_water_r is actual t96/s3 linear-clamp LOD0 red if water is enabled.
// It is an explicit finite [0,1] input, ignored only when that branch is false.
// Depth operands must share the original/declared preview units. No extra
// saturate after water multiplication, and no absent-volume fallback K=1.
float3 qcm_vbt_terminal_k(float3 sampled_integral, float sample_z, uint n, float native_pixel_depth, uint classification_word, float classification_depth, uint flags451, float sampled_water_r) {
    precise float3 tau_front = qcm_vbt_tau_front(sampled_integral, sample_z, n);
    if (qcm_vbt_water_enabled(native_pixel_depth, classification_word, classification_depth, flags451)) {
        tau_front = (1.0 - sampled_water_r) * tau_front;
    }
    return qcm_vbt_terminal_channels(tau_front, flags451);
}

// The original e0 sample grid is explicitly 2x2: sample_index is 0..3 and
// sv_xy is finite/nonnegative with room for the doubled uint pixel coordinates.
// This mapping does not claim equivalence for arbitrary MSAA sample layouts.
qcm_VbtE0Grid qcm_vbt_e0_grid(float2 sv_xy, uint sample_index) {
    uint2 pixel = ((uint2)(sv_xy));
    qcm_VbtE0Grid result = (qcm_VbtE0Grid)0;
    uint2 packed_pixel = uint2((pixel.x << 1u) | (sample_index & 1u), (pixel.y << 1u) + (sample_index >> 1u));
    // Preserve original %14/15 -> float %16/17 -> uint %18/19 conversion.
    result.integral_pixel = ((uint2)(((float2)(packed_pixel))));
    result.depth_load_pixel = result.integral_pixel >> ((uint2)(1u));
    return result;
}

// Raw t65 uint encoding, not a normalized depth attachment or float bitcast.
// Valid source values must decode to finite compatible depth for log-depth.
float qcm_vbt_raw_float_z_decode(uint raw_depth) {
    precise float code = float(raw_depth >> 1u);
    precise float exponent = code * asfloat(0x3a180261u);
    return exp2(exponent) - 1.0;
}

// e0 has no optional waterR factor. Its native blend is ZERO/SRC_COLOR/ADD,
// so the caller multiplies the declared background by this returned RGB.
float3 qcm_vbt_destination_multiplier(float3 sampled_integral, float sample_z, uint n, uint flags451) {
    return qcm_vbt_terminal_channels(qcm_vbt_tau_front(sampled_integral, sample_z, n), flags451);
}

bool qcm_vbt_destination_is_identity(float3 multiplier) {
    return all(multiplier == ((float3)(1.0)));
}
