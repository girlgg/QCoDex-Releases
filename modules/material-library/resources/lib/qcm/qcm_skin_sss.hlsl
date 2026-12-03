// FF25 original main screen-SSS PS547b, pure bounded transcription only.
// DXBC SHA256 547b938866eb8ae3e7c220cd7b5c4873b76c9f86771dcca52d0bfce0de3b11e4.
// Main task394 material215b074b698e69f8 / techset10f35a3520a1e645.
// The alternate aeed2381/code242,243,247 variant is NOT covered.
//
// No resources, frame defaults, renderer integration or floating-edge repair.
// Every result payload is valid ONLY when issues==0. Failed results contain
// uncomputed fields for transport, never a fallback color/radius/coordinate.
// Caller must propagate an unsupported-input diagnostic, not render those fields.
// enabled=false is a distinct, proved byte-gate branch, not unsupported input.
//
// Source line numbers refer to the unchanged original PS547b DXIL dump.
// Exp/Log mean exp2/log2. Grouping follows original SSA; backend FTZ, intrinsic
// approximation, fusion and exceptional arithmetic have not been GPU-proved.
// Raw/decoded depth, native MS/array samples, camera/control units, noise/frame,
// root selection and resources remain explicit caller responsibilities.

static const uint qcm_skin_sss_issue_nonfinite = 1u;
static const uint qcm_skin_sss_issue_typed_sample = 2u;
static const uint qcm_skin_sss_issue_footprint = 4u;
static const uint qcm_skin_sss_issue_cdf_endpoint = 8u;
static const uint qcm_skin_sss_issue_conversion = 16u;
static const uint qcm_skin_sss_issue_noise = 32u;
static const uint qcm_skin_sss_issue_inverse = 64u;
static const uint qcm_skin_sss_issue_pdf = 128u;
static const uint qcm_skin_sss_issue_depth = 256u;
static const uint qcm_skin_sss_issue_coordinate = 512u;
static const uint qcm_skin_sss_issue_accumulation = 1024u;
static const uint qcm_skin_sss_issue_inactive_call = 2048u;
static const uint qcm_skin_sss_issue_missing_input = 4096u;

bool qcm_skin_sss_supported(uint issues) { return issues == 0u; }
bool qcm_skin_sss_finite(float x) {
    return (asuint(x) & 0x7f800000u) != 0x7f800000u;
}
bool qcm_skin_sss_finite2(float2 x) {
    return qcm_skin_sss_finite(x.x) && qcm_skin_sss_finite(x.y);
}
bool qcm_skin_sss_finite3(float3 x) {
    return qcm_skin_sss_finite(x.x) && qcm_skin_sss_finite(x.y) && qcm_skin_sss_finite(x.z);
}
bool qcm_skin_sss_finite4(float4 x) {
    return qcm_skin_sss_finite3(x.xyz) && qcm_skin_sss_finite(x.w);
}

struct qcm_skin_sss_Scalar { uint issues; float value; };
qcm_skin_sss_Scalar qcm_skin_sss_Scalar_make(uint issues, float value) { qcm_skin_sss_Scalar result_struct = {issues, value}; return result_struct; }
struct qcm_skin_sss_RGB { uint issues; float3 rgb; };
qcm_skin_sss_RGB qcm_skin_sss_RGB_make(uint issues, float3 rgb) { qcm_skin_sss_RGB result_struct = {issues, rgb}; return result_struct; }
struct qcm_skin_sss_Classification { uint issues; bool special; };
qcm_skin_sss_Classification qcm_skin_sss_Classification_make(uint issues, bool special) { qcm_skin_sss_Classification result_struct = {issues, special}; return result_struct; }
struct qcm_skin_sss_Profile {
    uint issues; bool enabled;
    float3 sqrt_color; float3 compose_color;
    float3 mfp; float3 q;
};
qcm_skin_sss_Profile qcm_skin_sss_Profile_make(uint issues, bool enabled, float3 sqrt_color, float3 compose_color, float3 mfp, float3 q) { qcm_skin_sss_Profile result_struct = {issues, enabled, sqrt_color, compose_color, mfp, q}; return result_struct; }
struct qcm_skin_sss_Grid { uint issues; uint2 pixel; float2 uv; };
qcm_skin_sss_Grid qcm_skin_sss_Grid_make(uint issues, uint2 pixel, float2 uv) { qcm_skin_sss_Grid result_struct = {issues, pixel, uv}; return result_struct; }
struct qcm_skin_sss_NoiseAddress { uint issues; int2 pixel; uint layer; };
qcm_skin_sss_NoiseAddress qcm_skin_sss_NoiseAddress_make(uint issues, int2 pixel, uint layer) { qcm_skin_sss_NoiseAddress result_struct = {issues, pixel, layer}; return result_struct; }
struct qcm_skin_sss_Footprint {
    uint issues; float2 width; float2 inverse_width;
    float inner_radius; float outer_radius;
};
qcm_skin_sss_Footprint qcm_skin_sss_Footprint_make(uint issues, float2 width, float2 inverse_width, float inner_radius, float outer_radius) { qcm_skin_sss_Footprint result_struct = {issues, width, inverse_width, inner_radius, outer_radius}; return result_struct; }
struct qcm_skin_sss_Interval {
    uint issues; float3 p0; float3 p1; float3 delta;
    float3 channel_weight; uint count; float inverse_count;
    float scale_per_sample; float depth_inverse;
};
qcm_skin_sss_Interval qcm_skin_sss_Interval_make(uint issues, float3 p0, float3 p1, float3 delta, float3 channel_weight, uint count, float inverse_count, float scale_per_sample, float depth_inverse) { qcm_skin_sss_Interval result_struct = {issues, p0, p1, delta, channel_weight, count, inverse_count, scale_per_sample, depth_inverse}; return result_struct; }
struct qcm_skin_sss_Phase {
    uint issues; uint channel; float angle; float selector; float u; float v;
};
qcm_skin_sss_Phase qcm_skin_sss_Phase_make(uint issues, uint channel, float angle, float selector, float u, float v) { qcm_skin_sss_Phase result_struct = {issues, channel, angle, selector, u, v}; return result_struct; }
struct qcm_skin_sss_Sample {
    uint issues; uint channel; float radial_u; float v; float radius;
    float2 uv; float3 pre_weight; float3 pdf;
};
qcm_skin_sss_Sample qcm_skin_sss_Sample_make(uint issues, uint channel, float radial_u, float v, float radius, float2 uv, float3 pre_weight, float3 pdf) { qcm_skin_sss_Sample result_struct = {issues, channel, radial_u, v, radius, uv, pre_weight, pdf}; return result_struct; }
struct qcm_skin_sss_NeighborAddress {
    uint issues; uint2 grid_pixel; uint2 diffuse_pixel; uint diffuse_sample;
};
qcm_skin_sss_NeighborAddress qcm_skin_sss_NeighborAddress_make(uint issues, uint2 grid_pixel, uint2 diffuse_pixel, uint diffuse_sample) { qcm_skin_sss_NeighborAddress result_struct = {issues, grid_pixel, diffuse_pixel, diffuse_sample}; return result_struct; }
struct qcm_skin_sss_Accumulation {
    uint issues; float3 weighted_rgb; float3 rejected_norm; float3 ideal_norm;
};
qcm_skin_sss_Accumulation qcm_skin_sss_Accumulation_make(uint issues, float3 weighted_rgb, float3 rejected_norm, float3 ideal_norm) { qcm_skin_sss_Accumulation result_struct = {issues, weighted_rgb, rejected_norm, ideal_norm}; return result_struct; }
struct qcm_skin_sss_Finish {
    uint issues; bool enabled; float3 scattered_diffuse; float3 core_rgb;
};
qcm_skin_sss_Finish qcm_skin_sss_Finish_make(uint issues, bool enabled, float3 scattered_diffuse, float3 core_rgb) { qcm_skin_sss_Finish result_struct = {issues, enabled, scattered_diffuse, core_rgb}; return result_struct; }

