// requires: qcm_hair_2e3c_diffuse, qcm_hair_2e3c_s_surface, qcm_hair_2e3c_s_lighting
// Bounded two-layer PS2e3c response with file coefficients and explicit preview runtime cuts.
// No bindings, entry point, derivative, atomic, resource write or renderer interface.
// The caller must retain all executed upstream operations and qualify endpoints.
// Authored preview geometry/scene endpoints do not certify native VS/quad/runtime.

// This response implements basic C/N, mask weight and the declared Side/H
// fields. Emission, height, transmission, remap, film and extra lighting paths
// remain outside this preview implementation; these are feature exclusions.
bool qcm_hair16c_layer_supported(uint4 words, uint4 r86, bool later) {
    uint flags = words.x; uint exec = words.y;
    if ((flags&384u)!=384u || (flags&0xf004ba00u)!=0u
        || (exec&8192u)==0u || (exec&0x40420340u)!=0u
        || ((flags>>4u)&7u)>5u || (r86.x>>16u)!=257u) { return false; }
    // EXEC24 replaces emission coefficients through t8; FLAGS9 is excluded,
    // so it does not alter this supported output and is not an identity gate.
    // The supported later fold is native RGB/S mode0 + aux3. It calculates
    // local C/N/Side before retaining first G/XY/O/Side/Control at the latch.
    if (later && ((flags&3u)!=0u || ((flags>>2u)&3u)!=3u || (exec&1048576u)!=0u)) { return false; }
    return true;
}
struct qcm_Hair16cProfileInputs {
    qcm_Hair2e3cQualification own_identity_layout;
    qcm_Hair2e3cWordInput runtime_layer_count;
    qcm_Hair2e3cWordsInput r8; qcm_Hair2e3cWordsInput r9;
    qcm_Hair2e3cWordsInput r10; qcm_Hair2e3cWordsInput r85;
    qcm_Hair2e3cWordsInput r86; qcm_Hair2e3cWordsInput r88;
    qcm_Hair2e3cWordsInput r93;
};
qcm_Hair16cProfileInputs qcm_Hair16cProfileInputs_make(qcm_Hair2e3cQualification own_identity_layout, qcm_Hair2e3cWordInput runtime_layer_count, qcm_Hair2e3cWordsInput r8, qcm_Hair2e3cWordsInput r9, qcm_Hair2e3cWordsInput r10, qcm_Hair2e3cWordsInput r85, qcm_Hair2e3cWordsInput r86, qcm_Hair2e3cWordsInput r88, qcm_Hair2e3cWordsInput r93) { qcm_Hair16cProfileInputs result_struct = {own_identity_layout, runtime_layer_count, r8, r9, r10, r85, r86, r88, r93}; return result_struct; }struct qcm_Hair16cProfile {
    uint issues; qcm_Hair2e3cMaterialQualification base;
    qcm_Hair2e3cSQualification s;
};
qcm_Hair16cProfile qcm_Hair16cProfile_make(uint issues, qcm_Hair2e3cMaterialQualification base, qcm_Hair2e3cSQualification s) { qcm_Hair16cProfile result_struct = {issues, base, s}; return result_struct; }qcm_Hair16cProfile qcm_hair16c_profile(qcm_Hair16cProfileInputs p) {
    uint issues = qcm_hair_2e3c_qualification_issues(p.own_identity_layout);
    if (!p.runtime_layer_count.provided || !p.r8.provided || !p.r9.provided || !p.r10.provided
        || !p.r85.provided || !p.r86.provided || !p.r88.provided || !p.r93.provided) {
        issues=issues|qcm_hair_2e3c_issue_missing;
    }
    if (issues==0u) {
        if (p.runtime_layer_count.value!=2u
            || !qcm_hair16c_layer_supported(p.r85.value,p.r86.value,false)
            || (p.r8.value.y&0x00401000u)!=0u || (p.r8.value.y&4u)==0u
            || (p.r8.value.x&536870912u)==0u || ((p.r8.value.x>>7u)&7u)!=1u) {
            issues=qcm_hair_2e3c_issue_unsupported;
        }
    }
    // These sibling structs are typed transports, not the m5/m7 qualification.
    // Numeric profile1 is strict source F2I-domain arithmetic; no native guarantee.
    qcm_Hair2e3cMaterialQualification base = qcm_Hair2e3cMaterialQualification_make(issues,p.r8.value,p.r86.value,p.r88.value,asfloat(p.r9.value.z),1u);
    qcm_Hair2e3cSQualification sq = qcm_Hair2e3cSQualification_make(issues,p.r8.value,p.r85.value,p.r86.value,p.r9.value,p.r10.value,p.r93.value);
    return qcm_Hair16cProfile_make(issues,base,sq);
}

