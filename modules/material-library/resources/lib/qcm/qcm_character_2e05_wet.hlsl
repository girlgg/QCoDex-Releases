// requires: qcm_character_2e05_surface, qcm_character_2e05_frame, qcm_character_2e05_types
// Own2e05 material/wet finite source reference; requires qcm_character_local,
// qcm_character_2e05_surface and qcm_character_2e05_frame. No resources.
// Source helpers compute once; rich carry transports already-calculated2962.
struct qcm_Character2e05WetMaterial {
    float3 diffuse2971; float3 f02980; float g2983;
    float3 mfp3005; float difference2962; uint computed; uint issues;
};
qcm_Character2e05WetMaterial qcm_Character2e05WetMaterial_make(float3 diffuse2971, float3 f02980, float g2983, float3 mfp3005, float difference2962, uint computed, uint issues) { qcm_Character2e05WetMaterial result_struct = {diffuse2971, f02980, g2983, mfp3005, difference2962, computed, issues}; return result_struct; }
qcm_Character2e05WetMaterial qcm_character_2e05_wet_material_failure(uint i) {
    return qcm_Character2e05WetMaterial_make(((float3)(0.0)),((float3)(0.0)),0.0,
        ((float3)(0.0)),0.0,0u,i);
}
qcm_Character2e05WetMaterial qcm_character_2e05_material_for_wet(float3 instance2942, float3 mfp2948,
    float g2953, uint raw2985) {
    if (!qcm_character_finite3(instance2942) || !qcm_character_finite3(mfp2948)
        || !qcm_character_finite(g2953)) { return qcm_character_2e05_wet_material_failure(qcm_character_NONFINITE); }
    precise float encoded2951 = asfloat(0x3d11e05fu);
    precise float difference2962 = encoded2951+asfloat(0xbdcccccdu);
    precise float sat2963 = clamp(difference2962,0.0,1.0);
    precise float metal2964 = sat2963*asfloat(0x3f8e38e4u);
    precise float floor2965 = min(encoded2951,asfloat(0x3dcccccdu));
    precise float difference2966 = 1.0-metal2964;
    precise float remainder2967 = clamp(difference2966,0.0,1.0);
    precise float3 product2968 = remainder2967*instance2942;
    precise float3 diffuse2971 = clamp(product2968,((float3)(0.0)),((float3)(1.0)));
    precise float3 product2974 = metal2964*instance2942;
    precise float3 sum2977 = product2974+((float3)(floor2965));
    precise float3 f02980 = clamp(sum2977,((float3)(0.0)),((float3)(1.0)));
    precise float g2983 = clamp(g2953,0.0,1.0);
    precise float3 mfp3005 = mfp2948;
    uint issues = 0u;
    if ((raw2985&131072u)!=0u) {
        precise float gb2989 = max(diffuse2971.g,diffuse2971.b);
        precise float maximum2990 = max(diffuse2971.r,gb2989);
        precise float reciprocal2997 = 0.0;
        if (maximum2990>0.0) {
            int bits2993 = asint(maximum2990);
            // maximum2990 is SAT Cd in (0,1]: integer bits in [1,0x3f800000].
            // Thus original nsw C-bits fits signed32; no widened wrap profile.
            int word2994 = 2129859010-bits2993;
            reciprocal2997=asfloat(word2994);
        }
        precise float3 product2998 = diffuse2971*mfp2948;
        precise float3 result3001 = product2998*reciprocal2997;
        if (!qcm_character_finite(gb2989) || !qcm_character_finite(maximum2990)
            || !qcm_character_finite(reciprocal2997) || !qcm_character_finite3(product2998)
            || !qcm_character_finite3(result3001)) { issues=issues|qcm_character_NONFINITE; }
        mfp3005=result3001;
    }
    if (!qcm_character_finite(difference2962) || !qcm_character_finite(sat2963)
        || !qcm_character_finite(metal2964) || !qcm_character_finite(floor2965)
        || !qcm_character_finite(difference2966) || !qcm_character_finite(remainder2967)
        || !qcm_character_finite3(product2968) || !qcm_character_finite3(product2974)
        || !qcm_character_finite3(sum2977) || !qcm_character_finite3(mfp3005)) {
        issues=issues|qcm_character_NONFINITE;
    }
    if (issues!=0u) { return qcm_character_2e05_wet_material_failure(issues); }
    return qcm_Character2e05WetMaterial_make(diffuse2971,f02980,g2983,mfp3005,difference2962,1u,0u);
}