// PS prior branch to %207 /415-449. t81 LOD0/s3 is required only on its branch.
// This factor's native typed view and frame threshold must be caller-provided.
qcm_skin_sss_Classification qcm_skin_sss_classification(uint scene24_x, bool mask_available, float mask_sample, float scene348_x) {
    uint result_issues = 0u;
    bool result_special = false;
    bool classification_active = (scene24_x & 3u) != 0u;
    if ((scene24_x & 12u) != 4u) {
        result_special = classification_active;
        return qcm_skin_sss_Classification_make(result_issues, result_special);
    }
    if (!classification_active) { return qcm_skin_sss_Classification_make(result_issues, result_special); }
    if (!mask_available) {
        result_issues = qcm_skin_sss_issue_missing_input;
        return qcm_skin_sss_Classification_make(result_issues, result_special);
    }
    if (!qcm_skin_sss_finite(mask_sample) || !qcm_skin_sss_finite(scene348_x)) {
        result_issues = qcm_skin_sss_issue_nonfinite;
        return qcm_skin_sss_Classification_make(result_issues, result_special);
    }
    result_special = (1.0 - mask_sample) < scene348_x;
    return qcm_skin_sss_Classification_make(result_issues, result_special);
}

// PS415-478. Inputs are native LOAD results: t1 RGBA8_UNORM /t3 RG8_UNORM,
// linear normalized bytes, not sRGB or unquantized producer values. Classification
// zeroes only GB recomposition multipliers; all original RGB still constructs q.
qcm_skin_sss_Profile qcm_skin_sss_profile(float4 albedo, float2 aux, qcm_skin_sss_Classification classification) {
    uint result_issues = 0u;
    bool result_enabled = false;
    float3 result_sqrt_color = ((float3)(0.0));
    float3 result_compose_color = ((float3)(0.0));
    float3 result_mfp = ((float3)(0.0));
    float3 result_q = ((float3)(0.0));
    result_issues = classification.issues;
    if (!qcm_skin_sss_finite4(albedo) || !qcm_skin_sss_finite2(aux)) {
        result_issues |= qcm_skin_sss_issue_nonfinite;
        return qcm_skin_sss_Profile_make(result_issues, result_enabled, result_sqrt_color, result_compose_color, result_mfp, result_q);
    }
    if (any(albedo < ((float4)(0.0))) || any(albedo > ((float4)(1.0))) ||
        any(aux < ((float2)(0.0))) || any(aux > ((float2)(1.0)))) {
        result_issues |= qcm_skin_sss_issue_typed_sample;
        return qcm_skin_sss_Profile_make(result_issues, result_enabled, result_sqrt_color, result_compose_color, result_mfp, result_q);
    }
    if (result_issues != 0u) { return qcm_skin_sss_Profile_make(result_issues, result_enabled, result_sqrt_color, result_compose_color, result_mfp, result_q); }
    result_enabled = max(aux.x, aux.y) >= asfloat(0x3b808081u);
    precise float3 mfp0 = select(result_enabled, 2.0 * float3(albedo.w, aux), ((float3)(0.0)));
    result_mfp = max(((float3)(asfloat(0x38d1b717u))), mfp0);
    result_sqrt_color = select(result_enabled, albedo.xyz, ((float3)(0.0)));
    result_compose_color = float3(result_sqrt_color.x, select(classification.special, 0.0, result_sqrt_color.y), select(classification.special, 0.0, result_sqrt_color.z));
    if (!result_enabled) { return qcm_skin_sss_Profile_make(result_issues, result_enabled, result_sqrt_color, result_compose_color, result_mfp, result_q); } // q is unexecuted in this original branch.
    precise float3 cd = albedo.xyz * albedo.xyz;
    precise float3 x = cd + ((float3)(asfloat(0xbea8f5c3u)));
    precise float3 x2 = x * x;
    precise float3 x4 = x2 * x2;
    precise float3 numerator = (x4 * 100.0) + ((float3)(3.5));
    result_q = numerator / max(result_mfp, ((float3)(asfloat(0x38800000u))));
    if (!qcm_skin_sss_finite3(result_q) || any(result_q <= ((float3)(0.0)))) {
        result_issues |= qcm_skin_sss_issue_nonfinite;
    }
    return qcm_skin_sss_Profile_make(result_issues, result_enabled, result_sqrt_color, result_compose_color, result_mfp, result_q);
}