struct qcm_Hair16cSideInputs {
    qcm_Hair2e3cWordInput layer;
    qcm_Hair2e3cWordsInput words; qcm_Hair2e3cWordsInput r86;
    qcm_Hair2e3cWordsInput r87; qcm_Hair2e3cWordsInput r90;
    qcm_Hair2e3cWordsInput r93;
    // Own local C1927..29 before post-loop/instance tint, not final Cd.
    qcm_Hair2e3cVec3Input local_color;
    qcm_Hair2e3cVec4Input t78; qcm_Hair2e3cQualification side_source;
    qcm_Hair2e3cVec4Input t84; qcm_Hair2e3cQualification control_source;
};
qcm_Hair16cSideInputs qcm_Hair16cSideInputs_make(qcm_Hair2e3cWordInput layer, qcm_Hair2e3cWordsInput words, qcm_Hair2e3cWordsInput r86, qcm_Hair2e3cWordsInput r87, qcm_Hair2e3cWordsInput r90, qcm_Hair2e3cWordsInput r93, qcm_Hair2e3cVec3Input local_color, qcm_Hair2e3cVec4Input t78, qcm_Hair2e3cQualification side_source, qcm_Hair2e3cVec4Input t84, qcm_Hair2e3cQualification control_source) { qcm_Hair16cSideInputs result_struct = {layer, words, r86, r87, r90, r93, local_color, t78, side_source, t84, control_source}; return result_struct; }struct qcm_Hair16cSide {
    uint issues; float3 layer_mfp; float4 controls;
    float3 coat_color; float coat_exponent; float coat_amount;
    float extra; float film; float mark;
};
qcm_Hair16cSide qcm_Hair16cSide_make(uint issues, float3 layer_mfp, float4 controls, float3 coat_color, float coat_exponent, float coat_amount, float extra, float film, float mark) { qcm_Hair16cSide result_struct = {issues, layer_mfp, controls, coat_color, coat_exponent, coat_amount, extra, film, mark}; return result_struct; }qcm_Hair16cSide qcm_hair16c_side_failure(uint i) {
    return qcm_Hair16cSide_make(i,((float3)(0.0)),((float4)(0.0)),((float3)(0.0)),0.0,0.0,0.0,0.0,0.0);
}
qcm_Hair16cSide qcm_hair16c_side(qcm_Hair16cProfile q, qcm_Hair16cSideInputs p) {
    if (q.issues!=0u) { return qcm_hair16c_side_failure(q.issues); }
    if (!p.layer.provided || !p.words.provided || !p.r86.provided || !p.r87.provided || !p.r90.provided || !p.r93.provided) {
        return qcm_hair16c_side_failure(qcm_hair_2e3c_issue_missing);
    }
    if (p.layer.value>1u) { return qcm_hair16c_side_failure(qcm_hair_2e3c_issue_unsupported); }
    uint flags = p.words.value.x; uint exec = p.words.value.y;
    if (!qcm_hair16c_layer_supported(p.words.value,p.r86.value,p.layer.value==1u)) {
        return qcm_hair16c_side_failure(qcm_hair_2e3c_issue_unsupported);
    }
    if (p.layer.value==0u) {
        // Same-source consistency is retained; no coefficient value is pinned.
        if (any(p.words.value!=q.s.raw_r85) || any(p.r86.value!=q.s.raw_r86) || any(p.r93.value!=q.s.raw_r93)) {
            return qcm_hair16c_side_failure(qcm_hair_2e3c_issue_qualification);
        }
    }
    precise float3 mfp = ((float3)(0.0)); precise float3 coat_color = ((float3)(0.0));
    precise float h = 0.0; precise float amount = 0.0; precise float extra = 0.0; precise float film = 0.0;
    // Both selected layers execute this original sample branch; aux3 does not skip it.
    if ((flags&507904u)!=0u) {
        uint si = qcm_hair_2e3c_qualification_issues(p.side_source)|qcm_hair_2e3c_vec3_issues(p.local_color);
        if (si!=0u || !p.t78.provided) { return qcm_hair16c_side_failure(si|select(!p.t78.provided, qcm_hair_2e3c_issue_missing, 0u)); }
        bool swizzle = (flags&16777216u)!=0u;
        // Check consumed lanes only. Layer1 swizzle selects literal1 and does
        // not consume sampled RGB, but its resource request remains mandatory.
        if (((flags&65536u)!=0u && !qcm_hair_2e3c_finite3(p.t78.value.xyz))
            || (!swizzle && !qcm_hair_2e3c_finite(p.t78.value.z))
            || (!swizzle && (flags&131072u)!=0u && !qcm_hair_2e3c_finite(p.t78.value.x))) {
            return qcm_hair16c_side_failure(qcm_hair_2e3c_issue_nonfinite);
        }
        precise float r = select(swizzle, 1.0, p.t78.value.x); precise float b = select(swizzle, 1.0, p.t78.value.z);
        if ((flags&65536u)!=0u) {
            precise float mb = select(swizzle, p.t78.value.z, p.t78.value.y);
            precise float mr = select(swizzle, p.t78.value.x, p.t78.value.y);
            precise float gain = float((p.r86.value.z>>16u)&255u)*asfloat(0x3c008081u);
            mfp=float3(mr*gain, p.t78.value.y*gain, mb*gain);
        }
        if ((flags&131072u)!=0u) {
            precise float byte_scale = float(p.r86.value.z>>24u)*asfloat(0x3b808081u);
            h=byte_scale*r;
            precise float half_amount = float2(f16tof32((p.r90.value.w) & 65535u), f16tof32((p.r90.value.w) >> 16u)).x;
            precise float product = b*half_amount;
            amount=select((exec&2097152u)!=0u, product, half_amount);
        }
        // Original extra multiplication executes even when bit18 is clear.
        precise float packed_extra = float2(f16tof32(((p.r86.value.w>>22u)<<5u) & 65535u), f16tof32(((p.r86.value.w>>22u)<<5u) >> 16u)).x;
        precise float extra_product = b*packed_extra;
        extra=select((flags&262144u)!=0u, extra_product, 0.0);
        if ((flags&32768u)!=0u) {
            precise float2 halves = float2(f16tof32((p.r87.value.w) & 65535u), f16tof32((p.r87.value.w) >> 16u));
            precise float film_product = b*halves.x; precise float film_sum = film_product+halves.y;
            film=select(b>0.0, film_sum, 0.0);
            if (!qcm_hair_2e3c_finite(film_product)||!qcm_hair_2e3c_finite(film_sum)) { return qcm_hair16c_side_failure(qcm_hair_2e3c_issue_numeric_domain); }
        }
        precise float luma = dot(p.local_color.value,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
        if (!qcm_hair_2e3c_finite(luma)) { return qcm_hair16c_side_failure(qcm_hair_2e3c_issue_numeric_domain); }
        precise float3 normalized = ((float3)(1.0)); // original low-luma phi
        if (luma>asfloat(0x33ff8cf1u)) {
            precise float inv = 1.0/luma; precise float3 products = inv*p.local_color.value;
            if (!qcm_hair_2e3c_finite(inv)||!qcm_hair_2e3c_finite3(products)) { return qcm_hair16c_side_failure(qcm_hair_2e3c_issue_numeric_domain); }
            normalized=qcm_hair_2e3c_sat3(products);
        }
        uint packed = p.r93.value.y;
        precise float3 reference = float3(float2(f16tof32(((packed<<4u)&32752u) & 65535u), f16tof32(((packed<<4u)&32752u) >> 16u)).x, float2(f16tof32(((packed>>7u)&32752u) & 65535u), f16tof32(((packed>>7u)&32752u) >> 16u)).x, float2(f16tof32(((packed>>22u)<<5u) & 65535u), f16tof32(((packed>>22u)<<5u) >> 16u)).x);
        precise float lerp = float(p.r87.value.x>>24u)*asfloat(0x3b808081u);
        precise float3 difference = normalized-reference; precise float3 products = difference*lerp; coat_color=products+reference;
        if (!qcm_hair_2e3c_finite(extra_product)||!qcm_hair_2e3c_finite3(reference)||!qcm_hair_2e3c_finite3(difference)||!qcm_hair_2e3c_finite3(products)) {
            return qcm_hair16c_side_failure(qcm_hair_2e3c_issue_numeric_domain);
        }
    }
    precise float4 controls = ((float4)(0.0)); // actual inactive EXEC20 phi only
    if ((exec&1048576u)!=0u) {
        uint ci = qcm_hair_2e3c_vec4_issues(p.t84)|qcm_hair_2e3c_qualification_issues(p.control_source);
        if (ci!=0u) { return qcm_hair16c_side_failure(ci); }
        precise float2 gain = float2(f16tof32((p.r93.value.x) & 65535u), f16tof32((p.r93.value.x) >> 16u));
        controls=float4(p.t84.value.xy, p.t84.value.z*gain.x, p.t84.value.w*gain.y);
    }
    precise float mark = select((exec&131072u)!=0u, 1.0, 0.0); // EXEC17, not FLAGS17
    if (!qcm_hair_2e3c_finite3(mfp)||!qcm_hair_2e3c_finite4(controls)||!qcm_hair_2e3c_finite3(coat_color)
        || !qcm_hair_2e3c_finite(h)||!qcm_hair_2e3c_finite(amount)||!qcm_hair_2e3c_finite(extra)||!qcm_hair_2e3c_finite(film)) {
        return qcm_hair16c_side_failure(qcm_hair_2e3c_issue_numeric_domain);
    }
    return qcm_Hair16cSide_make(0u,mfp,controls,coat_color,h,amount,extra,film,mark);
}

// F4500..4521, per-channel F0; these are processed source endpoints after overlays.
qcm_Hair2e3cLocalSurface qcm_hair16c_response(qcm_Hair16cProfile q, qcm_Hair16cSide side, qcm_Hair2e3cVec3Input color, qcm_Hair2e3cScalarInput sval, qcm_Hair2e3cScalarInput gval, qcm_Hair2e3cVec3Input normal, qcm_Hair2e3cScalarInput occlusion, qcm_Hair2e3cScalarInput coverage, qcm_Hair2e3cScalarInput micro_override, qcm_Hair2e3cQualification processed_source) {
    uint i = q.issues|side.issues|qcm_hair_2e3c_vec3_issues(color)|qcm_hair_2e3c_scalar_issues(sval)
        |qcm_hair_2e3c_scalar_issues(gval)|qcm_hair_2e3c_vec3_issues(normal)|qcm_hair_2e3c_scalar_issues(occlusion)
        |qcm_hair_2e3c_scalar_issues(coverage)|qcm_hair_2e3c_scalar_issues(micro_override)|qcm_hair_2e3c_qualification_issues(processed_source);
    if (i!=0u) { return qcm_hair_2e3c_surface_failure(i); }
    precise float minus = sval.value+asfloat(0xbdcccccdu);
    precise float metal_sat = qcm_hair_2e3c_sat(minus); precise float metal = metal_sat*asfloat(0x3f8e38e4u);
    precise float dielectric = min(sval.value,asfloat(0x3dcccccdu));
    precise float inverse = 1.0-metal; precise float complement = qcm_hair_2e3c_sat(inverse);
    precise float3 cd_products = complement*color.value;
    precise float3 f0_products = metal*color.value; precise float3 f0_sum = f0_products+((float3)(dielectric));
    if (!qcm_hair_2e3c_finite(minus)||!qcm_hair_2e3c_finite(metal)||!qcm_hair_2e3c_finite3(cd_products)||!qcm_hair_2e3c_finite3(f0_products)||!qcm_hair_2e3c_finite3(f0_sum)) {
        return qcm_hair_2e3c_surface_failure(qcm_hair_2e3c_issue_numeric_domain);
    }
    precise float3 cd = qcm_hair_2e3c_sat3(cd_products); precise float3 f0 = qcm_hair_2e3c_sat3(f0_sum);
    precise float g = qcm_hair_2e3c_sat(gval.value);
    precise float prepared_product = q.base.prefix_g*g;
    if (!qcm_hair_2e3c_finite(prepared_product)) { return qcm_hair_2e3c_surface_failure(qcm_hair_2e3c_issue_numeric_domain); }
    precise float prepared = qcm_hair_2e3c_sat(prepared_product);
    return qcm_Hair2e3cLocalSurface_make(0u,cd,f0,normal.value,gval.value,prepared,occlusion.value,coverage.value,micro_override.value,
        side.film,side.coat_exponent,side.coat_amount,side.extra,side.mark,1u);
}

// F11112..11121 and F11648..11660. No cancellation of the original amount0.
// Strict source-domain profile1 only; native fast/F2I boundary behavior unverified.
qcm_Hair2e3cScalar qcm_hair16c_coat(qcm_Hair2e3cLocalSurface surface, float cosine) {
    if (surface.issues!=0u) { return qcm_Hair2e3cScalar_make(surface.issues,0.0); }
    if (surface.numeric_profile!=1u) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_profile,0.0); }
    if (!qcm_hair_2e3c_finite(cosine)||!qcm_hair_2e3c_finite(surface.coat_exponent)||!qcm_hair_2e3c_finite(surface.coat_amount)) {
        return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_nonfinite,0.0);
    }
    precise float input = 1.0-cosine;
    precise float integer_as_float = float(asint(input));
    precise float four = surface.coat_exponent*4.0; precise float coefficient = 5.0-four;
    precise float bias_product = surface.coat_exponent*asfloat(0x4f7dfc4au);
    precise float bias = bias_product+asfloat(0xcf7dfc4au);
    precise float product = integer_as_float*coefficient; precise float operand = bias+product;
    if (!qcm_hair_2e3c_finite(input)||!qcm_hair_2e3c_finite(four)||!qcm_hair_2e3c_finite(coefficient)
        ||!qcm_hair_2e3c_finite(bias_product)||!qcm_hair_2e3c_finite(bias)||!qcm_hair_2e3c_finite(product)||!qcm_hair_2e3c_finite(operand)) {
        return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0);
    }
    if (operand< -2147483648.0 || operand>=2147483648.0) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_integer_domain,0.0); }
    int word = int(operand); precise float reconstructed = asfloat(word);
    if (!qcm_hair_2e3c_finite(reconstructed)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    precise float saturated = qcm_hair_2e3c_sat(reconstructed); precise float value = saturated*surface.coat_amount;
    if (!qcm_hair_2e3c_finite(value)) { return qcm_Hair2e3cScalar_make(qcm_hair_2e3c_issue_numeric_domain,0.0); }
    return qcm_Hair2e3cScalar_make(0u,value);
}

