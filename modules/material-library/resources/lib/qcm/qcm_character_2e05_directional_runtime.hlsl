// requires: qcm_character_2e05_surface, qcm_character_2e05_wet, qcm_character_2e05_weather
// Own PS2e05 finite source-observable directional-light delta and terminal.
// Source reference used by the explicit light caller. Requires qcm_character_local, qcm_character_uv_and_instance, qcm_character_2e05_surface/frame/wet and
// qcm_character_2e05_weather (strict normative Log-zero reference).
// No generic BRDF, free incoming RGB, whole-material or native-GPU ready claim.

struct qcm_Character2e05LightSample {
    float4 value; float2 uv;float lod;uint source_code;uint context;uint provided;uint qualified;uint origin;
};
qcm_Character2e05LightSample qcm_Character2e05LightSample_make(float4 value, float2 uv, float lod, uint source_code, uint context, uint provided, uint qualified, uint origin) { qcm_Character2e05LightSample result_struct = {value, uv, lod, source_code, context, provided, qualified, origin}; return result_struct; }
uint qcm_character_2e05_light_sample_issue(qcm_Character2e05LightSample s, uint source_code, float2 uv, uint context) {
    if (s.provided!=1u||s.qualified!=1u||(s.origin!=1u&&s.origin!=2u)||s.context!=context) {return qcm_character_MISSING;}
    if (s.source_code!=source_code||any(s.uv!=uv)||s.lod!=0.0) {return qcm_character_UNSUPPORTED;}
    if (!qcm_character_finite2(s.uv)||!qcm_character_finite(s.lod)) {return qcm_character_NONFINITE;}
    // Original code31 consumes BA only, code32 consumes RGB only.
    if (source_code==31u && !qcm_character_finite2(s.value.ba)) {return qcm_character_NONFINITE;}
    if (source_code==32u && !qcm_character_finite3(s.value.rgb)) {return qcm_character_NONFINITE;}
    return 0u;
}

struct qcm_Character2e05LightPrelude {
    float3 unit5521; float filtered_roughness5559; float filtered_g5560;
    float nv5799; float nv5800; float3 reflected5806; float3 effective_f05798;
    float glint5518; uint context; uint view_computed; uint computed; uint issues;
};
qcm_Character2e05LightPrelude qcm_Character2e05LightPrelude_make(float3 unit5521, float filtered_roughness5559, float filtered_g5560, float nv5799, float nv5800, float3 reflected5806, float3 effective_f05798, float glint5518, uint context, uint view_computed, uint computed, uint issues) { qcm_Character2e05LightPrelude result_struct = {unit5521, filtered_roughness5559, filtered_g5560, nv5799, nv5800, reflected5806, effective_f05798, glint5518, context, view_computed, computed, issues}; return result_struct; }
qcm_Character2e05LightPrelude qcm_character_2e05_light_prelude_failure(uint i) {
    qcm_Character2e05LightPrelude r = (qcm_Character2e05LightPrelude)0;r.issues=i;return r;
}
// n198 is the original signed WORLD geometry endpoint, not N4824 or OBJECT N273.
// unit5521 derivatives are acquired by the caller from the SAME normalization.
// The caller must obtain fine UV and coarse normalized geometry before varying
// failure/discard; they are actual derivative values, not editable snapshots.
qcm_CharacterNormal qcm_character_2e05_light_geometry(float3 n198, uint3 gate) {
    if (gate.x!=1u || gate.y!=1u || (gate.z!=1u && gate.z!=2u)) {
        return qcm_CharacterNormal_make(((float3)(0.0)),0u,qcm_character_MISSING);
    }
    if (!qcm_character_finite3(n198)) { return qcm_CharacterNormal_make(((float3)(0.0)),0u,qcm_character_NONFINITE); }
    precise float l5519 = dot(n198,n198);
    if (!qcm_character_finite(l5519)) { return qcm_CharacterNormal_make(((float3)(0.0)),0u,qcm_character_NONFINITE); }
    if (l5519<=0.0) { return qcm_CharacterNormal_make(((float3)(0.0)),0u,qcm_character_DOMAIN); }
    precise float inverse5520 = rsqrt(l5519);precise float3 unit5521 = inverse5520*n198;
    if (!qcm_character_finite(inverse5520)||!qcm_character_finite3(unit5521)) { return qcm_CharacterNormal_make(((float3)(0.0)),0u,qcm_character_NONFINITE); }
    return qcm_CharacterNormal_make(unit5521,1u,0u);
}
qcm_Character2e05LightPrelude qcm_character_2e05_light_roughness(qcm_Character2e05First first, qcm_Character2e05Wet wet, qcm_CharacterNormal geometry, float3 position268, float camera9_z, float2 uv_fine_x, float2 uv_fine_y, float3 normal_coarse_x, float3 normal_coarse_y, float2 scene726, uint scene724, uint context, uint3 gate) {
    if (first.computed!=1u || wet.computed!=1u || geometry.computed!=1u
        || first.issues!=0u || wet.issues!=0u || geometry.issues!=0u) {
        return qcm_character_2e05_light_prelude_failure(first.issues|wet.issues|geometry.issues|qcm_character_MISSING);
    }
    if (gate.x!=1u||gate.y!=1u||(gate.z!=1u&&gate.z!=2u)||context==0u) {
        return qcm_character_2e05_light_prelude_failure(qcm_character_MISSING);
    }
    if (!qcm_character_finite3(position268)
        ||!qcm_character_finite(camera9_z)||!qcm_character_finite2(uv_fine_x)||!qcm_character_finite2(uv_fine_y)
        ||!qcm_character_finite3(normal_coarse_x)||!qcm_character_finite3(normal_coarse_y)
        ||!qcm_character_finite2(scene726)||!qcm_character_finite(first.scalar1844)) {
        return qcm_character_2e05_light_prelude_failure(qcm_character_NONFINITE);
    }
    precise float2 scaled4836 = camera9_z*uv_fine_x;
    precise float2 scaled4840 = float2(camera9_z*uv_fine_y.x, uv_fine_y.y*camera9_z);
    if (!qcm_character_finite2(scaled4836)||!qcm_character_finite2(scaled4840)) {
        return qcm_character_2e05_light_prelude_failure(qcm_character_NONFINITE);
    }
    precise float fade4858 = 0.0;
    if (scene726.x>0.0) {
        precise float x4846 = position268.x*position268.x;precise float y4847 = position268.y*position268.y;
        precise float xy4848 = x4846+y4847;precise float z4849 = position268.z*position268.z;precise float sum4850 = xy4848+z4849;
        if (!qcm_character_finite(x4846)||!qcm_character_finite(y4847)||!qcm_character_finite(xy4848)
            ||!qcm_character_finite(z4849)||!qcm_character_finite(sum4850)) {
            return qcm_character_2e05_light_prelude_failure(qcm_character_NONFINITE);
        }
        precise float length4851 = sqrt(sum4850);precise float distance4852 = length4851-scene726.x;
        precise float denominator4854 = max(scene726.y,asfloat(0x3727c5acu));
        precise float ratio4855 = distance4852/denominator4854;
        if (!qcm_character_finite(length4851)||!qcm_character_finite(distance4852)||!qcm_character_finite(ratio4855)) {
            return qcm_character_2e05_light_prelude_failure(qcm_character_NONFINITE);
        }
        fade4858=clamp(ratio4855,0.0,1.0);
    }
    precise float remainder4859 = 1.0-fade4858;precise float glint_weight4860 = remainder4859*first.scalar1844;
    bool requires_glint4865 = scene724!=0u && glint_weight4860>0.0;
    precise float roughness4866 = 1.0-wet.g4827;precise float floor4867 = max(roughness4866,asfloat(0x3cf5c28fu));
    precise float alpha4868 = floor4867*floor4867;
    if (!qcm_character_finite(remainder4859)||!qcm_character_finite(glint_weight4860)
        ||!qcm_character_finite(roughness4866)||!qcm_character_finite(floor4867)||!qcm_character_finite(alpha4868)) {
        return qcm_character_2e05_light_prelude_failure(qcm_character_NONFINITE);
    }
    if (requires_glint4865) { return qcm_character_2e05_light_prelude_failure(qcm_character_UNSUPPORTED); }
    // Actual supported first/no-global source path scalar1844=0 proves this
    // original predecessor. Other glint callers are explicitly not supported.
    precise float scale5524 = camera9_z*asfloat(0x3eb504f3u);
    precise float3 abs5528 = abs(normal_coarse_x);precise float3 abs5534 = abs(normal_coarse_y);
    precise float3 sum5537 = abs5534+abs5528;precise float3 delta5540 = sum5537*scale5524;
    precise float3 perturbed5543 = delta5540+geometry.value;
    precise float length5546 = dot(perturbed5543,perturbed5543);
    if (!qcm_character_finite(scale5524)||!qcm_character_finite3(sum5537)||!qcm_character_finite3(delta5540)
        ||!qcm_character_finite3(perturbed5543)||!qcm_character_finite(length5546)) {
        return qcm_character_2e05_light_prelude_failure(qcm_character_NONFINITE);
    }
    if (length5546<=0.0) { return qcm_character_2e05_light_prelude_failure(qcm_character_DOMAIN); }
    precise float inverse5547 = rsqrt(length5546);
    precise float3 filtered5548 = float3(inverse5547*perturbed5543.x, perturbed5543.y*inverse5547, perturbed5543.z*inverse5547);
    precise float dot5551 = dot(filtered5548,geometry.value);precise float difference5552 = dot5551-1.0;
    precise float alpha_four5553 = alpha4868*alpha4868;precise float variance5554 = difference5552*asfloat(0x3c5e5bd8u);
    precise float difference5555 = alpha_four5553-variance5554;precise float positive5556 = max(difference5555,0.0);
    if (!qcm_character_finite(inverse5547)||!qcm_character_finite3(filtered5548)||!qcm_character_finite(dot5551)
        ||!qcm_character_finite(difference5552)||!qcm_character_finite(alpha_four5553)
        ||!qcm_character_finite(variance5554)||!qcm_character_finite(difference5555)||!qcm_character_finite(positive5556)) {
        return qcm_character_2e05_light_prelude_failure(qcm_character_NONFINITE);
    }
    // Own F6659..6661: Log then *.25 then Exp. Strict-zero -> zero exp
    // uses this own positive exponent; no floating Inf or epsilon.
    qcm_Character2e05WeatherScalar root5559 = qcm_character_2e05_weather_power(positive5556,0.25);
    if (root5559.computed!=1u||root5559.issues!=0u) { return qcm_character_2e05_light_prelude_failure(root5559.issues); }
    precise float filtered_g5560 = 1.0-root5559.value;
    if (!qcm_character_finite(filtered_g5560)) {return qcm_character_2e05_light_prelude_failure(qcm_character_NONFINITE);}
    return qcm_Character2e05LightPrelude_make(geometry.value,root5559.value,filtered_g5560,
        0.0,0.0,((float3)(0.0)),((float3)(0.0)),1.0,context,0u,1u,0u);
}
// Source AUX5729..5794 executes between roughness and view5799..5808.
// This separate view function prevents caller composition from moving it above AUX.
qcm_Character2e05LightPrelude qcm_character_2e05_light_view(qcm_Character2e05LightPrelude rough, qcm_Character2e05Wet wet, float3 negative380, uint derived3056, uint3 gate) {
    if (rough.computed!=1u||rough.issues!=0u||wet.computed!=1u||wet.issues!=0u
        ||gate.x!=1u||gate.y!=1u||(gate.z!=1u&&gate.z!=2u)||rough.context==0u) {
        return qcm_character_2e05_light_prelude_failure(rough.issues|wet.issues|qcm_character_MISSING);
    }
    if (!qcm_character_finite3(negative380)||!qcm_character_finite3(wet.normal4824)||!qcm_character_finite3(wet.f04821)) {
        return qcm_character_2e05_light_prelude_failure(qcm_character_NONFINITE);
    }
    precise float nv5799 = dot(wet.normal4824,negative380);precise float nv5800 = clamp(nv5799,0.0,1.0);
    precise float3 positive379 = ((float3)(asfloat(0x80000000u)))-negative380;
    precise float positive_dot5801 = dot(positive379,wet.normal4824);precise float twice5802 = positive_dot5801*2.0;
    precise float3 reflected_product5803 = twice5802*wet.normal4824;precise float3 reflected5806 = positive379-reflected_product5803;
    precise float effective_blue5798 = select((derived3056&1u)!=0u, 0.0, wet.f04821.b);
    if (!qcm_character_finite(nv5799)
        ||!qcm_character_finite3(positive379)||!qcm_character_finite(positive_dot5801)
        ||!qcm_character_finite(twice5802)||!qcm_character_finite3(reflected_product5803)||!qcm_character_finite3(reflected5806)) {
        return qcm_character_2e05_light_prelude_failure(qcm_character_NONFINITE);
    }
    return qcm_Character2e05LightPrelude_make(rough.unit5521,rough.filtered_roughness5559,rough.filtered_g5560,
        nv5799,nv5800,reflected5806,float3(wet.f04821.rg, effective_blue5798),rough.glint5518,rough.context,1u,1u,0u);
}