// PS248-298. pixel is the already domain-checked native fptoui(SV_Position.xy).
// Qualified mode is sampleIndex0..3 and nonwrapping 2x2 sample grid. stable6 is
// cb2[6] exactly; caller must match its dimensions/reciprocals to actual resources.
qcm_skin_sss_Grid qcm_skin_sss_grid(uint2 pixel, uint sample_index, float4 stable6) {
    uint result_issues = 0u;
    uint2 result_pixel = ((uint2)(0u));
    float2 result_uv = ((float2)(0.0));
    if (!qcm_skin_sss_finite4(stable6)) {
        result_issues = qcm_skin_sss_issue_nonfinite;
        return qcm_skin_sss_Grid_make(result_issues, result_pixel, result_uv);
    }
    if (sample_index > 3u || any(pixel > ((uint2)(0x3fffffffu))) ||
        any(stable6.xy < ((float2)(1.0))) ||
        any(stable6.xy >= ((float2)(asfloat(0x4f000000u)))) ||
        any(stable6.zw <= ((float2)(0.0)))) {
        result_issues = qcm_skin_sss_issue_coordinate;
        return qcm_skin_sss_Grid_make(result_issues, result_pixel, result_uv);
    }
    result_pixel = uint2((pixel.x << 1u) | (sample_index & 1u), (pixel.y << 1u) + (sample_index >> 1u));
    uint2 dimensions = ((uint2)(stable6.xy));
    if (any(result_pixel >= dimensions)) {
        result_issues = qcm_skin_sss_issue_coordinate;
        return qcm_skin_sss_Grid_make(result_issues, result_pixel, result_uv);
    }
    precise float2 g = ((float2)(result_pixel)); // Original uitofp, before the noise fptosi.
    result_uv = (g + ((float2)(0.5))) * stable6.zw;
    if (!qcm_skin_sss_finite2(result_uv)) { result_issues = qcm_skin_sss_issue_nonfinite; }
    return qcm_skin_sss_Grid_make(result_issues, result_pixel, result_uv);
}

// Optional original SV_Position.xy fptoui wrapper. Conversion is evaluated
// only in its finite unsigned domain; the grid helper narrows the supported
// camera/resource range further, without clamping or changing a supplied value.
qcm_skin_sss_Grid qcm_skin_sss_grid_from_position(float2 position, uint sample_index, float4 stable6) {
    uint result_issues = 0u;
    uint2 result_pixel = ((uint2)(0u));
    float2 result_uv = ((float2)(0.0));
    if (!qcm_skin_sss_finite2(position) || any(position < ((float2)(0.0))) ||
        any(position >= ((float2)(asfloat(0x4f800000u))))) {
        result_issues = qcm_skin_sss_issue_conversion;
        return qcm_skin_sss_Grid_make(result_issues, result_pixel, result_uv);
    }
    return qcm_skin_sss_grid(((uint2)(position)), sample_index, stable6);
}

// PS248-314, j=0 only. All four loaded noise values exist in the full shader;
// only %113/noise0 is used by this core. Original frem is retained, not positive
// modulo repair. Default native noise is128x128x64 R8_UNORM key5a1b2c31bb3f5b2b.
// Actual slot35->selected space2 heap copy and scene39.z remain caller-owned.
qcm_skin_sss_NoiseAddress qcm_skin_sss_noise_address(qcm_skin_sss_Grid grid, float scene39_z) {
    uint result_issues = 0u;
    int2 result_pixel = ((int2)(0));
    uint result_layer = 0u;
    result_issues = grid.issues;
    if (!qcm_skin_sss_finite(scene39_z)) {
        result_issues |= qcm_skin_sss_issue_nonfinite;
        return qcm_skin_sss_NoiseAddress_make(result_issues, result_pixel, result_layer);
    }
    if (scene39_z < 0.0 || any(grid.pixel > ((uint2)(0x7fffffffu)))) {
        result_issues |= qcm_skin_sss_issue_noise;
        return qcm_skin_sss_NoiseAddress_make(result_issues, result_pixel, result_layer);
    }
    if (result_issues != 0u) { return qcm_skin_sss_NoiseAddress_make(result_issues, result_pixel, result_layer); }
    precise float2 unsigned_grid_float = ((float2)(grid.pixel)); // Original %78/%83.
    // The source next performs fptosi of this ROUNDED float. An integer grid
    // below INTMAX can still round to2^31; check the actual converted float.
    if (any(unsigned_grid_float >= ((float2)(asfloat(0x4f000000u))))) {
        result_issues |= qcm_skin_sss_issue_conversion;
        return qcm_skin_sss_NoiseAddress_make(result_issues, result_pixel, result_layer);
    }
    int2 signed_grid = ((int2)(unsigned_grid_float)); // Original %86/%87.
    precise float2 signed_grid_float = ((float2)(signed_grid)); // Original %88/%89.
    precise float nx = signed_grid_float.x % 128.0;
    precise float ny = signed_grid_float.y % 128.0;
    precise float layer = scene39_z % 64.0;
    if (!qcm_skin_sss_finite2(float2(nx, ny)) || !qcm_skin_sss_finite(layer) ||
        nx < 0.0 || nx >= 128.0 || ny < 0.0 || ny >= 128.0 ||
        layer < 0.0 || layer >= 64.0) {
        result_issues |= qcm_skin_sss_issue_conversion;
        return qcm_skin_sss_NoiseAddress_make(result_issues, result_pixel, result_layer);
    }
    result_pixel = int2(int(nx), int(ny));
    result_layer = uint(layer);
    return qcm_skin_sss_NoiseAddress_make(result_issues, result_pixel, result_layer);
}