// Finite implementation domain for the response kernels below.
// Coat h/amount are transported; optional film/extra/mark/class branches stay explicit.
uint qcm_hair16c_lighting_issues(qcm_Hair2e3cSLightingQualification q, qcm_Hair2e3cLocalSurface surface) {
    uint i = q.issues|surface.issues;
    if (i!=0u) { return i; }
    if (q.numeric_profile!=1u||surface.numeric_profile!=1u) { return qcm_hair_2e3c_issue_profile; }
    if (!qcm_hair_2e3c_finite3(surface.cd)||!qcm_hair_2e3c_finite3(surface.f0)||!qcm_hair_2e3c_finite3(surface.normal)
        ||!qcm_hair_2e3c_finite(surface.local_g)||!qcm_hair_2e3c_finite(surface.prepared_g)||!qcm_hair_2e3c_finite(surface.occlusion)
        ||!qcm_hair_2e3c_finite(surface.coat_exponent)||!qcm_hair_2e3c_finite(surface.coat_amount)) { return qcm_hair_2e3c_issue_nonfinite; }
    if (any(surface.cd<((float3)(0.0)))||any(surface.cd>((float3)(1.0)))||any(surface.f0<((float3)(0.0)))||any(surface.f0>((float3)(1.0)))) {
        return qcm_hair_2e3c_issue_range;
    }
    if (surface.film!=0.0||surface.extra!=0.0||surface.mark!=0.0||surface.coverage!=1.0||(q.runtime_flags&191u)!=0u) {
        return qcm_hair_2e3c_issue_unsupported;
    }
    return 0u;
}