// Own PS2e05 positive-coverage consumer, no-global source branch.
// Original weather requests are rejected at SSA4361 after executed prelude.
// No original weather result is replaced by a provided/free blend or normal.
struct qcm_Character2e05WetWord { float value; uint computed; uint issues; };
qcm_Character2e05WetWord qcm_Character2e05WetWord_make(float value, uint computed, uint issues) { qcm_Character2e05WetWord result_struct = {value, computed, issues}; return result_struct; }
// Original signed nsw C - bitcast word. Preserve the original defined domain.
qcm_Character2e05WetWord qcm_character_2e05_wet_reciprocal_word(float value) {
    if (!qcm_character_finite(value)) { return qcm_Character2e05WetWord_make(0.0,0u,qcm_character_NONFINITE); }
    int bits = asint(value);
    // C-INT_MAX = -17624637. C-bits cannot underflow since C>0.
    if (bits < -17624637) { return qcm_Character2e05WetWord_make(0.0,0u,qcm_character_DOMAIN); }
    int original = 2129859010-bits;
    precise float result = asfloat(original);
    if (!qcm_character_finite(result)) { return qcm_Character2e05WetWord_make(0.0,0u,qcm_character_NONFINITE); }
    return qcm_Character2e05WetWord_make(result,1u,0u);
}
// One complete channel of SSA4718..4744; red then green then blue.
qcm_Character2e05WetWord qcm_character_2e05_wet_root_word(float value) {
    if (!qcm_character_finite(value)) { return qcm_Character2e05WetWord_make(0.0,0u,qcm_character_NONFINITE); }
    int input4718 = asint(value);
    int shifted4719 = input4718>>1u;
    // Any signed32 arithmetic shift1 is [-1073741824,1073741823];
    // adding532487669 yields[-541254155,1606229492], strictly signed32.
    int added4720 = shifted4719+532487669;
    precise float root4721 = asfloat(added4720);
    precise float difference4722 = 1.0-root4721;
    qcm_Character2e05WetWord reciprocal4725 = qcm_character_2e05_wet_reciprocal_word(difference4722);
    if (reciprocal4725.issues!=0u) { return reciprocal4725; }
    precise float doubled4726 = reciprocal4725.value*2.0;
    if (!qcm_character_finite(root4721) || !qcm_character_finite(difference4722)
        || !qcm_character_finite(doubled4726)) { return qcm_Character2e05WetWord_make(0.0,0u,qcm_character_NONFINITE); }
    return qcm_Character2e05WetWord_make(doubled4726,1u,0u);
}
// One complete channel of SSA4745..4765; red then green then blue.
qcm_Character2e05WetWord qcm_character_2e05_wet_ratio_word(float doubled4726) {
    if (!qcm_character_finite(doubled4726)) { return qcm_Character2e05WetWord_make(0.0,0u,qcm_character_NONFINITE); }
    precise float difference4745 = asfloat(0x40154fdfu)-doubled4726;
    precise float offset4746 = doubled4726+asfloat(0x3eaa7ef8u);
    qcm_Character2e05WetWord reciprocal4749 = qcm_character_2e05_wet_reciprocal_word(offset4746);
    if (reciprocal4749.issues!=0u) { return reciprocal4749; }
    precise float ratio4750 = reciprocal4749.value*difference4745;
    precise float square4751 = ratio4750*ratio4750;
    if (!qcm_character_finite4(float4(difference4745, offset4746, ratio4750, square4751))) {
        return qcm_Character2e05WetWord_make(0.0,0u,qcm_character_NONFINITE);
    }
    return qcm_Character2e05WetWord_make(square4751,1u,0u);
}