// PS299-322 /734-750. Optional native encoded-depth route; not frag.w or an
// invented orthographic encoding. Caller can instead supply explicitly decoded
// center/neighbor depth in one authored unit while retaining mip/sample mapping.
qcm_skin_sss_Scalar qcm_skin_sss_decode_depth(float raw, float scene35_y) {
    uint result_issues = 0u;
    float result_value = 0.0;
    if (!qcm_skin_sss_finite(raw)) {
        result_issues = qcm_skin_sss_issue_nonfinite;
        return qcm_skin_sss_Scalar_make(result_issues, result_value);
    }
    float depth = (float)0;
    if (raw < -1.0) {
        precise float denominator = mad(raw, asfloat(0xb77d7504u), asfloat(0x3c28a432u));
        if (!qcm_skin_sss_finite(denominator) || denominator == 0.0) {
            result_issues = qcm_skin_sss_issue_depth;
            return qcm_skin_sss_Scalar_make(result_issues, result_value);
        }
        depth = 1.0 / denominator;
    } else {
        if (!qcm_skin_sss_finite(scene35_y)) {
            result_issues = qcm_skin_sss_issue_nonfinite;
            return qcm_skin_sss_Scalar_make(result_issues, result_value);
        }
        depth = mad(raw, scene35_y, scene35_y);
    }
    result_value = abs(depth);
    if (!qcm_skin_sss_finite(result_value)) { result_issues = qcm_skin_sss_issue_depth; }
    return qcm_skin_sss_Scalar_make(result_issues, result_value);
}

// PS479-487 /518-521. per_object_zw is cb1[0].zw, scale from unit depth to
// ray-plane widths; all depth/radius/MFP distance units must agree. The outer
// radius uses dx only. Positive finite widths/inverses are a qualified domain,
// not a claim that original gameplay prohibited all other camera configurations.
qcm_skin_sss_Footprint qcm_skin_sss_footprint(float4 stable6, float2 per_object_zw, float center_depth, float outer_radius_scale) {
    uint result_issues = 0u;
    float2 result_width = ((float2)(0.0));
    float2 result_inverse_width = ((float2)(0.0));
    float result_inner_radius = 0.0;
    float result_outer_radius = 0.0;
    if (!qcm_skin_sss_finite4(stable6) || !qcm_skin_sss_finite2(per_object_zw) ||
        !qcm_skin_sss_finite(center_depth) || !qcm_skin_sss_finite(outer_radius_scale)) {
        result_issues = qcm_skin_sss_issue_nonfinite;
        return qcm_skin_sss_Footprint_make(result_issues, result_width, result_inverse_width, result_inner_radius, result_outer_radius);
    }
    if (any(stable6.zw <= ((float2)(0.0))) || center_depth <= 0.0 || outer_radius_scale < 0.0) {
        result_issues = qcm_skin_sss_issue_footprint;
        return qcm_skin_sss_Footprint_make(result_issues, result_width, result_inverse_width, result_inner_radius, result_outer_radius);
    }
    result_width = per_object_zw * center_depth;
    if (!qcm_skin_sss_finite2(result_width) || any(result_width <= ((float2)(0.0)))) {
        result_issues = qcm_skin_sss_issue_footprint;
        return qcm_skin_sss_Footprint_make(result_issues, result_width, result_inverse_width, result_inner_radius, result_outer_radius);
    }
    result_inverse_width = ((float2)(1.0)) / result_width;
    precise float area0 = stable6.w * stable6.z;
    precise float area1 = area0 * result_width.x;
    precise float area = area1 * result_width.y;
    result_outer_radius = outer_radius_scale * result_width.x;
    if (!qcm_skin_sss_finite2(result_inverse_width) || !qcm_skin_sss_finite(area0) ||
        !qcm_skin_sss_finite(area1) || !qcm_skin_sss_finite(area) || area < 0.0 ||
        !qcm_skin_sss_finite(result_outer_radius)) {
        result_issues = qcm_skin_sss_issue_footprint;
        return qcm_skin_sss_Footprint_make(result_issues, result_width, result_inverse_width, result_inner_radius, result_outer_radius);
    }
    result_inner_radius = sqrt(area) * 0.5;
    if (!qcm_skin_sss_finite(result_inner_radius)) { result_issues = qcm_skin_sss_issue_footprint; }
    return qcm_skin_sss_Footprint_make(result_issues, result_width, result_inverse_width, result_inner_radius, result_outer_radius);
}

// PS488-517 /528-551. Exact grouped source CDF, not Gaussian or ideal exact1/3.
qcm_skin_sss_RGB qcm_skin_sss_cdf(float3 q, float radius) {
    uint result_issues = 0u;
    float3 result_rgb = ((float3)(0.0));
    if (!qcm_skin_sss_finite3(q) || !qcm_skin_sss_finite(radius) ||
        any(q <= ((float3)(0.0))) || radius < 0.0) {
        result_issues = qcm_skin_sss_issue_cdf_endpoint;
        return qcm_skin_sss_RGB_make(result_issues, result_rgb);
    }
    precise float3 qa = q * asfloat(0xbfb8aa3bu);
    precise float3 qb = q * asfloat(0xbef6384fu);
    precise float3 xa = radius * qa;
    precise float3 xb = radius * qb;
    if (!qcm_skin_sss_finite3(xa) || !qcm_skin_sss_finite3(xb)) {
        result_issues = qcm_skin_sss_issue_cdf_endpoint;
        return qcm_skin_sss_RGB_make(result_issues, result_rgb);
    }
    precise float3 a = exp2(xa) * 0.25;
    precise float3 b = exp2(xb) * 0.75;
    result_rgb = (((float3)(1.0)) - a) - b;
    if (!qcm_skin_sss_finite3(result_rgb)) { result_issues = qcm_skin_sss_issue_cdf_endpoint; }
    return qcm_skin_sss_RGB_make(result_issues, result_rgb);
}