// Own %2505..07/%2523 into the existing sibling material transport. E is a
// separately qualified post-processing endpoint; FLAGS9clear layerE0 does not
// prove that optional later scene/overlay sources are inactive.
qcm_Hair2e3cSMaterial qcm_hair16c_material(qcm_Hair16cProfile q, qcm_Hair16cSide side, qcm_Hair2e3cVec3Input emission, qcm_Hair2e3cQualification processed_source) {
    uint i = q.issues|side.issues|qcm_hair_2e3c_vec3_issues(emission)|qcm_hair_2e3c_qualification_issues(processed_source);
    if (i!=0u) { return qcm_Hair2e3cSMaterial_make(i,((float3)(0.0)),((float3)(0.0)),0.0); }
    return qcm_Hair2e3cSMaterial_make(0u,side.coat_color,emission.value,side.coat_exponent);
}

// Specialized same-own-shader reference; exact sibling-body inverse recorded.
qcm_Hair2e3cContribution qcm_hair16c_ambient_d(qcm_Hair2e3cMaterialQualification q, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cView view, qcm_Hair2e3cFilter filtered_surface, qcm_Hair2e3cVec3 front, qcm_Hair2e3cScalar k16, qcm_Hair2e3cAmbientInputs input) {
    uint prerequisite_issues = q.issues|surface.issues|view.issues|filtered_surface.issues;
    if (prerequisite_issues != 0u) { return qcm_hair_2e3c_contribution_failure(prerequisite_issues); }
    if ((q.raw_r8.z&1048576u) != 0u) { return qcm_Hair2e3cContribution_make(0u,false,((float3)(0.0))); }
    uint issues = front.issues|k16.issues|qcm_hair_2e3c_vec4_issues(input.entity48)|qcm_hair_2e3c_scalar_issues(input.scene7_x);
    if (issues != 0u) { return qcm_hair_2e3c_contribution_failure(issues); }
    qcm_Hair2e3cScalar remainder = qcm_hair_2e3c_energy_remainder(surface,input.t31,input.t31_native_sample);
    qcm_Hair2e3cScalar micro = qcm_hair_2e3c_ambient_micro(surface,view,filtered_surface);
    qcm_Hair2e3cScalar coat = qcm_hair16c_coat(surface,view.nv);
    uint kernel_issues = remainder.issues|micro.issues|coat.issues;
    if (kernel_issues != 0u) { return qcm_hair_2e3c_contribution_failure(kernel_issues); }
    if (surface.extra != 0.0) { return qcm_hair_2e3c_contribution_failure(qcm_hair_2e3c_issue_unsupported); }
    precise float3 entity_delta = input.entity48.value.xyz+((float3)(-1.0));
    precise float3 entity_product = entity_delta*input.entity48.value.w;
    precise float3 occl_d = entity_product+((float3)(1.0));
    precise float k_plus_one = k16.value+1.0; precise float3 scaled = k_plus_one*occl_d;
    precise float3 scaled_inv = ((float3)(1.0))-scaled;
    precise float3 correction_mul = input.scene7_x.value*scaled_inv; precise float3 correction = correction_mul+scaled;
    precise float add_scale = input.scene7_x.value*k16.value; precise float3 add = add_scale*occl_d;
    precise float one_minus_coat = 1.0-coat.value; precise float remaining_coat = one_minus_coat*remainder.value;
    precise float3 response_mul = micro.value*correction; precise float3 response = ((float3)(surface.extra))+response_mul;
    precise float3 lit = response*front.value; precise float3 weighted = lit*remaining_coat;
    precise float3 with_add = weighted+add; precise float3 value = with_add*surface.coverage;
    if (!qcm_hair_2e3c_finite3(entity_product) || !qcm_hair_2e3c_finite3(scaled) || !qcm_hair_2e3c_finite3(correction_mul) ||
        !qcm_hair_2e3c_finite3(correction) || !qcm_hair_2e3c_finite3(add) || !qcm_hair_2e3c_finite3(lit) ||
        !qcm_hair_2e3c_finite3(weighted) || !qcm_hair_2e3c_finite3(value)) {
        return qcm_hair_2e3c_contribution_failure(qcm_hair_2e3c_issue_numeric_domain);
    }
    return qcm_Hair2e3cContribution_make(0u,true,value);
}