struct qcm_Character2e05Aux {
    float3 weighted_mfp5760;float3 store_rgb5778;float3 store_cd5792;
    uint mark5782;uint store_required;uint context;uint computed;uint issues;
};
qcm_Character2e05Aux qcm_Character2e05Aux_make(float3 weighted_mfp5760, float3 store_rgb5778, float3 store_cd5792, uint mark5782, uint store_required, uint context, uint computed, uint issues) { qcm_Character2e05Aux result_struct = {weighted_mfp5760, store_rgb5778, store_cd5792, mark5782, store_required, context, computed, issues}; return result_struct; }
qcm_Character2e05Aux qcm_character_2e05_aux_failure(uint i) {qcm_Character2e05Aux r = (qcm_Character2e05Aux)0;r.issues=i;return r;}
// The actual AUX/MFP producer; original UAV coordinates/writes are not performed here.
qcm_Character2e05Aux qcm_character_2e05_aux(qcm_Character2e05First first, qcm_Character2e05Wet wet, float3 mfp4250, float weight2952, float position107, float camera8_z, float scene133_z, float2 scene273, uint context, uint3 gate) {
    if (first.computed!=1u||first.issues!=0u||wet.computed!=1u||wet.issues!=0u
        ||gate.x!=1u||gate.y!=1u||(gate.z!=1u&&gate.z!=2u)||context==0u) {
        return qcm_character_2e05_aux_failure(first.issues|wet.issues|qcm_character_MISSING);
    }
    if (!qcm_character_finite3(mfp4250)||!qcm_character_finite(weight2952)||!qcm_character_finite(position107)
        ||!qcm_character_finite(camera8_z)||!qcm_character_finite(scene133_z)||!qcm_character_finite2(scene273)
        ||!qcm_character_finite(first.coverage1846)) {return qcm_character_2e05_aux_failure(qcm_character_NONFINITE);}

    // F5224 / %4250
    precise float v4250 = mfp4250.r;
    // F5225 / %4251
    precise float v4251 = mfp4250.g;
    // F5226 / %4252
    precise float v4252 = mfp4250.b;
    // F3720 / %2952
    precise float v2952 = weight2952;
    // F404 / %107
    precise float v107 = position107;
    // F6851 / %5733
    precise float v5733 = camera8_z;
    // F6853 / %5735
    precise float v5735 = scene133_z;
    // F6872 / %5754
    precise float v5754 = scene273.x;
    // F6874 / %5756
    precise float v5756 = scene273.y;
    // F2442 / %1846
    precise float v1846 = first.coverage1846;
    // F6847 / %5729
    precise float v5729 = v4250 * v2952;
    if (!qcm_character_finite(v5729)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6848 / %5730
    precise float v5730 = v4251 * v2952;
    if (!qcm_character_finite(v5730)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6849 / %5731
    precise float v5731 = v4252 * v2952;
    if (!qcm_character_finite(v5731)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6854 / %5736
    precise float v5736 = max(v5730,v5731);
    if (!qcm_character_finite(v5736)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6855 / %5737
    precise float v5737 = max(v5729,v5736);
    if (!qcm_character_finite(v5737)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6856 / %5738
    int v5738 = asint(v5737);
    if (v5738 < -17624637) { return qcm_character_2e05_aux_failure(qcm_character_DOMAIN); }
    // F6857 / %5739
    int v5739 = 2129859010 - v5738;
    // F6858 / %5740
    precise float v5740 = asfloat(v5739);
    if (!qcm_character_finite(v5740)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6859 / %5741
    precise float v5741 = v107 * asfloat(0x3fe02757u);
    if (!qcm_character_finite(v5741)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6860 / %5742
    precise float v5742 = v5741 * v5733;
    if (!qcm_character_finite(v5742)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6861 / %5743
    precise float v5743 = v5742 * v5735;
    if (!qcm_character_finite(v5743)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6862 / %5744
    precise float v5744 = v5743 * v5740;
    if (!qcm_character_finite(v5744)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6863 / %5745
    precise float v5745 = v5744 * asfloat(0xbfb8aa3bu);
    if (!qcm_character_finite(v5745)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6864 / %5746
    precise float v5746 = exp2(v5745);
    if (!qcm_character_finite(v5746)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6865 / %5747
    precise float v5747 = v5746 * 2.500000e-01;
    if (!qcm_character_finite(v5747)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6866 / %5748
    precise float v5748 = v5744 * asfloat(0xbef6384fu);
    if (!qcm_character_finite(v5748)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6867 / %5749
    precise float v5749 = exp2(v5748);
    if (!qcm_character_finite(v5749)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6868 / %5750
    precise float v5750 = v5749 * 7.500000e-01;
    if (!qcm_character_finite(v5750)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6869 / %5751
    precise float v5751 = v5750 + v5747;
    if (!qcm_character_finite(v5751)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6870 / %5752
    precise float v5752 = clamp(v5751,0.0,1.0);
    if (!qcm_character_finite(v5752)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6873 / %5755
    precise float v5755 = v5754 * v5752;
    if (!qcm_character_finite(v5755)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6875 / %5757
    precise float v5757 = 1.000000e+00 - v5756;
    if (!qcm_character_finite(v5757)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6876 / %5758
    precise float v5758 = v5757 + v5755;
    if (!qcm_character_finite(v5758)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6877 / %5759
    precise float v5759 = clamp(v5758,0.0,1.0);
    if (!qcm_character_finite(v5759)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6878 / %5760
    precise float v5760 = v5759 * v5729;
    if (!qcm_character_finite(v5760)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6879 / %5761
    precise float v5761 = v5759 * v5730;
    if (!qcm_character_finite(v5761)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6880 / %5762
    precise float v5762 = v5759 * v5731;
    if (!qcm_character_finite(v5762)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6881 / %5763
    precise float v5763 = max(v5761,v5762);
    if (!qcm_character_finite(v5763)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6882 / %5764
    precise float v5764 = max(v5760,v5763);
    if (!qcm_character_finite(v5764)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6883 / %5765
    bool v5765 = v5764 > 0.000000e+00;
    // F6884 / %5766
    uint v5766 = select(v5765, 1u, 0u);
    // F6885 / %5767
    bool v5767 = v1846 >= 1.000000e+00;
    // F6886 / %5768
    uint v5768 = select(v5767, 0u, v5766);
    // F6887 / %5769
    bool v5769 = v5768 == 0;
    precise float3 store_rgb5778 = ((float3)(0.0));precise float3 store_cd5792 = ((float3)(0.0));
    if (!v5769) {
    // F6891 / %5771
    precise float v5771 = v5760 * 5.000000e-01;
    if (!qcm_character_finite(v5771)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6892 / %5772
    precise float v5772 = v5761 * 5.000000e-01;
    if (!qcm_character_finite(v5772)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6893 / %5773
    precise float v5773 = v5762 * 5.000000e-01;
    if (!qcm_character_finite(v5773)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6894 / %5774
    precise float v5774 = max(v5771,asfloat(0x3b808081u));
    if (!qcm_character_finite(v5774)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6895 / %5775
    precise float v5775 = max(v5772,asfloat(0x3b808081u));
    if (!qcm_character_finite(v5775)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    // F6896 / %5776
    precise float v5776 = max(v5773,asfloat(0x3b808081u));
    if (!qcm_character_finite(v5776)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
        store_rgb5778=float3(v5774, v5775, v5776);
    }
    // F6903 / %5781
    bool v5781 = v5768 != 0;
    // F6904 / %5782
    uint v5782 = select(v5781, 128u, 0u);
    if (!v5769) {
    // F5867 / %4818
    precise float v4818 = wet.cd4818.r;
    // F5868 / %4819
    precise float v4819 = wet.cd4818.g;
    // F5869 / %4820
    precise float v4820 = wet.cd4818.b;
    if (v4818 < 0.0) { return qcm_character_2e05_aux_failure(qcm_character_DOMAIN); }
    // F6917 / %5792
    precise float v5792 = sqrt(v4818);
    if (!qcm_character_finite(v5792)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    if (v4819 < 0.0) { return qcm_character_2e05_aux_failure(qcm_character_DOMAIN); }
    // F6918 / %5793
    precise float v5793 = sqrt(v4819);
    if (!qcm_character_finite(v5793)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
    if (v4820 < 0.0) { return qcm_character_2e05_aux_failure(qcm_character_DOMAIN); }
    // F6919 / %5794
    precise float v5794 = sqrt(v4820);
    if (!qcm_character_finite(v5794)) { return qcm_character_2e05_aux_failure(qcm_character_NONFINITE); }
        store_cd5792=float3(v5792, v5793, v5794);
    }
    return qcm_Character2e05Aux_make(float3(v5760, v5761, v5762),store_rgb5778,store_cd5792,
        v5782,v5768,context,1u,0u);
}
struct qcm_Character2e05EnvironmentPlan {
    float2 ba_uv;float2 film_uv;uint film_required;uint required;uint context;uint computed;uint issues;
};
qcm_Character2e05EnvironmentPlan qcm_character_2e05_environment_plan(qcm_Character2e05LightPrelude pre, qcm_Character2e05Wet wet, uint prefix40_z) {
    qcm_Character2e05EnvironmentPlan r = (qcm_Character2e05EnvironmentPlan)0;
    if (pre.computed!=1u||pre.view_computed!=1u||pre.issues!=0u||wet.computed!=1u||wet.issues!=0u||pre.context==0u) {
        r.issues=pre.issues|wet.issues|qcm_character_MISSING;return r;
    }
    r.context=pre.context;
    if ((prefix40_z&1048576u)!=0u) {r.computed=1u;return r;}
    if (!qcm_character_finite(pre.nv5800)||!qcm_character_finite(pre.filtered_g5560)||!qcm_character_finite(wet.film4829)) {
        r.issues=qcm_character_NONFINITE;return r;
    }
    precise float x6101 = pre.nv5800*0.984375;precise float y6102 = pre.filtered_g5560*0.984375;
    r.ba_uv=float2(x6101+0.0078125, y6102+0.0078125);
    r.film_uv=float2(wet.film4829, pre.nv5800);
    if (!qcm_character_finite2(r.ba_uv)||!qcm_character_finite2(r.film_uv)) {r.issues=qcm_character_NONFINITE;return r;}
    r.film_required=select(wet.film4829>0.0, 1u, 0u);r.required=1u;r.computed=1u;return r;
}
struct qcm_Character2e05EnvironmentEnergy {
    float3 f06143;float multiscatter6147;float remainder6150;uint required;uint context;uint computed;uint issues;
};
qcm_Character2e05EnvironmentEnergy qcm_Character2e05EnvironmentEnergy_make(float3 f06143, float multiscatter6147, float remainder6150, uint required, uint context, uint computed, uint issues) { qcm_Character2e05EnvironmentEnergy result_struct = {f06143, multiscatter6147, remainder6150, required, context, computed, issues}; return result_struct; }
qcm_Character2e05EnvironmentEnergy qcm_character_2e05_environment_failure(uint i) {
    qcm_Character2e05EnvironmentEnergy r = (qcm_Character2e05EnvironmentEnergy)0;r.issues=i;return r;
}
qcm_Character2e05EnvironmentEnergy qcm_character_2e05_environment_energy(qcm_Character2e05EnvironmentPlan p, qcm_Character2e05LightPrelude pre, qcm_Character2e05LightSample ba, qcm_Character2e05LightSample film) {
    if (p.computed!=1u||p.issues!=0u||pre.view_computed!=1u||pre.computed!=1u||pre.issues!=0u||p.context!=pre.context) {
        return qcm_character_2e05_environment_failure(p.issues|pre.issues|qcm_character_MISSING);
    }
    qcm_Character2e05EnvironmentEnergy r = (qcm_Character2e05EnvironmentEnergy)0;r.context=p.context;
    // Exact original prefix bit20 predecessor, never a sampled-energy substitute.
    if (p.required==0u) {r.computed=1u;return r;}
    uint issue_ba = qcm_character_2e05_light_sample_issue(ba,31u,p.ba_uv,p.context);
    if (issue_ba!=0u) {return qcm_character_2e05_environment_failure(issue_ba);}

    // F7254 / %6106
    precise float v6106 = ba.value.b;
    // F7255 / %6107
    precise float v6107 = ba.value.a;
    // F5870 / %4821
    precise float v4821 = pre.effective_f05798.r;
    // F5871 / %4822
    precise float v4822 = pre.effective_f05798.g;
    // F6926 / %5798
    precise float v5798 = pre.effective_f05798.b;
    // F7256 / %6108
    precise float v6108 = v6106 * v4821;
    if (!qcm_character_finite(v6108)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7257 / %6109
    precise float v6109 = v6106 * v4822;
    if (!qcm_character_finite(v6109)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7258 / %6110
    precise float v6110 = v6106 * v5798;
    if (!qcm_character_finite(v6110)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7259 / %6111
    precise float v6111 = v6108 + v6107;
    if (!qcm_character_finite(v6111)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7260 / %6112
    precise float v6112 = v6109 + v6107;
    if (!qcm_character_finite(v6112)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7261 / %6113
    precise float v6113 = v6110 + v6107;
    if (!qcm_character_finite(v6113)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7262 / %6114
    precise float v6114 = v6106 + v6107;
    if (!qcm_character_finite(v6114)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    precise float3 f06143 = float3(v6111, v6112, v6113);
    if (p.film_required!=0u) {
    uint issue_film = qcm_character_2e05_light_sample_issue(film,32u,p.film_uv,p.context);
    if (issue_film!=0u) {return qcm_character_2e05_environment_failure(issue_film);}
    // F7268 / %6118
    precise float v6118 = film.value.r;
    // F7269 / %6119
    precise float v6119 = film.value.g;
    // F7270 / %6120
    precise float v6120 = film.value.b;
    // F7271 / %6121
    precise float v6121 = v6118 + -5.000000e-01;
    if (!qcm_character_finite(v6121)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7272 / %6122
    precise float v6122 = v6119 + -5.000000e-01;
    if (!qcm_character_finite(v6122)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7273 / %6123
    precise float v6123 = v6120 + -5.000000e-01;
    if (!qcm_character_finite(v6123)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7274 / %6124
    precise float v6124 = 1.000000e+00 - v4821;
    if (!qcm_character_finite(v6124)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7275 / %6125
    precise float v6125 = 1.000000e+00 - v4822;
    if (!qcm_character_finite(v6125)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7276 / %6126
    precise float v6126 = 1.000000e+00 - v5798;
    if (!qcm_character_finite(v6126)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7277 / %6127
    precise float v6127 = v4821 * 4.000000e+00;
    if (!qcm_character_finite(v6127)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7278 / %6128
    precise float v6128 = v6127 * v6124;
    if (!qcm_character_finite(v6128)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7279 / %6129
    precise float v6129 = v6128 * v6121;
    if (!qcm_character_finite(v6129)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7280 / %6130
    precise float v6130 = v4822 * 4.000000e+00;
    if (!qcm_character_finite(v6130)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7281 / %6131
    precise float v6131 = v6130 * v6125;
    if (!qcm_character_finite(v6131)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7282 / %6132
    precise float v6132 = v6131 * v6122;
    if (!qcm_character_finite(v6132)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7283 / %6133
    precise float v6133 = v5798 * 4.000000e+00;
    if (!qcm_character_finite(v6133)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7284 / %6134
    precise float v6134 = v6133 * v6126;
    if (!qcm_character_finite(v6134)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7285 / %6135
    precise float v6135 = v6134 * v6123;
    if (!qcm_character_finite(v6135)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7286 / %6136
    precise float v6136 = v6129 + v6111;
    if (!qcm_character_finite(v6136)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7287 / %6137
    precise float v6137 = v6132 + v6112;
    if (!qcm_character_finite(v6137)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7288 / %6138
    precise float v6138 = v6135 + v6113;
    if (!qcm_character_finite(v6138)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7289 / %6139
    precise float v6139 = clamp(v6136,0.0,1.0);
    if (!qcm_character_finite(v6139)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7290 / %6140
    precise float v6140 = clamp(v6137,0.0,1.0);
    if (!qcm_character_finite(v6140)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7291 / %6141
    precise float v6141 = clamp(v6138,0.0,1.0);
    if (!qcm_character_finite(v6141)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
        f06143=float3(v6139, v6140, v6141);
    }
    // F7295 / %6143
    precise float v6143 = f06143.r;
    // F7296 / %6144
    precise float v6144 = f06143.g;
    // F7297 / %6145
    precise float v6145 = f06143.b;
    if (v6114==0.0) { return qcm_character_2e05_environment_failure(qcm_character_DOMAIN); }
    // F7298 / %6146
    precise float v6146 = 1.000000e+00 / v6114;
    if (!qcm_character_finite(v6146)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7299 / %6147
    precise float v6147 = v6146 + -1.000000e+00;
    if (!qcm_character_finite(v6147)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7300 / %6148
    precise float v6148 = max(v6144,v6145);
    if (!qcm_character_finite(v6148)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7301 / %6149
    precise float v6149 = max(v6143,v6148);
    if (!qcm_character_finite(v6149)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    // F7302 / %6150
    precise float v6150 = 1.000000e+00 - v6149;
    if (!qcm_character_finite(v6150)) { return qcm_character_2e05_environment_failure(qcm_character_NONFINITE); }
    return qcm_Character2e05EnvironmentEnergy_make(f06143,v6147,v6150,1u,p.context,1u,0u);
}
struct qcm_Character2e05MainPlan {
    float value[23]; float2 brdf_uv; float2 film_vh_uv;float2 film_nl_uv;
    uint film_required; uint required; uint context; uint computed; uint issues;
};
qcm_Character2e05MainPlan qcm_character_2e05_main_failure(uint i) {
    qcm_Character2e05MainPlan r = (qcm_Character2e05MainPlan)0;r.issues=i;return r;
}
// This source profile uses actual scene82.w<0 (original shadow skip), and
// exposes entity prefix+40.y bit18; it does not invent a shadow sample.
void qcm_character_2e05_main_plan(qcm_Character2e05First first, qcm_Character2e05Wet wet, qcm_Character2e05LightPrelude pre, float3 negative380, float4 scene82, float3 scene83, float4 scene84, float scene30_x, float scene85_z, uint scene85_x, uint scene724, uint prefix40_y, uint derived3056, uint3 gate, inout qcm_Character2e05MainPlan runtime_output) {
    // Separate fresh-zero result: partial success r is never exposed on failure.
    qcm_Character2e05MainPlan runtime_zero = (qcm_Character2e05MainPlan)0;
    runtime_output=runtime_zero;

    if (pre.view_computed!=1u||pre.computed!=1u||pre.issues!=0u||wet.computed!=1u||wet.issues!=0u||first.computed!=1u||first.issues!=0u) {
        runtime_output.issues=pre.issues|wet.issues|first.issues|qcm_character_MISSING; return;
    }
    if (gate.x!=1u||gate.y!=1u||(gate.z!=1u&&gate.z!=2u)||pre.context==0u) {
        runtime_output.issues=qcm_character_MISSING; return;
    }
    if (!qcm_character_finite(scene82.w)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    qcm_Character2e05MainPlan r = (qcm_Character2e05MainPlan)0;r.context=pre.context;
    if (scene82.w < -1.0 || (prefix40_y&262144u)!=0u) {r.computed=1u;runtime_output=r; return;}
    if (!qcm_character_finite3(scene82.xyz)||!qcm_character_finite3(scene83)||!qcm_character_finite4(scene84)
        ||!qcm_character_finite(scene30_x)||!qcm_character_finite(scene85_z)||!qcm_character_finite3(negative380)) {
        runtime_output.issues=qcm_character_NONFINITE; return;
    }

    // F10330 / %8862
    precise float v8862 = scene82.x;
    // F10331 / %8863
    precise float v8863 = scene82.y;
    // F10332 / %8864
    precise float v8864 = scene82.z;
    // F10334 / %8866
    precise float v8866 = scene83.r;
    // F10335 / %8867
    precise float v8867 = scene83.g;
    // F10336 / %8868
    precise float v8868 = scene83.b;
    // F10338 / %8870
    precise float v8870 = scene84.x;
    // F10339 / %8871
    precise float v8871 = scene84.y;
    // F10340 / %8872
    precise float v8872 = dot(float3(v8866, v8867, v8868),float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    if (!qcm_character_finite(v8872)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F6925 / %5797
    bool v5797 = (derived3056&1u)!=0u;
    // F10341 / %8873
    precise float v8873 = select(v5797, v8870, v8866);
    if (!qcm_character_finite(v8873)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10342 / %8874
    precise float v8874 = select(v5797, v8872, v8867);
    if (!qcm_character_finite(v8874)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10343 / %8875
    precise float v8875 = select(v5797, v8871, v8868);
    if (!qcm_character_finite(v8875)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10345 / %8877
    precise float v8877 = scene30_x;
    // F10346 / %8878
    precise float v8878 = v8877 * v8873;
    if (!qcm_character_finite(v8878)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10347 / %8879
    precise float v8879 = v8877 * v8874;
    if (!qcm_character_finite(v8879)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10348 / %8880
    precise float v8880 = v8877 * v8875;
    if (!qcm_character_finite(v8880)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10349 / %8881
    precise float v8881 = scene84.z;
    // F10350 / %8882
    precise float v8882 = scene84.w;
    // F10351 / %8883
    precise float v8883 = abs(scene82.w);
    // F10353 / %8885
    precise float v8885 = scene85_z;
    // F10356 / %8888
    bool v8888 = scene85_x==2u;
    // F10357 / %8889
    precise float v8889 = select(v8888, 1.000000e+00, v8885);
    if (!qcm_character_finite(v8889)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (scene82.w >= 0.0) { runtime_output.issues=qcm_character_UNSUPPORTED; return; }
    // F10401 / %8925
    precise float v8925 = 1.0;
    // F10402 / %8926
    precise float v8926 = 1.0;
    // F10403 / %8927
    precise float v8927 = 1.0;
    // F10404 / %8928
    precise float v8928 = min(v8926,v8927);
    if (!qcm_character_finite(v8928)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10405 / %8929
    precise float v8929 = min(v8925,v8928);
    if (!qcm_character_finite(v8929)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10406 / %8930
    bool v8930 = v8929 < asfloat(0x38800000u);
    if (v8930) {r.computed=1u;runtime_output=r; return;}
    // F6662 / %5560
    precise float v5560 = pre.filtered_g5560;
    // F709 / %379
    precise float v379 = asfloat(0x80000000u)-negative380.x;
    // F711 / %381
    precise float v381 = asfloat(0x80000000u)-negative380.y;
    // F713 / %383
    precise float v383 = asfloat(0x80000000u)-negative380.z;
    // F710 / %380
    precise float v380 = negative380.x;
    // F712 / %382
    precise float v382 = negative380.y;
    // F714 / %384
    precise float v384 = negative380.z;
    // F5873 / %4824
    precise float v4824 = wet.normal4824.x;
    // F5874 / %4825
    precise float v4825 = wet.normal4824.y;
    // F5875 / %4826
    precise float v4826 = wet.normal4824.z;
    // F5877 / %4828
    precise float v4828 = wet.visibility4828;
    // F6927 / %5799
    precise float v5799 = pre.nv5799;
    // F6928 / %5800
    precise float v5800 = pre.nv5800;
    // F5880 / %4831
    precise float v4831 = wet.extra4831;
    // F5230 / %4256
    precise float v4256 = first.coat1842;
    // F6934 / %5806
    precise float v5806 = pre.reflected5806.x;
    // F6935 / %5807
    precise float v5807 = pre.reflected5806.y;
    // F6936 / %5808
    precise float v5808 = pre.reflected5806.z;
    // F10410 / %8932
    precise float v8932 = v8889 * v5560;
    if (!qcm_character_finite(v8932)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10411 / %8933
    precise float v8933 = v8862 - v379;
    if (!qcm_character_finite(v8933)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10412 / %8934
    precise float v8934 = v8863 - v381;
    if (!qcm_character_finite(v8934)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10413 / %8935
    precise float v8935 = v8864 - v383;
    if (!qcm_character_finite(v8935)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10414 / %8936
    precise float v8936 = dot(float3(v8933, v8934, v8935),float3(v8933, v8934, v8935));
    if (!qcm_character_finite(v8936)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v8936 <= 0.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10415 / %8937
    precise float v8937 = rsqrt(v8936);
    if (!qcm_character_finite(v8937)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10416 / %8938
    precise float v8938 = v8937 * v8933;
    if (!qcm_character_finite(v8938)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10417 / %8939
    precise float v8939 = v8937 * v8934;
    if (!qcm_character_finite(v8939)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10418 / %8940
    precise float v8940 = v8937 * v8935;
    if (!qcm_character_finite(v8940)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10419 / %8941
    precise float v8941 = dot(float3(v380, v382, v384),float3(v8938, v8939, v8940));
    if (!qcm_character_finite(v8941)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10420 / %8942
    precise float v8942 = dot(float3(v8862, v8863, v8864),float3(v4824, v4825, v4826));
    if (!qcm_character_finite(v8942)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10421 / %8943
    precise float v8943 = clamp(v8942,0.0,1.0);
    if (!qcm_character_finite(v8943)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10422 / %8944
    precise float v8944 = 1.000000e+00 - v4828;
    if (!qcm_character_finite(v8944)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10423 / %8945
    int v8945 = asint(v8944);
    if (v8945 < -17624637) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10424 / %8946
    int v8946 = 2129859010 - v8945;
    // F10425 / %8947
    precise float v8947 = asfloat(v8946);
    if (!qcm_character_finite(v8947)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10426 / %8948
    precise float v8948 = v8943 * v8943;
    if (!qcm_character_finite(v8948)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10427 / %8949
    precise float v8949 = v8948 * v8947;
    if (!qcm_character_finite(v8949)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10428 / %8950
    precise float v8950 = clamp(v8949,0.0,1.0);
    if (!qcm_character_finite(v8950)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10429 / %8951
    precise float v8951 = v8950 * v8943;
    if (!qcm_character_finite(v8951)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10430 / %8952
    precise float v8952 = abs(v5799);
    if (!qcm_character_finite(v8952)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10431 / %8953
    precise float v8953 = dot(float3(v4824, v4825, v4826),float3(v8938, v8939, v8940));
    if (!qcm_character_finite(v8953)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10432 / %8954
    precise float v8954 = abs(v8953);
    if (!qcm_character_finite(v8954)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10433 / %8955
    precise float v8955 = 1.000000e+00 - v8932;
    if (!qcm_character_finite(v8955)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10434 / %8956
    precise float v8956 = v8955 * v8955;
    if (!qcm_character_finite(v8956)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10435 / %8957
    precise float v8957 = v8955 * asfloat(0x3fcccccdu);
    if (!qcm_character_finite(v8957)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10436 / %8958
    precise float v8958 = 1.250000e+00 - v8957;
    if (!qcm_character_finite(v8958)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10437 / %8959
    precise float v8959 = v8955 * asfloat(0x3e4ccccdu);
    if (!qcm_character_finite(v8959)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10438 / %8960
    precise float v8960 = asfloat(0x3f0ccccdu) - v8959;
    if (!qcm_character_finite(v8960)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10439 / %8961
    precise float v8961 = max(v8960,v8958);
    if (!qcm_character_finite(v8961)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10440 / %8962
    precise float v8962 = v8956 * 4.000000e+00;
    if (!qcm_character_finite(v8962)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10441 / %8963
    precise float v8963 = min(v8962,1.000000e+00);
    if (!qcm_character_finite(v8963)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10442 / %8964
    precise float v8964 = v8963 + v8954;
    if (!qcm_character_finite(v8964)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10443 / %8965
    precise float v8965 = v8964 * v8961;
    if (!qcm_character_finite(v8965)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10444 / %8966
    precise float v8966 = v8954 + asfloat(0x3ccccccdu);
    if (!qcm_character_finite(v8966)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v8966==0.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10445 / %8967
    precise float v8967 = v8965 / v8966;
    if (!qcm_character_finite(v8967)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10446 / %8968
    precise float v8968 = v8941 * v8941;
    if (!qcm_character_finite(v8968)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10447 / %8969
    precise float v8969 = v8968 * v8967;
    if (!qcm_character_finite(v8969)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10448 / %8970
    precise float v8970 = 1.000000e+00 - v8942;
    if (!qcm_character_finite(v8970)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10449 / %8971
    int v8971 = asint(v8970);
    // F10450 / %8972
    precise float v8972 = float(v8971);
    if (!qcm_character_finite(v8972)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10451 / %8973
    precise float v8973 = v8972 * 5.000000e+00;
    if (!qcm_character_finite(v8973)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10452 / %8974
    precise float v8974 = v8973 + asfloat(0xcf7dfc4au);
    if (!qcm_character_finite(v8974)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v8974 < -2147483648.0 || v8974 >= 2147483648.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10453 / %8975
    int v8975 = int(v8974);
    // F10454 / %8976
    precise float v8976 = asfloat(v8975);
    if (!qcm_character_finite(v8976)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10455 / %8977
    precise float v8977 = clamp(v8976,0.0,1.0);
    if (!qcm_character_finite(v8977)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10456 / %8978
    precise float v8978 = 1.000000e+00 - v8977;
    if (!qcm_character_finite(v8978)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10457 / %8979
    precise float v8979 = v8978 * asfloat(0x3f866666u);
    if (!qcm_character_finite(v8979)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10458 / %8980
    precise float v8980 = asfloat(0x3f7fff58u) - v8952;
    if (!qcm_character_finite(v8980)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10459 / %8981
    int v8981 = asint(v8980);
    // F10460 / %8982
    precise float v8982 = float(v8981);
    if (!qcm_character_finite(v8982)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10461 / %8983
    precise float v8983 = v8982 * 5.000000e+00;
    if (!qcm_character_finite(v8983)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10462 / %8984
    precise float v8984 = v8983 + asfloat(0xcf7dfc4au);
    if (!qcm_character_finite(v8984)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v8984 < -2147483648.0 || v8984 >= 2147483648.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10463 / %8985
    int v8985 = int(v8984);
    // F10464 / %8986
    precise float v8986 = asfloat(v8985);
    if (!qcm_character_finite(v8986)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10465 / %8987
    precise float v8987 = clamp(v8986,0.0,1.0);
    if (!qcm_character_finite(v8987)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10466 / %8988
    precise float v8988 = 1.000000e+00 - v8987;
    if (!qcm_character_finite(v8988)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10467 / %8989
    precise float v8989 = v8979 * v8988;
    if (!qcm_character_finite(v8989)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10468 / %8990
    precise float v8990 = v8969 - v8989;
    if (!qcm_character_finite(v8990)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10469 / %8991
    precise float v8991 = v8990 * v8955;
    if (!qcm_character_finite(v8991)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10470 / %8992
    precise float v8992 = v8956 * asfloat(0x3ec28f5cu);
    if (!qcm_character_finite(v8992)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10471 / %8993
    precise float v8993 = v8989 + v8992;
    if (!qcm_character_finite(v8993)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10472 / %8994
    precise float v8994 = v8993 + v8991;
    if (!qcm_character_finite(v8994)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10473 / %8995
    precise float v8995 = 1.000000e+00 - v8994;
    if (!qcm_character_finite(v8995)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10474 / %8996
    precise float v8996 = v8995 * v4831;
    if (!qcm_character_finite(v8996)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10475 / %8997
    precise float v8997 = v8996 + v8994;
    if (!qcm_character_finite(v8997)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10476 / %8998
    bool v8998 = v4256 > 0.000000e+00;
    precise float response9017 = v8997;
    if (v8998) {
    // F10480 / %9000
    precise float v9000 = v8862 + v5806;
    if (!qcm_character_finite(v9000)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10481 / %9001
    precise float v9001 = v8863 + v5807;
    if (!qcm_character_finite(v9001)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10482 / %9002
    precise float v9002 = v8864 + v5808;
    if (!qcm_character_finite(v9002)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10483 / %9003
    precise float v9003 = dot(float3(v9000, v9001, v9002),float3(v9000, v9001, v9002));
    if (!qcm_character_finite(v9003)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v9003 <= 0.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10484 / %9004
    precise float v9004 = rsqrt(v9003);
    if (!qcm_character_finite(v9004)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10485 / %9005
    precise float v9005 = v9004 * v9000;
    if (!qcm_character_finite(v9005)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10486 / %9006
    precise float v9006 = v9004 * v9001;
    if (!qcm_character_finite(v9006)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10487 / %9007
    precise float v9007 = v9004 * v9002;
    if (!qcm_character_finite(v9007)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10488 / %9008
    precise float v9008 = dot(float3(v4824, v4825, v4826),float3(v9005, v9006, v9007));
    if (!qcm_character_finite(v9008)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10489 / %9009
    precise float v9009 = v9008 * v9008;
    if (!qcm_character_finite(v9009)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10490 / %9010
    precise float v9010 = v9009 * asfloat(0x3f7ded29u);
    if (!qcm_character_finite(v9010)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10491 / %9011
    precise float v9011 = 1.000000e+00 - v9010;
    if (!qcm_character_finite(v9011)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10492 / %9012
    precise float v9012 = v9011 * v9011;
    if (!qcm_character_finite(v9012)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v9012==0.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10493 / %9013
    precise float v9013 = asfloat(0x3b04b5ddu) / v9012;
    if (!qcm_character_finite(v9013)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10494 / %9014
    precise float v9014 = v9013 * v4256;
    if (!qcm_character_finite(v9014)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10495 / %9015
    precise float v9015 = v9014 + v8997;
    if (!qcm_character_finite(v9015)) { runtime_output.issues=qcm_character_NONFINITE; return; }
        response9017=v9015;
    }
    // F10499 / %9017
    precise float v9017 = response9017;
    // F10500 / %9018
    precise float v9018 = dot(float3(v8862, v8863, v8864),float3(v5806, v5807, v5808));
    if (!qcm_character_finite(v9018)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10501 / %9019
    bool v9019 = v9018 > v8882;
    precise float3 projected9052 = pre.reflected5806;
    if (!v9019) {
    // F10505 / %9021
    precise float v9021 = v8882 * v8862;
    if (!qcm_character_finite(v9021)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10506 / %9022
    precise float v9022 = v8882 * v8863;
    if (!qcm_character_finite(v9022)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10507 / %9023
    precise float v9023 = v8882 * v8864;
    if (!qcm_character_finite(v9023)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10508 / %9024
    precise float v9024 = v8864 * v5807;
    if (!qcm_character_finite(v9024)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10509 / %9025
    precise float v9025 = v8863 * v5808;
    if (!qcm_character_finite(v9025)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10510 / %9026
    precise float v9026 = v9024 - v9025;
    if (!qcm_character_finite(v9026)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10511 / %9027
    precise float v9027 = v8862 * v5808;
    if (!qcm_character_finite(v9027)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10512 / %9028
    precise float v9028 = v8864 * v5806;
    if (!qcm_character_finite(v9028)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10513 / %9029
    precise float v9029 = v9027 - v9028;
    if (!qcm_character_finite(v9029)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10514 / %9030
    precise float v9030 = v8863 * v5806;
    if (!qcm_character_finite(v9030)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10515 / %9031
    precise float v9031 = v8862 * v5807;
    if (!qcm_character_finite(v9031)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10516 / %9032
    precise float v9032 = v9030 - v9031;
    if (!qcm_character_finite(v9032)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10517 / %9033
    precise float v9033 = v9032 * v8863;
    if (!qcm_character_finite(v9033)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10518 / %9034
    precise float v9034 = v9029 * v8864;
    if (!qcm_character_finite(v9034)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10519 / %9035
    precise float v9035 = v9033 - v9034;
    if (!qcm_character_finite(v9035)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10520 / %9036
    precise float v9036 = v9026 * v8864;
    if (!qcm_character_finite(v9036)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10521 / %9037
    precise float v9037 = v9032 * v8862;
    if (!qcm_character_finite(v9037)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10522 / %9038
    precise float v9038 = v9036 - v9037;
    if (!qcm_character_finite(v9038)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10523 / %9039
    precise float v9039 = v9029 * v8862;
    if (!qcm_character_finite(v9039)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10524 / %9040
    precise float v9040 = v9026 * v8863;
    if (!qcm_character_finite(v9040)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10525 / %9041
    precise float v9041 = v9039 - v9040;
    if (!qcm_character_finite(v9041)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10526 / %9042
    precise float v9042 = dot(float3(v9035, v9038, v9041),float3(v9035, v9038, v9041));
    if (!qcm_character_finite(v9042)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v9042 <= 0.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10527 / %9043
    precise float v9043 = rsqrt(v9042);
    if (!qcm_character_finite(v9043)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10528 / %9044
    precise float v9044 = v9043 * v8883;
    if (!qcm_character_finite(v9044)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10529 / %9045
    precise float v9045 = v9044 * v9035;
    if (!qcm_character_finite(v9045)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10530 / %9046
    precise float v9046 = v9044 * v9038;
    if (!qcm_character_finite(v9046)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10531 / %9047
    precise float v9047 = v9044 * v9041;
    if (!qcm_character_finite(v9047)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10532 / %9048
    precise float v9048 = v9045 + v9021;
    if (!qcm_character_finite(v9048)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10533 / %9049
    precise float v9049 = v9046 + v9022;
    if (!qcm_character_finite(v9049)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10534 / %9050
    precise float v9050 = v9047 + v9023;
    if (!qcm_character_finite(v9050)) { runtime_output.issues=qcm_character_NONFINITE; return; }
        projected9052=float3(v9048, v9049, v9050);
    }
    // F10538 / %9052
    precise float v9052 = projected9052.x;
    // F10539 / %9053
    precise float v9053 = projected9052.y;
    // F10540 / %9054
    precise float v9054 = projected9052.z;
    // F10541 / %9055
    precise float v9055 = v9052 - v379;
    if (!qcm_character_finite(v9055)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10542 / %9056
    precise float v9056 = v9053 - v381;
    if (!qcm_character_finite(v9056)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10543 / %9057
    precise float v9057 = v9054 - v383;
    if (!qcm_character_finite(v9057)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10544 / %9058
    precise float v9058 = dot(float3(v4824, v4825, v4826),float3(v4824, v4825, v4826));
    if (!qcm_character_finite(v9058)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v9058 <= 0.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10545 / %9059
    precise float v9059 = rsqrt(v9058);
    if (!qcm_character_finite(v9059)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10546 / %9060
    precise float v9060 = v9059 * v4824;
    if (!qcm_character_finite(v9060)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10547 / %9061
    precise float v9061 = v9059 * v4825;
    if (!qcm_character_finite(v9061)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10548 / %9062
    precise float v9062 = v9059 * v4826;
    if (!qcm_character_finite(v9062)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10549 / %9063
    precise float v9063 = dot(float3(v9055, v9056, v9057),float3(v9055, v9056, v9057));
    if (!qcm_character_finite(v9063)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v9063 <= 0.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10550 / %9064
    precise float v9064 = rsqrt(v9063);
    if (!qcm_character_finite(v9064)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10551 / %9065
    precise float v9065 = v9064 * v9055;
    if (!qcm_character_finite(v9065)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10552 / %9066
    precise float v9066 = v9064 * v9056;
    if (!qcm_character_finite(v9066)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10553 / %9067
    precise float v9067 = v9064 * v9057;
    if (!qcm_character_finite(v9067)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10554 / %9068
    precise float v9068 = dot(float3(v9060, v9061, v9062),float3(v9065, v9066, v9067));
    if (!qcm_character_finite(v9068)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10555 / %9069
    precise float v9069 = v9068 * v9068;
    if (!qcm_character_finite(v9069)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10556 / %9070
    precise float v9070 = abs(v8942);
    if (!qcm_character_finite(v9070)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10557 / %9071
    precise float v9071 = max(v8955,asfloat(0x3cf5c28fu));
    if (!qcm_character_finite(v9071)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10558 / %9072
    precise float v9072 = v9071 * v9071;
    if (!qcm_character_finite(v9072)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10559 / %9073
    precise float v9073 = v9072 * v9072;
    if (!qcm_character_finite(v9073)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10562 / %9076
    bool v9076 = scene724!=0u;
    // F7212 / %6070
    bool v6070 = pre.glint5518!=1.0;
    // F10563 / %9077
    bool v9077 = v6070 && v9076;
    // F10564 / %9078
    precise float v9078 = v9073 * v9069;
    if (!qcm_character_finite(v9078)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10565 / %9079
    precise float v9079 = 1.000000e+00 - v9069;
    if (!qcm_character_finite(v9079)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10566 / %9080
    precise float v9080 = v9078 + v9079;
    if (!qcm_character_finite(v9080)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10567 / %9081
    precise float v9081 = 1.000000e+00 - v9073;
    if (!qcm_character_finite(v9081)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10568 / %9082
    precise float v9082 = v5800 * v5800;
    if (!qcm_character_finite(v9082)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10569 / %9083
    precise float v9083 = v9082 * v9081;
    if (!qcm_character_finite(v9083)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10570 / %9084
    precise float v9084 = v9083 + v9073;
    if (!qcm_character_finite(v9084)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10571 / %9085
    int v9085 = asint(v9084);
    // F10572 / %9086
    int v9086 = v9085 >> 1u;
    if (v9086 > 1614995978) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10573 / %9087
    int v9087 = v9086 + 532487669;
    // F10574 / %9088
    precise float v9088 = asfloat(v9087);
    if (!qcm_character_finite(v9088)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10575 / %9089
    precise float v9089 = v9088 * v9070;
    if (!qcm_character_finite(v9089)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10576 / %9090
    precise float v9090 = v9070 * v9070;
    if (!qcm_character_finite(v9090)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10577 / %9091
    precise float v9091 = v9090 * v9081;
    if (!qcm_character_finite(v9091)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10578 / %9092
    precise float v9092 = v9091 + v9073;
    if (!qcm_character_finite(v9092)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10579 / %9093
    int v9093 = asint(v9092);
    // F10580 / %9094
    int v9094 = v9093 >> 1u;
    if (v9094 > 1614995978) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10581 / %9095
    int v9095 = v9094 + 532487669;
    // F10582 / %9096
    precise float v9096 = asfloat(v9095);
    if (!qcm_character_finite(v9096)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10583 / %9097
    precise float v9097 = v9096 * v5800;
    if (!qcm_character_finite(v9097)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10584 / %9098
    precise float v9098 = v9089 + v9097;
    if (!qcm_character_finite(v9098)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10585 / %9099
    precise float v9099 = v9080 * v9080;
    if (!qcm_character_finite(v9099)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    precise float distribution9253 = 0.0;
    if (v9077) {
    // F6620 / %5518
    precise float v5518 = pre.glint5518;
    // F10743 / %9245
    precise float v9245 = v9098 * 2.000000e+00;
    if (!qcm_character_finite(v9245)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v9099==0.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10744 / %9246
    precise float v9246 = 1.000000e+00 / v9099;
    if (!qcm_character_finite(v9246)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10745 / %9247
    precise float v9247 = max(v9245,asfloat(0x33ff8cf1u));
    if (!qcm_character_finite(v9247)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v9247==0.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10746 / %9248
    precise float v9248 = 1.000000e+00 / v9247;
    if (!qcm_character_finite(v9248)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10747 / %9249
    precise float v9249 = v9073 * v5518;
    if (!qcm_character_finite(v9249)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10748 / %9250
    precise float v9250 = v9249 * v9246;
    if (!qcm_character_finite(v9250)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10749 / %9251
    precise float v9251 = v9250 * v9248;
    if (!qcm_character_finite(v9251)) { runtime_output.issues=qcm_character_NONFINITE; return; }
        distribution9253=v9251;
    } else {
    // F10735 / %9239
    precise float v9239 = v9098 * 2.000000e+00;
    if (!qcm_character_finite(v9239)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10736 / %9240
    precise float v9240 = v9239 * v9099;
    if (!qcm_character_finite(v9240)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10737 / %9241
    precise float v9241 = max(v9240,asfloat(0x00800000u));
    if (!qcm_character_finite(v9241)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v9241==0.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10738 / %9242
    precise float v9242 = 1.000000e+00 / v9241;
    if (!qcm_character_finite(v9242)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10739 / %9243
    precise float v9243 = v9242 * v9073;
    if (!qcm_character_finite(v9243)) { runtime_output.issues=qcm_character_NONFINITE; return; }
        distribution9253=v9243;
    }
    // F10753 / %9253
    precise float v9253 = distribution9253;
    // F10754 / %9254
    int v9254 = asint(v9073);
    // F10755 / %9255
    precise float v9255 = float(v9254);
    if (!qcm_character_finite(v9255)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10756 / %9256
    precise float v9256 = v9255 * asfloat(0x3f3fb98cu);
    if (!qcm_character_finite(v9256)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10757 / %9257
    precise float v9257 = v9256 + asfloat(0x4d7f13e2u);
    if (!qcm_character_finite(v9257)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v9257 < -2147483648.0 || v9257 >= 2147483648.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10758 / %9258
    int v9258 = int(v9257);
    // F10759 / %9259
    precise float v9259 = asfloat(v9258);
    if (!qcm_character_finite(v9259)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10760 / %9260
    precise float v9260 = v8881 * asfloat(0x3ec074ebu);
    if (!qcm_character_finite(v9260)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10761 / %9261
    precise float v9261 = v9259 + v9260;
    if (!qcm_character_finite(v9261)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10762 / %9262
    int v9262 = asint(v9261);
    if (v9262 < -17624637) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10763 / %9263
    int v9263 = 2129859010 - v9262;
    // F10764 / %9264
    precise float v9264 = asfloat(v9263);
    if (!qcm_character_finite(v9264)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10765 / %9265
    precise float v9265 = v9259 * v9264;
    if (!qcm_character_finite(v9265)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10766 / %9266
    precise float v9266 = v9265 * v9253;
    if (!qcm_character_finite(v9266)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10767 / %9267
    precise float v9267 = abs(v8941);
    if (!qcm_character_finite(v9267)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10768 / %9268
    precise float v9268 = 1.000000e+00 - v9267;
    if (!qcm_character_finite(v9268)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10769 / %9269
    int v9269 = asint(v9268);
    // F10770 / %9270
    precise float v9270 = float(v9269);
    if (!qcm_character_finite(v9270)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10771 / %9271
    precise float v9271 = v9270 * 5.000000e+00;
    if (!qcm_character_finite(v9271)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10772 / %9272
    precise float v9272 = v9271 + asfloat(0xcf7dfc4au);
    if (!qcm_character_finite(v9272)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v9272 < -2147483648.0 || v9272 >= 2147483648.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10773 / %9273
    int v9273 = int(v9272);
    // F10774 / %9274
    precise float v9274 = asfloat(v9273);
    if (!qcm_character_finite(v9274)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10775 / %9275
    precise float v9275 = clamp(v9274,0.0,1.0);
    if (!qcm_character_finite(v9275)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F5870 / %4821
    precise float v4821 = pre.effective_f05798.r;
    // F5871 / %4822
    precise float v4822 = pre.effective_f05798.g;
    // F6926 / %5798
    precise float v5798 = pre.effective_f05798.b;
    // F10776 / %9276
    precise float v9276 = 1.000000e+00 - v4821;
    if (!qcm_character_finite(v9276)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10777 / %9277
    precise float v9277 = 1.000000e+00 - v4822;
    if (!qcm_character_finite(v9277)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10778 / %9278
    precise float v9278 = 1.000000e+00 - v5798;
    if (!qcm_character_finite(v9278)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10779 / %9279
    precise float v9279 = v9275 * v9276;
    if (!qcm_character_finite(v9279)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10780 / %9280
    precise float v9280 = v9275 * v9277;
    if (!qcm_character_finite(v9280)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10781 / %9281
    precise float v9281 = v9275 * v9278;
    if (!qcm_character_finite(v9281)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10782 / %9282
    precise float v9282 = v9279 + v4821;
    if (!qcm_character_finite(v9282)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10783 / %9283
    precise float v9283 = v9280 + v4822;
    if (!qcm_character_finite(v9283)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10784 / %9284
    precise float v9284 = v9281 + v5798;
    if (!qcm_character_finite(v9284)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F5878 / %4829
    precise float v4829 = wet.film4829;
    // F10785 / %9285
    bool v9285 = v4829 > 0.000000e+00;
    r.value[0u]=v8881;
    r.value[1u]=v8882;
    r.value[2u]=v8883;
    r.value[3u]=v8878;
    r.value[4u]=v8879;
    r.value[5u]=v8880;
    r.value[6u]=v8932;
    r.value[7u]=v8941;
    r.value[8u]=v8942;
    r.value[9u]=v8951;
    r.value[10u]=v9017;
    r.value[11u]=v9266;
    r.value[12u]=v9267;
    r.value[13u]=v9276;
    r.value[14u]=v9277;
    r.value[15u]=v9278;
    r.value[16u]=v9282;
    r.value[17u]=v9283;
    r.value[18u]=v9284;
    r.value[19u]=v8925;
    r.value[20u]=v8926;
    r.value[21u]=v8927;
    r.value[22u]=v8929;
    r.brdf_uv=float2(v8942*0.984375+0.0078125, v8932*0.984375+0.0078125);
    r.film_vh_uv=float2(wet.film4829, v9267);r.film_nl_uv=float2(wet.film4829, v8942);
    if (!qcm_character_finite2(r.brdf_uv)||!qcm_character_finite2(r.film_vh_uv)||!qcm_character_finite2(r.film_nl_uv)) {
        runtime_output.issues=qcm_character_NONFINITE; return;
    }
    r.film_required=select(v9285, 1u, 0u);r.required=1u;r.computed=1u;runtime_output=r; return;
}
struct qcm_Character2e05DirectionalDelta {
    float3 main9232;float3 independent9226;float minimum9287;
    uint context;uint computed;uint issues;
};
qcm_Character2e05DirectionalDelta qcm_character_2e05_delta_failure(uint i) {
    qcm_Character2e05DirectionalDelta r = (qcm_Character2e05DirectionalDelta)0;r.issues=i;return r;
}
// multiscatter6147 comes only from the SAME genuine earlier BA/film energy packet.
void qcm_character_2e05_main_finish(qcm_Character2e05MainPlan p, qcm_Character2e05First first, qcm_Character2e05Wet wet, qcm_Character2e05LightPrelude pre, qcm_Character2e05LightSample film_vh, qcm_Character2e05LightSample brdf, qcm_Character2e05LightSample film_nl, qcm_Character2e05EnvironmentEnergy energy, float weight2952, inout qcm_Character2e05DirectionalDelta runtime_output) {
    // Separate fresh-zero result: partial success r is never exposed on failure.
    qcm_Character2e05DirectionalDelta runtime_zero = (qcm_Character2e05DirectionalDelta)0;
    runtime_output=runtime_zero;

    if (p.computed!=1u||p.issues!=0u||p.context!=pre.context||pre.computed!=1u||pre.issues!=0u) {
        runtime_output.issues=p.issues|pre.issues|qcm_character_MISSING; return;
    }
    qcm_Character2e05DirectionalDelta r = (qcm_Character2e05DirectionalDelta)0;r.context=p.context;
    if (p.required==0u) {r.computed=1u;runtime_output=r; return;}
    if (first.computed!=1u||first.issues!=0u||wet.computed!=1u||wet.issues!=0u) {
        runtime_output.issues=first.issues|wet.issues|qcm_character_MISSING; return;
    }
    if (energy.computed!=1u||energy.issues!=0u||energy.context!=p.context) {
        runtime_output.issues=qcm_character_MISSING; return;
    }
    if (!qcm_character_finite(energy.multiscatter6147)||!qcm_character_finite(weight2952)) {
        runtime_output.issues=qcm_character_NONFINITE; return;
    }

    // F10349 / %8881
    precise float v8881 = p.value[0u];
    // F10350 / %8882
    precise float v8882 = p.value[1u];
    // F10351 / %8883
    precise float v8883 = p.value[2u];
    // F10346 / %8878
    precise float v8878 = p.value[3u];
    // F10347 / %8879
    precise float v8879 = p.value[4u];
    // F10348 / %8880
    precise float v8880 = p.value[5u];
    // F10410 / %8932
    precise float v8932 = p.value[6u];
    // F10419 / %8941
    precise float v8941 = p.value[7u];
    // F10420 / %8942
    precise float v8942 = p.value[8u];
    // F10429 / %8951
    precise float v8951 = p.value[9u];
    // F10499 / %9017
    precise float v9017 = p.value[10u];
    // F10766 / %9266
    precise float v9266 = p.value[11u];
    // F10767 / %9267
    precise float v9267 = p.value[12u];
    // F10776 / %9276
    precise float v9276 = p.value[13u];
    // F10777 / %9277
    precise float v9277 = p.value[14u];
    // F10778 / %9278
    precise float v9278 = p.value[15u];
    // F10782 / %9282
    precise float v9282 = p.value[16u];
    // F10783 / %9283
    precise float v9283 = p.value[17u];
    // F10784 / %9284
    precise float v9284 = p.value[18u];
    // F10401 / %8925
    precise float v8925 = p.value[19u];
    // F10402 / %8926
    precise float v8926 = p.value[20u];
    // F10403 / %8927
    precise float v8927 = p.value[21u];
    // F10405 / %8929
    precise float v8929 = p.value[22u];
    // F5870 / %4821
    precise float v4821 = pre.effective_f05798.r;
    // F5871 / %4822
    precise float v4822 = pre.effective_f05798.g;
    // F6926 / %5798
    precise float v5798 = pre.effective_f05798.b;
    // F5878 / %4829
    precise float v4829 = wet.film4829;
    // F5879 / %4830
    precise float v4830 = wet.amount4830;
    // F2428 / %1832
    precise float v1832 = first.colour1832.r;
    // F2429 / %1833
    precise float v1833 = first.colour1832.g;
    // F2430 / %1834
    precise float v1834 = first.colour1832.b;
    // F2435 / %1839
    precise float v1839 = first.side1839;
    // F10316 / %8852
    precise float v8852 = energy.multiscatter6147;
    // F3720 / %2952
    precise float v2952 = weight2952;
    precise float3 fresnel9124 = float3(v9282, v9283, v9284);
    if (p.film_required!=0u) {
    uint issue_vh = qcm_character_2e05_light_sample_issue(film_vh,32u,p.film_vh_uv,p.context);
    if (issue_vh!=0u) {runtime_output.issues=issue_vh; return;}
    // F10590 / %9102
    precise float v9102 = film_vh.value.r;
    // F10591 / %9103
    precise float v9103 = film_vh.value.g;
    // F10592 / %9104
    precise float v9104 = film_vh.value.b;
    // F10593 / %9105
    precise float v9105 = v9102 + -5.000000e-01;
    if (!qcm_character_finite(v9105)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10594 / %9106
    precise float v9106 = v9103 + -5.000000e-01;
    if (!qcm_character_finite(v9106)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10595 / %9107
    precise float v9107 = v9104 + -5.000000e-01;
    if (!qcm_character_finite(v9107)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10596 / %9108
    precise float v9108 = v4821 * 4.000000e+00;
    if (!qcm_character_finite(v9108)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10597 / %9109
    precise float v9109 = v9108 * v9276;
    if (!qcm_character_finite(v9109)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10598 / %9110
    precise float v9110 = v9109 * v9105;
    if (!qcm_character_finite(v9110)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10599 / %9111
    precise float v9111 = v4822 * 4.000000e+00;
    if (!qcm_character_finite(v9111)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10600 / %9112
    precise float v9112 = v9111 * v9277;
    if (!qcm_character_finite(v9112)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10601 / %9113
    precise float v9113 = v9112 * v9106;
    if (!qcm_character_finite(v9113)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10602 / %9114
    precise float v9114 = v5798 * 4.000000e+00;
    if (!qcm_character_finite(v9114)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10603 / %9115
    precise float v9115 = v9114 * v9278;
    if (!qcm_character_finite(v9115)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10604 / %9116
    precise float v9116 = v9115 * v9107;
    if (!qcm_character_finite(v9116)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10605 / %9117
    precise float v9117 = v9110 + v9282;
    if (!qcm_character_finite(v9117)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10606 / %9118
    precise float v9118 = v9113 + v9283;
    if (!qcm_character_finite(v9118)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10607 / %9119
    precise float v9119 = v9116 + v9284;
    if (!qcm_character_finite(v9119)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10608 / %9120
    precise float v9120 = clamp(v9117,0.0,1.0);
    if (!qcm_character_finite(v9120)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10609 / %9121
    precise float v9121 = clamp(v9118,0.0,1.0);
    if (!qcm_character_finite(v9121)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10610 / %9122
    precise float v9122 = clamp(v9119,0.0,1.0);
    if (!qcm_character_finite(v9122)) { runtime_output.issues=qcm_character_NONFINITE; return; }
        fresnel9124=float3(v9120, v9121, v9122);
    }
    // F10614 / %9124
    precise float v9124 = fresnel9124.r;
    // F10615 / %9125
    precise float v9125 = fresnel9124.g;
    // F10616 / %9126
    precise float v9126 = fresnel9124.b;
    // F10617 / %9127
    precise float v9127 = v8942 * 9.843750e-01;
    if (!qcm_character_finite(v9127)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10618 / %9128
    precise float v9128 = v8932 * 9.843750e-01;
    if (!qcm_character_finite(v9128)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10619 / %9129
    precise float v9129 = v9127 + 7.812500e-03;
    if (!qcm_character_finite(v9129)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10620 / %9130
    precise float v9130 = v9128 + 7.812500e-03;
    if (!qcm_character_finite(v9130)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    uint issue_ba = qcm_character_2e05_light_sample_issue(brdf,31u,float2(v9129, v9130),p.context);
    if (issue_ba!=0u) {runtime_output.issues=issue_ba; return;}
    // F10622 / %9132
    precise float v9132 = brdf.value.b;
    // F10623 / %9133
    precise float v9133 = brdf.value.a;
    // F10624 / %9134
    precise float v9134 = v9132 * v4821;
    if (!qcm_character_finite(v9134)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10625 / %9135
    precise float v9135 = v9132 * v4822;
    if (!qcm_character_finite(v9135)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10626 / %9136
    precise float v9136 = v9132 * v5798;
    if (!qcm_character_finite(v9136)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10627 / %9137
    precise float v9137 = v9134 + v9133;
    if (!qcm_character_finite(v9137)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10628 / %9138
    precise float v9138 = v9135 + v9133;
    if (!qcm_character_finite(v9138)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10629 / %9139
    precise float v9139 = v9136 + v9133;
    if (!qcm_character_finite(v9139)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    precise float3 energy9164 = float3(v9137, v9138, v9139);
    if (p.film_required!=0u) {
    uint issue_nl = qcm_character_2e05_light_sample_issue(film_nl,32u,p.film_nl_uv,p.context);
    if (issue_nl!=0u) {runtime_output.issues=issue_nl; return;}
    // F10634 / %9142
    precise float v9142 = film_nl.value.r;
    // F10635 / %9143
    precise float v9143 = film_nl.value.g;
    // F10636 / %9144
    precise float v9144 = film_nl.value.b;
    // F10637 / %9145
    precise float v9145 = v9142 + -5.000000e-01;
    if (!qcm_character_finite(v9145)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10638 / %9146
    precise float v9146 = v9143 + -5.000000e-01;
    if (!qcm_character_finite(v9146)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10639 / %9147
    precise float v9147 = v9144 + -5.000000e-01;
    if (!qcm_character_finite(v9147)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10640 / %9148
    precise float v9148 = v4821 * 4.000000e+00;
    if (!qcm_character_finite(v9148)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10641 / %9149
    precise float v9149 = v9148 * v9276;
    if (!qcm_character_finite(v9149)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10642 / %9150
    precise float v9150 = v9149 * v9145;
    if (!qcm_character_finite(v9150)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10643 / %9151
    precise float v9151 = v4822 * 4.000000e+00;
    if (!qcm_character_finite(v9151)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10644 / %9152
    precise float v9152 = v9151 * v9277;
    if (!qcm_character_finite(v9152)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10645 / %9153
    precise float v9153 = v9152 * v9146;
    if (!qcm_character_finite(v9153)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10646 / %9154
    precise float v9154 = v5798 * 4.000000e+00;
    if (!qcm_character_finite(v9154)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10647 / %9155
    precise float v9155 = v9154 * v9278;
    if (!qcm_character_finite(v9155)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10648 / %9156
    precise float v9156 = v9155 * v9147;
    if (!qcm_character_finite(v9156)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10649 / %9157
    precise float v9157 = v9150 + v9137;
    if (!qcm_character_finite(v9157)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10650 / %9158
    precise float v9158 = v9153 + v9138;
    if (!qcm_character_finite(v9158)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10651 / %9159
    precise float v9159 = v9156 + v9139;
    if (!qcm_character_finite(v9159)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10652 / %9160
    precise float v9160 = clamp(v9157,0.0,1.0);
    if (!qcm_character_finite(v9160)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10653 / %9161
    precise float v9161 = clamp(v9158,0.0,1.0);
    if (!qcm_character_finite(v9161)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10654 / %9162
    precise float v9162 = clamp(v9159,0.0,1.0);
    if (!qcm_character_finite(v9162)) { runtime_output.issues=qcm_character_NONFINITE; return; }
        energy9164=float3(v9160, v9161, v9162);
    }
    // F10658 / %9164
    precise float v9164 = energy9164.r;
    // F10659 / %9165
    precise float v9165 = energy9164.g;
    // F10660 / %9166
    precise float v9166 = energy9164.b;
    // F10661 / %9167
    precise float v9167 = max(v9165,v9166);
    if (!qcm_character_finite(v9167)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10662 / %9168
    precise float v9168 = max(v9164,v9167);
    if (!qcm_character_finite(v9168)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10663 / %9169
    precise float v9169 = 1.000000e+00 - v9168;
    if (!qcm_character_finite(v9169)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10664 / %9170
    precise float v9170 = v1839 * 4.000000e+00;
    if (!qcm_character_finite(v9170)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10665 / %9171
    precise float v9171 = 5.000000e+00 - v9170;
    if (!qcm_character_finite(v9171)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10666 / %9172
    precise float v9172 = 1.000000e+00 - v8941;
    if (!qcm_character_finite(v9172)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10667 / %9173
    precise float v9173 = v1839 * asfloat(0x4f7dfc4au);
    if (!qcm_character_finite(v9173)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10668 / %9174
    precise float v9174 = v9173 + asfloat(0xcf7dfc4au);
    if (!qcm_character_finite(v9174)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10669 / %9175
    int v9175 = asint(v9172);
    // F10670 / %9176
    precise float v9176 = float(v9175);
    if (!qcm_character_finite(v9176)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10671 / %9177
    precise float v9177 = v9176 * v9171;
    if (!qcm_character_finite(v9177)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10672 / %9178
    precise float v9178 = v9174 + v9177;
    if (!qcm_character_finite(v9178)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v9178 < -2147483648.0 || v9178 >= 2147483648.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10673 / %9179
    int v9179 = int(v9178);
    // F10674 / %9180
    precise float v9180 = asfloat(v9179);
    if (!qcm_character_finite(v9180)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10675 / %9181
    precise float v9181 = clamp(v9180,0.0,1.0);
    if (!qcm_character_finite(v9181)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10676 / %9182
    precise float v9182 = v9181 * v4830;
    if (!qcm_character_finite(v9182)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10677 / %9183
    precise float v9183 = v9182 * v1832;
    if (!qcm_character_finite(v9183)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10678 / %9184
    precise float v9184 = v9182 * v1833;
    if (!qcm_character_finite(v9184)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10679 / %9185
    precise float v9185 = v9182 * v1834;
    if (!qcm_character_finite(v9185)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10680 / %9186
    precise float v9186 = 1.000000e+00 - v9182;
    if (!qcm_character_finite(v9186)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10681 / %9187
    precise float v9187 = v9266 * v9186;
    if (!qcm_character_finite(v9187)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10682 / %9188
    precise float v9188 = v9187 * v9124;
    if (!qcm_character_finite(v9188)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10683 / %9189
    precise float v9189 = v9187 * v9125;
    if (!qcm_character_finite(v9189)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10684 / %9190
    precise float v9190 = v9187 * v9126;
    if (!qcm_character_finite(v9190)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10685 / %9191
    precise float v9191 = v8852 * v4821;
    if (!qcm_character_finite(v9191)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10686 / %9192
    precise float v9192 = v9191 * v9188;
    if (!qcm_character_finite(v9192)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10687 / %9193
    precise float v9193 = v8852 * v4822;
    if (!qcm_character_finite(v9193)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10688 / %9194
    precise float v9194 = v9193 * v9189;
    if (!qcm_character_finite(v9194)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10689 / %9195
    precise float v9195 = v8852 * v5798;
    if (!qcm_character_finite(v9195)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10690 / %9196
    precise float v9196 = v9195 * v9190;
    if (!qcm_character_finite(v9196)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10691 / %9197
    precise float v9197 = v9188 + v9183;
    if (!qcm_character_finite(v9197)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10692 / %9198
    precise float v9198 = v9197 + v9192;
    if (!qcm_character_finite(v9198)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10693 / %9199
    precise float v9199 = v9189 + v9184;
    if (!qcm_character_finite(v9199)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10694 / %9200
    precise float v9200 = v9199 + v9194;
    if (!qcm_character_finite(v9200)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10695 / %9201
    precise float v9201 = v9190 + v9185;
    if (!qcm_character_finite(v9201)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10696 / %9202
    precise float v9202 = v9201 + v9196;
    if (!qcm_character_finite(v9202)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10697 / %9203
    precise float v9203 = v8878 * v8925;
    if (!qcm_character_finite(v9203)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10698 / %9204
    precise float v9204 = v8879 * v8926;
    if (!qcm_character_finite(v9204)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10699 / %9205
    precise float v9205 = v8880 * v8927;
    if (!qcm_character_finite(v9205)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10700 / %9206
    precise float v9206 = v9169 * v8951;
    if (!qcm_character_finite(v9206)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10701 / %9207
    precise float v9207 = v9206 * v9186;
    if (!qcm_character_finite(v9207)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10702 / %9208
    precise float v9208 = v9017 * v9203;
    if (!qcm_character_finite(v9208)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10703 / %9209
    precise float v9209 = v9208 * v9207;
    if (!qcm_character_finite(v9209)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10704 / %9210
    precise float v9210 = v9017 * v9204;
    if (!qcm_character_finite(v9210)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10705 / %9211
    precise float v9211 = v9210 * v9207;
    if (!qcm_character_finite(v9211)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10706 / %9212
    precise float v9212 = v9017 * v9205;
    if (!qcm_character_finite(v9212)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10707 / %9213
    precise float v9213 = v9212 * v9207;
    if (!qcm_character_finite(v9213)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10708 / %9214
    precise float v9214 = min(v9209,3.225500e+04);
    if (!qcm_character_finite(v9214)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10709 / %9215
    precise float v9215 = min(v9211,3.225500e+04);
    if (!qcm_character_finite(v9215)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10710 / %9216
    precise float v9216 = min(v9213,3.225500e+04);
    if (!qcm_character_finite(v9216)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10711 / %9217
    precise float v9217 = v8951 * v9203;
    if (!qcm_character_finite(v9217)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10712 / %9218
    precise float v9218 = v9217 * v9198;
    if (!qcm_character_finite(v9218)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10713 / %9219
    precise float v9219 = v8951 * v9204;
    if (!qcm_character_finite(v9219)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10714 / %9220
    precise float v9220 = v9219 * v9200;
    if (!qcm_character_finite(v9220)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10715 / %9221
    precise float v9221 = v8951 * v9205;
    if (!qcm_character_finite(v9221)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10716 / %9222
    precise float v9222 = v9221 * v9202;
    if (!qcm_character_finite(v9222)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10717 / %9223
    precise float v9223 = min(v9218,3.225500e+04);
    if (!qcm_character_finite(v9223)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10718 / %9224
    precise float v9224 = min(v9220,3.225500e+04);
    if (!qcm_character_finite(v9224)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10719 / %9225
    precise float v9225 = min(v9222,3.225500e+04);
    if (!qcm_character_finite(v9225)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10720 / %9226
    precise float v9226 = v9214 * v2952;
    if (!qcm_character_finite(v9226)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10721 / %9227
    precise float v9227 = v9215 * v2952;
    if (!qcm_character_finite(v9227)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10722 / %9228
    precise float v9228 = v9216 * v2952;
    if (!qcm_character_finite(v9228)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10726 / %9232
    precise float v9232 = v9223 * v2952;
    if (!qcm_character_finite(v9232)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10727 / %9233
    precise float v9233 = v9224 * v2952;
    if (!qcm_character_finite(v9233)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10728 / %9234
    precise float v9234 = v9225 * v2952;
    if (!qcm_character_finite(v9234)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    r.main9232=float3(v9232, v9233, v9234);
    r.independent9226=float3(v9226, v9227, v9228);
    r.minimum9287=v8929;r.computed=1u;runtime_output=r; return;
}
struct qcm_Character2e05LightingPair {float3 main;float3 independent;float minimum9287;uint context;uint computed;uint issues;};
struct qcm_Character2e05RadianceEndpoint {float3 value;uint3 gate;uint context;};
qcm_Character2e05RadianceEndpoint qcm_Character2e05RadianceEndpoint_make(float3 value, uint3 gate, uint context) { qcm_Character2e05RadianceEndpoint result_struct = {value, gate, context}; return result_struct; }
struct qcm_Character2e05EnvironmentEntity {
    float scalar8553;float scalar8555;float scalar8557;uint descriptor_index8559;
    float4 tint8560;float4 tint8565;uint3 gate;uint context;
};
qcm_Character2e05EnvironmentEntity qcm_Character2e05EnvironmentEntity_make(float scalar8553, float scalar8555, float scalar8557, uint descriptor_index8559, float4 tint8560, float4 tint8565, uint3 gate, uint context) { qcm_Character2e05EnvironmentEntity result_struct = {scalar8553, scalar8555, scalar8557, descriptor_index8559, tint8560, tint8565, gate, context}; return result_struct; }
struct qcm_Character2e05EnvironmentDescriptor {
    uint index;float4 position_radius8570;uint2 packed8575;uint3 gate;uint context;
};
qcm_Character2e05EnvironmentDescriptor qcm_Character2e05EnvironmentDescriptor_make(uint index, float4 position_radius8570, uint2 packed8575, uint3 gate, uint context) { qcm_Character2e05EnvironmentDescriptor result_struct = {index, position_radius8570, packed8575, gate, context}; return result_struct; }
uint qcm_character_2e05_radiance_issue(qcm_Character2e05RadianceEndpoint x, uint context) {
    if (x.gate.x!=1u||x.gate.y!=1u||(x.gate.z!=1u&&x.gate.z!=2u)||x.context!=context) {return qcm_character_MISSING;}
    if (!qcm_character_finite3(x.value)) {return qcm_character_NONFINITE;}return 0u;
}
qcm_Character2e05LightingPair qcm_character_2e05_pair_failure(uint i) {qcm_Character2e05LightingPair r = (qcm_Character2e05LightingPair)0;r.issues=i;return r;}
// Explicit original-semantic irradiance cuts: ambient6086 is processed ambient
// diffuse, probe8549 is the post-environment/probe RGB phi, contribution2945 is
// the earlier actual material/T2 contribution. They are not a final-light RGB.
// Authoring these endpoints does NOT claim their original producer recovered.
void qcm_character_2e05_environment_fold(qcm_Character2e05First first, qcm_Character2e05Wet wet, qcm_Character2e05LightPrelude pre, qcm_Character2e05EnvironmentEnergy energy, qcm_Character2e05RadianceEndpoint ambient6086, qcm_Character2e05RadianceEndpoint probe8549, qcm_Character2e05RadianceEndpoint contribution2945, float weight2952, qcm_Character2e05EnvironmentEntity entity, qcm_Character2e05EnvironmentDescriptor descriptor, float3 scene196, float4 scene8, float3 scene7, float3 position268, float nv_coarse_x, float nv_coarse_y, uint3 runtime_gate, inout qcm_Character2e05LightingPair runtime_output) {
    // Separate fresh-zero result: partial success r is never exposed on failure.
    qcm_Character2e05LightingPair runtime_zero = (qcm_Character2e05LightingPair)0;
    runtime_output=runtime_zero;

    if (first.computed!=1u||first.issues!=0u||wet.computed!=1u||wet.issues!=0u
        ||pre.computed!=1u||pre.view_computed!=1u||pre.issues!=0u||energy.computed!=1u||energy.issues!=0u
        ||energy.context!=pre.context||pre.context==0u) {
        runtime_output.issues=first.issues|wet.issues|pre.issues|energy.issues|qcm_character_MISSING; return;
    }
    uint contribution_issue = qcm_character_2e05_radiance_issue(contribution2945,pre.context);
    if (contribution_issue!=0u) {runtime_output.issues=contribution_issue; return;}
    if (!qcm_character_finite(weight2952)) {runtime_output.issues=qcm_character_NONFINITE; return;}
    qcm_Character2e05LightingPair r = (qcm_Character2e05LightingPair)0;r.context=pre.context;
    if (energy.required==0u) {
        // Original 6089..6091 and 8846..8852 exact skip predecessor.
        r.main=float3(weight2952*contribution2945.value.r, weight2952*contribution2945.value.g, weight2952*contribution2945.value.b);
        if (!qcm_character_finite3(r.main)) {runtime_output.issues=qcm_character_NONFINITE; return;}
        r.computed=1u;runtime_output=r; return;
    }
    uint ambient_issue = qcm_character_2e05_radiance_issue(ambient6086,pre.context);
    uint probe_issue = qcm_character_2e05_radiance_issue(probe8549,pre.context);
    if (ambient_issue!=0u||probe_issue!=0u) {runtime_output.issues=ambient_issue|probe_issue; return;}
    if (entity.gate.x!=1u||entity.gate.y!=1u||(entity.gate.z!=1u&&entity.gate.z!=2u)||entity.context!=pre.context
        ||descriptor.gate.x!=1u||descriptor.gate.y!=1u||(descriptor.gate.z!=1u&&descriptor.gate.z!=2u)
        ||descriptor.context!=pre.context||runtime_gate.x!=1u||runtime_gate.y!=1u||(runtime_gate.z!=1u&&runtime_gate.z!=2u)) {
        runtime_output.issues=qcm_character_MISSING; return;
    }
    if (descriptor.index!=entity.descriptor_index8559) {runtime_output.issues=qcm_character_UNSUPPORTED; return;}
    if (!qcm_character_finite(entity.scalar8553)||!qcm_character_finite(entity.scalar8555)||!qcm_character_finite(entity.scalar8557)
        ||!qcm_character_finite4(entity.tint8560)||!qcm_character_finite4(entity.tint8565)||!qcm_character_finite4(descriptor.position_radius8570)
        ||!qcm_character_finite3(scene196)||!qcm_character_finite4(scene8)||!qcm_character_finite3(scene7)||!qcm_character_finite3(position268)
        ||!qcm_character_finite(nv_coarse_x)||!qcm_character_finite(nv_coarse_y)) {runtime_output.issues=qcm_character_NONFINITE; return;}

    // F10007 / %8553
    precise float v8553 = entity.scalar8553;
    // F10009 / %8555
    precise float v8555 = entity.scalar8555;
    // F10011 / %8557
    precise float v8557 = entity.scalar8557;
    // F10030 / %8576
    uint v8576 = descriptor.packed8575.x;
    // F10031 / %8577
    uint v8577 = descriptor.packed8575.y;
    // F10058 / %8604
    precise float v8604 = scene196.x;
    // F10059 / %8605
    precise float v8605 = scene196.y;
    // F10060 / %8606
    precise float v8606 = scene196.z;
    // F581 / %268
    precise float v268 = position268.x;
    // F583 / %270
    precise float v270 = position268.y;
    // F585 / %272
    precise float v272 = position268.z;
    // F10078 / %8624
    precise float v8624 = scene8.x;
    // F10080 / %8626
    precise float v8626 = scene8.y;
    // F10084 / %8630
    precise float v8630 = scene8.z;
    // F10086 / %8632
    precise float v8632 = scene8.w;
    // F10119 / %8661
    precise float v8661 = nv_coarse_x;
    // F10120 / %8662
    precise float v8662 = nv_coarse_y;
    // F10128 / %8670
    precise float v8670 = scene7.z;
    // F10129 / %8671
    precise float v8671 = scene7.y;
    // F10145 / %8687
    precise float v8687 = scene7.x;
    // F6928 / %5800
    precise float v5800 = pre.nv5800;
    // F6623 / %5521
    precise float v5521 = pre.unit5521.x;
    // F6624 / %5522
    precise float v5522 = pre.unit5521.y;
    // F6625 / %5523
    precise float v5523 = pre.unit5521.z;
    // F6661 / %5559
    precise float v5559 = pre.filtered_roughness5559;
    // F2435 / %1839
    precise float v1839 = first.side1839;
    // F2428 / %1832
    precise float v1832 = first.colour1832.r;
    // F2429 / %1833
    precise float v1833 = first.colour1832.g;
    // F2430 / %1834
    precise float v1834 = first.colour1832.b;
    // F5879 / %4830
    precise float v4830 = wet.amount4830;
    // F5880 / %4831
    precise float v4831 = wet.extra4831;
    // F5230 / %4256
    precise float v4256 = first.coat1842;
    // F3720 / %2952
    precise float v2952 = weight2952;
    // F7295 / %6143
    precise float v6143 = energy.f06143.r;
    // F7296 / %6144
    precise float v6144 = energy.f06143.g;
    // F7297 / %6145
    precise float v6145 = energy.f06143.b;
    // F7299 / %6147
    precise float v6147 = energy.multiscatter6147;
    // F7302 / %6150
    precise float v6150 = energy.remainder6150;
    // F5870 / %4821
    precise float v4821 = pre.effective_f05798.r;
    // F5871 / %4822
    precise float v4822 = pre.effective_f05798.g;
    // F6926 / %5798
    precise float v5798 = pre.effective_f05798.b;
    // F5867 / %4818
    precise float v4818 = wet.cd4818.r;
    // F5868 / %4819
    precise float v4819 = wet.cd4818.g;
    // F5869 / %4820
    precise float v4820 = wet.cd4818.b;
    // F10015 / %8561
    precise float v8561 = entity.tint8560.r;
    // F10020 / %8566
    precise float v8566 = entity.tint8565.r;
    // F10025 / %8571
    precise float v8571 = descriptor.position_radius8570.r;
    // F10016 / %8562
    precise float v8562 = entity.tint8560.g;
    // F10021 / %8567
    precise float v8567 = entity.tint8565.g;
    // F10026 / %8572
    precise float v8572 = descriptor.position_radius8570.g;
    // F10017 / %8563
    precise float v8563 = entity.tint8560.b;
    // F10022 / %8568
    precise float v8568 = entity.tint8565.b;
    // F10027 / %8573
    precise float v8573 = descriptor.position_radius8570.b;
    // F10018 / %8564
    precise float v8564 = entity.tint8560.a;
    // F10023 / %8569
    precise float v8569 = entity.tint8565.a;
    // F10028 / %8574
    precise float v8574 = descriptor.position_radius8570.a;
    // F7232 / %6086
    precise float v6086 = ambient6086.value.r;
    // F10003 / %8549
    precise float v8549 = probe8549.value.r;
    // F3713 / %2945
    precise float v2945 = contribution2945.value.r;
    // F7233 / %6087
    precise float v6087 = ambient6086.value.g;
    // F10004 / %8550
    precise float v8550 = probe8549.value.g;
    // F3714 / %2946
    precise float v2946 = contribution2945.value.g;
    // F7234 / %6088
    precise float v6088 = ambient6086.value.b;
    // F10005 / %8551
    precise float v8551 = probe8549.value.b;
    // F3715 / %2947
    precise float v2947 = contribution2945.value.b;
    // F10032 / %8578
    uint v8578 = v8576 & 2097151u;
    // F10033 / %8579
    precise float v8579 = float(v8578);
    if (!qcm_character_finite(v8579)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10034 / %8580
    uint v8580 = v8576 >> 21u;
    // F10035 / %8581
    uint v8581 = v8577 << 11u;
    // F10036 / %8582
    uint v8582 = v8581 & 2095104u;
    // F10037 / %8583
    uint v8583 = v8582 | v8580;
    // F10038 / %8584
    precise float v8584 = float(v8583);
    if (!qcm_character_finite(v8584)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10039 / %8585
    uint v8585 = v8577 >> 10u;
    // F10040 / %8586
    uint v8586 = v8585 & 2097151u;
    // F10041 / %8587
    precise float v8587 = float(v8586);
    if (!qcm_character_finite(v8587)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (2.097151e+06==0.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10042 / %8588
    precise float v8588 = v8579 / 2.097151e+06;
    if (!qcm_character_finite(v8588)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (2.097151e+06==0.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10043 / %8589
    precise float v8589 = v8584 / 2.097151e+06;
    if (!qcm_character_finite(v8589)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (2.097151e+06==0.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10044 / %8590
    precise float v8590 = v8587 / 2.097151e+06;
    if (!qcm_character_finite(v8590)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10045 / %8591
    precise float v8591 = v8588 * 2.000000e+00;
    if (!qcm_character_finite(v8591)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10046 / %8592
    precise float v8592 = v8589 * 2.000000e+00;
    if (!qcm_character_finite(v8592)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10047 / %8593
    precise float v8593 = v8590 * 2.000000e+00;
    if (!qcm_character_finite(v8593)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10048 / %8594
    precise float v8594 = v8591 + -1.000000e+00;
    if (!qcm_character_finite(v8594)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10049 / %8595
    precise float v8595 = v8592 + -1.000000e+00;
    if (!qcm_character_finite(v8595)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10050 / %8596
    precise float v8596 = v8593 + -1.000000e+00;
    if (!qcm_character_finite(v8596)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10051 / %8597
    precise float v8597 = v8574 * v8594;
    if (!qcm_character_finite(v8597)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10052 / %8598
    precise float v8598 = v8574 * v8595;
    if (!qcm_character_finite(v8598)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10053 / %8599
    precise float v8599 = v8574 * v8596;
    if (!qcm_character_finite(v8599)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10054 / %8600
    precise float v8600 = v8571 + v8597;
    if (!qcm_character_finite(v8600)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10055 / %8601
    precise float v8601 = v8572 + v8598;
    if (!qcm_character_finite(v8601)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10056 / %8602
    precise float v8602 = v8573 + v8599;
    if (!qcm_character_finite(v8602)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10061 / %8607
    precise float v8607 = v8600 - v8604;
    if (!qcm_character_finite(v8607)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10062 / %8608
    precise float v8608 = v8601 - v8605;
    if (!qcm_character_finite(v8608)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10063 / %8609
    precise float v8609 = v8602 - v8606;
    if (!qcm_character_finite(v8609)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10064 / %8610
    precise float v8610 = v8607 - v268;
    if (!qcm_character_finite(v8610)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10065 / %8611
    precise float v8611 = v8608 - v270;
    if (!qcm_character_finite(v8611)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10066 / %8612
    precise float v8612 = v8609 - v272;
    if (!qcm_character_finite(v8612)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10067 / %8613
    precise float v8613 = v8610 * v8610;
    if (!qcm_character_finite(v8613)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10068 / %8614
    precise float v8614 = v8611 * v8611;
    if (!qcm_character_finite(v8614)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10069 / %8615
    precise float v8615 = v8614 + v8613;
    if (!qcm_character_finite(v8615)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10070 / %8616
    precise float v8616 = v8612 * v8612;
    if (!qcm_character_finite(v8616)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10071 / %8617
    precise float v8617 = v8615 + v8616;
    if (!qcm_character_finite(v8617)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v8617 < 0.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10072 / %8618
    precise float v8618 = sqrt(v8617);
    if (!qcm_character_finite(v8618)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10073 / %8619
    precise float v8619 = v8574 * 2.000000e+00;
    if (!qcm_character_finite(v8619)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v8619==0.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10074 / %8620
    precise float v8620 = v8618 / v8619;
    if (!qcm_character_finite(v8620)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10075 / %8621
    precise float v8621 = 1.000000e+00 - v8620;
    if (!qcm_character_finite(v8621)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10076 / %8622
    precise float v8622 = clamp(v8621,0.0,1.0);
    if (!qcm_character_finite(v8622)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10079 / %8625
    precise float v8625 = v8624 * v8622;
    if (!qcm_character_finite(v8625)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10081 / %8627
    precise float v8627 = v8625 + v8626;
    if (!qcm_character_finite(v8627)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10082 / %8628
    precise float v8628 = clamp(v8627,0.0,1.0);
    if (!qcm_character_finite(v8628)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10083 / %8629
    precise float v8629 = dot(float3(0.000000e+00, 0.000000e+00, 1.000000e+00),float3(v5521, v5522, v5523));
    if (!qcm_character_finite(v8629)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10085 / %8631
    precise float v8631 = v8629 * v8630;
    if (!qcm_character_finite(v8631)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10087 / %8633
    precise float v8633 = v8631 + v8632;
    if (!qcm_character_finite(v8633)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10088 / %8634
    precise float v8634 = clamp(v8633,0.0,1.0);
    if (!qcm_character_finite(v8634)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10089 / %8635
    precise float v8635 = v8634 * v8628;
    if (!qcm_character_finite(v8635)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10090 / %8636
    precise float v8636 = v8635 * v8553;
    if (!qcm_character_finite(v8636)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10091 / %8637
    precise float v8637 = v8635 * v8557;
    if (!qcm_character_finite(v8637)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10092 / %8638
    precise float v8638 = dot(float3(v4818, v4819, v4820),float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    if (!qcm_character_finite(v8638)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10093 / %8639
    bool v8639 = v8638 > asfloat(0x33ff8cf1u);
    precise float3 reference8649 = ((float3)(1.0));
    if (v8639) {
    if (v8638==0.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10097 / %8641
    precise float v8641 = 1.000000e+00 / v8638;
    if (!qcm_character_finite(v8641)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10098 / %8642
    precise float v8642 = v8641 * v4818;
    if (!qcm_character_finite(v8642)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10099 / %8643
    precise float v8643 = v8641 * v4819;
    if (!qcm_character_finite(v8643)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10100 / %8644
    precise float v8644 = v8641 * v4820;
    if (!qcm_character_finite(v8644)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10101 / %8645
    precise float v8645 = clamp(v8642,0.0,1.0);
    if (!qcm_character_finite(v8645)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10102 / %8646
    precise float v8646 = clamp(v8643,0.0,1.0);
    if (!qcm_character_finite(v8646)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10103 / %8647
    precise float v8647 = clamp(v8644,0.0,1.0);
    if (!qcm_character_finite(v8647)) { runtime_output.issues=qcm_character_NONFINITE; return; }
        reference8649=float3(v8645, v8646, v8647);
    }
    // F10107 / %8649
    precise float v8649 = reference8649.r;
    // F10108 / %8650
    precise float v8650 = reference8649.g;
    // F10109 / %8651
    precise float v8651 = reference8649.b;
    // F10110 / %8652
    precise float v8652 = v8561 - v8649;
    if (!qcm_character_finite(v8652)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10111 / %8653
    precise float v8653 = v8562 - v8650;
    if (!qcm_character_finite(v8653)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10112 / %8654
    precise float v8654 = v8563 - v8651;
    if (!qcm_character_finite(v8654)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10113 / %8655
    precise float v8655 = v8652 * v8564;
    if (!qcm_character_finite(v8655)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10114 / %8656
    precise float v8656 = v8653 * v8564;
    if (!qcm_character_finite(v8656)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10115 / %8657
    precise float v8657 = v8654 * v8564;
    if (!qcm_character_finite(v8657)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10116 / %8658
    precise float v8658 = v8655 + v8649;
    if (!qcm_character_finite(v8658)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10117 / %8659
    precise float v8659 = v8656 + v8650;
    if (!qcm_character_finite(v8659)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10118 / %8660
    precise float v8660 = v8657 + v8651;
    if (!qcm_character_finite(v8660)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10121 / %8663
    precise float v8663 = v8661 * v8661;
    if (!qcm_character_finite(v8663)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10122 / %8664
    precise float v8664 = v8662 * v8662;
    if (!qcm_character_finite(v8664)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10123 / %8665
    precise float v8665 = v8664 + v8663;
    if (!qcm_character_finite(v8665)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v8665 < 0.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10124 / %8666
    precise float v8666 = sqrt(v8665);
    if (!qcm_character_finite(v8666)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10125 / %8667
    precise float v8667 = max(v8666,v8555);
    if (!qcm_character_finite(v8667)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10126 / %8668
    precise float v8668 = clamp(v8667,0.0,1.0);
    if (!qcm_character_finite(v8668)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10130 / %8672
    precise float v8672 = v8670 - v8671;
    if (!qcm_character_finite(v8672)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10131 / %8673
    precise float v8673 = v8672 * v8668;
    if (!qcm_character_finite(v8673)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10132 / %8674
    precise float v8674 = v8673 + v8671;
    if (!qcm_character_finite(v8674)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10133 / %8675
    precise float v8675 = v8674 * 4.000000e+00;
    if (!qcm_character_finite(v8675)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10134 / %8676
    precise float v8676 = 5.000000e+00 - v8675;
    if (!qcm_character_finite(v8676)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10135 / %8677
    precise float v8677 = 1.000000e+00 - v5800;
    if (!qcm_character_finite(v8677)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10136 / %8678
    precise float v8678 = v8674 * asfloat(0x4f7dfc4au);
    if (!qcm_character_finite(v8678)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10137 / %8679
    precise float v8679 = v8678 + asfloat(0xcf7dfc4au);
    if (!qcm_character_finite(v8679)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10138 / %8680
    int v8680 = asint(v8677);
    // F10139 / %8681
    precise float v8681 = float(v8680);
    if (!qcm_character_finite(v8681)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10140 / %8682
    precise float v8682 = v8676 * v8681;
    if (!qcm_character_finite(v8682)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10141 / %8683
    precise float v8683 = v8679 + v8682;
    if (!qcm_character_finite(v8683)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v8683 < -2147483648.0 || v8683 >= 2147483648.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10142 / %8684
    int v8684 = int(v8683);
    // F10143 / %8685
    precise float v8685 = asfloat(v8684);
    if (!qcm_character_finite(v8685)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10144 / %8686
    precise float v8686 = clamp(v8685,0.0,1.0);
    if (!qcm_character_finite(v8686)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10146 / %8688
    precise float v8688 = 1.000000e+00 - v6086;
    if (!qcm_character_finite(v8688)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10147 / %8689
    precise float v8689 = 1.000000e+00 - v6087;
    if (!qcm_character_finite(v8689)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10148 / %8690
    precise float v8690 = 1.000000e+00 - v6088;
    if (!qcm_character_finite(v8690)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10149 / %8691
    precise float v8691 = v8687 * v8688;
    if (!qcm_character_finite(v8691)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10150 / %8692
    precise float v8692 = v8687 * v8689;
    if (!qcm_character_finite(v8692)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10151 / %8693
    precise float v8693 = v8687 * v8690;
    if (!qcm_character_finite(v8693)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10152 / %8694
    precise float v8694 = v8691 + v6086;
    if (!qcm_character_finite(v8694)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10153 / %8695
    precise float v8695 = v8692 + v6087;
    if (!qcm_character_finite(v8695)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10154 / %8696
    precise float v8696 = v8693 + v6088;
    if (!qcm_character_finite(v8696)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10155 / %8697
    precise float v8697 = v8636 * v8686;
    if (!qcm_character_finite(v8697)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10156 / %8698
    precise float v8698 = v8697 * v8658;
    if (!qcm_character_finite(v8698)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10157 / %8699
    precise float v8699 = v8698 * v8694;
    if (!qcm_character_finite(v8699)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10158 / %8700
    precise float v8700 = v8697 * v8659;
    if (!qcm_character_finite(v8700)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10159 / %8701
    precise float v8701 = v8700 * v8695;
    if (!qcm_character_finite(v8701)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10160 / %8702
    precise float v8702 = v8697 * v8660;
    if (!qcm_character_finite(v8702)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10161 / %8703
    precise float v8703 = v8702 * v8696;
    if (!qcm_character_finite(v8703)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10162 / %8704
    precise float v8704 = v8699 + v2945;
    if (!qcm_character_finite(v8704)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10163 / %8705
    precise float v8705 = v8701 + v2946;
    if (!qcm_character_finite(v8705)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10164 / %8706
    precise float v8706 = v8703 + v2947;
    if (!qcm_character_finite(v8706)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10165 / %8707
    precise float v8707 = v5800 * 5.000000e-01;
    if (!qcm_character_finite(v8707)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10166 / %8708
    precise float v8708 = v8707 + 5.000000e-01;
    if (!qcm_character_finite(v8708)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10167 / %8709
    precise float v8709 = v5559 * v5559;
    if (!qcm_character_finite(v8709)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10168 / %8710
    int v8710 = asint(v8708);
    // F10169 / %8711
    int v8711 = v8710 >> 1u;
    if (v8711 > 1614995978) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10170 / %8712
    int v8712 = v8711 + 532487669;
    // F10171 / %8713
    precise float v8713 = asfloat(v8712);
    if (!qcm_character_finite(v8713)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10172 / %8714
    precise float v8714 = v5559 * asfloat(0x3fcccccdu);
    if (!qcm_character_finite(v8714)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10173 / %8715
    precise float v8715 = 1.250000e+00 - v8714;
    if (!qcm_character_finite(v8715)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10174 / %8716
    precise float v8716 = v5559 * asfloat(0x3e4ccccdu);
    if (!qcm_character_finite(v8716)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10175 / %8717
    precise float v8717 = asfloat(0x3f0ccccdu) - v8716;
    if (!qcm_character_finite(v8717)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10176 / %8718
    precise float v8718 = max(v8717,v8715);
    if (!qcm_character_finite(v8718)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10177 / %8719
    precise float v8719 = v8709 * 4.000000e+00;
    if (!qcm_character_finite(v8719)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10178 / %8720
    precise float v8720 = min(v8719,1.000000e+00);
    if (!qcm_character_finite(v8720)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10179 / %8721
    precise float v8721 = v8720 + v8713;
    if (!qcm_character_finite(v8721)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10180 / %8722
    precise float v8722 = v8721 * v8718;
    if (!qcm_character_finite(v8722)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10181 / %8723
    precise float v8723 = v8713 + asfloat(0x3ccccccdu);
    if (!qcm_character_finite(v8723)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v8723==0.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10182 / %8724
    precise float v8724 = v8722 / v8723;
    if (!qcm_character_finite(v8724)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10183 / %8725
    precise float v8725 = v8724 * v8708;
    if (!qcm_character_finite(v8725)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10184 / %8726
    precise float v8726 = v8681 * 5.000000e+00;
    if (!qcm_character_finite(v8726)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10185 / %8727
    precise float v8727 = v8726 + asfloat(0xcf7dfc4au);
    if (!qcm_character_finite(v8727)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v8727 < -2147483648.0 || v8727 >= 2147483648.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10186 / %8728
    int v8728 = int(v8727);
    // F10187 / %8729
    precise float v8729 = asfloat(v8728);
    if (!qcm_character_finite(v8729)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10188 / %8730
    precise float v8730 = clamp(v8729,0.0,1.0);
    if (!qcm_character_finite(v8730)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10189 / %8731
    precise float v8731 = 1.000000e+00 - v8730;
    if (!qcm_character_finite(v8731)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10190 / %8732
    precise float v8732 = v8731 * asfloat(0x3f866666u);
    if (!qcm_character_finite(v8732)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10191 / %8733
    precise float v8733 = v8725 - v8732;
    if (!qcm_character_finite(v8733)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10192 / %8734
    precise float v8734 = v8733 * v5559;
    if (!qcm_character_finite(v8734)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10193 / %8735
    precise float v8735 = v8709 * asfloat(0x3ec28f5cu);
    if (!qcm_character_finite(v8735)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10194 / %8736
    precise float v8736 = v8732 + v8735;
    if (!qcm_character_finite(v8736)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10195 / %8737
    precise float v8737 = v8736 + v8734;
    if (!qcm_character_finite(v8737)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10196 / %8738
    precise float v8738 = 1.000000e+00 - v8737;
    if (!qcm_character_finite(v8738)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10197 / %8739
    precise float v8739 = v8738 * v4831;
    if (!qcm_character_finite(v8739)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10198 / %8740
    precise float v8740 = v8739 + v8737;
    if (!qcm_character_finite(v8740)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10199 / %8741
    bool v8741 = v4256 > 0.000000e+00;
    precise float coat8749 = 0.0;
    if (v8741) {
    // F10203 / %8743
    precise float v8743 = v5800 * asfloat(0x3f630ea2u);
    if (!qcm_character_finite(v8743)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10204 / %8744
    precise float v8744 = v8743 + asfloat(0x3d090258u);
    if (!qcm_character_finite(v8744)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10205 / %8745
    precise float v8745 = v8744 * v5800;
    if (!qcm_character_finite(v8745)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10206 / %8746
    precise float v8746 = v8745 + asfloat(0x3c98a28eu);
    if (!qcm_character_finite(v8746)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10207 / %8747
    precise float v8747 = v8746 * v4256;
    if (!qcm_character_finite(v8747)) { runtime_output.issues=qcm_character_NONFINITE; return; }
        coat8749=v8747;
    }
    // F10211 / %8749
    precise float v8749 = coat8749;
    // F10212 / %8750
    precise float v8750 = v8566 + -1.000000e+00;
    if (!qcm_character_finite(v8750)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10213 / %8751
    precise float v8751 = v8567 + -1.000000e+00;
    if (!qcm_character_finite(v8751)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10214 / %8752
    precise float v8752 = v8568 + -1.000000e+00;
    if (!qcm_character_finite(v8752)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10215 / %8753
    precise float v8753 = v8750 * v8569;
    if (!qcm_character_finite(v8753)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10216 / %8754
    precise float v8754 = v8751 * v8569;
    if (!qcm_character_finite(v8754)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10217 / %8755
    precise float v8755 = v8752 * v8569;
    if (!qcm_character_finite(v8755)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10218 / %8756
    precise float v8756 = v8753 + 1.000000e+00;
    if (!qcm_character_finite(v8756)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10219 / %8757
    precise float v8757 = v8754 + 1.000000e+00;
    if (!qcm_character_finite(v8757)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10220 / %8758
    precise float v8758 = v8755 + 1.000000e+00;
    if (!qcm_character_finite(v8758)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10221 / %8759
    precise float v8759 = v8637 + 1.000000e+00;
    if (!qcm_character_finite(v8759)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10222 / %8760
    precise float v8760 = v8759 * v8756;
    if (!qcm_character_finite(v8760)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10223 / %8761
    precise float v8761 = v8759 * v8757;
    if (!qcm_character_finite(v8761)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10224 / %8762
    precise float v8762 = v8759 * v8758;
    if (!qcm_character_finite(v8762)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10225 / %8763
    precise float v8763 = 1.000000e+00 - v8760;
    if (!qcm_character_finite(v8763)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10226 / %8764
    precise float v8764 = 1.000000e+00 - v8761;
    if (!qcm_character_finite(v8764)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10227 / %8765
    precise float v8765 = 1.000000e+00 - v8762;
    if (!qcm_character_finite(v8765)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10228 / %8766
    precise float v8766 = v8687 * v8763;
    if (!qcm_character_finite(v8766)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10229 / %8767
    precise float v8767 = v8687 * v8764;
    if (!qcm_character_finite(v8767)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10230 / %8768
    precise float v8768 = v8687 * v8765;
    if (!qcm_character_finite(v8768)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10231 / %8769
    precise float v8769 = v8766 + v8760;
    if (!qcm_character_finite(v8769)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10232 / %8770
    precise float v8770 = v8767 + v8761;
    if (!qcm_character_finite(v8770)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10233 / %8771
    precise float v8771 = v8768 + v8762;
    if (!qcm_character_finite(v8771)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10234 / %8772
    precise float v8772 = v8687 * v8637;
    if (!qcm_character_finite(v8772)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10235 / %8773
    precise float v8773 = v8772 * v8756;
    if (!qcm_character_finite(v8773)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10236 / %8774
    precise float v8774 = v8772 * v8757;
    if (!qcm_character_finite(v8774)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10237 / %8775
    precise float v8775 = v8772 * v8758;
    if (!qcm_character_finite(v8775)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10238 / %8776
    precise float v8776 = v6086 - v8549;
    if (!qcm_character_finite(v8776)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10239 / %8777
    precise float v8777 = v6087 - v8550;
    if (!qcm_character_finite(v8777)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10240 / %8778
    precise float v8778 = v6088 - v8551;
    if (!qcm_character_finite(v8778)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10241 / %8779
    precise float v8779 = v8776 * v1839;
    if (!qcm_character_finite(v8779)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10242 / %8780
    precise float v8780 = v8777 * v1839;
    if (!qcm_character_finite(v8780)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10243 / %8781
    precise float v8781 = v8778 * v1839;
    if (!qcm_character_finite(v8781)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10244 / %8782
    precise float v8782 = v8779 + v8549;
    if (!qcm_character_finite(v8782)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10245 / %8783
    precise float v8783 = v8780 + v8550;
    if (!qcm_character_finite(v8783)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10246 / %8784
    precise float v8784 = v8781 + v8551;
    if (!qcm_character_finite(v8784)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10247 / %8785
    precise float v8785 = v1839 * 4.000000e+00;
    if (!qcm_character_finite(v8785)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10248 / %8786
    precise float v8786 = 5.000000e+00 - v8785;
    if (!qcm_character_finite(v8786)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10249 / %8787
    precise float v8787 = v1839 * asfloat(0x4f7dfc4au);
    if (!qcm_character_finite(v8787)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10250 / %8788
    precise float v8788 = v8787 + asfloat(0xcf7dfc4au);
    if (!qcm_character_finite(v8788)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10251 / %8789
    precise float v8789 = v8681 * v8786;
    if (!qcm_character_finite(v8789)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10252 / %8790
    precise float v8790 = v8788 + v8789;
    if (!qcm_character_finite(v8790)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    if (v8790 < -2147483648.0 || v8790 >= 2147483648.0) { runtime_output.issues=qcm_character_DOMAIN; return; }
    // F10253 / %8791
    int v8791 = int(v8790);
    // F10254 / %8792
    precise float v8792 = asfloat(v8791);
    if (!qcm_character_finite(v8792)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10255 / %8793
    precise float v8793 = clamp(v8792,0.0,1.0);
    if (!qcm_character_finite(v8793)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10256 / %8794
    precise float v8794 = v8793 * v4830;
    if (!qcm_character_finite(v8794)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10257 / %8795
    precise float v8795 = v8782 * v1832;
    if (!qcm_character_finite(v8795)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10258 / %8796
    precise float v8796 = v8795 * v8794;
    if (!qcm_character_finite(v8796)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10259 / %8797
    precise float v8797 = v8783 * v1833;
    if (!qcm_character_finite(v8797)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10260 / %8798
    precise float v8798 = v8797 * v8794;
    if (!qcm_character_finite(v8798)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10261 / %8799
    precise float v8799 = v8784 * v1834;
    if (!qcm_character_finite(v8799)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10262 / %8800
    precise float v8800 = v8799 * v8794;
    if (!qcm_character_finite(v8800)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10263 / %8801
    precise float v8801 = 1.000000e+00 - v8794;
    if (!qcm_character_finite(v8801)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10264 / %8802
    precise float v8802 = v8801 * v6150;
    if (!qcm_character_finite(v8802)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10265 / %8803
    precise float v8803 = v8740 * v8769;
    if (!qcm_character_finite(v8803)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10266 / %8804
    precise float v8804 = v8740 * v8770;
    if (!qcm_character_finite(v8804)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10267 / %8805
    precise float v8805 = v8740 * v8771;
    if (!qcm_character_finite(v8805)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10268 / %8806
    precise float v8806 = v8749 + v8803;
    if (!qcm_character_finite(v8806)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10269 / %8807
    precise float v8807 = v8749 + v8804;
    if (!qcm_character_finite(v8807)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10270 / %8808
    precise float v8808 = v8749 + v8805;
    if (!qcm_character_finite(v8808)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10271 / %8809
    precise float v8809 = v8806 * v6086;
    if (!qcm_character_finite(v8809)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10272 / %8810
    precise float v8810 = v8807 * v6087;
    if (!qcm_character_finite(v8810)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10273 / %8811
    precise float v8811 = v8808 * v6088;
    if (!qcm_character_finite(v8811)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10274 / %8812
    precise float v8812 = v8809 * v8802;
    if (!qcm_character_finite(v8812)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10275 / %8813
    precise float v8813 = v8810 * v8802;
    if (!qcm_character_finite(v8813)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10276 / %8814
    precise float v8814 = v8811 * v8802;
    if (!qcm_character_finite(v8814)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10277 / %8815
    precise float v8815 = v8812 + v8773;
    if (!qcm_character_finite(v8815)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10278 / %8816
    precise float v8816 = v8813 + v8774;
    if (!qcm_character_finite(v8816)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10279 / %8817
    precise float v8817 = v8814 + v8775;
    if (!qcm_character_finite(v8817)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10280 / %8818
    precise float v8818 = v8549 * v6143;
    if (!qcm_character_finite(v8818)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10281 / %8819
    precise float v8819 = v8818 * v8801;
    if (!qcm_character_finite(v8819)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10282 / %8820
    precise float v8820 = v8550 * v6144;
    if (!qcm_character_finite(v8820)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10283 / %8821
    precise float v8821 = v8820 * v8801;
    if (!qcm_character_finite(v8821)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10284 / %8822
    precise float v8822 = v8551 * v6145;
    if (!qcm_character_finite(v8822)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10285 / %8823
    precise float v8823 = v8822 * v8801;
    if (!qcm_character_finite(v8823)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10286 / %8824
    precise float v8824 = v8819 + v8796;
    if (!qcm_character_finite(v8824)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10287 / %8825
    precise float v8825 = v8821 + v8798;
    if (!qcm_character_finite(v8825)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10288 / %8826
    precise float v8826 = v8823 + v8800;
    if (!qcm_character_finite(v8826)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10289 / %8827
    precise float v8827 = v6147 * v4821;
    if (!qcm_character_finite(v8827)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10290 / %8828
    precise float v8828 = v6147 * v4822;
    if (!qcm_character_finite(v8828)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10291 / %8829
    precise float v8829 = v6147 * v5798;
    if (!qcm_character_finite(v8829)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10292 / %8830
    precise float v8830 = v8827 + 1.000000e+00;
    if (!qcm_character_finite(v8830)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10293 / %8831
    precise float v8831 = v8828 + 1.000000e+00;
    if (!qcm_character_finite(v8831)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10294 / %8832
    precise float v8832 = v8829 + 1.000000e+00;
    if (!qcm_character_finite(v8832)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10295 / %8833
    precise float v8833 = v8824 * v8830;
    if (!qcm_character_finite(v8833)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10296 / %8834
    precise float v8834 = v8825 * v8831;
    if (!qcm_character_finite(v8834)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10297 / %8835
    precise float v8835 = v8826 * v8832;
    if (!qcm_character_finite(v8835)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10298 / %8836
    precise float v8836 = v8704 + v8833;
    if (!qcm_character_finite(v8836)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10299 / %8837
    precise float v8837 = v8836 * v2952;
    if (!qcm_character_finite(v8837)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10300 / %8838
    precise float v8838 = v8705 + v8834;
    if (!qcm_character_finite(v8838)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10301 / %8839
    precise float v8839 = v8838 * v2952;
    if (!qcm_character_finite(v8839)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10302 / %8840
    precise float v8840 = v8706 + v8835;
    if (!qcm_character_finite(v8840)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10303 / %8841
    precise float v8841 = v8840 * v2952;
    if (!qcm_character_finite(v8841)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10304 / %8842
    precise float v8842 = v8817 * v2952;
    if (!qcm_character_finite(v8842)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10305 / %8843
    precise float v8843 = v8816 * v2952;
    if (!qcm_character_finite(v8843)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    // F10306 / %8844
    precise float v8844 = v8815 * v2952;
    if (!qcm_character_finite(v8844)) { runtime_output.issues=qcm_character_NONFINITE; return; }
    r.main=float3(v8837, v8839, v8841);r.independent=float3(v8844, v8843, v8842);
    r.computed=1u;runtime_output=r; return;
}
qcm_Character2e05LightingPair qcm_character_2e05_lighting_join(qcm_Character2e05LightingPair prior, qcm_Character2e05DirectionalDelta delta) {
    qcm_Character2e05LightingPair r = (qcm_Character2e05LightingPair)0;
    if (prior.computed!=1u||prior.issues!=0u||prior.context==0u||prior.context!=delta.context||delta.computed!=1u||delta.issues!=0u) {
        r.issues=prior.issues|delta.issues|qcm_character_MISSING;return r;
    }
    if (!qcm_character_finite3(prior.main)||!qcm_character_finite3(prior.independent)) {
        r.issues=qcm_character_NONFINITE;return r;
    }
    // Source main specular/F0 is 9232..34; independent diffuse is 9226..28.
    r.main=delta.main9232+prior.main;r.independent=delta.independent9226+prior.independent;
    if (!qcm_character_finite3(r.main)||!qcm_character_finite3(r.independent)) {r.issues=qcm_character_NONFINITE;return r;}
    r.minimum9287=delta.minimum9287;r.context=delta.context;r.computed=1u;return r;
}
struct qcm_Character2e05OrdinaryOutput {float3 target0;float3 target1;uint context;uint computed;uint issues;};
qcm_Character2e05OrdinaryOutput qcm_Character2e05OrdinaryOutput_make(float3 target0, float3 target1, uint context, uint computed, uint issues) { qcm_Character2e05OrdinaryOutput result_struct = {target0, target1, context, computed, issues}; return result_struct; }
qcm_Character2e05OrdinaryOutput qcm_character_2e05_output_failure(uint i) {qcm_Character2e05OrdinaryOutput r = (qcm_Character2e05OrdinaryOutput)0;r.issues=i;return r;}
// No local-light list when scene71.x==0. CLASS bit0 special encoding remains
// explicitly unsupported AFTER the mandatory entity scaling and Cd roots.
// The independent Target1 is still emitted in the 128-clear composition.
qcm_Character2e05OrdinaryOutput qcm_character_2e05_ordinary_output(qcm_Character2e05LightingPair pair, qcm_Character2e05Wet wet, qcm_Character2e05First first, float entity10373, uint scene71_x, uint derived3056, uint prefix40_z, uint3 gate, qcm_Character2e05Aux auxiliary) {
    if (pair.computed!=1u||pair.issues!=0u||wet.computed!=1u||wet.issues!=0u||first.computed!=1u||first.issues!=0u
        ||gate.x!=1u||gate.y!=1u||(gate.z!=1u&&gate.z!=2u)||pair.context==0u) {
        return qcm_character_2e05_output_failure(pair.issues|wet.issues|first.issues|qcm_character_MISSING);
    }
    if (scene71_x!=0u) {return qcm_character_2e05_output_failure(qcm_character_UNSUPPORTED);}
    if (!qcm_character_finite(entity10373)||!qcm_character_finite(first.coverage1846)||!qcm_character_finite3(wet.cd4818)
        ||!qcm_character_finite3(pair.main)||!qcm_character_finite3(pair.independent)) {return qcm_character_2e05_output_failure(qcm_character_NONFINITE);}

    // F11989 / %10366
    precise float v10366 = pair.main.r;
    // F11990 / %10367
    precise float v10367 = pair.main.g;
    // F11991 / %10368
    precise float v10368 = pair.main.b;
    // F11992 / %10369
    precise float v10369 = pair.independent.r;
    // F11993 / %10370
    precise float v10370 = pair.independent.g;
    // F11994 / %10371
    precise float v10371 = pair.independent.b;
    // F11996 / %10373
    precise float v10373 = entity10373;
    // F5867 / %4818
    precise float v4818 = wet.cd4818.r;
    // F5868 / %4819
    precise float v4819 = wet.cd4818.g;
    // F5869 / %4820
    precise float v4820 = wet.cd4818.b;
    // F11997 / %10374
    precise float v10374 = v10373 * v10369;
    if (!qcm_character_finite(v10374)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F11998 / %10375
    precise float v10375 = v10373 * v10370;
    if (!qcm_character_finite(v10375)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F11999 / %10376
    precise float v10376 = v10373 * v10371;
    if (!qcm_character_finite(v10376)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12000 / %10377
    precise float v10377 = v10373 * v10367;
    if (!qcm_character_finite(v10377)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12001 / %10378
    precise float v10378 = v10373 * v10368;
    if (!qcm_character_finite(v10378)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    if (v4818 < 0.0) { return qcm_character_2e05_output_failure(qcm_character_DOMAIN); }
    // F12002 / %10379
    precise float v10379 = sqrt(v4818);
    if (!qcm_character_finite(v10379)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    if (v4819 < 0.0) { return qcm_character_2e05_output_failure(qcm_character_DOMAIN); }
    // F12003 / %10380
    precise float v10380 = sqrt(v4819);
    if (!qcm_character_finite(v10380)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    if (v4820 < 0.0) { return qcm_character_2e05_output_failure(qcm_character_DOMAIN); }
    // F12004 / %10381
    precise float v10381 = sqrt(v4820);
    if (!qcm_character_finite(v10381)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12005 / %10382
    precise float v10382 = v10374 * v10379;
    if (!qcm_character_finite(v10382)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12006 / %10383
    precise float v10383 = v10375 * v10380;
    if (!qcm_character_finite(v10383)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12007 / %10384
    precise float v10384 = v10381 * v10376;
    if (!qcm_character_finite(v10384)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    if ((derived3056&1u)!=0u) {return qcm_character_2e05_output_failure(qcm_character_UNSUPPORTED);}
    // F12069 / %10433
    precise float v10433 = v10382;
    // F12070 / %10434
    precise float v10434 = v10383;
    // F12071 / %10435
    precise float v10435 = v10384;
    // F6925 / %5797
    bool v5797 = false;
    // F12072 / %10436
    precise float v10436 = v10367 + v10366;
    if (!qcm_character_finite(v10436)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12073 / %10437
    precise float v10437 = select(v5797, v10436, v10366);
    if (!qcm_character_finite(v10437)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12074 / %10438
    precise float v10438 = v10437 * v10373;
    if (!qcm_character_finite(v10438)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12075 / %10439
    precise float v10439 = select(v5797, 0.000000e+00, v10377);
    if (!qcm_character_finite(v10439)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12076 / %10440
    precise float v10440 = select(v5797, 0.000000e+00, v10378);
    if (!qcm_character_finite(v10440)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12077 / %10441
    precise float v10441 = min(v10433,3.225500e+04);
    if (!qcm_character_finite(v10441)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12078 / %10442
    precise float v10442 = min(v10434,3.225500e+04);
    if (!qcm_character_finite(v10442)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12079 / %10443
    precise float v10443 = min(v10435,3.225500e+04);
    if (!qcm_character_finite(v10443)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12080 / %10444
    precise float v10444 = min(v10438,3.225500e+04);
    if (!qcm_character_finite(v10444)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12081 / %10445
    precise float v10445 = min(v10439,3.225500e+04);
    if (!qcm_character_finite(v10445)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12082 / %10446
    precise float v10446 = min(v10440,3.225500e+04);
    if (!qcm_character_finite(v10446)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F6885 / %5767
    bool v5767 = first.coverage1846>=1.0;
    // mark5782 derives from the AUX/MFP producer5768, not Cd or fileflag.
    if (auxiliary.computed!=1u||auxiliary.issues!=0u||auxiliary.context!=pair.context) {return qcm_character_2e05_output_failure(qcm_character_MISSING);}
    if (auxiliary.mark5782!=0u&&auxiliary.mark5782!=128u) {return qcm_character_2e05_output_failure(qcm_character_UNSUPPORTED);}
    bool branch10449 = ((derived3056&128u)|auxiliary.mark5782)==0u;
    precise float3 target0 = float3(v10444, v10445, v10446);
    if (branch10449) {
    // F12089 / %10451
    precise float v10451 = v10441 * v10379;
    if (!qcm_character_finite(v10451)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12090 / %10452
    precise float v10452 = v10442 * v10380;
    if (!qcm_character_finite(v10452)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12091 / %10453
    precise float v10453 = v10443 * v10381;
    if (!qcm_character_finite(v10453)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12092 / %10454
    precise float v10454 = v10444 + v10451;
    if (!qcm_character_finite(v10454)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12093 / %10455
    precise float v10455 = v10445 + v10452;
    if (!qcm_character_finite(v10455)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
    // F12094 / %10456
    precise float v10456 = v10446 + v10453;
    if (!qcm_character_finite(v10456)) { return qcm_character_2e05_output_failure(qcm_character_NONFINITE); }
        target0=float3(v10454, v10455, v10456);
    }
    precise float3 target1 = select(v5767, ((float3)(0.0)), float3(v10441, v10442, v10443));
    precise float3 gated0 = select((prefix40_z&8192u)!=0u, ((float3)(0.0)), target0);
    return qcm_Character2e05OrdinaryOutput_make(gated0,target1,pair.context,1u,0u);
}