// PS522-613. Original saturate(p0), min(1,p1), saturate(delta), count conversion,
// MFP channel mixture and guarded inverse scales. No arbitrary count cap. The
// conversion is admitted only below2^31, preserving signed sitofp/nuw/nsw loop
// domain. A computed count0 is a supported native branch, not acceptance of SSS.
qcm_skin_sss_Interval qcm_skin_sss_interval(qcm_skin_sss_Profile profile, qcm_skin_sss_Footprint footprint, float count_control, float depth_reject_scale) {
    uint result_issues = 0u;
    float3 result_p0 = ((float3)(0.0));
    float3 result_p1 = ((float3)(0.0));
    float3 result_delta = ((float3)(0.0));
    float3 result_channel_weight = ((float3)(0.0));
    uint result_count = 0u;
    float result_inverse_count = 0.0;
    float result_scale_per_sample = 0.0;
    float result_depth_inverse = 0.0;
    result_issues = profile.issues | footprint.issues;
    if (!profile.enabled) { result_issues |= qcm_skin_sss_issue_inactive_call; }
    if (!qcm_skin_sss_finite(count_control) || !qcm_skin_sss_finite(depth_reject_scale)) {
        result_issues |= qcm_skin_sss_issue_nonfinite;
    }
    if (result_issues != 0u) { return qcm_skin_sss_Interval_make(result_issues, result_p0, result_p1, result_delta, result_channel_weight, result_count, result_inverse_count, result_scale_per_sample, result_depth_inverse); }
    qcm_skin_sss_RGB c0 = qcm_skin_sss_cdf(profile.q, footprint.inner_radius);
    qcm_skin_sss_RGB c1 = qcm_skin_sss_cdf(profile.q, footprint.outer_radius);
    result_issues |= c0.issues | c1.issues;
    if (result_issues != 0u) { return qcm_skin_sss_Interval_make(result_issues, result_p0, result_p1, result_delta, result_channel_weight, result_count, result_inverse_count, result_scale_per_sample, result_depth_inverse); }
    result_p0 = clamp(c0.rgb, ((float3)(0.0)), ((float3)(1.0)));
    result_p1 = min(((float3)(1.0)), c1.rgb);
    result_delta = clamp(result_p1 - result_p0, ((float3)(0.0)), ((float3)(1.0)));
    precise float max_delta = max(result_delta.x, max(result_delta.y, result_delta.z));
    precise float count_value = max_delta * count_control;
    if (!qcm_skin_sss_finite(count_value) || count_value < 0.0 ||
        count_value >= asfloat(0x4f000000u)) {
        result_issues |= qcm_skin_sss_issue_conversion;
        return qcm_skin_sss_Interval_make(result_issues, result_p0, result_p1, result_delta, result_channel_weight, result_count, result_inverse_count, result_scale_per_sample, result_depth_inverse);
    }
    result_count = uint(count_value);
    precise float inverse_count = 1.0 / float(result_count);
    result_inverse_count = select(result_count != 0u, inverse_count, 0.0);
    result_scale_per_sample = result_inverse_count * asfloat(0x3d22f983u);
    precise float msum = (profile.mfp.y + profile.mfp.x) + profile.mfp.z;
    if (msum > asfloat(0x38d1b717u)) {
        result_channel_weight = profile.mfp / msum;
    } else {
        result_channel_weight = ((float3)(asfloat(0x3eaaaaabu)));
    }
    precise float max_mfp = max(profile.mfp.x, max(profile.mfp.y, profile.mfp.z));
    precise float ds = max_mfp * depth_reject_scale;
    if (!qcm_skin_sss_finite(msum) || !qcm_skin_sss_finite3(result_channel_weight) ||
        !qcm_skin_sss_finite(ds)) {
        result_issues |= qcm_skin_sss_issue_nonfinite;
        return qcm_skin_sss_Interval_make(result_issues, result_p0, result_p1, result_delta, result_channel_weight, result_count, result_inverse_count, result_scale_per_sample, result_depth_inverse);
    }
    precise float inverse_ds = 1.0 / ds; // Original div-before-select, including its zero guard.
    result_depth_inverse = select(ds > asfloat(0x38d1b717u), inverse_ds, 0.0);
    // F32 p0/p1==1 is not fixed by an epsilon cap. count0 does not execute the
    // inverse; when looping, every selectable channel must satisfy this bound,
    // and phase additionally checks its actually computed v.
    if (any(result_p1 < ((float3)(0.0))) ||
        (result_count != 0u && (any(result_p0 >= ((float3)(1.0))) ||
                               any(result_p1 >= ((float3)(1.0)))))) {
        result_issues |= qcm_skin_sss_issue_cdf_endpoint;
    }
    if (!qcm_skin_sss_finite(result_depth_inverse) || !qcm_skin_sss_finite(result_inverse_count)) {
        result_issues |= qcm_skin_sss_issue_nonfinite;
    }
    return qcm_skin_sss_Interval_make(result_issues, result_p0, result_p1, result_delta, result_channel_weight, result_count, result_inverse_count, result_scale_per_sample, result_depth_inverse);
}