// Specialized same-own-shader reference; exact sibling-body inverse recorded.
qcm_Hair2e3cMainWithCoat qcm_hair16c_main_d_with_coat(qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cView view, qcm_Hair2e3cMainGeometry geometry, qcm_Hair2e3cMainInputs input) {
    uint issues = surface.issues|view.issues|geometry.issues;
    if (issues != 0u) { return qcm_Hair2e3cMainWithCoat_make(qcm_hair_2e3c_contribution_failure(issues), qcm_Hair2e3cSharedMainCoat_make(false,qcm_Hair2e3cScalar_make(0u,0.0))); }
    if (!geometry.enabled) { return qcm_Hair2e3cMainWithCoat_make(qcm_Hair2e3cContribution_make(0u,false,((float3)(0.0))), qcm_Hair2e3cSharedMainCoat_make(false,qcm_Hair2e3cScalar_make(0u,0.0))); }
    if (surface.extra != 0.0) { return qcm_Hair2e3cMainWithCoat_make(qcm_hair_2e3c_contribution_failure(qcm_hair_2e3c_issue_unsupported), qcm_Hair2e3cSharedMainCoat_make(false,qcm_Hair2e3cScalar_make(0u,0.0))); }
    qcm_Hair2e3cScalar micro = qcm_hair_2e3c_main_micro(surface,view,geometry);
    qcm_Hair2e3cScalar energy = qcm_hair_2e3c_energy_remainder(surface,input.t31,input.t31_native_sample);
    qcm_Hair2e3cScalar coat = qcm_hair16c_coat(surface,geometry.lh);
    qcm_Hair2e3cSharedMainCoat shared_coat = qcm_Hair2e3cSharedMainCoat_make(true,coat);
    uint kernel_issues = micro.issues|energy.issues|coat.issues;
    if (kernel_issues != 0u) { return qcm_Hair2e3cMainWithCoat_make(qcm_hair_2e3c_contribution_failure(kernel_issues),shared_coat); }
    precise float3 lit = geometry.light*geometry.visibility;
    precise float one_minus_coat = 1.0-coat.value;
    precise float weight0 = energy.value*geometry.nl_soft; precise float weight = weight0*one_minus_coat;
    precise float3 micro_light = micro.value*lit; precise float3 weighted = micro_light*weight;
    if (!qcm_hair_2e3c_finite3(lit) || !qcm_hair_2e3c_finite(weight) || !qcm_hair_2e3c_finite3(micro_light) || !qcm_hair_2e3c_finite3(weighted)) { return qcm_Hair2e3cMainWithCoat_make(qcm_hair_2e3c_contribution_failure(qcm_hair_2e3c_issue_numeric_domain),shared_coat); }
    precise float3 capped = min(weighted,((float3)(32255.0))); precise float3 value = capped*surface.coverage;
    return qcm_Hair2e3cMainWithCoat_make(qcm_Hair2e3cContribution_make(0u,true,value),shared_coat);
}