// F5244..5880. Coverage is the ACTUAL successful field3137, not an input knob.
// WORLD normal2939/4247 and raw OBJECT normal273/4262 are independent endpoints.
// Runtime byte t11+40.w / +104.xy / third camera6 read are independent authored
// source-semantic inputs with origin1, never material file R8/R37 replacements.
qcm_Character2e05Wet qcm_character_2e05_wet_no_global(float3 cd4241, float3 f04244,
    float3 normal4247, float g4253, float4 first_aux,
    float s2951, float difference2962, float coverage3137,
    float3 negative380, float3 object_normal4262, float3 world3144,
    uint prefix40_w4277, uint2 raw104_words, float3 camera6_third,
    float3 scene624, float scene649_x, uint scene619_x,
    uint3 gate) {
    qcm_Character2e05Wet r = qcm_Character2e05Wet_make(cd4241,f04244,normal4247,g4253,
        first_aux.x,first_aux.y,first_aux.z,first_aux.w,0u,0u,0u);
    // Original 4270 false skips every branch-only wet input/read.
    if (!qcm_character_finite(coverage3137)) { return qcm_character_2e05_wet_failure(qcm_character_NONFINITE); }
    if (!qcm_character_finite3(cd4241) || !qcm_character_finite3(f04244)
        || !qcm_character_finite3(normal4247) || !qcm_character_finite(g4253)
        || !qcm_character_finite4(first_aux)) {
        return qcm_character_2e05_wet_failure(qcm_character_NONFINITE);
    }
    if (coverage3137==0.0) { r.computed=1u; return r; }
    uint qualification = qcm_character_2e05_frame_gate(gate);
    if (qualification!=0u) { return qcm_character_2e05_wet_failure(qualification); }
    if (!qcm_character_finite(s2951) || !qcm_character_finite(difference2962)
        || !qcm_character_finite3(negative380)
        || !qcm_character_finite3(object_normal4262) || !qcm_character_finite3(world3144)) {
        return qcm_character_2e05_wet_failure(qcm_character_NONFINITE);
    }
    precise float dot4272 = dot(negative380,normal4247);
    precise float remainder4273 = 1.0-coverage3137;
    precise float dot4274 = dot(object_normal4262,float3(0.0, 0.0, 1.0));
    precise float orientation4275 = clamp(dot4274,0.0,1.0);
    uint shifted4278 = prefix40_w4277>>3u;
    uint class4279 = shifted4278&15u;
    precise float scaled4280 = difference2962*10.0;
    precise float sat4281 = clamp(scaled4280,0.0,1.0);
    precise float twice4282 = sat4281*2.0;
    precise float three4283 = 3.0-twice4282;
    precise float square4284 = sat4281*sat4281;
    precise float product4285 = square4284*three4283;
    precise float remainder4286 = 1.0-product4285;
    precise float strength4290 = asfloat(raw104_words.y);
    if (!qcm_character_finite4(float4(dot4272, remainder4273, dot4274, orientation4275))
        || !qcm_character_finite4(float4(scaled4280, sat4281, twice4282, three4283))
        || !qcm_character_finite4(float4(square4284, product4285, remainder4286, strength4290))) {
        return qcm_character_2e05_wet_failure(qcm_character_NONFINITE);
    }
    precise float strength4315 = strength4290;
    if (strength4290<0.0) {
        precise float input4294 = asfloat(raw104_words.x);
        if (!qcm_character_finite(input4294)) { return qcm_character_2e05_wet_failure(qcm_character_NONFINITE); }
        precise float selected4303 = input4294;
        if (input4294<0.0) {
            // 0..15 minus1 is original signed nsw -1..14; compare as unsigned.
            int minus4297 = int(class4279)-1;
            bool greater4298 = asuint(minus4297)>9u;
            bool equal4299 = class4279==11u;
            bool combined4300 = equal4299 || greater4298;
            selected4303=select(combined4300, 0.0, 1.0);
        }
        precise float one4304 = 1.0-g4253;
        precise float product4305 = selected4303*one4304;
        precise float sum4306 = product4305+g4253;
        precise float one4307 = 1.0-sum4306;
        precise float film4308 = one4307*first_aux.y;
        precise float bias4309 = asfloat(0x3f19999au)-sum4306;
        precise float difference4310 = bias4309-film4308;
        precise float scaled4311 = difference4310*asfloat(0x40555555u);
        precise float sat4312 = clamp(scaled4311,0.0,1.0);
        precise float product4313 = sat4312*remainder4286;
        if (!qcm_character_finite4(float4(selected4303, one4304, product4305, sum4306))
            || !qcm_character_finite4(float4(one4307, film4308, bias4309, difference4310))
            || !qcm_character_finite3(float3(scaled4311, sat4312, product4313))) {
            return qcm_character_2e05_wet_failure(qcm_character_NONFINITE);
        }
        strength4315=product4313;
    }
    if (!qcm_character_finite3(camera6_third) || !qcm_character_finite(scene624.x)
        || !qcm_character_finite(scene649_x)) { return qcm_character_2e05_wet_failure(qcm_character_NONFINITE); }
    precise float3 camera_difference4320 = world3144-camera6_third;
    precise float square4323 = camera_difference4320.x*camera_difference4320.x;
    precise float square4324 = camera_difference4320.y*camera_difference4320.y;
    precise float sum4325 = square4323+square4324;
    precise float square4326 = camera_difference4320.z*camera_difference4320.z;
    precise float sum4327 = sum4325+square4326;
    if (!qcm_character_finite3(camera_difference4320)
        || !qcm_character_finite4(float4(square4323, square4324, sum4325, square4326))
        || !qcm_character_finite(sum4327)) { return qcm_character_2e05_wet_failure(qcm_character_NONFINITE); }
    if (sum4327<0.0) { return qcm_character_2e05_wet_failure(qcm_character_DOMAIN); }
    precise float distance4328 = sqrt(sum4327);
    if (!qcm_character_finite(distance4328)) { return qcm_character_2e05_wet_failure(qcm_character_NONFINITE); }
    precise float fade4339 = 0.0;
    if (!(distance4328>scene624.x)) {
        if (!qcm_character_finite2(scene624.yz)) { return qcm_character_2e05_wet_failure(qcm_character_NONFINITE); }
        precise float mad4335 = mad(distance4328,scene624.y,scene624.z);
        precise float sat4336 = clamp(mad4335,0.0,1.0);
        precise float difference4337 = 1.0-sat4336;
        if (!qcm_character_finite3(float3(mad4335, sat4336, difference4337))) {
            return qcm_character_2e05_wet_failure(qcm_character_NONFINITE);
        }
        fade4339=difference4337;
    }
    // No-global phi4269=3137, but retain the actual original max operands.
    precise float maximum4340 = max(coverage3137,coverage3137);
    precise float maximum4341 = max(maximum4340,0.0);
    if (!qcm_character_finite(maximum4340) || !qcm_character_finite(maximum4341)) {
        return qcm_character_2e05_wet_failure(qcm_character_NONFINITE);
    }
    precise float blend4683 = 0.0;
    if (distance4328<scene649_x) {
        uint bits4348 = scene619_x&6u;
        precise float active4350 = select(bits4348!=0u, 1.0, 0.0);
        bool condition4351 = s2951>asfloat(0x3dcccccdu);
        bool condition4352 = strength4315<0.75;
        bool combined4353 = condition4351 || condition4352;
        precise float selected4354 = select(combined4353, 1.0, 0.0);
        precise float product4355 = selected4354*remainder4273;
        precise float product4356 = product4355*active4350;
        precise float product4357 = maximum4341*asfloat(0x409fffffu);
        precise float difference4358 = product4357+asfloat(0xbfffffffu);
        precise float sat4359 = clamp(difference4358,0.0,1.0);
        precise float minimum4360 = min(product4356,sat4359);
        if (!qcm_character_finite4(float4(product4355, product4356, product4357, difference4358))
            || !qcm_character_finite2(float2(sat4359, minimum4360))) {
            return qcm_character_2e05_wet_failure(qcm_character_NONFINITE);
        }
        if (minimum4360>0.0) {
            qcm_Character2e05Wet failure = qcm_character_2e05_wet_failure(qcm_character_UNSUPPORTED);
            failure.weather_requested4361=1u;
            return failure; // exact reached own weather texture/Log kernel boundary
        }
        // False4361 reaches4673, whose own phi4674 is literal0. FMax remains
        // an executed original operation even when its two operands are zero.
        precise float no_weather4674 = 0.0;
        precise float maximum4678 = max(0.0,no_weather4674);
        if (!qcm_character_finite(maximum4678)) {
            return qcm_character_2e05_wet_failure(qcm_character_NONFINITE);
        }
        blend4683=maximum4678;
    }
    // SSA4673/4679 original no-weather phis: blend4683=0, N4680=object N.
    // The following arithmetic still executes; no positive-coverage early skip.
    precise float scaled4684 = blend4683*asfloat(0x42a9ffffu);
    precise float offset4685 = scaled4684+asfloat(0xbeaaaaaau);
    precise float sat4686 = clamp(offset4685,0.0,1.0);
    precise float maximum4687 = max(maximum4341,sat4686);
    precise float3 scaled4688 = cd4241*asfloat(0x3f515c31u);
    // Original first computes RGB scale4688..90, then complete R4691..93,
    // G4694..96, B4697..99 chains, before the three Saturate4700..02 calls.
    precise float red4691 = scaled4688.x+asfloat(0x3e40efddu);
    precise float red4692 = red4691*cd4241.x;
    precise float red4693 = red4692+asfloat(0x3c887301u);
    precise float green4694 = scaled4688.y+asfloat(0x3e40efddu);
    precise float green4695 = green4694*cd4241.y;
    precise float green4696 = green4695+asfloat(0x3c887301u);
    precise float blue4697 = scaled4688.z+asfloat(0x3e40efddu);
    precise float blue4698 = blue4697*cd4241.z;
    precise float blue4699 = blue4698+asfloat(0x3c887301u);
    precise float3 offset4691 = float3(red4691, green4694, blue4697);
    precise float3 product4692 = float3(red4692, green4695, blue4698);
    precise float3 offset4693 = float3(red4693, green4696, blue4699);
    precise float3 saturated4700 = clamp(offset4693,((float3)(0.0)),((float3)(1.0)));
    precise float3 difference4703 = saturated4700-cd4241;
    precise float strength4706 = maximum4687*strength4315;
    precise float3 product4707 = difference4703*strength4706;
    precise float3 cd4710 = product4707+cd4241;
    if (!qcm_character_finite4(float4(scaled4684, offset4685, sat4686, maximum4687))
        || !qcm_character_finite3(scaled4688) || !qcm_character_finite3(offset4691)
        || !qcm_character_finite3(product4692) || !qcm_character_finite3(offset4693)
        || !qcm_character_finite3(saturated4700) || !qcm_character_finite3(difference4703)
        || !qcm_character_finite(strength4706) || !qcm_character_finite3(product4707)
        || !qcm_character_finite3(cd4710)) { return qcm_character_2e05_wet_failure(qcm_character_NONFINITE); }
    r.cd4818=cd4710;
    if (fade4339==0.0 || coverage3137==1.0) { r.computed=1u; return r; }
    precise float sat4717 = clamp(maximum4687,0.0,1.0);
    qcm_Character2e05WetWord red4726 = qcm_character_2e05_wet_root_word(f04244.x);
    qcm_Character2e05WetWord green4735 = qcm_character_2e05_wet_root_word(f04244.y);
    qcm_Character2e05WetWord blue4744 = qcm_character_2e05_wet_root_word(f04244.z);
    if ((red4726.issues|green4735.issues|blue4744.issues)!=0u) {
        return qcm_character_2e05_wet_failure(red4726.issues|green4735.issues|blue4744.issues);
    }
    qcm_Character2e05WetWord red4751 = qcm_character_2e05_wet_ratio_word(red4726.value);
    qcm_Character2e05WetWord green4758 = qcm_character_2e05_wet_ratio_word(green4735.value);
    qcm_Character2e05WetWord blue4765 = qcm_character_2e05_wet_ratio_word(blue4744.value);
    if ((red4751.issues|green4758.issues|blue4765.issues)!=0u) {
        return qcm_character_2e05_wet_failure(red4751.issues|green4758.issues|blue4765.issues);
    }
    precise float3 square4751 = float3(red4751.value, green4758.value, blue4765.value);
    precise float3 floor4766 = max(((float3)(asfloat(0x3ccccccdu))),square4751);
    precise float one4769 = 1.0-dot4272;
    precise float sum4770 = one4769+remainder4286;
    precise float sat4771 = clamp(sum4770,0.0,1.0);
    precise float product4772 = remainder4273*-0.5;
    precise float product4773 = product4772*strength4315;
    precise float product4774 = product4773*fade4339;
    precise float product4775 = product4774*sat4717;
    precise float sum4776 = product4775+1.0;
    precise float difference4777 = g4253+-1.0;
    precise float product4778 = sum4776*difference4777;
    precise float sum4779 = product4778+1.0;
    precise float3 difference4780 = floor4766-f04244;
    precise float3 product4783 = difference4780*blend4683;
    precise float3 f04786 = product4783+f04244;
    precise float3 difference4789 = object_normal4262-normal4247;
    precise float3 product4792 = blend4683*difference4789;
    precise float3 normal4795 = product4792+normal4247;
    precise float product4798 = sat4771*blend4683;
    precise float sat4799 = clamp(sum4779,0.0,1.0);
    precise float difference4800 = 1.0-sat4799;
    precise float product4801 = product4798*difference4800;
    precise float g4802 = product4801+sat4799;
    precise float difference4803 = 1.0-first_aux.x;
    precise float product4804 = blend4683*difference4803;
    precise float visibility4805 = product4804+first_aux.x;
    precise float product4806 = blend4683*first_aux.y;
    precise float film4807 = first_aux.y-product4806;
    precise float product4808 = blend4683*first_aux.z;
    precise float amount4809 = first_aux.z-product4808;
    precise float product4810 = blend4683*first_aux.w;
    precise float extra4811 = first_aux.w-product4810;
    if (!qcm_character_finite3(square4751) || !qcm_character_finite3(floor4766)
        || !qcm_character_finite4(float4(one4769, sum4770, sat4771, product4772))
        || !qcm_character_finite4(float4(product4773, product4774, product4775, sum4776))
        || !qcm_character_finite3(float3(difference4777, product4778, sum4779))
        || !qcm_character_finite3(difference4780) || !qcm_character_finite3(product4783)
        || !qcm_character_finite3(f04786) || !qcm_character_finite3(difference4789)
        || !qcm_character_finite3(product4792) || !qcm_character_finite3(normal4795)
        || !qcm_character_finite4(float4(product4798, sat4799, difference4800, product4801))
        || !qcm_character_finite4(float4(g4802, difference4803, product4804, visibility4805))
        || !qcm_character_finite4(float4(product4806, film4807, product4808, amount4809))
        || !qcm_character_finite2(float2(product4810, extra4811))) {
        return qcm_character_2e05_wet_failure(qcm_character_NONFINITE);
    }
    precise float length4812 = dot(normal4795,normal4795);
    if (!qcm_character_finite(length4812)) { return qcm_character_2e05_wet_failure(qcm_character_NONFINITE); }
    if (length4812<=0.0) { return qcm_character_2e05_wet_failure(qcm_character_DOMAIN); }
    precise float reciprocal4813 = rsqrt(length4812);
    precise float3 normalized4814 = reciprocal4813*normal4795;
    if (!qcm_character_finite(reciprocal4813) || !qcm_character_finite3(normalized4814)) {
        return qcm_character_2e05_wet_failure(qcm_character_NONFINITE);
    }
    r.f04821=f04786; r.normal4824=normalized4814; r.g4827=g4802;
    r.visibility4828=visibility4805; r.film4829=film4807;
    r.amount4830=amount4809; r.extra4831=extra4811; r.computed=1u; return r;
}