// PS606-648. Genuine R8 noise includes BOTH0 and1. Only angle/channel selection
// uses frac. Radial u is (signedFloat(i)+noise)*inverse_count, with NO frac.
qcm_skin_sss_Phase qcm_skin_sss_phase(qcm_skin_sss_Interval interval, uint index, float noise) {
    uint result_issues = 0u;
    uint result_channel = 0u;
    float result_angle = 0.0;
    float result_selector = 0.0;
    float result_u = 0.0;
    float result_v = 0.0;
    result_issues = interval.issues;
    if (!qcm_skin_sss_finite(noise) || noise < 0.0 || noise > 1.0) {
        result_issues |= qcm_skin_sss_issue_noise;
    }
    if (interval.count == 0u || interval.count > 0x7fffffffu ||
        index >= interval.count || index > 0x7fffffffu) {
        result_issues |= qcm_skin_sss_issue_conversion;
    }
    if (result_issues != 0u) { return qcm_skin_sss_Phase_make(result_issues, result_channel, result_angle, result_selector, result_u, result_v); }
    precise float fi = float(asint(index));
    precise float golden = fi * asfloat(0x3fcf1bbdu);
    result_angle = (frac(golden) + noise) * asfloat(0x40c90fdbu);
    result_selector = frac(golden + noise);
    precise float green_threshold = interval.channel_weight.y + interval.channel_weight.x;
    uint gb = select(result_selector < green_threshold, 1u, 2u);
    result_channel = select(result_selector < interval.channel_weight.x, 0u, gb);
    result_u = (fi + noise) * interval.inverse_count;
    precise float one_minus_p0 = 1.0 - interval.p0[result_channel];
    precise float u_delta = result_u * interval.delta[result_channel];
    result_v = one_minus_p0 - u_delta;
    if (!qcm_skin_sss_finite(result_angle) || !qcm_skin_sss_finite(result_selector) ||
        !qcm_skin_sss_finite(result_u) || !qcm_skin_sss_finite(result_v) ||
        result_u < 0.0 || result_u > 1.0 || result_v <= 0.0 || result_v > 1.0) {
        result_issues |= qcm_skin_sss_issue_inverse;
    }
    return qcm_skin_sss_Phase_make(result_issues, result_channel, result_angle, result_selector, result_u, result_v);
}

// PS649-668. Retains original rounded coefficients, base2 Exp/Log and grouping.
// Actual v>0 and every inverse intermediate must be finite. No noise/CDF repair.
qcm_skin_sss_Scalar qcm_skin_sss_inverse_cdf(float v, float q) {
    uint result_issues = 0u;
    float result_value = 0.0;
    if (!qcm_skin_sss_finite(v) || !qcm_skin_sss_finite(q) ||
        v <= 0.0 || v > 1.0 || q <= 0.0) {
        result_issues = qcm_skin_sss_issue_inverse;
        return qcm_skin_sss_Scalar_make(result_issues, result_value);
    }
    precise float a = v * 4.0;
    precise float b = v * 2.0;
    precise float c = sqrt((a * v) + 1.0);
    precise float d = b + c;
    precise float e = (a * d) + 1.0;
    if (!qcm_skin_sss_finite(e) || e <= 0.0) {
        result_issues = qcm_skin_sss_issue_inverse;
        return qcm_skin_sss_Scalar_make(result_issues, result_value);
    }
    precise float f = exp2(log2(e) * asfloat(0xbeaaaaabu));
    precise float g = (f * f) * e;
    precise float h = (f + 1.0) + g;
    precise float reciprocal_v = 0.25 / v;
    precise float j = h * reciprocal_v;
    if (!qcm_skin_sss_finite(f) || !qcm_skin_sss_finite(g) || !qcm_skin_sss_finite(h) ||
        !qcm_skin_sss_finite(reciprocal_v) || !qcm_skin_sss_finite(j) || j <= 0.0) {
        result_issues = qcm_skin_sss_issue_inverse;
        return qcm_skin_sss_Scalar_make(result_issues, result_value);
    }
    result_value = (log2(j) * asfloat(0x40051592u)) / q;
    if (!qcm_skin_sss_finite(result_value)) { result_issues = qcm_skin_sss_issue_inverse; }
    return qcm_skin_sss_Scalar_make(result_issues, result_value);
}

// PS669-713 /757-763. Provides a UV and pre-rejection weight for caller reads.
// Center UV and widths come from original sample-grid/camera inputs or an
// explicitly authored equivalent; this function binds no textures or MS target.
qcm_skin_sss_Sample qcm_skin_sss_sample(qcm_skin_sss_Profile profile, qcm_skin_sss_Footprint footprint, qcm_skin_sss_Interval interval, float2 center_uv, uint index, float noise) {
    uint result_issues = 0u;
    uint result_channel = 0u;
    float result_radial_u = 0.0;
    float result_v = 0.0;
    float result_radius = 0.0;
    float2 result_uv = ((float2)(0.0));
    float3 result_pre_weight = ((float3)(0.0));
    float3 result_pdf = ((float3)(0.0));
    result_issues = profile.issues | footprint.issues | interval.issues;
    if (!qcm_skin_sss_finite2(center_uv)) { result_issues |= qcm_skin_sss_issue_nonfinite; }
    if (result_issues != 0u) { return qcm_skin_sss_Sample_make(result_issues, result_channel, result_radial_u, result_v, result_radius, result_uv, result_pre_weight, result_pdf); }
    qcm_skin_sss_Phase phase = qcm_skin_sss_phase(interval, index, noise);
    result_issues |= phase.issues;
    if (result_issues != 0u) { return qcm_skin_sss_Sample_make(result_issues, result_channel, result_radial_u, result_v, result_radius, result_uv, result_pre_weight, result_pdf); }
    result_channel = phase.channel;
    result_radial_u = phase.u;
    result_v = phase.v;
    qcm_skin_sss_Scalar radius = qcm_skin_sss_inverse_cdf(phase.v, profile.q[phase.channel]);
    result_issues |= radius.issues;
    if (result_issues != 0u) { return qcm_skin_sss_Sample_make(result_issues, result_channel, result_radial_u, result_v, result_radius, result_uv, result_pre_weight, result_pdf); }
    result_radius = radius.value;
    precise float ra = result_radius * asfloat(0xbfb8aa3bu);
    precise float rb = result_radius * asfloat(0xbef6384fu);
    precise float3 exponent_a = ra * profile.q;
    precise float3 exponent_b = rb * profile.q;
    if (!qcm_skin_sss_finite3(exponent_a) || !qcm_skin_sss_finite3(exponent_b)) {
        result_issues |= qcm_skin_sss_issue_pdf;
        return qcm_skin_sss_Sample_make(result_issues, result_channel, result_radial_u, result_v, result_radius, result_uv, result_pre_weight, result_pdf);
    }
    precise float3 response = exp2(exponent_b) + exp2(exponent_a);
    precise float3 delta_reciprocal = ((float3)(1.0)) / interval.delta;
    precise float3 inverse_delta = select(interval.delta > ((float3)(0.0)), delta_reciprocal, ((float3)(0.0))); // Original division before select.
    result_pdf = ((response * profile.q) * asfloat(0x3d22f983u)) * inverse_delta;
    precise float mixed_pdf = dot(interval.channel_weight, result_pdf);
    if (!qcm_skin_sss_finite3(result_pdf) || !qcm_skin_sss_finite(mixed_pdf) || mixed_pdf < 0.0) {
        result_issues |= qcm_skin_sss_issue_pdf;
        return qcm_skin_sss_Sample_make(result_issues, result_channel, result_radial_u, result_v, result_radius, result_uv, result_pre_weight, result_pdf);
    }
    precise float pdf_reciprocal = 1.0 / mixed_pdf;
    precise float inverse_pdf = select(mixed_pdf > 0.0, pdf_reciprocal, 0.0);
    precise float scale = inverse_pdf * interval.scale_per_sample;
    result_pre_weight = (scale * profile.q) * response;
    precise float sine = sin(phase.angle);
    precise float cosine = cos(phase.angle);
    precise float offset_x = (cosine * footprint.inverse_width.x) * result_radius;
    precise float offset_y = (sine * footprint.inverse_width.y) * result_radius;
    result_uv = float2(offset_x + center_uv.x, offset_y + center_uv.y);
    if (!qcm_skin_sss_finite3(result_pre_weight) || !qcm_skin_sss_finite2(result_uv) ||
        any(result_pre_weight < ((float3)(0.0)))) {
        result_issues |= qcm_skin_sss_issue_pdf;
    }
    return qcm_skin_sss_Sample_make(result_issues, result_channel, result_radial_u, result_v, result_radius, result_uv, result_pre_weight, result_pdf);
}