// Specialized same-own-shader reference; exact sibling-body inverse recorded.
qcm_Hair2e3cSAmbient qcm_hair16c_ambient_s(qcm_Hair2e3cSLightingQualification q, qcm_Hair2e3cSQualification material_q, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cView view, qcm_Hair2e3cSMaterial material, qcm_Hair2e3cSIrradiancePair irradiance, qcm_Hair2e3cScalar probe_s, qcm_Hair2e3cScalar frame_response, qcm_Hair2e3cSAmbientInputs p) {
    uint prerequisite = qcm_hair16c_lighting_issues(q,surface)|material_q.issues|view.issues|material.issues;
    if (prerequisite!=0u) { return qcm_Hair2e3cSAmbient_make(prerequisite,false,((float3)(0.0)),0.0); }
    if ((material_q.raw_r8.z&1048576u)!=0u) {
        precise float3 value = surface.coverage*material.emission;
        if (!qcm_hair_2e3c_finite3(value)) { return qcm_Hair2e3cSAmbient_make(qcm_hair_2e3c_issue_numeric_domain,false,((float3)(0.0)),0.0); }
        return qcm_Hair2e3cSAmbient_make(0u,false,value,0.0); // original %6872..74/%9634 inactive phi0
    }
    uint active_issues = irradiance.issues|probe_s.issues|frame_response.issues|qcm_hair_2e3c_scalar_issues(p.scene7_x)|qcm_hair_2e3c_vec3_issues(p.reflected_rgb)|qcm_hair_2e3c_qualification_issues(p.reflected_source);
    if (active_issues!=0u) { return qcm_Hair2e3cSAmbient_make(active_issues,false,((float3)(0.0)),0.0); }
    if (!qcm_hair_2e3c_finite3(irradiance.forward) || !qcm_hair_2e3c_finite3(irradiance.backward) || !qcm_hair_2e3c_finite(probe_s.value) || !qcm_hair_2e3c_finite(frame_response.value)) {
        return qcm_Hair2e3cSAmbient_make(qcm_hair_2e3c_issue_nonfinite,false,((float3)(0.0)),0.0);
    }
    qcm_Hair2e3cVec3 color = qcm_hair_2e3c_s_frame_color(surface,p.entity32);
    qcm_Hair2e3cSEnergy energy = qcm_hair_2e3c_s_energy(surface,p.t31,p.t31_sample);
    qcm_Hair2e3cScalar coat = qcm_hair16c_coat(surface,view.nv); // evaluated even though original coat amount0
    uint kernel = color.issues|energy.issues|coat.issues;
    if (kernel!=0u) { return qcm_Hair2e3cSAmbient_make(kernel,false,((float3)(0.0)),0.0); }
    precise float3 front_inverse = ((float3)(1.0))-irradiance.forward;
    precise float3 front_mix = p.scene7_x.value*front_inverse; precise float3 front_blend = front_mix+irradiance.forward;
    precise float frame_gain = probe_s.value*frame_response.value;
    precise float3 frame_color = frame_gain*color.value; precise float3 frame_lit = frame_color*front_blend;
    precise float3 frame_emission = frame_lit+material.emission;
    // Retain h interpolation and coat products even in qualified original h0/amount0.
    precise float3 reflection_difference = irradiance.forward-p.reflected_rgb.value;
    precise float3 reflection_mix = reflection_difference*material.material_h;
    precise float3 coat_reflection_input = reflection_mix+p.reflected_rgb.value;
    precise float3 coat_color_product = coat_reflection_input*material.coat_color;
    precise float3 coat_reflection = coat_color_product*coat.value;
    precise float one_minus_coat = 1.0-coat.value;
    precise float3 reflected_energy = p.reflected_rgb.value*energy.energy;
    precise float3 reflected_base = reflected_energy*one_minus_coat;
    precise float3 reflected_with_coat = reflected_base+coat_reflection;
    precise float3 phi_f0 = energy.phi*surface.f0; precise float3 compensation = phi_f0+((float3)(1.0));
    precise float3 compensated = reflected_with_coat*compensation;
    precise float3 incoming = frame_emission+compensated; precise float3 value = incoming*surface.coverage;
    if (!qcm_hair_2e3c_finite3(frame_color) || !qcm_hair_2e3c_finite3(frame_lit) || !qcm_hair_2e3c_finite3(frame_emission) || !qcm_hair_2e3c_finite3(coat_color_product) || !qcm_hair_2e3c_finite3(reflected_energy) || !qcm_hair_2e3c_finite3(compensation) || !qcm_hair_2e3c_finite3(compensated) || !qcm_hair_2e3c_finite3(value)) {
        return qcm_Hair2e3cSAmbient_make(qcm_hair_2e3c_issue_numeric_domain,false,((float3)(0.0)),0.0);
    }
    return qcm_Hair2e3cSAmbient_make(0u,true,value,energy.phi);
}

// Specialized same-own-shader reference; exact sibling-body inverse recorded.
qcm_Hair2e3cSLobes qcm_hair16c_main_lobes(qcm_Hair2e3cSLightingQualification q, qcm_Hair2e3cSQualification material_q, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cView view, qcm_Hair2e3cSAxes axes, qcm_Hair2e3cSLobeGeometry geometry, qcm_Hair2e3cMainGeometry main, qcm_Hair2e3cMainInputs input, qcm_Hair2e3cSMainInputs p) {
    uint issues = qcm_hair16c_lighting_issues(q,surface)|material_q.issues|view.issues|axes.issues|geometry.issues|main.issues|qcm_hair_2e3c_scalar_issues(p.scene84_z);
    if (issues!=0u) { return qcm_Hair2e3cSLobes_make(issues,0.0,0.0,((float3)(0.0))); }
    precise float multiplier = 1.0;
    if (!input.smoothness_mode.provided) { return qcm_Hair2e3cSLobes_make(qcm_hair_2e3c_issue_missing,0.0,0.0,((float3)(0.0))); }
    if (input.smoothness_mode.value!=2) {
        uint multiplier_issues = qcm_hair_2e3c_scalar_issues(input.smoothness_multiplier);
        if (multiplier_issues!=0u) { return qcm_Hair2e3cSLobes_make(multiplier_issues,0.0,0.0,((float3)(0.0))); }
        multiplier=input.smoothness_multiplier.value;
    }
    precise float once_sat = qcm_hair_2e3c_sat(surface.local_g); precise float twice_sat = qcm_hair_2e3c_sat(once_sat);
    precise float second_g = multiplier*twice_sat;
    qcm_Hair2e3cScalar first_lobe = qcm_hair_2e3c_s_lobe(main.smoothness,axes.axis_a,axes.anisotropy,geometry,view,p.scene84_z.value,true,q.numeric_profile,p);
    qcm_Hair2e3cScalar second_lobe = qcm_hair_2e3c_s_lobe(second_g,axes.axis_b,axes.anisotropy,geometry,view,p.scene84_z.value,false,q.numeric_profile,p);
    qcm_Hair2e3cVec3 prefix = qcm_hair_2e3c_s_prefix72(material_q,surface);
    uint kernel = first_lobe.issues|second_lobe.issues|prefix.issues;
    if (kernel!=0u) { return qcm_Hair2e3cSLobes_make(kernel,0.0,0.0,((float3)(0.0))); }
    precise float3 weighted = prefix.value*first_lobe.value;
    precise float3 response = ((float3)(second_lobe.value))+weighted; // %9959 + weighted A, original B-first add
    if (!qcm_hair_2e3c_finite3(response)) { return qcm_Hair2e3cSLobes_make(qcm_hair_2e3c_issue_numeric_domain,0.0,0.0,((float3)(0.0))); }
    return qcm_Hair2e3cSLobes_make(0u,first_lobe.value,second_lobe.value,response);
}

