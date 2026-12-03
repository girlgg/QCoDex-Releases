// Own PS2e05 source-ordered finite class/field reference. No resources.
// requires: qcm_character_local, qcm_character_uv_and_instance
// Input origin1 is an authored original-semantic endpoint, never a native capture.
// A packet with computed!=1 or issues!=0 must not be consumed.
uint qcm_character_2e05_frame_gate(uint3 g) {
    if (g.x!=1u) { return qcm_character_MISSING; }
    if (g.y!=1u || g.z!=1u) { return qcm_character_UNSUPPORTED; }
    return 0u;
}
struct qcm_Character2e05Screen {
    float2 scaled118;
    float2 screen238;
    float3 position268;
    uint computed;
    uint issues;
};
// F413..416,548..585. SV position.w is its original reciprocal-W
// semantic; the engine fragment builtin is only the explicitly qualified cut.
qcm_Character2e05Screen qcm_character_2e05_screen(float3 position105, float camera9_x,
    float2 camera8_zw, float3 scene134, float3 scene135,
    float3 scene136, uint3 gate) {
    qcm_Character2e05Screen r = (qcm_Character2e05Screen)0;
    r.issues=qcm_character_2e05_frame_gate(gate);
    if (!qcm_character_finite3(position105) || !qcm_character_finite(camera9_x)
        || !qcm_character_finite2(camera8_zw) || !qcm_character_finite3(scene134)
        || !qcm_character_finite3(scene135) || !qcm_character_finite3(scene136)) {
        r.issues=r.issues|qcm_character_NONFINITE; return r;
    }
    if (r.issues!=0u) { return r; }
    precise float x118 = camera9_x*position105.x;
    precise float y119 = camera9_x*position105.y;
    precise float x238 = camera8_zw.x*x118;
    precise float x239 = x238*2.0;
    precise float y240 = camera8_zw.y*y119;
    precise float y241 = y240*2.0;
    precise float x242 = 1.0-x239;
    precise float y243 = 1.0-y241;
    precise float3 a248 = scene134*x242;
    precise float3 b255 = scene135*y243;
    precise float3 first262 = scene136+a248;
    precise float3 sum263 = first262+b255;
    precise float3 position268 = sum263*position105.z;
    precise float negative269 = asfloat(0x80000000u)-position268.x;
    precise float negative271 = asfloat(0x80000000u)-position268.y;
    if (!qcm_character_finite2(float2(x118, y119))
        || !qcm_character_finite4(float4(x238, x239, y240, y241))
        || !qcm_character_finite2(float2(x242, y243))
        || !qcm_character_finite3(a248) || !qcm_character_finite3(b255)
        || !qcm_character_finite3(first262) || !qcm_character_finite3(sum263)
        || !qcm_character_finite3(position268) || !qcm_character_finite(negative269)
        || !qcm_character_finite(negative271)) {
        r.issues=qcm_character_NONFINITE; return r;
    }
    r.scaled118=float2(x118, y119);
    r.screen238=float2(x238, y240);
    r.position268=position268;
    r.computed=1u;
    return r;
}
struct qcm_Character2e05View { float3 negative380; uint computed; uint issues; };
qcm_Character2e05View qcm_Character2e05View_make(float3 negative380, uint computed, uint issues) { qcm_Character2e05View result_struct = {negative380, computed, issues}; return result_struct; }
// F707..714 occurs AFTER the original four noise Loads and selected early
// global branch. Caller preserves this placement rather than folding it into screen.
qcm_Character2e05View qcm_character_2e05_view(float3 position268, uint3 gate) {
    qcm_Character2e05View r = (qcm_Character2e05View)0;
    r.issues=qcm_character_2e05_frame_gate(gate);
    if (!qcm_character_finite3(position268)) { r.issues=r.issues|qcm_character_NONFINITE; return r; }
    if (r.issues!=0u) { return r; }
    precise float length377 = dot(position268,position268);
    if (!qcm_character_finite(length377)) { r.issues=qcm_character_NONFINITE; return r; }
    if (length377<=0.0) { r.issues=qcm_character_DOMAIN; return r; }
    precise float reciprocal378 = rsqrt(length377);
    precise float3 positive379 = reciprocal378*position268;
    precise float3 negative380 = ((float3)(asfloat(0x80000000u)))-positive379;
    if (!qcm_character_finite(reciprocal378) || !qcm_character_finite3(positive379)
        || !qcm_character_finite3(negative380)) { r.issues=qcm_character_NONFINITE; return r; }
    r.negative380=negative380; r.computed=1u; return r;
}
struct qcm_Character2e05BaseClass { uint flags294; uint computed; uint issues; };
// F601..607 original camera5/TEXCOORD6 class producer, BEFORE class/sample/noise.
qcm_Character2e05BaseClass qcm_character_2e05_base_class(float camera5_x, float texcoord6_x85,
    uint3 gate) {
    qcm_Character2e05BaseClass r = (qcm_Character2e05BaseClass)0;
    r.issues=qcm_character_2e05_frame_gate(gate);
    if (!qcm_character_finite(camera5_x) || !qcm_character_finite(texcoord6_x85)) {
        r.issues=r.issues|qcm_character_NONFINITE; return r;
    }
    if (r.issues!=0u) { return r; }
    bool camera291 = camera5_x!=0.0;
    uint base292 = select(camera291, 64u, 0u);
    uint with293 = base292|256u;
    bool condition213 = texcoord6_x85<=asfloat(0x80000000u);
    uint flags294 = select(condition213, with293, base292);
    r.flags294=flags294; r.computed=1u; return r;
}
struct qcm_Character2e05SceneClass {
    uint classification313;
    uint requests_t81;
    uint computed;
    uint issues;
};
struct qcm_Character2e05ObjectBasis {
    float3 normal273;
    float3 bitangent285;
    uint computed;
    uint issues;
};
// F586..600: OBJECT_NORMAL times face sign; original cross OBJECT_NORMAL ×
// OBJECT_TANGENT then Tw. This span has NO normalization and NO face sign on B.
qcm_Character2e05ObjectBasis qcm_character_2e05_object_basis(float3 normal65, float4 tangent61,
    float face197, uint3 gate) {
    qcm_Character2e05ObjectBasis r = (qcm_Character2e05ObjectBasis)0;
    r.issues=qcm_character_2e05_frame_gate(gate);
    if (!qcm_character_finite3(normal65) || !qcm_character_finite4(tangent61)
        || !qcm_character_finite(face197)) { r.issues=r.issues|qcm_character_NONFINITE; return r; }
    if (r.issues!=0u) { return r; }
    precise float3 normal273 = normal65*face197;
    precise float a276 = normal65.y*tangent61.z;
    precise float b277 = normal65.z*tangent61.y;
    precise float x278 = a276-b277;
    precise float a279 = normal65.z*tangent61.x;
    precise float b280 = normal65.x*tangent61.z;
    precise float y281 = a279-b280;
    precise float a282 = normal65.x*tangent61.y;
    precise float b283 = normal65.y*tangent61.x;
    precise float z284 = a282-b283;
    precise float3 bitangent285 = float3(x278, y281, z284)*tangent61.w;
    if (!qcm_character_finite3(normal273) || !qcm_character_finite4(float4(a276, b277, x278, a279))
        || !qcm_character_finite4(float4(b280, y281, a282, b283)) || !qcm_character_finite(z284)
        || !qcm_character_finite3(bitangent285)) { r.issues=qcm_character_NONFINITE; return r; }
    r.normal273=normal273; r.bitangent285=bitangent285; r.computed=1u;
    return r;
}
// F608..633. The optional t81 sample is a distinct runtime texture, not R81.
// This plan exposes its actual branch; no sample value is replaced with zero.
qcm_Character2e05SceneClass qcm_character_2e05_scene_class_plan(uint scene24_first, uint3 gate) {
    qcm_Character2e05SceneClass r = (qcm_Character2e05SceneClass)0;
    r.issues=qcm_character_2e05_frame_gate(gate);
    if (r.issues!=0u) { return r; }
    uint mode297 = scene24_first&12u;
    bool equal298 = mode297==4u;
    uint low299 = scene24_first&3u;
    bool nonzero300 = low299!=0u;
    bool request301 = equal298 && nonzero300;
    r.requests_t81=select(request301, 1u, 0u);
    if (!request301) {
        bool neq310 = mode297!=4u;
        bool value311 = neq310 && nonzero300;
        r.classification313=select(value311, 1u, 0u);
        r.computed=1u;
    }
    return r;
}
// F618..623. Only an actually requested t81/space2 R sample enters this leaf.
// It is not material R81 and is not a provided classification result.
qcm_Character2e05SceneClass qcm_character_2e05_scene_class_finish(qcm_Character2e05SceneClass plan,
    float sample304, float scene348_x) {
    qcm_Character2e05SceneClass r = plan;
    if (r.issues!=0u) { return r; }
    if (r.requests_t81==0u) { return r; }
    if (!qcm_character_finite(sample304) || !qcm_character_finite(scene348_x)) {
        r.issues=qcm_character_NONFINITE; return r;
    }
    precise float difference305 = 1.0-sample304;
    if (!qcm_character_finite(difference305)) { r.issues=qcm_character_NONFINITE; return r; }
    r.classification313=select(difference305<scene348_x, 1u, 0u);
    r.computed=1u;
    return r;
}
struct qcm_Character2e05NoiseRequest {
    int2 coordinate328;
    uint layer333;
    uint computed;
    uint issues;
};
// F638..654. Original loop has exactly four iterations. These are request
// coordinates, never a provided Random[]/completed sample replacement.
qcm_Character2e05NoiseRequest qcm_character_2e05_noise_request(float2 scaled118, uint index316,
    float scene39_z, uint3 gate) {
    qcm_Character2e05NoiseRequest r = (qcm_Character2e05NoiseRequest)0;
    r.issues=qcm_character_2e05_frame_gate(gate);
    if (!qcm_character_finite2(scaled118) || !qcm_character_finite(scene39_z)) {
        r.issues=r.issues|qcm_character_NONFINITE; return r;
    }
    if (r.issues!=0u) { return r; }
    // Exact finite fptosi domain. No clamp/wrapping or replacement coordinate.
    if (any(scaled118<((float2)(-2147483648.0)))
        || any(scaled118>=((float2)(2147483648.0))) || index316>=4u) {
        r.issues=qcm_character_DOMAIN; return r;
    }
    int2 integer317 = ((int2)(scaled118));
    precise float2 float319 = ((float2)(integer317));
    precise float index321 = float(index316);
    precise float offset322 = index321*asfloat(0x42c13faau);
    precise float offset323 = index321*asfloat(0x4291e10eu);
    precise float x324 = offset322+float319.x;
    precise float y325 = offset323+float319.y;
    // LLVM frem has truncating-quotient sign semantics; WGSL '%' matches this
    // declared finite reference. It is not frac or Euclidean modulo.
    precise float x326 = x324%128.0;
    precise float y327 = y325%128.0;
    precise float layer332 = scene39_z%64.0;
    if (!qcm_character_finite4(float4(offset322, offset323, x324, y325))
        || !qcm_character_finite3(float3(x326, y327, layer332))) {
        r.issues=qcm_character_NONFINITE; return r;
    }
    if (x326<0.0 || x326>=128.0 || y327<0.0 || y327>=128.0
        || layer332<0.0 || layer332>=64.0) { r.issues=qcm_character_DOMAIN; return r; }
    r.coordinate328=int2(int(x326), int(y327));
    r.layer333=uint(layer332);
    r.computed=1u;
    return r;
}
struct qcm_Character2e05PreField {
    float3 diffuse3023;
    float3 mfp3027;
    uint computed;
    uint issues;
};
// F2443..2490 selected R8.x sign-clear produces ORIGINAL Side1878 literal0.
// A sign-set profile requires its actual descriptor/remap/sample producer.
// F3784..3809 preserves both executed luminance dots. Early flags294/340 are
// independent already-calculated producers; this leaf does not repeat them.
qcm_Character2e05PreField qcm_character_2e05_pre_field(float3 diffuse2971, float3 mfp3005,
    float instance2942, uint r8_x, uint classification313,
    uint scene24_second,
    uint3 gate) {
    qcm_Character2e05PreField r = (qcm_Character2e05PreField)0;
    r.issues=qcm_character_2e05_frame_gate(gate);
    if (!qcm_character_finite3(diffuse2971) || !qcm_character_finite3(mfp3005)
        || !qcm_character_finite(instance2942)) { r.issues=r.issues|qcm_character_NONFINITE; return r; }
    if ((r8_x&0x80000000u)!=0u) { r.issues=r.issues|qcm_character_UNSUPPORTED; }
    if (classification313>1u) { r.issues=r.issues|qcm_character_DOMAIN; }
    if (r.issues!=0u) { return r; }
    precise float side1878 = 0.0; // exact sign-clear original phi, not missing-input default
    precise float combined3009 = instance2942+side1878;
    precise float3 weights = float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u));
    precise float luma3010 = dot(diffuse2971,weights);
    precise float red3011 = select(classification313!=0u, combined3009, diffuse2971.x);
    precise float green3012 = select(classification313!=0u, luma3010, diffuse2971.y);
    precise float blue3013 = select(classification313!=0u, 1.0, diffuse2971.z);
    precise float3 cd3023 = float3(red3011, green3012, blue3013);
    if ((scene24_second&16u)!=0u) {
        cd3023=float3(max(diffuse2971.x,combined3009), max(diffuse2971.y,combined3009), max(diffuse2971.z,combined3009));
    }
    precise float luma3026 = dot(mfp3005,weights);
    precise float3 mfp3027 = select(classification313!=0u, ((float3)(luma3026)), mfp3005);
    if (!qcm_character_finite(combined3009) || !qcm_character_finite(luma3010)
        || !qcm_character_finite3(cd3023) || !qcm_character_finite(luma3026)
        || !qcm_character_finite3(mfp3027)) { r.issues=qcm_character_NONFINITE; return r; }
    r.diffuse3023=cd3023; r.mfp3027=mfp3027;
    r.computed=1u;
    return r;
}
struct qcm_Character2e05MsRequest {
    int2 coordinate3037;
    uint sample108;
    uint required;
    uint computed;
    uint issues;
};
// F3810..3821: t94 byte-space1 is independent of every material-record R94.
qcm_Character2e05MsRequest qcm_character_2e05_ms_request(uint frame3031, float2 scaled118,
    uint sample108, uint3 shape, uint3 gate) {
    qcm_Character2e05MsRequest r = (qcm_Character2e05MsRequest)0;
    r.issues=qcm_character_2e05_frame_gate(gate);
    r.sample108=sample108;
    r.required=select((frame3031&229376u)!=0u, 1u, 0u);
    if (r.issues!=0u) { return r; }
    if (r.required==0u) { r.computed=1u; return r; }
    if (!qcm_character_finite2(scaled118)) { r.issues=qcm_character_NONFINITE; return r; }
    if (any(scaled118<((float2)(0.0))) || any(scaled118>=((float2)(4294967296.0)))) {
        r.issues=qcm_character_DOMAIN; return r;
    }
    uint2 pixel3035 = ((uint2)(scaled118));
    uint2 grid3037 = pixel3035>>((uint2)(1u));
    if (any(grid3037>=shape.xy) || sample108>=shape.z
        || any(grid3037>((uint2)(2147483647u)))) { r.issues=qcm_character_DOMAIN; return r; }
    r.coordinate3037=((int2)(grid3037)); r.computed=1u;
    return r;
}
struct qcm_Character2e05Class {
    uint derived3056;
    float coverage3057;
    uint class3058;
    uint computed;
    uint issues;
};
// F3822..3842. Only the consumed R channel is finite-qualified.
qcm_Character2e05Class qcm_character_2e05_class_result(qcm_Character2e05MsRequest request,
    float sample3040, uint derived340) {
    qcm_Character2e05Class r = (qcm_Character2e05Class)0;
    r.issues=request.issues;
    if (request.computed!=1u) { r.issues=r.issues|qcm_character_MISSING; }
    if (r.issues!=0u) { return r; }
    r.derived3056=derived340;
    if (request.required==0u) { r.computed=1u; return r; }
    if (!qcm_character_finite(sample3040)) { r.issues=qcm_character_NONFINITE; return r; }
    precise float scaled3041 = sample3040*255.0;
    if (!qcm_character_finite(scaled3041)) { r.issues=qcm_character_NONFINITE; return r; }
    if (scaled3041<0.0 || scaled3041>=4294967296.0) { r.issues=qcm_character_DOMAIN; return r; }
    uint integer3042 = uint(scaled3041);
    uint class3043 = integer3042&7u;
    uint shifted3044 = class3043<<2u;
    uint base3045 = shifted3044|derived340;
    uint mask3046 = integer3042&5u;
    bool extra3049 = (mask3046==1u) || (class3043==5u);
    uint extra3050 = select(extra3049, 2u, 0u);
    uint flags3051 = base3045|extra3050;
    uint low3052 = integer3042&3u;
    precise float coverage3054 = select(low3052==1u, 1.0, 0.0);
    r.derived3056=flags3051; r.coverage3057=coverage3054; r.class3058=class3043;
    r.computed=1u;
    return r;
}
struct qcm_Character2e05FieldPlan {
    float2 uv3085;
    float source_position272;
    uint executed;
    uint requests_height;
    uint class3058;
    float coverage3057;
    uint computed;
    uint issues;
};
// F3843..3875. Field mask237632 is distinct from class mask229376.
// An active field can be geometrically outside without requesting a texture.
qcm_Character2e05FieldPlan qcm_character_2e05_field_plan(uint frame3031, float3 position268,
    float2 camera6_first, float3 scene484, qcm_Character2e05Class class_result,
    uint3 gate) {
    qcm_Character2e05FieldPlan r = (qcm_Character2e05FieldPlan)0;
    r.issues=qcm_character_2e05_frame_gate(gate)|class_result.issues;
    if (class_result.computed!=1u) { r.issues=r.issues|qcm_character_MISSING; }
    r.source_position272=position268.z;
    r.coverage3057=class_result.coverage3057; r.class3058=class_result.class3058;
    r.executed=select((frame3031&237632u)!=0u, 1u, 0u);
    if (r.issues!=0u) { return r; }
    if (r.executed==0u) { r.computed=1u; return r; }
    if (!qcm_character_finite3(position268) || !qcm_character_finite2(camera6_first)
        || !qcm_character_finite3(scene484)) { r.issues=qcm_character_NONFINITE; return r; }
    precise float2 position3065 = camera6_first+position268.xy;
    precise float2 scaled3069 = position3065*scene484.z;
    precise float2 field3073 = scaled3069+scene484.xy;
    precise float2 centered3074 = field3073+((float2)(-0.5));
    precise float2 absolute3077 = abs(centered3074);
    bool inside3081 = all(absolute3077<((float2)(0.5)));
    bool notclass4 = class_result.class3058!=4u;
    if (!qcm_character_finite2(position3065) || !qcm_character_finite2(scaled3069)
        || !qcm_character_finite2(field3073) || !qcm_character_finite2(centered3074)
        || !qcm_character_finite2(absolute3077)) { r.issues=qcm_character_NONFINITE; return r; }
    r.requests_height=select(notclass4 && inside3081, 1u, 0u);
    if (r.requests_height!=0u) { r.uv3085=clamp(field3073,((float2)(0.0)),((float2)(1.0))); }
    r.computed=1u;
    return r;
}
// Official LegacyF32ToF16 RTZ finite normal-output / signed-zero reference.
// Exact word producer, no generic pack2x16float substitution or authored half.
// Native opcode130 behavior outside this domain and backend equivalence remain open.
struct qcm_Character2e05HalfRtz { uint word; uint computed; uint issues; };
qcm_Character2e05HalfRtz qcm_Character2e05HalfRtz_make(uint word, uint computed, uint issues) { qcm_Character2e05HalfRtz result_struct = {word, computed, issues}; return result_struct; }
qcm_Character2e05HalfRtz qcm_character_2e05_half_rtz(uint input_word) {
    uint magnitude = input_word&0x7fffffffu;
    if ((magnitude&0x7f800000u)==0x7f800000u) {
        return qcm_Character2e05HalfRtz_make(0u,0u,qcm_character_NONFINITE);
    }
    if (magnitude!=0u && (magnitude<0x38800000u || magnitude>0x477fe000u)) {
        return qcm_Character2e05HalfRtz_make(0u,0u,qcm_character_DOMAIN);
    }
    uint sign_word = (input_word>>16u)&32768u;
    if (magnitude==0u) { return qcm_Character2e05HalfRtz_make(sign_word,1u,0u); }
    uint exponent = (magnitude>>23u)&255u;
    uint mantissa = magnitude&0x7fffffu;
    uint half_word = sign_word|((exponent-112u)<<10u)|(mantissa>>13u);
    return qcm_Character2e05HalfRtz_make(half_word,1u,0u);
}
struct qcm_Character2e05Field {
    uint packed3138;
    uint packed3139;
    float coverage3137;
    uint computed;
    uint issues;
};
struct qcm_Character2e05Height {
    float height3098; uint positive; uint computed; uint issues;
};
// F3876..3888 actual height sample predicate and scene height arithmetic,
// BEFORE the two independent t68/t69 RGB requests.
qcm_Character2e05Height qcm_character_2e05_height(qcm_Character2e05FieldPlan plan, float height3088,
    float2 scene473_zw, float scene196_z) {
    qcm_Character2e05Height r = (qcm_Character2e05Height)0;
    r.issues=plan.issues;
    if (plan.computed!=1u) { r.issues=r.issues|qcm_character_MISSING; }
    if (r.issues!=0u) { return r; }
    if (plan.executed==0u || plan.requests_height==0u) { r.computed=1u; return r; }
    if (!qcm_character_finite(height3088)) { r.issues=qcm_character_NONFINITE; return r; }
    if (height3088<=0.0) { r.computed=1u; return r; }
    if (!qcm_character_finite2(scene473_zw) || !qcm_character_finite(scene196_z)) {
        r.issues=qcm_character_NONFINITE; return r;
    }
    precise float height3093 = scene473_zw.x*height3088;
    precise float height3095 = height3093+scene473_zw.y;
    precise float height3098 = height3095-scene196_z;
    if (!qcm_character_finite3(float3(height3093, height3095, height3098))) {
        r.issues=qcm_character_NONFINITE; return r;
    }
    r.height3098=height3098; r.positive=1u; r.computed=1u; return r;
}
// F3876..3941. Caller requests t68 RGB then t69 RGB only when height R>0.
// R/G half conversions precede height comparison/conversion, then B conversion.
qcm_Character2e05Field qcm_character_2e05_field_result(qcm_Character2e05FieldPlan plan,
    qcm_Character2e05Height height,
    float3 scatter3100, float3 absorb3104) {
    qcm_Character2e05Field r = (qcm_Character2e05Field)0;
    r.issues=plan.issues|height.issues;
    if (plan.computed!=1u) { r.issues=r.issues|qcm_character_MISSING; }
    if (height.computed!=1u) { r.issues=r.issues|qcm_character_MISSING; }
    r.packed3139=64504u;
    r.coverage3137=plan.coverage3057;
    if (r.issues!=0u) { return r; }
    if (plan.executed==0u) { r.computed=1u; return r; }
    bool absent3123 = true;
    if (plan.requests_height!=0u) {
        if (height.positive!=0u) {
            if (!qcm_character_finite3(scatter3100) || !qcm_character_finite3(absorb3104)) {
                r.issues=qcm_character_NONFINITE; return r;
            }
            precise float3 combined3107 = absorb3104+scatter3100;
            if (!qcm_character_finite3(combined3107)) { r.issues=qcm_character_NONFINITE; return r; }
            qcm_Character2e05HalfRtz red3110 = qcm_character_2e05_half_rtz(asuint(combined3107.x));
            qcm_Character2e05HalfRtz green3111 = qcm_character_2e05_half_rtz(asuint(combined3107.y));
            if ((red3110.issues|green3111.issues)!=0u) {
                r.issues=red3110.issues|green3111.issues; return r;
            }
            uint shifted3112 = green3111.word<<16u;
            uint rg3113 = shifted3112|red3110.word;
            uint height3118 = 64504u;
            uint height_issues = 0u;
            if (height.height3098>-65280.0) {
                qcm_Character2e05HalfRtz converted3116 = qcm_character_2e05_half_rtz(asuint(height.height3098));
                if (converted3116.issues!=0u) { r.issues=converted3116.issues; return r; }
                height3118=converted3116.word; height_issues=converted3116.issues;
            }
            qcm_Character2e05HalfRtz blue3119 = qcm_character_2e05_half_rtz(asuint(combined3107.z));
            if (blue3119.issues!=0u) { r.issues=blue3119.issues; return r; }
            uint shifted3120 = blue3119.word<<16u;
            uint hb3121 = shifted3120|height3118;
            r.issues=red3110.issues|green3111.issues|height_issues|blue3119.issues;
            if (r.issues!=0u) { return r; }
            r.packed3138=rg3113; r.packed3139=hb3121;
            absent3123=false;
        }
    }
    precise float height_coverage3132 = 1.0;
    if (!absent3123) {
        uint low3127 = r.packed3139&65535u;
        qcm_CharacterHalfReference decoded3128 = qcm_character_half_reference(low3127);
        if (decoded3128.issues!=0u) { r.issues=decoded3128.issues; return r; }
        precise float difference3129 = decoded3128.value-plan.source_position272;
        if (!qcm_character_finite(difference3129)) { r.issues=qcm_character_NONFINITE; return r; }
        height_coverage3132=clamp(difference3129,0.0,1.0);
    }
    precise float product3133 = height_coverage3132*plan.coverage3057;
    bool class3 = plan.class3058==3u;
    precise float coverage3135 = select(class3, 1.0, product3133);
    if (!qcm_character_finite(product3133) || !qcm_character_finite(coverage3135)) {
        r.issues=qcm_character_NONFINITE; return r;
    }
    r.coverage3137=coverage3135; r.computed=1u;
    return r;
}
struct qcm_Character2e05CameraFinish { float3 world3144; uint computed; uint issues; };
qcm_Character2e05CameraFinish qcm_Character2e05CameraFinish_make(float3 world3144, uint computed, uint issues) { qcm_Character2e05CameraFinish result_struct = {world3144, computed, issues}; return result_struct; }
// F3942..3948 second camera6 reload, independent from the field's first XY read.
qcm_Character2e05CameraFinish qcm_character_2e05_camera_finish(float3 position268, float3 camera6_second,
    uint3 gate) {
    precise float3 result3144 = camera6_second+position268;
    uint issues = qcm_character_2e05_frame_gate(gate);
    if (!qcm_character_finite3(position268) || !qcm_character_finite3(camera6_second)
        || !qcm_character_finite3(result3144)) { issues=issues|qcm_character_NONFINITE; }
    return qcm_Character2e05CameraFinish_make(result3144,select(issues==0u, 1u, 0u),issues);
}