// PS714-732. Saturate/UMin are ORIGINAL diffuse load mapping. Neighbor diffuse
// is t2 Texture2DMS sample0, not center sampleIndex or an MS average. The depth
// read keeps sample.uv UNCLAMPED at LOD1 with native s3 packed0x1509 default
// MIN_MAG_LINEAR_MIP_POINT /CLAMP U,V,W. Actual root/bias are outside this core.
qcm_skin_sss_NeighborAddress qcm_skin_sss_neighbor_address(qcm_skin_sss_Sample sample_value, float2 stable_grid_xy) {
    uint result_issues = 0u;
    uint2 result_grid_pixel = ((uint2)(0u));
    uint2 result_diffuse_pixel = ((uint2)(0u));
    uint result_diffuse_sample = 0u;
    result_issues = sample_value.issues;
    if (!qcm_skin_sss_finite2(stable_grid_xy) || any(stable_grid_xy < ((float2)(1.0))) ||
        any(stable_grid_xy >= ((float2)(asfloat(0x4f000000u))))) {
        result_issues |= qcm_skin_sss_issue_conversion;
    }
    if (result_issues != 0u) { return qcm_skin_sss_NeighborAddress_make(result_issues, result_grid_pixel, result_diffuse_pixel, result_diffuse_sample); }
    uint2 dimensions = ((uint2)(stable_grid_xy));
    precise float2 uv_saturated = clamp(sample_value.uv, ((float2)(0.0)), ((float2)(1.0)));
    uint2 coordinate = ((uint2)(uv_saturated * stable_grid_xy));
    result_grid_pixel = min(coordinate, dimensions - ((uint2)(1u)));
    result_diffuse_pixel = result_grid_pixel >> ((uint2)(1u));
    result_diffuse_sample = 0u;
    return qcm_skin_sss_NeighborAddress_make(result_issues, result_grid_pixel, result_diffuse_pixel, result_diffuse_sample);
}

// PS751-756. Depths must be decoded abs values in ONE distance unit; neither
// clip.w nor raw depth can be mixed here. Original reject is exp2(-log2e*dd²).
qcm_skin_sss_Scalar qcm_skin_sss_depth_rejection(float center_depth, float neighbor_depth, float depth_inverse) {
    uint result_issues = 0u;
    float result_value = 0.0;
    if (!qcm_skin_sss_finite(center_depth) || !qcm_skin_sss_finite(neighbor_depth) ||
        !qcm_skin_sss_finite(depth_inverse) || center_depth < 0.0 ||
        neighbor_depth < 0.0 || depth_inverse < 0.0) {
        result_issues = qcm_skin_sss_issue_depth;
        return qcm_skin_sss_Scalar_make(result_issues, result_value);
    }
    precise float dd = abs(center_depth - neighbor_depth) * depth_inverse;
    precise float square = dd * dd;
    precise float exponent = square * asfloat(0xbfb8aa3bu);
    if (!qcm_skin_sss_finite(dd) || !qcm_skin_sss_finite(square) || !qcm_skin_sss_finite(exponent)) {
        result_issues = qcm_skin_sss_issue_depth;
        return qcm_skin_sss_Scalar_make(result_issues, result_value);
    }
    result_value = exp2(exponent);
    if (!qcm_skin_sss_finite(result_value)) { result_issues = qcm_skin_sss_issue_depth; }
    return qcm_skin_sss_Scalar_make(result_issues, result_value);
}

// Original %379..387 initializes exactly these zero algorithm accumulators.
qcm_skin_sss_Accumulation qcm_skin_sss_begin() {
    uint result_issues = 0u;
    float3 result_weighted_rgb = ((float3)(0.0));
    float3 result_rejected_norm = ((float3)(0.0));
    float3 result_ideal_norm = ((float3)(0.0));
    return qcm_skin_sss_Accumulation_make(result_issues, result_weighted_rgb, result_rejected_norm, result_ideal_norm);
}