// Specialized same-own-shader reference; exact sibling-body inverse recorded.
qcm_Hair2e3cContribution qcm_hair16c_main_s(qcm_Hair2e3cMaterialQualification base, qcm_Hair2e3cSLightingQualification q, qcm_Hair2e3cSQualification material_q, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cView view, qcm_Hair2e3cFilter filtered_surface, qcm_Hair2e3cSAxes axes, qcm_Hair2e3cSMaterial material, qcm_Hair2e3cSAmbient ambient, qcm_Hair2e3cMainInputs input, qcm_Hair2e3cSMainInputs p, qcm_Hair2e3cMainGeometry shared_main, qcm_Hair2e3cSharedMainCoat shared_main_coat) {
    uint prerequisite = qcm_hair16c_lighting_issues(q,surface)|base.issues|material_q.issues|ambient.issues|material.issues;
    if (prerequisite!=0u) { return qcm_hair_2e3c_contribution_failure(prerequisite); }
    qcm_Hair2e3cMainGeometry main = shared_main;
    if (main.issues!=0u) { return qcm_hair_2e3c_contribution_failure(main.issues); }
    if (!main.enabled) { return qcm_Hair2e3cContribution_make(0u,false,((float3)(0.0))); }
    uint active_issues = axes.issues|qcm_hair_2e3c_scalar_issues(p.scene84_w);
    if (active_issues!=0u) { return qcm_hair_2e3c_contribution_failure(active_issues); }
    qcm_Hair2e3cSLobeGeometry geometry = qcm_hair_2e3c_s_lobe_geometry(surface,view,main,input.direction.value,input.control_w.value,p.scene84_w.value);
    qcm_Hair2e3cSLobes lobes = qcm_hair16c_main_lobes(q,material_q,surface,view,axes,geometry,main,input,p);
    qcm_Hair2e3cScalar fraction = qcm_hair_2e3c_cached5(1.0-abs(main.lh),q.numeric_profile);
    if (!shared_main_coat.executed) { return qcm_hair_2e3c_contribution_failure(qcm_hair_2e3c_issue_qualification); }
    qcm_Hair2e3cScalar coat = shared_main_coat.result;
    uint kernel = lobes.issues|fraction.issues|coat.issues;
    if (kernel!=0u) { return qcm_hair_2e3c_contribution_failure(kernel); }
    precise float3 inverse_f0 = ((float3)(1.0))-surface.f0;
    precise float3 fresnel_mul = inverse_f0*fraction.value; precise float3 fresnel = fresnel_mul+surface.f0;
    precise float one_minus_coat = 1.0-coat.value;
    precise float3 coat_color = coat.value*material.coat_color;
    precise float3 response0 = fresnel*lobes.response; precise float3 response = response0*one_minus_coat;
    precise float3 phi_f0 = ambient.phi*surface.f0; precise float3 compensation = phi_f0*response;
    precise float3 with_coat = response+coat_color; precise float3 with_compensation = with_coat+compensation;
    precise float3 light_visibility = main.light*main.visibility;
    precise float3 incident = main.nl_soft*light_visibility; precise float3 product = incident*with_compensation;
    if (!qcm_hair_2e3c_finite3(fresnel) || !qcm_hair_2e3c_finite3(response) || !qcm_hair_2e3c_finite3(compensation) || !qcm_hair_2e3c_finite3(product)) { return qcm_hair_2e3c_contribution_failure(qcm_hair_2e3c_issue_numeric_domain); }
    precise float3 capped = min(product,((float3)(32255.0))); precise float3 value = capped*surface.coverage;
    if (!qcm_hair_2e3c_finite3(value)) { return qcm_hair_2e3c_contribution_failure(qcm_hair_2e3c_issue_numeric_domain); }
    return qcm_Hair2e3cContribution_make(0u,true,value);
}

// Specialized same-own-shader reference; exact sibling-body inverse recorded.
qcm_Hair2e3cSAux qcm_hair16c_aux(qcm_Hair2e3cSLightingQualification q, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cVec3 mfp, qcm_Hair2e3cSAuxInputs p) {
    uint issues = qcm_hair16c_lighting_issues(q,surface)|mfp.issues|qcm_hair_2e3c_scalar_issues(p.fragment_position_w)|qcm_hair_2e3c_scalar_issues(p.camera8_z)|qcm_hair_2e3c_scalar_issues(p.scene133_z)|qcm_hair_2e3c_vec2_issues(p.scene273_xy)|qcm_hair_2e3c_qualification_issues(p.same_sample_producer);
    if (issues!=0u) { return qcm_Hair2e3cSAux_make(issues,((float3)(0.0)),false,((float3)(0.0)),((float3)(0.0))); }
    if (!qcm_hair_2e3c_finite3(mfp.value) || any(mfp.value<((float3)(0.0)))) { return qcm_Hair2e3cSAux_make(qcm_hair_2e3c_issue_range,((float3)(0.0)),false,((float3)(0.0)),((float3)(0.0))); }
    precise float3 covered = mfp.value*surface.coverage;
    precise float max_gb = max(covered.y,covered.z); precise float maximum = max(covered.x,max_gb);
    int maximum_word = asint(maximum);
    if (maximum_word< -17624637) { return qcm_Hair2e3cSAux_make(qcm_hair_2e3c_issue_integer_domain,((float3)(0.0)),false,((float3)(0.0)),((float3)(0.0))); }
    precise float reciprocal = asfloat(2129859010u-asuint(maximum));
    precise float scale0 = p.fragment_position_w.value*asfloat(0x3fe02757u);
    precise float scale1 = scale0*p.camera8_z.value; precise float scale2 = scale1*p.scene133_z.value;
    precise float distance = scale2*reciprocal;
    precise float exp0_argument = distance*asfloat(0xbfb8aa3bu);
    precise float exp0 = exp2(exp0_argument); precise float weighted0 = exp0*0.25;
    precise float exp1_argument = distance*asfloat(0xbef6384fu);
    precise float exp1 = exp2(exp1_argument); precise float weighted1 = exp1*0.75;
    precise float sum = weighted1+weighted0; precise float attenuation = qcm_hair_2e3c_sat(sum);
    precise float controlled = p.scene273_xy.value.x*attenuation;
    precise float inverse_y = 1.0-p.scene273_xy.value.y; precise float control = inverse_y+controlled;
    precise float gain = qcm_hair_2e3c_sat(control); precise float3 scaled = gain*covered;
    if (!qcm_hair_2e3c_finite3(covered) || !qcm_hair_2e3c_finite(scale0) || !qcm_hair_2e3c_finite(scale1) || !qcm_hair_2e3c_finite(scale2) || !qcm_hair_2e3c_finite(distance) || !qcm_hair_2e3c_finite(exp0_argument) || !qcm_hair_2e3c_finite(exp1_argument) || !qcm_hair_2e3c_finite(exp0) || !qcm_hair_2e3c_finite(exp1) || !qcm_hair_2e3c_finite(control) || !qcm_hair_2e3c_finite3(scaled)) {
        return qcm_Hair2e3cSAux_make(qcm_hair_2e3c_issue_numeric_domain,((float3)(0.0)),false,((float3)(0.0)),((float3)(0.0)));
    }
    precise float max_scaled_gb = max(scaled.y,scaled.z); precise float max_scaled = max(scaled.x,max_scaled_gb);
    bool enabled = (max_scaled>0.0) && !(surface.mark>=1.0);
    precise float3 half_mfp_value = ((float3)(0.0)); precise float3 sqrt_cd = ((float3)(0.0));
    if (enabled) {
        precise float3 half0 = scaled*0.5;
        half_mfp_value=max(half0,((float3)(asfloat(0x3b808081u))));
        sqrt_cd=float3(sqrt(surface.cd.x), sqrt(surface.cd.y), sqrt(surface.cd.z));
    }
    return qcm_Hair2e3cSAux_make(0u,scaled,enabled,half_mfp_value,sqrt_cd);
}