// PS764-778. sample_diffuse is the native R11G11B10_FLOAT sample0 LOAD result,
// finite nonnegative radiance; never RGBA8/sRGB or precombined lit+specular RGB.
qcm_skin_sss_Accumulation qcm_skin_sss_accumulate(qcm_skin_sss_Accumulation accumulation, qcm_skin_sss_Sample sample_value, qcm_skin_sss_Scalar rejection, float3 sample_diffuse) {
    uint result_issues = accumulation.issues;
    float3 result_weighted_rgb = accumulation.weighted_rgb;
    float3 result_rejected_norm = accumulation.rejected_norm;
    float3 result_ideal_norm = accumulation.ideal_norm;
    result_issues |= sample_value.issues | rejection.issues;
    if (!qcm_skin_sss_finite3(sample_diffuse) || any(sample_diffuse < ((float3)(0.0))) ||
        rejection.value < 0.0 || rejection.value > 1.0) {
        result_issues |= qcm_skin_sss_issue_typed_sample;
    }
    if (result_issues != 0u) { return qcm_skin_sss_Accumulation_make(result_issues, result_weighted_rgb, result_rejected_norm, result_ideal_norm); }
    precise float3 weight = rejection.value * sample_value.pre_weight;
    result_weighted_rgb = weight * sample_diffuse + accumulation.weighted_rgb;
    result_rejected_norm = weight + accumulation.rejected_norm;
    result_ideal_norm = sample_value.pre_weight + accumulation.ideal_norm;
    if (!qcm_skin_sss_finite3(result_weighted_rgb) || !qcm_skin_sss_finite3(result_rejected_norm) ||
        !qcm_skin_sss_finite3(result_ideal_norm)) {
        result_issues |= qcm_skin_sss_issue_accumulation;
    }
    return qcm_skin_sss_Accumulation_make(result_issues, result_weighted_rgb, result_rejected_norm, result_ideal_norm);
}

// PS786-837. Original div-before-select and ideal-normal correction retained.
// A count0 caller passes begin(); do NOT replace this branch with centerDiffuse:
// it still has the original per-channel p0/mass and EPS selection behavior.
qcm_skin_sss_RGB qcm_skin_sss_normalize(qcm_skin_sss_Interval interval, qcm_skin_sss_Accumulation accumulation, float3 center_diffuse) {
    uint result_issues = 0u;
    float3 result_rgb = ((float3)(0.0));
    result_issues = interval.issues | accumulation.issues;
    if (!qcm_skin_sss_finite3(center_diffuse) || any(center_diffuse < ((float3)(0.0)))) {
        result_issues |= qcm_skin_sss_issue_typed_sample;
    }
    if (result_issues != 0u) { return qcm_skin_sss_RGB_make(result_issues, result_rgb); }
    precise float3 eps = ((float3)(asfloat(0x38d1b717u)));
    precise float3 correction_division = interval.delta / accumulation.ideal_norm;
    precise float3 correction = select(accumulation.ideal_norm > eps, correction_division, ((float3)(0.0)));
    precise float3 adjusted_norm = correction * accumulation.rejected_norm;
    precise float3 average_division = accumulation.weighted_rgb / adjusted_norm;
    precise float3 average = select(adjusted_norm > eps, average_division, ((float3)(0.0)));
    precise float3 center = interval.p0 * center_diffuse;
    precise float3 scattered = average * interval.delta;
    precise float3 mixed = scattered + center;
    precise float3 mass = interval.delta + interval.p0;
    precise float3 final_division = mixed / mass;
    result_rgb = select(mass > eps, final_division, ((float3)(0.0)));
    if (!qcm_skin_sss_finite3(correction) || !qcm_skin_sss_finite3(adjusted_norm) ||
        !qcm_skin_sss_finite3(average) || !qcm_skin_sss_finite3(mixed) ||
        !qcm_skin_sss_finite3(result_rgb)) {
        result_issues |= qcm_skin_sss_issue_accumulation;
    }
    return qcm_skin_sss_RGB_make(result_issues, result_rgb);
}

// PS840-843 /4323-4331. Returns the native CORE recomposition, not Target0.
// Caller must separately provide any full-screen t6/visibility, fog/environment,
// overlays, UAV/post output or dither branches; omitting them is not completion.
qcm_skin_sss_Finish qcm_skin_sss_finish(qcm_skin_sss_Profile profile, qcm_skin_sss_RGB scattered, float3 center_diffuse, float3 scene_specular) {
    uint result_issues = 0u;
    bool result_enabled = false;
    float3 result_scattered_diffuse = ((float3)(0.0));
    float3 result_core_rgb = ((float3)(0.0));
    result_issues = profile.issues;
    result_enabled = profile.enabled;
    if (!qcm_skin_sss_finite3(center_diffuse) || !qcm_skin_sss_finite3(scene_specular)) {
        result_issues |= qcm_skin_sss_issue_nonfinite;
    }
    if (any(center_diffuse < ((float3)(0.0)))) { result_issues |= qcm_skin_sss_issue_typed_sample; }
    if (result_issues != 0u) { return qcm_skin_sss_Finish_make(result_issues, result_enabled, result_scattered_diffuse, result_core_rgb); }
    if (!profile.enabled) {
        // Original disabled phi is centerD; subsequent deferred select is zero.
        result_scattered_diffuse = center_diffuse;
        result_core_rgb = scene_specular;
        return qcm_skin_sss_Finish_make(result_issues, result_enabled, result_scattered_diffuse, result_core_rgb);
    }
    result_issues |= scattered.issues;
    if (result_issues != 0u) { return qcm_skin_sss_Finish_make(result_issues, result_enabled, result_scattered_diffuse, result_core_rgb); }
    result_scattered_diffuse = scattered.rgb;
    result_core_rgb = scattered.rgb * profile.compose_color + scene_specular;
    if (!qcm_skin_sss_finite3(result_core_rgb)) { result_issues |= qcm_skin_sss_issue_accumulation; }
    return qcm_skin_sss_Finish_make(result_issues, result_enabled, result_scattered_diffuse, result_core_rgb);
}