// Specialized same-own-shader reference; exact sibling-body inverse recorded.
qcm_Hair2e3cSTerminal qcm_hair16c_terminal(qcm_Hair2e3cSLightingQualification q, qcm_Hair2e3cSQualification material_q, qcm_Hair2e3cLocalSurface surface, qcm_Hair2e3cVec3 incoming_s, qcm_Hair2e3cVec3 incoming_d, qcm_Hair2e3cScalarInput entity_scale, qcm_Hair2e3cSAux aux, qcm_Hair2e3cQualification same_sd_aux) {
    uint issues = qcm_hair16c_lighting_issues(q,surface)|material_q.issues|incoming_s.issues|incoming_d.issues|aux.issues|qcm_hair_2e3c_scalar_issues(entity_scale)|qcm_hair_2e3c_qualification_issues(same_sd_aux);
    if (issues!=0u) { return qcm_Hair2e3cSTerminal_make(issues,((float4)(0.0)),((float4)(0.0)),false); }
    if ((q.runtime_flags&1u)!=0u || surface.mark!=0.0) { return qcm_Hair2e3cSTerminal_make(qcm_hair_2e3c_issue_unsupported,((float4)(0.0)),((float4)(0.0)),false); }
    if (!qcm_hair_2e3c_finite3(incoming_s.value) || !qcm_hair_2e3c_finite3(incoming_d.value) || !qcm_hair_2e3c_finite3(aux.scaled_mfp) || any(surface.cd<((float3)(0.0))) || any(surface.cd>((float3)(1.0)))) {
        return qcm_Hair2e3cSTerminal_make(qcm_hair_2e3c_issue_nonfinite|qcm_hair_2e3c_issue_range,((float4)(0.0)),((float4)(0.0)),false);
    }
    precise float max_scaled = max(aux.scaled_mfp.x,max(aux.scaled_mfp.y,aux.scaled_mfp.z));
    if (aux.enabled!=((max_scaled>0.0) && !(surface.mark>=1.0))) { return qcm_Hair2e3cSTerminal_make(qcm_hair_2e3c_issue_qualification,((float4)(0.0)),((float4)(0.0)),false); }
    precise float3 d_scaled = entity_scale.value*incoming_d.value;
    precise float s_g = entity_scale.value*incoming_s.value.y; precise float s_b = entity_scale.value*incoming_s.value.z;
    precise float sqrt_r = sqrt(surface.cd.x); precise float sqrt_g = sqrt(surface.cd.y); precise float sqrt_b = sqrt(surface.cd.z);
    precise float d_r = d_scaled.x*sqrt_r; precise float d_g = d_scaled.y*sqrt_g; precise float d_b = sqrt_b*d_scaled.z;
    precise float s_r = incoming_s.value.x*entity_scale.value;
    if (!qcm_hair_2e3c_finite3(d_scaled) || !qcm_hair_2e3c_finite(d_r) || !qcm_hair_2e3c_finite(d_g) || !qcm_hair_2e3c_finite(d_b) || !qcm_hair_2e3c_finite(s_r) || !qcm_hair_2e3c_finite(s_g) || !qcm_hair_2e3c_finite(s_b)) {
        return qcm_Hair2e3cSTerminal_make(qcm_hair_2e3c_issue_numeric_domain,((float4)(0.0)),((float4)(0.0)),false);
    }
    precise float3 capped_d = float3(min(d_r,32255.0), min(d_g,32255.0), min(d_b,32255.0));
    precise float3 capped_s = float3(min(s_r,32255.0), min(s_g,32255.0), min(s_b,32255.0));
    uint aux_bit = select(aux.enabled, 128u, 0u);
    bool include_d = (aux_bit|(q.runtime_flags&128u))==0u;
    precise float3 primary = capped_s;
    if (include_d) {
        precise float3 extra_d = float3(capped_d.x*sqrt_r, capped_d.y*sqrt_g, capped_d.z*sqrt_b);
        primary=capped_s+extra_d;
    }
    if ((material_q.raw_r8.z&8192u)!=0u) { primary=((float3)(0.0)); } // original Target0-only bit13
    if (!qcm_hair_2e3c_finite3(primary)) { return qcm_Hair2e3cSTerminal_make(qcm_hair_2e3c_issue_numeric_domain,((float4)(0.0)),((float4)(0.0)),false); }
    return qcm_Hair2e3cSTerminal_make(0u,float4(primary, 0.0),float4(capped_d, 0.0),aux.enabled);
}