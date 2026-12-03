// Complete value records and forward-used function declarations.
struct qcm_F586MGate { uint provided; uint qualified; uint origin; };
struct qcm_F586MWord { qcm_F586MGate gate; uint value; };
struct qcm_F586MScalar { qcm_F586MGate gate; float value; };
struct qcm_F586MVec2 { qcm_F586MGate gate; float2 value; };
struct qcm_F586MVec4 { qcm_F586MGate gate; float4 value; };
struct qcm_F586MRaw {
    qcm_F586MGate gate; uint layer; uint record_layers;
    // R85/R86/R87/R88/R89/R90/R91/R92/R93/R95, each original16B.
    uint4 words[10];
};
struct qcm_F586MInstance {
    qcm_F586MGate gate; uint layer; uint instance167; uint flags; uint4 words; uint frame_word;
    // t8/space1, same original instance167 and layer: flags192+4k,
    // words24k/+4/+8/+12; frame20+24k ALWAYS loaded, even EXEC26 clear.
};
struct qcm_F586MRuntime {
    qcm_F586MVec2 scene30; qcm_F586MScalar scene504w; qcm_F586MVec2 texcoords0;
    qcm_F586MVec4 colour;
    qcm_F586MWord instance167;
    // Original selected class/tint scope204 and selected word200.
    // Not an editable completed RGB result. A caller must derive or label origin1.
    qcm_F586MWord tint_active204; qcm_F586MWord selected_word200;
    uint4 raw_r77; qcm_F586MGate raw_r77_gate;
};
struct qcm_F586MPlan {
    uint issues; uint computed; uint layer; uint flags; uint execution;
    float2 uv; float3 emission_coefficient; float3 tint;
    float frame; float2 gate_uv;
};
struct qcm_F586MPlanSet { uint issues; uint computed; qcm_F586MPlan plans[3]; };
struct qcm_F586MSample {
    qcm_F586MGate gate; qcm_F586MGate asset_gate; qcm_F586MGate sampler_gate;
    qcm_F586MGate quad_gate; uint resource_id; uint offset; uint layer; uint sampler_register;
    float2 uv; float4 value;
};
struct qcm_F586MLayerSamples { qcm_F586MSample gate_sample; qcm_F586MSample colour; qcm_F586MSample normal; qcm_F586MSample side; };
struct qcm_F586MLocal {
    uint issues; uint computed;
    float3 colour; float3 emission; float2 normal_xy;
    float s; float g; float o; float slot710;
    float3 mfp; float3 h_rgb; float thickness; float film;
    float h_amount; float h_material; float extra;
    float transmission_exponent;
};
struct qcm_F586MCarry {
    float2 normal_xy; float3 colour; float3 emission;
    float3 mfp; float3 h_rgb; float3 transmission;
    float s; float slot701; float g; float o; float thickness; float film;
    float h_amount; float h_material; float execution17; float extra;
    float slot710; float slot711; float slot712; float prior713;
};
struct qcm_F586MResult { uint issues; uint computed; qcm_F586MCarry carry; };
struct qcm_F586MTransmissionResult { uint issues; uint computed; float3 value; };
struct qcm_F586MExtended { uint issues; uint computed; uint category; };
struct qcm_F586MExtendedValue { uint issues; uint computed; float value; };
qcm_F586MGate qcm_F586MGate_make(uint provided, uint qualified, uint origin);
qcm_F586MWord qcm_F586MWord_make(qcm_F586MGate gate, uint value);
qcm_F586MScalar qcm_F586MScalar_make(qcm_F586MGate gate, float value);
qcm_F586MVec2 qcm_F586MVec2_make(qcm_F586MGate gate, float2 value);
qcm_F586MVec4 qcm_F586MVec4_make(qcm_F586MGate gate, float4 value);
qcm_F586MInstance qcm_F586MInstance_make(qcm_F586MGate gate, uint layer, uint instance167, uint flags, uint4 words, uint frame_word);
qcm_F586MRuntime qcm_F586MRuntime_make(qcm_F586MVec2 scene30, qcm_F586MScalar scene504w, qcm_F586MVec2 texcoords0, qcm_F586MVec4 colour, qcm_F586MWord instance167, qcm_F586MWord tint_active204, qcm_F586MWord selected_word200, uint4 raw_r77, qcm_F586MGate raw_r77_gate);
uint qcm_f586m_gate(qcm_F586MGate g);
bool qcm_f586m_finite(float v);
bool qcm_f586m_finite2(float2 v);
bool qcm_f586m_finite3(float3 v);
bool qcm_f586m_finite4(float4 v);
uint qcm_f586m_half_issues(uint w);
float qcm_f586m_half(uint w);
uint qcm_f586m_packed_issues(uint w);
float3 qcm_f586m_packed(uint w);
qcm_F586MPlan qcm_f586m_fail_plan(uint i);
qcm_F586MLocal qcm_f586m_fail_local(uint i);
qcm_F586MResult qcm_f586m_fail_result(uint i);
uint qcm_f586m_implementation_issues(uint flags, uint execution);
uint qcm_f586m_raw_issues(qcm_F586MRaw raw);
qcm_F586MPlan qcm_f586m_plan(qcm_F586MRaw raw, qcm_F586MInstance t8, qcm_F586MRuntime s);
qcm_F586MPlanSet qcm_f586m_prepare(qcm_F586MRaw raws[3], qcm_F586MInstance instances[3], qcm_F586MRuntime runtime, qcm_F586MWord count);
uint qcm_f586m_sample_issues(qcm_F586MSample s, uint resource_id, uint offset, uint layer, uint sampler_register, float2 uv, uint lanes);
qcm_F586MLocal qcm_f586m_local(qcm_F586MRaw raw, qcm_F586MPlan plan, qcm_F586MLayerSamples samples, uint raw_r8_y);
qcm_F586MExtended qcm_F586MExtended_make(uint issues, uint computed, uint category);
qcm_F586MExtended qcm_f586m_log_positive_zero();
qcm_F586MExtended qcm_f586m_positive_times_log(float coefficient, qcm_F586MExtended logarithm);
qcm_F586MExtended qcm_f586m_log_times_positive(qcm_F586MExtended logarithm, float coefficient);
qcm_F586MExtendedValue qcm_f586m_exp_extended(qcm_F586MExtended exponent);
qcm_F586MTransmissionResult qcm_f586m_transmission_strict(qcm_F586MRaw raw, qcm_F586MLocal local, qcm_F586MWord raw_r8_y);
qcm_F586MResult qcm_f586m_finish_local(qcm_F586MRaw raw, qcm_F586MLocal local, qcm_F586MWord raw_r8_y);
qcm_F586MResult qcm_f586m_fold(qcm_F586MCarry previous, qcm_F586MCarry current, qcm_F586MRaw raw, float weight, qcm_F586MScalar scene30_y);
qcm_F586MResult qcm_f586m_layers(qcm_F586MRaw raws[3], qcm_F586MPlan plans[3], qcm_F586MLayerSamples samples[3], qcm_F586MWord count, qcm_F586MVec4 colour, qcm_F586MScalar scene30_y, qcm_F586MWord raw_r8_y);
// One native F586 material loop for counts1..3. The former single-loop
// copy used identical numerical operations; only capacity checks differed.
// Registered bounded own f586 layered caller when this candidate is applied; strict tagged transmission is source/spec reference.
// Original DXIL text: 7510f68685cb6c42aa7777bbd515712c050cf6f99fb2d54f856e419a61f60cb2.
// Native record count1..3 and input ownership are shared provider obligations.
// Approved strict source/spec Log-zero tags preserve the own positive-coefficient chain; original fast/native equivalence remains unverified.
// No renderer resources, fabricated native endpoints or material-success override.
static const uint qcm_F586M_MISSING =1u;
static const uint qcm_F586M_QUALIFICATION =2u;
static const uint qcm_F586M_NONFINITE =4u;
static const uint qcm_F586M_DOMAIN =8u;
static const uint qcm_F586M_UNSUPPORTED =16u;

qcm_F586MGate qcm_F586MGate_make(uint provided, uint qualified, uint origin) { qcm_F586MGate result_struct = {provided, qualified, origin}; return result_struct; }

qcm_F586MWord qcm_F586MWord_make(qcm_F586MGate gate, uint value) { qcm_F586MWord result_struct = {gate, value}; return result_struct; }

qcm_F586MScalar qcm_F586MScalar_make(qcm_F586MGate gate, float value) { qcm_F586MScalar result_struct = {gate, value}; return result_struct; }

qcm_F586MVec2 qcm_F586MVec2_make(qcm_F586MGate gate, float2 value) { qcm_F586MVec2 result_struct = {gate, value}; return result_struct; }

qcm_F586MVec4 qcm_F586MVec4_make(qcm_F586MGate gate, float4 value) { qcm_F586MVec4 result_struct = {gate, value}; return result_struct; }


qcm_F586MInstance qcm_F586MInstance_make(qcm_F586MGate gate, uint layer, uint instance167, uint flags, uint4 words, uint frame_word) { qcm_F586MInstance result_struct = {gate, layer, instance167, flags, words, frame_word}; return result_struct; }

qcm_F586MRuntime qcm_F586MRuntime_make(qcm_F586MVec2 scene30, qcm_F586MScalar scene504w, qcm_F586MVec2 texcoords0, qcm_F586MVec4 colour, qcm_F586MWord instance167, qcm_F586MWord tint_active204, qcm_F586MWord selected_word200, uint4 raw_r77, qcm_F586MGate raw_r77_gate) { qcm_F586MRuntime result_struct = {scene30, scene504w, texcoords0, colour, instance167, tint_active204, selected_word200, raw_r77, raw_r77_gate}; return result_struct; }








uint qcm_f586m_gate(qcm_F586MGate g) {
    if (g.provided==0u) {return qcm_F586M_MISSING;}
    if (g.provided!=1u || g.qualified!=1u || (g.origin!=1u && g.origin!=2u)) {return qcm_F586M_QUALIFICATION;}
    return 0u;
}
bool qcm_f586m_finite(float v) {return v==v && abs(v)<=3.4028234663852886e38;}
bool qcm_f586m_finite2(float2 v) {return qcm_f586m_finite(v.x)&&qcm_f586m_finite(v.y);}
bool qcm_f586m_finite3(float3 v) {return qcm_f586m_finite(v.x)&&qcm_f586m_finite(v.y)&&qcm_f586m_finite(v.z);}
bool qcm_f586m_finite4(float4 v) {return qcm_f586m_finite3(v.xyz)&&qcm_f586m_finite(v.w);}
uint qcm_f586m_half_issues(uint w) {
    uint h = w&65535u;uint exponent = h&31744u;
    if (exponent==31744u) {return qcm_F586M_NONFINITE;}
    if (exponent==0u&&(h&1023u)!=0u) {return qcm_F586M_UNSUPPORTED;}
    return 0u;
}
// Same finite normal/zero legacy-half preview domain as the own prefix source.
// Negative normal values and signed zero remain legal; subnormal/native mapping is open.
float qcm_f586m_half(uint w) {return float2(f16tof32((w&65535u) & 65535u), f16tof32((w&65535u) >> 16u)).x;}
uint qcm_f586m_packed_issues(uint w) {
    return qcm_f586m_half_issues((w<<4u)&32752u)|qcm_f586m_half_issues((w>>7u)&32752u)|qcm_f586m_half_issues((w>>22u)<<5u);
}
float3 qcm_f586m_packed(uint w) {
    return float3(qcm_f586m_half((w<<4u)&32752u), qcm_f586m_half((w>>7u)&32752u), qcm_f586m_half((w>>22u)<<5u));
}
qcm_F586MPlan qcm_f586m_fail_plan(uint i) {qcm_F586MPlan r = (qcm_F586MPlan)0;r.issues=i;return r;}
qcm_F586MLocal qcm_f586m_fail_local(uint i) {qcm_F586MLocal r = (qcm_F586MLocal)0;r.issues=i;return r;}
qcm_F586MResult qcm_f586m_fail_result(uint i) {qcm_F586MResult r = (qcm_F586MResult)0;r.issues=i;return r;}
// The current transcribed loop has no E, tint-mask/remap, alternate normal
// basis, height/mask or nonlinear-color implementation. These are feature
// limits; all coefficients are supplied by the current native record.
uint qcm_f586m_implementation_issues(uint flags, uint execution) {
    uint unsupported_flags = 512u|4096u|8192u|2097152u|268435456u|536870912u|1073741824u|2147483648u;
    uint unsupported_execution = 64u|256u|512u|4194304u|1073741824u;
    if ((flags&unsupported_flags)!=0u || (execution&unsupported_execution)!=0u) {return qcm_F586M_UNSUPPORTED;}
    return 0u;
}
uint qcm_f586m_raw_issues(qcm_F586MRaw raw) {
    uint i = qcm_f586m_gate(raw.gate);
    if (raw.gate.origin!=2u) {i|=qcm_F586M_QUALIFICATION;}
    if (raw.record_layers<1u || raw.record_layers>3u) {i|=qcm_F586M_UNSUPPORTED;}
    if (raw.layer>=raw.record_layers || raw.layer>2u) {i|=qcm_F586M_DOMAIN;return i;}
    uint flags = raw.words[0].x;uint execution = raw.words[0].y;
    i|=qcm_f586m_implementation_issues(flags,execution);
    // All layers use the same genuine C/N input and operation branches.
    return i;
}

// F1193..1393: coefficients, both frame additions and t8 selections.
// Unsupported EXEC/FLAGS branches are checked explicitly by the implementation contract.
qcm_F586MPlan qcm_f586m_plan(qcm_F586MRaw raw, qcm_F586MInstance t8, qcm_F586MRuntime s) {
    uint issues = qcm_f586m_raw_issues(raw)|qcm_f586m_gate(t8.gate)|qcm_f586m_gate(s.scene30.gate)|qcm_f586m_gate(s.scene504w.gate)|qcm_f586m_gate(s.texcoords0.gate)|qcm_f586m_gate(s.tint_active204.gate)|qcm_f586m_gate(s.instance167.gate);
    if (t8.layer!=raw.layer||t8.instance167!=s.instance167.value) {issues|=qcm_F586M_QUALIFICATION;}
    if (s.tint_active204.value>1u) {issues|=qcm_F586M_DOMAIN;}
    if (s.tint_active204.value==1u) {issues|=qcm_f586m_gate(s.selected_word200.gate)|qcm_f586m_gate(s.raw_r77_gate);if (s.raw_r77_gate.origin!=2u) {issues|=qcm_F586M_QUALIFICATION;}}
    if (issues!=0u) {return qcm_f586m_fail_plan(issues);}
    if (!qcm_f586m_finite(s.scene30.value.x)||!qcm_f586m_finite(s.scene504w.value)||!qcm_f586m_finite2(s.texcoords0.value)) {return qcm_f586m_fail_plan(qcm_F586M_NONFINITE);}
    uint execution = raw.words[0].y;
    { uint half_issue = qcm_f586m_half_issues((raw.words[2].y<<4u)&32752u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
    precise float v811 = qcm_f586m_half((raw.words[2].y<<4u)&32752u);
    { uint half_issue = qcm_f586m_half_issues((raw.words[2].y>>7u)&32752u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
    precise float v814 = qcm_f586m_half((raw.words[2].y>>7u)&32752u);
    { uint half_issue = qcm_f586m_half_issues((raw.words[2].y>>22u)<<5u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
    precise float v817 = qcm_f586m_half((raw.words[2].y>>22u)<<5u);
    precise float v819 = s.scene30.value.x;
    precise float v820 = v819 * v811;
    if (!qcm_f586m_finite(v820)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v821 = v819 * v814;
    if (!qcm_f586m_finite(v821)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v822 = v819 * v817;
    if (!qcm_f586m_finite(v822)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v845 = v820;precise float v846 = v821;precise float v847 = v822;
    if (s.tint_active204.value==1u) {
    { uint half_issue = qcm_f586m_half_issues(s.selected_word200.value&65535u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
        precise float v826 = qcm_f586m_half(s.selected_word200.value&65535u);
        precise float v830 = asfloat(s.raw_r77.w);precise float v835 = asfloat(s.raw_r77.x);precise float v836 = asfloat(s.raw_r77.y);precise float v837 = asfloat(s.raw_r77.z);
        if (!qcm_f586m_finite(v826)||!qcm_f586m_finite4(float4(v835, v836, v837, v830))) {return qcm_f586m_fail_plan(qcm_F586M_NONFINITE);}
    precise float v831 = v830 * v826;
    if (!qcm_f586m_finite(v831)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v838 = v831 * v835;
    if (!qcm_f586m_finite(v838)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v839 = v831 * v836;
    if (!qcm_f586m_finite(v839)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v840 = v831 * v837;
    if (!qcm_f586m_finite(v840)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v841 = v838 + v820;
    if (!qcm_f586m_finite(v841)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v842 = v839 + v821;
    if (!qcm_f586m_finite(v842)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v843 = v840 + v822;
    if (!qcm_f586m_finite(v843)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
        v845=v841;v846=v842;v847=v843;
    }
    uint v850 = raw.words[3].x;
    precise float v853 = float(v850&255u)*asfloat(0x3b808081u);
    precise float v857 = float((v850>>8u)&255u)*asfloat(0x3b808081u);
    precise float v861 = float((v850>>16u)&255u)*asfloat(0x3b808081u);
    { uint half_issue = qcm_f586m_half_issues(raw.words[0].w&65535u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
    precise float v866 = qcm_f586m_half(raw.words[0].w&65535u);    { uint half_issue = qcm_f586m_half_issues(raw.words[0].w>>16u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
precise float v868 = qcm_f586m_half(raw.words[0].w>>16u);
    if (!qcm_f586m_finite2(float2(v866, v868))) {return qcm_f586m_fail_plan(qcm_F586M_NONFINITE);}
    precise float v906 = v845;precise float v907 = v846;precise float v908 = v847;
    if ((execution&16777216u)!=0u) {
    { uint half_issue = qcm_f586m_half_issues((t8.words.x<<4u)&32752u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
        precise float v881 = qcm_f586m_half((t8.words.x<<4u)&32752u);    { uint half_issue = qcm_f586m_half_issues((t8.words.x>>7u)&32752u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
precise float v884 = qcm_f586m_half((t8.words.x>>7u)&32752u);    { uint half_issue = qcm_f586m_half_issues((t8.words.x>>22u)<<5u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
precise float v887 = qcm_f586m_half((t8.words.x>>22u)<<5u);
        if (!qcm_f586m_finite3(float3(v881, v884, v887))) {return qcm_f586m_fail_plan(qcm_F586M_NONFINITE);}
    precise float v888 = v881 * v819;
    if (!qcm_f586m_finite(v888)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v889 = v884 * v819;
    if (!qcm_f586m_finite(v889)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v890 = v887 * v819;
    if (!qcm_f586m_finite(v890)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
        precise float v893 = select((t8.flags&1u)!=0u, v888, v845);precise float v894 = select((t8.flags&1u)!=0u, v889, v846);precise float v895 = select((t8.flags&1u)!=0u, v890, v847);
        precise float v898 = asfloat(t8.words.y);
        if (!qcm_f586m_finite(v898)) {return qcm_f586m_fail_plan(qcm_F586M_NONFINITE);}
        precise float v901 = select((t8.flags&2u)!=0u, v898, 1.0);
    precise float v902 = v901 * v893;
    if (!qcm_f586m_finite(v902)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v903 = v901 * v894;
    if (!qcm_f586m_finite(v903)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v904 = v901 * v895;
    if (!qcm_f586m_finite(v904)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
        v906=v902;v907=v903;v908=v904;
    }
    precise float v931 = v906;precise float v932 = v907;precise float v933 = v908;
    if (s.tint_active204.value==1u) {
    { uint half_issue = qcm_f586m_half_issues(s.selected_word200.value&65535u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
        precise float v912 = qcm_f586m_half(s.selected_word200.value&65535u);
        precise float v916 = asfloat(s.raw_r77.w);precise float v921 = asfloat(s.raw_r77.x);precise float v922 = asfloat(s.raw_r77.y);precise float v923 = asfloat(s.raw_r77.z);
        if (!qcm_f586m_finite(v912)||!qcm_f586m_finite4(float4(v921, v922, v923, v916))) {return qcm_f586m_fail_plan(qcm_F586M_NONFINITE);}
    precise float v917 = v916 * v912;
    if (!qcm_f586m_finite(v917)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v924 = v917 * v921;
    if (!qcm_f586m_finite(v924)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v925 = v917 * v922;
    if (!qcm_f586m_finite(v925)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v926 = v917 * v923;
    if (!qcm_f586m_finite(v926)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v927 = v924 + v906;
    if (!qcm_f586m_finite(v927)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v928 = v925 + v907;
    if (!qcm_f586m_finite(v928)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v929 = v926 + v908;
    if (!qcm_f586m_finite(v929)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
        v931=v927;v932=v928;v933=v929;
    }
    precise float v955 = v853;precise float v956 = v857;precise float v957 = v861;
    if ((execution&33554432u)!=0u) {
    { uint half_issue = qcm_f586m_half_issues((t8.words.z<<4u)&32752u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
        precise float v942 = qcm_f586m_half((t8.words.z<<4u)&32752u);    { uint half_issue = qcm_f586m_half_issues((t8.words.z>>7u)&32752u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
precise float v945 = qcm_f586m_half((t8.words.z>>7u)&32752u);    { uint half_issue = qcm_f586m_half_issues((t8.words.z>>22u)<<5u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
precise float v948 = qcm_f586m_half((t8.words.z>>22u)<<5u);
        if (!qcm_f586m_finite3(float3(v942, v945, v948))) {return qcm_f586m_fail_plan(qcm_F586M_NONFINITE);}
        v955=select((t8.flags&8u)!=0u, v942, v853);v956=select((t8.flags&8u)!=0u, v945, v857);v957=select((t8.flags&8u)!=0u, v948, v861);
    }
    precise float v973 = v866;precise float v974 = v868;
    if ((execution&67108864u)!=0u) {
    { uint half_issue = qcm_f586m_half_issues(t8.words.w&65535u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
        precise float v965 = qcm_f586m_half(t8.words.w&65535u);    { uint half_issue = qcm_f586m_half_issues(t8.words.w>>16u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
precise float v967 = qcm_f586m_half(t8.words.w>>16u);
        if (!qcm_f586m_finite2(float2(v965, v967))) {return qcm_f586m_fail_plan(qcm_F586M_NONFINITE);}
        v973=select((t8.flags&4u)!=0u, v965, v866);v974=select((t8.flags&4u)!=0u, v967, v868);
    }
    precise float v980 = float(asint(t8.frame_word));precise float v981 = select((t8.flags&32u)!=0u, v980, -1.0);
    precise float v1184 = s.texcoords0.value.x;precise float v1185 = s.texcoords0.value.y;
    { uint half_issue = qcm_f586m_half_issues((raw.words[0].z<<4u)&32752u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
    precise float v1237 = qcm_f586m_half((raw.words[0].z<<4u)&32752u);    { uint half_issue = qcm_f586m_half_issues((raw.words[0].z>>7u)&32752u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
precise float v1238 = qcm_f586m_half((raw.words[0].z>>7u)&32752u);    { uint half_issue = qcm_f586m_half_issues((raw.words[0].z>>22u)<<5u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
precise float v1243 = qcm_f586m_half((raw.words[0].z>>22u)<<5u);
    { uint half_issue = qcm_f586m_half_issues(raw.words[4].w&65535u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
    precise float v1248 = qcm_f586m_half(raw.words[4].w&65535u);    { uint half_issue = qcm_f586m_half_issues(raw.words[4].w>>16u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
precise float v1250 = qcm_f586m_half(raw.words[4].w>>16u);
    precise float v1257 = float((raw.words[1].x>>16u)&255u);precise float v1258 = float(raw.words[1].x>>24u);
    { uint half_issue = qcm_f586m_half_issues(raw.words[4].z&65535u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
    precise float v1263 = qcm_f586m_half(raw.words[4].z&65535u);    { uint half_issue = qcm_f586m_half_issues(raw.words[4].z>>16u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
precise float v1265 = qcm_f586m_half(raw.words[4].z>>16u);
    { uint half_issue = qcm_f586m_half_issues(raw.words[3].w>>16u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
    precise float v1270 = qcm_f586m_half(raw.words[3].w>>16u);    { uint half_issue = qcm_f586m_half_issues(raw.words[9].x&65535u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
precise float v1275 = qcm_f586m_half(raw.words[9].x&65535u);
    { uint half_issue = qcm_f586m_half_issues(raw.words[4].y>>16u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
    precise float v1280 = qcm_f586m_half(raw.words[4].y>>16u);    { uint half_issue = qcm_f586m_half_issues(raw.words[6].x&65535u); if (half_issue!=0u) { return qcm_f586m_fail_plan(half_issue); } }
precise float v1285 = qcm_f586m_half(raw.words[6].x&65535u);
    if (!qcm_f586m_finite3(float3(v1237, v1238, v1243))||!qcm_f586m_finite2(float2(v1248, v1250))||!qcm_f586m_finite4(float4(v1263, v1265, v1270, v1275))||!qcm_f586m_finite2(float2(v1280, v1285))) {return qcm_f586m_fail_plan(qcm_F586M_NONFINITE);}
    precise float v1291 = s.scene504w.value;
    precise float v1292 = v1291 * v1263;
    if (!qcm_f586m_finite(v1292)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1293 = frac(v1292);
    if (!qcm_f586m_finite(v1293)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1294 = v1293 + v973;
    if (!qcm_f586m_finite(v1294)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1295 = v1291 * v1265;
    if (!qcm_f586m_finite(v1295)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1296 = frac(v1295);
    if (!qcm_f586m_finite(v1296)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1297 = v1296 + v974;
    if (!qcm_f586m_finite(v1297)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1298 = v1291 * v1280;
    if (!qcm_f586m_finite(v1298)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1299 = frac(v1298);
    if (!qcm_f586m_finite(v1299)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1300 = v1299 * asfloat(0x40c90fdbu);
    if (!qcm_f586m_finite(v1300)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1301 = v1300 + v1243;
    if (!qcm_f586m_finite(v1301)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1302 = sin(v1301);
    if (!qcm_f586m_finite(v1302)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1303 = cos(v1301);
    if (!qcm_f586m_finite(v1303)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1304 = asfloat(0x80000000u) - v1302;
    if (!qcm_f586m_finite(v1304)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1344 = v1184;precise float v1345 = v1185;
    precise float v1346 = v1344 + -5.000000e-01;
    if (!qcm_f586m_finite(v1346)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1347 = v1345 + -5.000000e-01;
    if (!qcm_f586m_finite(v1347)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1348 = v1346 * v1248;
    if (!qcm_f586m_finite(v1348)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1349 = v1347 * v1250;
    if (!qcm_f586m_finite(v1349)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1350 = v1348 + 5.000000e-01;
    if (!qcm_f586m_finite(v1350)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1351 = v1349 + 5.000000e-01;
    if (!qcm_f586m_finite(v1351)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1352 = v1350 * v1237;
    if (!qcm_f586m_finite(v1352)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1353 = v1351 * v1238;
    if (!qcm_f586m_finite(v1353)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1354 = v1352 * v1303;
    if (!qcm_f586m_finite(v1354)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1355 = mad(v1304,v1353,v1354);
    if (!qcm_f586m_finite(v1355)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1356 = v1352 * v1302;
    if (!qcm_f586m_finite(v1356)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1357 = mad(v1303,v1353,v1356);
    if (!qcm_f586m_finite(v1357)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1358 = v1294 + v1355;
    if (!qcm_f586m_finite(v1358)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1359 = v1297 + v1357;
    if (!qcm_f586m_finite(v1359)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1390 = v1358;precise float v1391 = v1359;
    if (v1257>1.0 || v1258>1.0) {
        if (v1257==0.0 || v1258==0.0) {return qcm_f586m_fail_plan(qcm_F586M_DOMAIN);}
        precise float v1373 = v981;
        if (v981<0.0) {
    precise float v1366 = v1291 * v1270;
    if (!qcm_f586m_finite(v1366)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1367 = v1366 + v1275;
    if (!qcm_f586m_finite(v1367)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1368 = frac(v1367);
    if (!qcm_f586m_finite(v1368)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1369 = v1257 * v1258;
    if (!qcm_f586m_finite(v1369)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1370 = v1369 * v1368;
    if (!qcm_f586m_finite(v1370)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1371 = floor(v1370);
    if (!qcm_f586m_finite(v1371)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
            v1373=v1371;
        }
    precise float v1374 = v1373 / v1257;
    if (!qcm_f586m_finite(v1374)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1375 = asfloat(0x80000000u) - v1374;
    if (!qcm_f586m_finite(v1375)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
        bool v1376 = v1374>=v1375;
    precise float v1377 = abs(v1374);
    if (!qcm_f586m_finite(v1377)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1378 = frac(v1377);
    if (!qcm_f586m_finite(v1378)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1379 = asfloat(0x80000000u) - v1378;
    if (!qcm_f586m_finite(v1379)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
        precise float v1380 = select(v1376, v1378, v1379);
    precise float v1381 = v1380 * v1257;
    if (!qcm_f586m_finite(v1381)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1382 = floor(v1374);
    if (!qcm_f586m_finite(v1382)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1383 = frac(v1358);
    if (!qcm_f586m_finite(v1383)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1384 = frac(v1359);
    if (!qcm_f586m_finite(v1384)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1385 = v1383 + v1381;
    if (!qcm_f586m_finite(v1385)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1386 = v1384 + v1382;
    if (!qcm_f586m_finite(v1386)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1387 = v1385 / v1257;
    if (!qcm_f586m_finite(v1387)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
    precise float v1388 = v1386 / v1258;
    if (!qcm_f586m_finite(v1388)) { return qcm_f586m_fail_plan(qcm_F586M_NONFINITE); }
        v1390=v1387;v1391=v1388;
    }
    qcm_F586MPlan r = (qcm_F586MPlan)0;r.layer=raw.layer;r.flags=raw.words[0].x;r.execution=execution;
    r.uv=float2(v1390, v1391);r.gate_uv=s.texcoords0.value;
    r.emission_coefficient=float3(v931, v932, v933);r.tint=float3(v955, v956, v957);r.frame=v981;r.computed=1u;return r;
}

// Pure plan caller. Raw count gate is independent of the captured file-layer count.
// Resource acquisition follows this plan, with all original implicit sampling and
// derivatives prepared coherently before ANY varying material return/discard.
qcm_F586MPlanSet qcm_f586m_prepare(qcm_F586MRaw raws[3], qcm_F586MInstance instances[3], qcm_F586MRuntime runtime, qcm_F586MWord count) {
    qcm_F586MPlanSet r = (qcm_F586MPlanSet)0;r.issues=qcm_f586m_gate(count.gate);
    if (count.value<1u||count.value>3u) {r.issues|=qcm_F586M_UNSUPPORTED;}
    if (r.issues!=0u) {return r;}
    {
        uint k = 0u;
        if (raws[k].layer!=k||raws[k].record_layers!=count.value) {r.issues|=qcm_F586M_QUALIFICATION;}
        r.plans[k]=qcm_f586m_plan(raws[k],instances[k],runtime);
        r.issues|=r.plans[k].issues;
        if (r.plans[k].computed!=1u) {r.issues|=qcm_F586M_QUALIFICATION;}
        }
    if (count.value>1u) {
        uint k = 1u;
        if (raws[k].layer!=k||raws[k].record_layers!=count.value) {r.issues|=qcm_F586M_QUALIFICATION;}
        r.plans[k]=qcm_f586m_plan(raws[k],instances[k],runtime);
        r.issues|=r.plans[k].issues;
        if (r.plans[k].computed!=1u) {r.issues|=qcm_F586M_QUALIFICATION;}
        }
    if (count.value>2u) {
        uint k = 2u;
        if (raws[k].layer!=k||raws[k].record_layers!=count.value) {r.issues|=qcm_F586M_QUALIFICATION;}
        r.plans[k]=qcm_f586m_plan(raws[k],instances[k],runtime);
        r.issues|=r.plans[k].issues;
        if (r.plans[k].computed!=1u) {r.issues|=qcm_F586M_QUALIFICATION;}
        }
    if (r.issues==0u) {r.computed=1u;}
    return r;
}

// Qualification is not a texture value. Caller supplies the actual own resource,
// descriptor/view/bytes, s9/s11 SamplerState and same UV/quad association independently.
uint qcm_f586m_sample_issues(qcm_F586MSample s, uint resource_id, uint offset, uint layer, uint sampler_register, float2 uv, uint lanes) {
    uint i = qcm_f586m_gate(s.gate)|qcm_f586m_gate(s.asset_gate)|qcm_f586m_gate(s.sampler_gate)|qcm_f586m_gate(s.quad_gate);
    if (s.asset_gate.origin!=2u) {i|=qcm_F586M_QUALIFICATION;}
    if (s.resource_id!=resource_id||s.offset!=offset||s.layer!=layer||s.sampler_register!=sampler_register||any(s.uv!=uv)) {i|=qcm_F586M_QUALIFICATION;}
    if (((lanes&1u)!=0u&&!qcm_f586m_finite(s.value.x))||((lanes&2u)!=0u&&!qcm_f586m_finite(s.value.y))||((lanes&4u)!=0u&&!qcm_f586m_finite(s.value.z))||((lanes&8u)!=0u&&!qcm_f586m_finite(s.value.w))) {i|=qcm_F586M_NONFINITE;}
    return i;
}
// Pre-Log material local: this computed flag is ONLY the finite prefix result.
// It must pass qcm_f586m_finish_local before ANY fold or material output consumes it.
qcm_F586MLocal qcm_f586m_local(qcm_F586MRaw raw, qcm_F586MPlan plan, qcm_F586MLayerSamples samples, uint raw_r8_y) {
    uint issues = qcm_f586m_raw_issues(raw)|plan.issues;
    if (plan.computed!=1u||plan.layer!=raw.layer||plan.flags!=raw.words[0].x||plan.execution!=raw.words[0].y) {issues|=qcm_F586M_QUALIFICATION;}
    // All selected original records have prefix C8.y bit22 clear.
    if ((raw_r8_y&4194304u)!=0u) {issues|=qcm_F586M_UNSUPPORTED;}
    uint flags = raw.words[0].x;uint k = raw.layer;
    if ((flags&128u)!=0u) {issues|=qcm_f586m_sample_issues(samples.colour,71u+16u*k,300u+204u*k,k,9u,plan.uv,15u);}
    if ((flags&256u)!=0u) {issues|=qcm_f586m_sample_issues(samples.normal,72u+16u*k,304u+204u*k,k,9u,plan.uv,15u);}
    uint side_lanes = 8u;
    if ((flags&65536u)!=0u) {side_lanes|=7u;}
    if ((flags&507904u)!=0u) {issues|=qcm_f586m_sample_issues(samples.side,78u+16u*k,328u+204u*k,k,11u,plan.uv,side_lanes);}
    if (issues!=0u) {return qcm_f586m_fail_local(issues);}
    uint v1538 = raw.words[1].x;uint v1546 = raw.words[3].y;uint v1561 = raw.words[3].x;uint v1577 = raw.words[3].z;uint v1583 = raw.words[3].w;uint v1588 = raw.words[1].z;
    precise float v1549 = float(v1546&255u)*asfloat(0x3b808081u);precise float v1553 = float((v1546>>8u)&255u)*asfloat(0x3b808081u);precise float v1557 = float((v1546>>16u)&255u)*asfloat(0x3b808081u);precise float v1559 = float(v1546>>24u);
    precise float v1564 = float(v1561&255u)*asfloat(0x3b808081u);precise float v1568 = float((v1561>>8u)&255u)*asfloat(0x3b808081u);precise float v1572 = float((v1561>>16u)&255u)*asfloat(0x3b808081u);precise float v1574 = float(v1561>>24u);
    { uint half_issue = qcm_f586m_half_issues(v1577&65535u); if (half_issue!=0u) { return qcm_f586m_fail_local(half_issue); } }
    precise float v1579 = qcm_f586m_half(v1577&65535u);    { uint half_issue = qcm_f586m_half_issues(v1577>>16u); if (half_issue!=0u) { return qcm_f586m_fail_local(half_issue); } }
precise float v1581 = qcm_f586m_half(v1577>>16u);    { uint half_issue = qcm_f586m_half_issues(v1583&65535u); if (half_issue!=0u) { return qcm_f586m_fail_local(half_issue); } }
precise float v1585 = qcm_f586m_half(v1583&65535u);
    precise float v1590 = float(v1588&255u);precise float v1593 = float((v1588>>8u)&255u);
    uint v1600 = raw.words[2].z;    { uint half_issue = qcm_f586m_half_issues((v1600>>22u)<<5u); if (half_issue!=0u) { return qcm_f586m_fail_local(half_issue); } }
precise float v1603 = qcm_f586m_half((v1600>>22u)<<5u);
    uint v1608 = raw.words[1].y;uint v1613 = raw.words[4].x;
    { uint half_issue = qcm_f586m_half_issues(v1613>>16u); if (half_issue!=0u) { return qcm_f586m_fail_local(half_issue); } }
    precise float v1615 = qcm_f586m_half(v1613>>16u);    { uint half_issue = qcm_f586m_half_issues(raw.words[4].y&65535u); if (half_issue!=0u) { return qcm_f586m_fail_local(half_issue); } }
precise float v1619 = qcm_f586m_half(raw.words[4].y&65535u);    { uint half_issue = qcm_f586m_half_issues(v1613&65535u); if (half_issue!=0u) { return qcm_f586m_fail_local(half_issue); } }
precise float v1621 = qcm_f586m_half(v1613&65535u);
    precise float v1640 = float((v1588>>16u)&255u);    { uint half_issue = qcm_f586m_half_issues((v1600<<4u)&32752u); if (half_issue!=0u) { return qcm_f586m_fail_local(half_issue); } }
precise float v1643 = qcm_f586m_half((v1600<<4u)&32752u);precise float v1646 = float(v1588>>24u)*asfloat(0x3b808081u);
    { uint half_issue = qcm_f586m_half_issues((raw.words[1].w>>22u)<<5u); if (half_issue!=0u) { return qcm_f586m_fail_local(half_issue); } }
    precise float v1652 = qcm_f586m_half((raw.words[1].w>>22u)<<5u);    { uint half_issue = qcm_f586m_half_issues(raw.words[2].w&65535u); if (half_issue!=0u) { return qcm_f586m_fail_local(half_issue); } }
precise float v1657 = qcm_f586m_half(raw.words[2].w&65535u);    { uint half_issue = qcm_f586m_half_issues(raw.words[2].w>>16u); if (half_issue!=0u) { return qcm_f586m_fail_local(half_issue); } }
precise float v1659 = qcm_f586m_half(raw.words[2].w>>16u);    { uint half_issue = qcm_f586m_half_issues(raw.words[5].w&65535u); if (half_issue!=0u) { return qcm_f586m_fail_local(half_issue); } }
precise float v1664 = qcm_f586m_half(raw.words[5].w&65535u);
    precise float v1670 = float(raw.words[2].x>>24u)*asfloat(0x3b808081u);    { uint half_issue = qcm_f586m_packed_issues(raw.words[8].y); if (half_issue!=0u) { return qcm_f586m_fail_local(half_issue); } }
precise float3 p = qcm_f586m_packed(raw.words[8].y);precise float v1676 = p.x;precise float v1679 = p.y;precise float v1682 = p.z;
    if (!qcm_f586m_finite3(float3(v1579, v1581, v1585))||!qcm_f586m_finite4(float4(v1603, v1615, v1619, v1621))||!qcm_f586m_finite4(float4(v1643, v1652, v1657, v1659))||!qcm_f586m_finite(v1664)||!qcm_f586m_finite3(p)) {return qcm_f586m_fail_local(qcm_F586M_NONFINITE);}
    // Actual FLAGS12/29/31 clear: tint-mask phi1, ordinary tint² branch.
    precise float v1818 = 1.0;precise float v955 = plan.tint.x;precise float v956 = plan.tint.y;precise float v957 = plan.tint.z;
    precise float v1939 = 1.0;precise float v1940 = 1.0;precise float v1941 = 1.0;precise float v1942 = asfloat(0x3d11e05fu);
    if ((flags&128u)!=0u) {
        precise float v1810 = samples.colour.value.x;precise float v1811 = samples.colour.value.y;precise float v1812 = samples.colour.value.z;precise float v1813 = samples.colour.value.w;
        precise float v1821 = float(v1538&255u);precise float v1824 = float((v1538>>8u)&255u);
    precise float v1825 = v1813 * v1821;
    if (!qcm_f586m_finite(v1825)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1826 = v1825 + v1824;
    if (!qcm_f586m_finite(v1826)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1827 = v1826 * asfloat(0x3b808080u);
    if (!qcm_f586m_finite(v1827)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1923 = v955 * v955;
    if (!qcm_f586m_finite(v1923)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1924 = v956 * v956;
    if (!qcm_f586m_finite(v1924)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1925 = v957 * v957;
    if (!qcm_f586m_finite(v1925)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1926 = v1923 + -1.000000e+00;
    if (!qcm_f586m_finite(v1926)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1927 = v1924 + -1.000000e+00;
    if (!qcm_f586m_finite(v1927)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1928 = v1925 + -1.000000e+00;
    if (!qcm_f586m_finite(v1928)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1929 = v1818 * v1926;
    if (!qcm_f586m_finite(v1929)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1930 = v1818 * v1927;
    if (!qcm_f586m_finite(v1930)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1931 = v1818 * v1928;
    if (!qcm_f586m_finite(v1931)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1932 = v1929 + 1.000000e+00;
    if (!qcm_f586m_finite(v1932)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1933 = v1930 + 1.000000e+00;
    if (!qcm_f586m_finite(v1933)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1934 = v1931 + 1.000000e+00;
    if (!qcm_f586m_finite(v1934)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1935 = v1932 * v1810;
    if (!qcm_f586m_finite(v1935)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1936 = v1933 * v1811;
    if (!qcm_f586m_finite(v1936)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1937 = v1934 * v1812;
    if (!qcm_f586m_finite(v1937)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
        v1939=v1935;v1940=v1936;v1941=v1937;v1942=v1827;
    }
    precise float v1943 = dot(float3(v1939, v1940, v1941),float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    if (!qcm_f586m_finite(v1943)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1944 = v1943 * v1593;
    if (!qcm_f586m_finite(v1944)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1945 = v1944 + v1590;
    if (!qcm_f586m_finite(v1945)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1946 = v1945 * asfloat(0x3b808081u);
    if (!qcm_f586m_finite(v1946)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1947 = clamp(v1946,0.0,1.0);
    if (!qcm_f586m_finite(v1947)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    // Every selected FLAGS9 is clear. Coefficient t8 math already executed in plan.
    precise float v1973 = 0.0;precise float v1974 = 0.0;precise float v1975 = 0.0;
    precise float v2029 = asfloat(0x3eb33333u);precise float v2030 = 0.0;precise float v2031 = 0.0;precise float v2032 = 1.0;
    if ((flags&256u)!=0u) {
        precise float v1978 = samples.normal.value.x;precise float v1979 = samples.normal.value.y;precise float v1980 = samples.normal.value.z;precise float v1981 = samples.normal.value.w;
        precise float v1983 = float(v1608&255u);precise float v1986 = float((v1608>>8u)&255u);precise float v1989 = float((v1608>>16u)&255u);
    precise float v1990 = v1989 * asfloat(0x3b808080u);
    if (!qcm_f586m_finite(v1990)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1991 = v1978 * v1983;
    if (!qcm_f586m_finite(v1991)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1992 = v1991 + v1986;
    if (!qcm_f586m_finite(v1992)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1993 = v1992 * asfloat(0x3b808080u);
    if (!qcm_f586m_finite(v1993)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1994 = v1979 + -5.000000e-01;
    if (!qcm_f586m_finite(v1994)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1995 = v1981 + -5.000000e-01;
    if (!qcm_f586m_finite(v1995)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1996 = v1994 * v1990;
    if (!qcm_f586m_finite(v1996)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1997 = v1995 * v1990;
    if (!qcm_f586m_finite(v1997)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1998 = v1996 + 5.000000e-01;
    if (!qcm_f586m_finite(v1998)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v1999 = v1997 + 5.000000e-01;
    if (!qcm_f586m_finite(v1999)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2000 = v1998 * 2.000000e+00;
    if (!qcm_f586m_finite(v2000)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2001 = v2000 + -1.000000e+00;
    if (!qcm_f586m_finite(v2001)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2002 = v1999 * 2.000000e+00;
    if (!qcm_f586m_finite(v2002)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2003 = v2002 + -1.000000e+00;
    if (!qcm_f586m_finite(v2003)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2004 = v2001 + v2003;
    if (!qcm_f586m_finite(v2004)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2005 = v2004 * 5.000000e-01;
    if (!qcm_f586m_finite(v2005)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2006 = v2001 - v2003;
    if (!qcm_f586m_finite(v2006)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2007 = v2006 * 5.000000e-01;
    if (!qcm_f586m_finite(v2007)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2008 = abs(v2005);
    if (!qcm_f586m_finite(v2008)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2009 = 1.000000e+00 - v2008;
    if (!qcm_f586m_finite(v2009)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2010 = abs(v2007);
    if (!qcm_f586m_finite(v2010)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2011 = v2009 - v2010;
    if (!qcm_f586m_finite(v2011)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2012 = dot(float3(v2005, v2007, v2011),float3(v2005, v2007, v2011));
    if (!qcm_f586m_finite(v2012)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
        if (v2012<=0.0) {return qcm_f586m_fail_local(qcm_F586M_DOMAIN);}
    precise float v2013 = rsqrt(v2012);
    if (!qcm_f586m_finite(v2013)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2014 = v2005 * v2013;
    if (!qcm_f586m_finite(v2014)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2015 = v2007 * v2013;
    if (!qcm_f586m_finite(v2015)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
        // Actual FLAGS30/21 clear, preserving G phi and normal identity matrix.
        precise float v2025 = v1993;precise float v1180 = 1.0;precise float v1181 = 0.0;precise float v1182 = 0.0;precise float v1183 = 1.0;
    precise float v2026 = dot(float2(v2014, v2015),float2(v1180, v1181));
    if (!qcm_f586m_finite(v2026)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2027 = dot(float2(v2014, v2015),float2(v1182, v1183));
    if (!qcm_f586m_finite(v2027)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
        v2029=v2025;v2030=v2026;v2031=v2027;v2032=v1980;
    }
    precise float v2098 = asfloat(0x3b808081u);precise float v2099 = 0.0;precise float v2100 = 0.0;precise float v2101 = 0.0;precise float v2102 = 0.0;precise float v2103 = 0.0;precise float v2104 = 0.0;precise float v2105 = 0.0;precise float v2106 = 0.0;precise float v2107 = 0.0;precise float v2108 = 0.0;
    if ((flags&507904u)!=0u) {
        precise float v2037 = samples.side.value.x;precise float v2038 = samples.side.value.y;precise float v2039 = samples.side.value.z;precise float v2040 = samples.side.value.w;
        precise float v2041 = select((flags&16777216u)!=0u, 1.0, v2037);precise float v2042 = select((flags&16777216u)!=0u, 1.0, v2039);
        if ((flags&65536u)!=0u) {
            precise float v2044 = select((flags&16777216u)!=0u, v2039, v2038);precise float v2045 = select((flags&16777216u)!=0u, v2037, v2038);
    precise float v2046 = v1640 * asfloat(0x3c008081u);
    if (!qcm_f586m_finite(v2046)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2047 = v2045 * v2046;
    if (!qcm_f586m_finite(v2047)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2048 = v2038 * v2046;
    if (!qcm_f586m_finite(v2048)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2049 = v2044 * v2046;
    if (!qcm_f586m_finite(v2049)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
            v2100=v2047;v2101=v2048;v2102=v2049;
        }
        if ((flags&16384u)!=0u) {
    precise float v2055 = v2040 * v1643;
    if (!qcm_f586m_finite(v2055)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2056 = max(v2055,asfloat(0x3b808081u));
    if (!qcm_f586m_finite(v2056)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
            v2098=v2056;
        }
        if ((flags&131072u)!=0u) {
    precise float v2060 = v1646 * v2041;
    if (!qcm_f586m_finite(v2060)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2061 = v2042 * v1664;
    if (!qcm_f586m_finite(v2061)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
            precise float v2062 = select((raw.words[0].y&2097152u)!=0u, v2061, v1664);v2103=v2062;v2107=v2060;
        }
    precise float v2066 = v2042 * v1652;
    if (!qcm_f586m_finite(v2066)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
        precise float v2067 = select((flags&262144u)!=0u, v2066, 0.0);v2108=v2067;
        if ((flags&32768u)!=0u) {
            bool v2069 = v2042>0.0;
    precise float v2070 = v2042 * v1657;
    if (!qcm_f586m_finite(v2070)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2071 = v2070 + v1659;
    if (!qcm_f586m_finite(v2071)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
            precise float v2072 = select(v2069, v2071, 0.0);v2099=v2072;
        }
        precise float v2085 = 1.0;precise float v2086 = 1.0;precise float v2087 = 1.0;
        if (v1943>asfloat(0x33ff8cf1u)) {
    precise float v2077 = 1.000000e+00 / v1943;
    if (!qcm_f586m_finite(v2077)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2078 = v2077 * v1939;
    if (!qcm_f586m_finite(v2078)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2079 = v2077 * v1940;
    if (!qcm_f586m_finite(v2079)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2080 = v2077 * v1941;
    if (!qcm_f586m_finite(v2080)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2081 = clamp(v2078,0.0,1.0);
    if (!qcm_f586m_finite(v2081)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2082 = clamp(v2079,0.0,1.0);
    if (!qcm_f586m_finite(v2082)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2083 = clamp(v2080,0.0,1.0);
    if (!qcm_f586m_finite(v2083)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
            v2085=v2081;v2086=v2082;v2087=v2083;
        }
    precise float v2088 = v2085 - v1676;
    if (!qcm_f586m_finite(v2088)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2089 = v2086 - v1679;
    if (!qcm_f586m_finite(v2089)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2090 = v2087 - v1682;
    if (!qcm_f586m_finite(v2090)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2091 = v2088 * v1670;
    if (!qcm_f586m_finite(v2091)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2092 = v2089 * v1670;
    if (!qcm_f586m_finite(v2092)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2093 = v2090 * v1670;
    if (!qcm_f586m_finite(v2093)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2094 = v2091 + v1676;
    if (!qcm_f586m_finite(v2094)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2095 = v2092 + v1679;
    if (!qcm_f586m_finite(v2095)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    precise float v2096 = v2093 + v1682;
    if (!qcm_f586m_finite(v2096)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
        v2104=v2094;v2105=v2095;v2106=v2096;
    }
    // F2809..15: FLAGS13-clear colour phi0; C8.y22-clear factor1.
    { uint half_issue = qcm_f586m_half_issues((raw.words[2].z>>7u)&32752u); if (half_issue!=0u) { return qcm_f586m_fail_local(half_issue); } }
    precise float v2174 = qcm_f586m_half((raw.words[2].z>>7u)&32752u);precise float v2169 = 1.0;
    if (!qcm_f586m_finite(v2174)) {return qcm_f586m_fail_local(qcm_F586M_NONFINITE);}
    precise float v2175 = v2169 * v2174;
    if (!qcm_f586m_finite(v2175)) { return qcm_f586m_fail_local(qcm_F586M_NONFINITE); }
    qcm_F586MLocal r = (qcm_F586MLocal)0;r.computed=1u;r.colour=float3(v1939, v1940, v1941);r.emission=float3(v1973, v1974, v1975);r.normal_xy=float2(v2030, v2031);r.s=v1942;r.g=v2029;r.o=v2032;r.slot710=v1947;
    r.mfp=float3(v2100, v2101, v2102);r.h_rgb=float3(v2104, v2105, v2106);r.thickness=v2098;r.film=v2099;r.h_amount=v2103;r.h_material=v2107;r.extra=v2108;r.transmission_exponent=v2175;return r;
}
// Approved strict source/spec interpretation of F2807..2832 / SSA2162..2187.
// Integer tags carry extended-real categories; WGSL never manufactures Inf/NaN.
// Original fmul fast/native/GPU equivalence remains unverified.
static const uint qcm_F586M_NEGATIVE_INFINITY =1u;

qcm_F586MExtended qcm_F586MExtended_make(uint issues, uint computed, uint category) { qcm_F586MExtended result_struct = {issues, computed, category}; return result_struct; }

qcm_F586MExtended qcm_f586m_log_positive_zero() {
    return qcm_F586MExtended_make(0u,1u,qcm_F586M_NEGATIVE_INFINITY);
}
qcm_F586MExtended qcm_f586m_positive_times_log(float coefficient, qcm_F586MExtended logarithm) {
    qcm_F586MExtended r = logarithm;
    if (logarithm.issues!=0u||logarithm.computed!=1u||logarithm.category!=qcm_F586M_NEGATIVE_INFINITY) {
        r.issues|=qcm_F586M_QUALIFICATION;r.computed=0u;return r;
    }
    if (!qcm_f586m_finite(coefficient)) {r.issues=qcm_F586M_NONFINITE;r.computed=0u;return r;}
    if (coefficient<=0.0) {r.issues=qcm_F586M_DOMAIN;r.computed=0u;return r;}
    return r;
}
qcm_F586MExtended qcm_f586m_log_times_positive(qcm_F586MExtended logarithm, float coefficient) {
    // The B multiplication preserves original operand order in this API.
    // Category/sign multiplication agrees for these strict defined operands.
    return qcm_f586m_positive_times_log(coefficient,logarithm);
}
qcm_F586MExtendedValue qcm_f586m_exp_extended(qcm_F586MExtended exponent) {
    qcm_F586MExtendedValue r = (qcm_F586MExtendedValue)0;r.issues=exponent.issues;
    if (exponent.computed!=1u||exponent.category!=qcm_F586M_NEGATIVE_INFINITY) {
        r.issues|=qcm_F586M_QUALIFICATION;return r;
    }
    if (r.issues!=0u) {return r;}
    // DXIL strict Exp2(-infinity) is positive zero; this is the tag consumer.
    r.value=0.0;r.computed=1u;return r;
}
qcm_F586MTransmissionResult qcm_f586m_transmission_strict(qcm_F586MRaw raw, qcm_F586MLocal local, qcm_F586MWord raw_r8_y) {
    qcm_F586MTransmissionResult r = (qcm_F586MTransmissionResult)0;
    r.issues=local.issues|qcm_f586m_raw_issues(raw)|qcm_f586m_gate(raw_r8_y.gate);
    if (raw_r8_y.gate.origin!=2u||local.computed!=1u) {r.issues|=qcm_F586M_QUALIFICATION;}
    // Both selected original phi branches are proven from actual own raw words.
    if ((raw.words[0].x&8192u)!=0u||(raw_r8_y.value&4194304u)!=0u) {r.issues|=qcm_F586M_UNSUPPORTED;}
    uint half2173 = (raw.words[2].z>>7u)&32752u;
    uint exponent = half2173&31744u;
    if (exponent==31744u) {r.issues|=qcm_F586M_NONFINITE;}
    else if (exponent==0u) {r.issues|=qcm_F586M_DOMAIN;}
    // The original half2174 and product2175 already executed in local, once.
    // This endpoint is that source result, not an editable completed coefficient.
    if (!qcm_f586m_finite(local.transmission_exponent)) {r.issues|=qcm_F586M_NONFINITE;}
    else if (local.transmission_exponent<=0.0) {r.issues|=qcm_F586M_DOMAIN;}
    if (r.issues!=0u) {return r;}
    qcm_F586MExtended log2176 = qcm_f586m_log_positive_zero();
    qcm_F586MExtended log2177 = qcm_f586m_log_positive_zero();
    qcm_F586MExtended log2178 = qcm_f586m_log_positive_zero();
    qcm_F586MExtended product2179 = qcm_f586m_positive_times_log(local.transmission_exponent,log2176);
    qcm_F586MExtended product2180 = qcm_f586m_positive_times_log(local.transmission_exponent,log2177);
    qcm_F586MExtended product2181 = qcm_f586m_log_times_positive(log2178,local.transmission_exponent);
    qcm_F586MExtendedValue exp2182 = qcm_f586m_exp_extended(product2179);
    qcm_F586MExtendedValue exp2183 = qcm_f586m_exp_extended(product2180);
    qcm_F586MExtendedValue exp2184 = qcm_f586m_exp_extended(product2181);
    r.issues=product2179.issues|product2180.issues|product2181.issues|exp2182.issues|exp2183.issues|exp2184.issues;
    if (exp2182.computed!=1u||exp2183.computed!=1u||exp2184.computed!=1u) {r.issues|=qcm_F586M_QUALIFICATION;}
    if (r.issues!=0u) {return r;}
    r.value=float3(max(exp2182.value,0.0), max(exp2183.value,0.0), max(exp2184.value,0.0));
    r.computed=1u;return r;
}
qcm_F586MResult qcm_f586m_finish_local(qcm_F586MRaw raw, qcm_F586MLocal local, qcm_F586MWord raw_r8_y) {
    qcm_F586MTransmissionResult transmission = qcm_f586m_transmission_strict(raw,local,raw_r8_y);
    if (transmission.issues!=0u||transmission.computed!=1u) {return qcm_f586m_fail_result(transmission.issues|select(transmission.computed!=1u, qcm_F586M_QUALIFICATION, 0u));}
    // Full selected first-layer values at latch2526..2556. These assignments are
    // consumable only after the strict source/spec transmission producer succeeds.
    qcm_F586MResult r = (qcm_F586MResult)0;
    r.carry.normal_xy=local.normal_xy;r.carry.colour=local.colour;r.carry.emission=local.emission;
    r.carry.mfp=local.mfp;r.carry.h_rgb=local.h_rgb;r.carry.transmission=transmission.value;
    r.carry.s=local.s;r.carry.slot701=1.0;r.carry.g=local.g;r.carry.o=local.o;
    r.carry.thickness=local.thickness;r.carry.film=local.film;r.carry.h_amount=local.h_amount;r.carry.h_material=local.h_material;
    r.carry.execution17=select((raw.words[0].y&131072u)!=0u, 1.0, 0.0);r.carry.extra=local.extra;r.carry.slot710=local.slot710;r.carry.slot711=0.0;r.carry.slot712=0.0;r.computed=1u;return r;
}

// Full31 latch, not generic six-field blending. This pure internal fold is reached
// only after finish_local success; original fast/native behaviour is not asserted.
qcm_F586MResult qcm_f586m_fold(qcm_F586MCarry previous, qcm_F586MCarry current, qcm_F586MRaw raw, float weight, qcm_F586MScalar scene30_y) {
    uint i = qcm_f586m_raw_issues(raw);
    if (!qcm_f586m_finite(weight)) {i|=qcm_F586M_NONFINITE;}
    if (i!=0u) {return qcm_f586m_fail_result(i);}
    qcm_F586MResult r = (qcm_F586MResult)0;r.carry=previous;
    if (raw.layer==0u) {r.carry=current;r.carry.prior713=previous.prior713;r.computed=1u;return r;}
    uint flags = raw.words[0].x;
    precise float v1529 = weight;
    precise float v1939 = current.colour.x;precise float v1940 = current.colour.y;precise float v1941 = current.colour.z;precise float v1942 = current.s;precise float v1947 = current.slot710;
    precise float v1973 = current.emission.x;precise float v1974 = current.emission.y;precise float v1975 = current.emission.z;
    precise float v2030 = current.normal_xy.x;precise float v2031 = current.normal_xy.y;precise float v2029 = current.g;precise float v2032 = current.o;
    precise float v2098 = current.thickness;precise float v2099 = current.film;precise float v2100 = current.mfp.x;precise float v2101 = current.mfp.y;precise float v2102 = current.mfp.z;
    precise float v2103 = current.h_amount;precise float v2104 = current.h_rgb.x;precise float v2105 = current.h_rgb.y;precise float v2106 = current.h_rgb.z;precise float v2107 = current.h_material;precise float v2108 = current.extra;
    precise float v2185 = current.transmission.x;precise float v2186 = current.transmission.y;precise float v2187 = current.transmission.z;precise float v2192 = current.execution17;
    precise float v683 = previous.normal_xy.x;precise float v684 = previous.normal_xy.y;precise float v685 = previous.colour.x;precise float v686 = previous.colour.y;precise float v687 = previous.colour.z;
    precise float v688 = previous.emission.x;precise float v689 = previous.emission.y;precise float v690 = previous.emission.z;precise float v691 = previous.mfp.x;precise float v692 = previous.mfp.y;precise float v693 = previous.mfp.z;
    precise float v694 = previous.h_rgb.x;precise float v695 = previous.h_rgb.y;precise float v696 = previous.h_rgb.z;precise float v697 = previous.transmission.x;precise float v698 = previous.transmission.y;precise float v699 = previous.transmission.z;
    precise float v700 = previous.s;precise float v702 = previous.g;precise float v703 = previous.o;precise float v704 = previous.thickness;precise float v705 = previous.film;precise float v706 = previous.h_amount;precise float v707 = previous.h_material;precise float v708 = previous.execution17;precise float v709 = previous.extra;precise float v710 = previous.slot710;precise float v711 = previous.slot711;precise float v712 = previous.slot712;
    precise float v2231 = select((flags&128u)!=0u, weight, 0.0);precise float v2232 = select((flags&512u)!=0u, weight, 0.0);
    uint color_mode = flags&3u;uint aux_mode = (flags>>2u)&3u;
    if (color_mode==0u) {
    precise float v2235 = v1939 - v685;
    if (!qcm_f586m_finite(v2235)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2236 = v1940 - v686;
    if (!qcm_f586m_finite(v2236)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2237 = v1941 - v687;
    if (!qcm_f586m_finite(v2237)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2238 = v2231 * v2235;
    if (!qcm_f586m_finite(v2238)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2239 = v2231 * v2236;
    if (!qcm_f586m_finite(v2239)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2240 = v2231 * v2237;
    if (!qcm_f586m_finite(v2240)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2241 = v2238 + v685;
    if (!qcm_f586m_finite(v2241)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2242 = v2239 + v686;
    if (!qcm_f586m_finite(v2242)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2243 = v2240 + v687;
    if (!qcm_f586m_finite(v2243)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2244 = v1942 - v700;
    if (!qcm_f586m_finite(v2244)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2245 = v2231 * v2244;
    if (!qcm_f586m_finite(v2245)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2246 = v2245 + v700;
    if (!qcm_f586m_finite(v2246)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2247 = v1973 - v688;
    if (!qcm_f586m_finite(v2247)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2248 = v1974 - v689;
    if (!qcm_f586m_finite(v2248)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2249 = v1975 - v690;
    if (!qcm_f586m_finite(v2249)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2250 = v2232 * v2247;
    if (!qcm_f586m_finite(v2250)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2251 = v2232 * v2248;
    if (!qcm_f586m_finite(v2251)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2252 = v2232 * v2249;
    if (!qcm_f586m_finite(v2252)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2253 = v2250 + v688;
    if (!qcm_f586m_finite(v2253)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2254 = v2251 + v689;
    if (!qcm_f586m_finite(v2254)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2255 = v2252 + v690;
    if (!qcm_f586m_finite(v2255)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2256 = v1947 - v710;
    if (!qcm_f586m_finite(v2256)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2257 = v2231 * v2256;
    if (!qcm_f586m_finite(v2257)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2258 = v2257 + v710;
    if (!qcm_f586m_finite(v2258)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2259 = v1529 * v711;
    if (!qcm_f586m_finite(v2259)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2260 = v711 - v2259;
    if (!qcm_f586m_finite(v2260)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2261 = v1529 * v712;
    if (!qcm_f586m_finite(v2261)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2262 = v712 - v2261;
    if (!qcm_f586m_finite(v2262)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2263 = v2192 - v708;
    if (!qcm_f586m_finite(v2263)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2264 = v2231 * v2263;
    if (!qcm_f586m_finite(v2264)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2265 = v2264 + v708;
    if (!qcm_f586m_finite(v2265)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
        r.carry.colour=float3(v2241, v2242, v2243);r.carry.emission=float3(v2253, v2254, v2255);r.carry.s=v2246;r.carry.slot710=v2258;r.carry.slot711=v2260;r.carry.slot712=v2262;r.carry.execution17=v2265;
    } else if (color_mode==1u) {
        i|=qcm_f586m_gate(scene30_y.gate);
        if (!qcm_f586m_finite(scene30_y.value)) {i|=qcm_F586M_NONFINITE;}
        if (i!=0u) {return qcm_f586m_fail_result(i);}
        precise float v2282 = scene30_y.value;
    precise float v2269 = v1939 + -1.000000e+00;
    if (!qcm_f586m_finite(v2269)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2270 = v1940 + -1.000000e+00;
    if (!qcm_f586m_finite(v2270)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2271 = v1941 + -1.000000e+00;
    if (!qcm_f586m_finite(v2271)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2272 = v2231 * v2269;
    if (!qcm_f586m_finite(v2272)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2273 = v2231 * v2270;
    if (!qcm_f586m_finite(v2273)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2274 = v2231 * v2271;
    if (!qcm_f586m_finite(v2274)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2275 = v2272 + 1.000000e+00;
    if (!qcm_f586m_finite(v2275)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2276 = v2273 + 1.000000e+00;
    if (!qcm_f586m_finite(v2276)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2277 = v2274 + 1.000000e+00;
    if (!qcm_f586m_finite(v2277)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2278 = v2275 * v685;
    if (!qcm_f586m_finite(v2278)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2279 = v2276 * v686;
    if (!qcm_f586m_finite(v2279)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2280 = v2277 * v687;
    if (!qcm_f586m_finite(v2280)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2283 = v2282 * v1973;
    if (!qcm_f586m_finite(v2283)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2284 = v2282 * v1974;
    if (!qcm_f586m_finite(v2284)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2285 = v2282 * v1975;
    if (!qcm_f586m_finite(v2285)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2286 = v2283 + -1.000000e+00;
    if (!qcm_f586m_finite(v2286)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2287 = v2284 + -1.000000e+00;
    if (!qcm_f586m_finite(v2287)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2288 = v2285 + -1.000000e+00;
    if (!qcm_f586m_finite(v2288)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2289 = v2286 * v2232;
    if (!qcm_f586m_finite(v2289)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2290 = v2287 * v2232;
    if (!qcm_f586m_finite(v2290)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2291 = v2288 * v2232;
    if (!qcm_f586m_finite(v2291)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2292 = v2289 + 1.000000e+00;
    if (!qcm_f586m_finite(v2292)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2293 = v2290 + 1.000000e+00;
    if (!qcm_f586m_finite(v2293)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2294 = v2291 + 1.000000e+00;
    if (!qcm_f586m_finite(v2294)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2295 = v2292 * v688;
    if (!qcm_f586m_finite(v2295)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2296 = v2293 * v689;
    if (!qcm_f586m_finite(v2296)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2297 = v2294 * v690;
    if (!qcm_f586m_finite(v2297)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
        r.carry.colour=float3(v2278, v2279, v2280);r.carry.emission=float3(v2295, v2296, v2297);
    } else {return qcm_f586m_fail_result(qcm_F586M_UNSUPPORTED);}
    // Actual layer2 aux3 retains all previous aux, but colour/E mode1 above still runs.
    if (aux_mode==3u) {r.computed=1u;return r;}
    if (aux_mode!=1u) {return qcm_f586m_fail_result(qcm_F586M_UNSUPPORTED);}
    precise float v2342 = select((flags&256u)!=0u&&(flags&33554432u)!=0u, weight, 0.0);
    precise float v2343 = select((flags&256u)!=0u&&(flags&67108864u)!=0u, weight, 0.0);
    precise float v2344 = select((flags&256u)!=0u&&(flags&134217728u)!=0u, weight, 0.0);
    precise float v2345 = select((flags&8192u)!=0u, weight, 0.0);precise float v2346 = select((flags&16384u)!=0u, weight, 0.0);precise float v2347 = select((flags&32768u)!=0u, weight, 0.0);
    precise float v2348 = select((flags&65536u)!=0u, weight, 0.0);precise float v2349 = select((flags&131072u)!=0u, weight, 0.0);precise float v2350 = select((flags&262144u)!=0u, weight, 0.0);
    precise float v2410 = v2342 * v2030;
    if (!qcm_f586m_finite(v2410)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2411 = v2342 * v2031;
    if (!qcm_f586m_finite(v2411)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2412 = v2410 + v683;
    if (!qcm_f586m_finite(v2412)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2413 = v2411 + v684;
    if (!qcm_f586m_finite(v2413)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2414 = min(v703,v2032);
    if (!qcm_f586m_finite(v2414)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2415 = v2414 - v703;
    if (!qcm_f586m_finite(v2415)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2416 = v2415 * v2343;
    if (!qcm_f586m_finite(v2416)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2417 = v2416 + v703;
    if (!qcm_f586m_finite(v2417)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2418 = v2029 + v702;
    if (!qcm_f586m_finite(v2418)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2419 = v2418 * asfloat(0x3f99bfd7u);
    if (!qcm_f586m_finite(v2419)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2420 = v702 * v702;
    if (!qcm_f586m_finite(v2420)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2421 = v2029 * v2029;
    if (!qcm_f586m_finite(v2421)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2422 = v2421 + v2420;
    if (!qcm_f586m_finite(v2422)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2423 = v2422 * asfloat(0x3f28a958u);
    if (!qcm_f586m_finite(v2423)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2424 = v2029 * v702;
    if (!qcm_f586m_finite(v2424)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2425 = v2424 * asfloat(0x3e60fc2fu);
    if (!qcm_f586m_finite(v2425)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2426 = asfloat(0xbf09b1b8u) - v2425;
    if (!qcm_f586m_finite(v2426)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2427 = v2426 + v2419;
    if (!qcm_f586m_finite(v2427)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2428 = v2427 - v2423;
    if (!qcm_f586m_finite(v2428)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2429 = v2418 * asfloat(0x3dd37868u);
    if (!qcm_f586m_finite(v2429)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2430 = v2422 * asfloat(0x3e821944u);
    if (!qcm_f586m_finite(v2430)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2431 = v2424 * asfloat(0x3f788840u);
    if (!qcm_f586m_finite(v2431)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2432 = 1.000000e+00 - v2431;
    if (!qcm_f586m_finite(v2432)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2433 = v2432 - v2429;
    if (!qcm_f586m_finite(v2433)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2434 = v2433 + v2430;
    if (!qcm_f586m_finite(v2434)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    // Source computes this rational fit even when v2344==0. No zero-weight bypass.
    if (v2434==0.0) {return qcm_f586m_fail_result(qcm_F586M_DOMAIN);}
    precise float v2435 = v2428 / v2434;
    if (!qcm_f586m_finite(v2435)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2436 = clamp(v2435,0.0,1.0);
    if (!qcm_f586m_finite(v2436)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2437 = v2436 - v702;
    if (!qcm_f586m_finite(v2437)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2438 = v2437 * v2344;
    if (!qcm_f586m_finite(v2438)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2439 = v2438 + v702;
    if (!qcm_f586m_finite(v2439)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2440 = v2185 * v697;
    if (!qcm_f586m_finite(v2440)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2441 = v2186 * v698;
    if (!qcm_f586m_finite(v2441)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2442 = v2187 * v699;
    if (!qcm_f586m_finite(v2442)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2443 = v2440 - v697;
    if (!qcm_f586m_finite(v2443)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2444 = v2441 - v698;
    if (!qcm_f586m_finite(v2444)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2445 = v2442 - v699;
    if (!qcm_f586m_finite(v2445)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2446 = v2345 * v2443;
    if (!qcm_f586m_finite(v2446)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2447 = v2345 * v2444;
    if (!qcm_f586m_finite(v2447)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2448 = v2345 * v2445;
    if (!qcm_f586m_finite(v2448)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2449 = v2446 + v697;
    if (!qcm_f586m_finite(v2449)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2450 = v2447 + v698;
    if (!qcm_f586m_finite(v2450)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2451 = v2448 + v699;
    if (!qcm_f586m_finite(v2451)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2452 = v2346 * v2098;
    if (!qcm_f586m_finite(v2452)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2453 = v2452 + v704;
    if (!qcm_f586m_finite(v2453)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2454 = v2347 * v2099;
    if (!qcm_f586m_finite(v2454)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2455 = v2454 + v705;
    if (!qcm_f586m_finite(v2455)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2456 = v2348 * v2100;
    if (!qcm_f586m_finite(v2456)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2457 = v2348 * v2101;
    if (!qcm_f586m_finite(v2457)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2458 = v2348 * v2102;
    if (!qcm_f586m_finite(v2458)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2459 = v2456 + v691;
    if (!qcm_f586m_finite(v2459)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2460 = v2457 + v692;
    if (!qcm_f586m_finite(v2460)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2461 = v2458 + v693;
    if (!qcm_f586m_finite(v2461)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2462 = v2103 - v706;
    if (!qcm_f586m_finite(v2462)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2463 = v2349 * v2462;
    if (!qcm_f586m_finite(v2463)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2464 = v2463 + v706;
    if (!qcm_f586m_finite(v2464)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2465 = v2349 * v2104;
    if (!qcm_f586m_finite(v2465)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2466 = v2349 * v2105;
    if (!qcm_f586m_finite(v2466)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2467 = v2349 * v2106;
    if (!qcm_f586m_finite(v2467)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2468 = v2465 + v694;
    if (!qcm_f586m_finite(v2468)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2469 = v2466 + v695;
    if (!qcm_f586m_finite(v2469)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2470 = v2467 + v696;
    if (!qcm_f586m_finite(v2470)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2471 = v2349 * v2107;
    if (!qcm_f586m_finite(v2471)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2472 = v2471 + v707;
    if (!qcm_f586m_finite(v2472)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2473 = v2350 * v2108;
    if (!qcm_f586m_finite(v2473)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    precise float v2474 = v2473 + v709;
    if (!qcm_f586m_finite(v2474)) { return qcm_f586m_fail_result(qcm_F586M_NONFINITE); }
    r.carry.normal_xy=float2(v2412, v2413);r.carry.o=v2417;r.carry.g=v2439;r.carry.transmission=float3(v2449, v2450, v2451);r.carry.thickness=v2453;r.carry.film=v2455;
    r.carry.mfp=float3(v2459, v2460, v2461);r.carry.h_amount=v2464;r.carry.h_rgb=float3(v2468, v2469, v2470);r.carry.h_material=v2472;r.carry.extra=v2474;r.computed=1u;return r;
}

// Actual material math call chain, not a list of unused leaf declarations.
// All samples have already been acquired by the material entry in resource-site per-layer
// order, BEFORE varying return/discard; plan functions contain no derivative/resource calls.
// `plans` must come from one qcm_f586m_plan call per actual layer and the samples must
// carry the exact same UV, resource+offset, view/bytes and independently qualified quad.
qcm_F586MResult qcm_f586m_layers(qcm_F586MRaw raws[3], qcm_F586MPlan plans[3], qcm_F586MLayerSamples samples[3], qcm_F586MWord count, qcm_F586MVec4 colour, qcm_F586MScalar scene30_y, qcm_F586MWord raw_r8_y) {
    uint i = qcm_f586m_gate(count.gate)|qcm_f586m_gate(colour.gate)|qcm_f586m_gate(raw_r8_y.gate);
    if (raw_r8_y.gate.origin!=2u) {i|=qcm_F586M_QUALIFICATION;}
    if (count.value<1u||count.value>3u) {i|=qcm_F586M_UNSUPPORTED;}
    if (!qcm_f586m_finite4(colour.value)) {i|=qcm_F586M_NONFINITE;}
    if (i!=0u) {return qcm_f586m_fail_result(i);}
    qcm_F586MResult result = (qcm_F586MResult)0;
    // Original 31 zero loop phis, not default material packets.
    {
        uint k = 0u;
        qcm_F586MRaw raw = raws[k];qcm_F586MPlan plan = plans[k];
        i=qcm_f586m_raw_issues(raw)|plan.issues;
        if (raw.layer!=k||raw.record_layers!=count.value||plan.computed!=1u) {i|=qcm_F586M_QUALIFICATION;}
        i|=qcm_f586m_sample_issues(samples[k].gate_sample,81u+16u*k,332u+204u*k,k,11u,plan.gate_uv,1u);
        if (i!=0u) {return qcm_f586m_fail_result(i);}
        uint selector = (raw.words[0].x>>4u)&7u;
        uint selected = select(selector==4u, k, selector);
        precise float channel = 1.0;
        if (selected==0u) {channel=colour.value.x;}else if (selected==1u) {channel=colour.value.y;}else if (selected==2u) {channel=colour.value.z;}else if (selected==3u) {channel=colour.value.w;}
        // Gate sample always precedes original EXEC13 skip.
        precise float v768 = samples[k].gate_sample.value.x*channel;
        if (!qcm_f586m_finite(v768)) {return qcm_f586m_fail_result(qcm_F586M_NONFINITE);}
        if ((raw.words[0].y&8192u)!=0u) {
        // Actual EXEC9/22 clear, FLAGS28 clear, no height/mask consumption.
        precise float v799 = select(result.carry.prior713>=1.0, 0.0, v768);
        precise float v1529 = v799;
        if (!(k!=0u&&v1529<asfloat(0x3b808081u))) {
        qcm_F586MLocal local = qcm_f586m_local(raw,plan,samples[k],raw_r8_y.value);
        if (local.issues!=0u||local.computed!=1u) {return qcm_f586m_fail_result(local.issues|select(local.computed!=1u, qcm_F586M_QUALIFICATION, 0u));}
        qcm_F586MResult completed = qcm_f586m_finish_local(raw,local,raw_r8_y);
        if (completed.issues!=0u||completed.computed!=1u) {return qcm_f586m_fail_result(completed.issues|select(completed.computed!=1u, qcm_F586M_QUALIFICATION, 0u));}
        qcm_F586MResult folded = qcm_f586m_fold(result.carry,completed.carry,raw,v1529,scene30_y);
        if (folded.issues!=0u||folded.computed!=1u) {return qcm_f586m_fail_result(folded.issues|select(folded.computed!=1u, qcm_F586M_QUALIFICATION, 0u));}
        result=folded;
        // Exact EXEC22-clear phi1168=prior713 on selected records.
            }
        }
    }
    if (count.value>1u) {
        uint k = 1u;
        qcm_F586MRaw raw = raws[k];qcm_F586MPlan plan = plans[k];
        i=qcm_f586m_raw_issues(raw)|plan.issues;
        if (raw.layer!=k||raw.record_layers!=count.value||plan.computed!=1u) {i|=qcm_F586M_QUALIFICATION;}
        i|=qcm_f586m_sample_issues(samples[k].gate_sample,81u+16u*k,332u+204u*k,k,11u,plan.gate_uv,1u);
        if (i!=0u) {return qcm_f586m_fail_result(i);}
        uint selector = (raw.words[0].x>>4u)&7u;
        uint selected = select(selector==4u, k, selector);
        precise float channel = 1.0;
        if (selected==0u) {channel=colour.value.x;}else if (selected==1u) {channel=colour.value.y;}else if (selected==2u) {channel=colour.value.z;}else if (selected==3u) {channel=colour.value.w;}
        // Gate sample always precedes original EXEC13 skip.
        precise float v768 = samples[k].gate_sample.value.x*channel;
        if (!qcm_f586m_finite(v768)) {return qcm_f586m_fail_result(qcm_F586M_NONFINITE);}
        if ((raw.words[0].y&8192u)!=0u) {
        // Actual EXEC9/22 clear, FLAGS28 clear, no height/mask consumption.
        precise float v799 = select(result.carry.prior713>=1.0, 0.0, v768);
        precise float v1529 = v799;
        if (!(k!=0u&&v1529<asfloat(0x3b808081u))) {
        qcm_F586MLocal local = qcm_f586m_local(raw,plan,samples[k],raw_r8_y.value);
        if (local.issues!=0u||local.computed!=1u) {return qcm_f586m_fail_result(local.issues|select(local.computed!=1u, qcm_F586M_QUALIFICATION, 0u));}
        qcm_F586MResult completed = qcm_f586m_finish_local(raw,local,raw_r8_y);
        if (completed.issues!=0u||completed.computed!=1u) {return qcm_f586m_fail_result(completed.issues|select(completed.computed!=1u, qcm_F586M_QUALIFICATION, 0u));}
        qcm_F586MResult folded = qcm_f586m_fold(result.carry,completed.carry,raw,v1529,scene30_y);
        if (folded.issues!=0u||folded.computed!=1u) {return qcm_f586m_fail_result(folded.issues|select(folded.computed!=1u, qcm_F586M_QUALIFICATION, 0u));}
        result=folded;
        // Exact EXEC22-clear phi1168=prior713 on selected records.
            }
        }
    }
    if (count.value>2u) {
        uint k = 2u;
        qcm_F586MRaw raw = raws[k];qcm_F586MPlan plan = plans[k];
        i=qcm_f586m_raw_issues(raw)|plan.issues;
        if (raw.layer!=k||raw.record_layers!=count.value||plan.computed!=1u) {i|=qcm_F586M_QUALIFICATION;}
        i|=qcm_f586m_sample_issues(samples[k].gate_sample,81u+16u*k,332u+204u*k,k,11u,plan.gate_uv,1u);
        if (i!=0u) {return qcm_f586m_fail_result(i);}
        uint selector = (raw.words[0].x>>4u)&7u;
        uint selected = select(selector==4u, k, selector);
        precise float channel = 1.0;
        if (selected==0u) {channel=colour.value.x;}else if (selected==1u) {channel=colour.value.y;}else if (selected==2u) {channel=colour.value.z;}else if (selected==3u) {channel=colour.value.w;}
        // Gate sample always precedes original EXEC13 skip.
        precise float v768 = samples[k].gate_sample.value.x*channel;
        if (!qcm_f586m_finite(v768)) {return qcm_f586m_fail_result(qcm_F586M_NONFINITE);}
        if ((raw.words[0].y&8192u)!=0u) {
        // Actual EXEC9/22 clear, FLAGS28 clear, no height/mask consumption.
        precise float v799 = select(result.carry.prior713>=1.0, 0.0, v768);
        precise float v1529 = v799;
        if (!(k!=0u&&v1529<asfloat(0x3b808081u))) {
        qcm_F586MLocal local = qcm_f586m_local(raw,plan,samples[k],raw_r8_y.value);
        if (local.issues!=0u||local.computed!=1u) {return qcm_f586m_fail_result(local.issues|select(local.computed!=1u, qcm_F586M_QUALIFICATION, 0u));}
        qcm_F586MResult completed = qcm_f586m_finish_local(raw,local,raw_r8_y);
        if (completed.issues!=0u||completed.computed!=1u) {return qcm_f586m_fail_result(completed.issues|select(completed.computed!=1u, qcm_F586M_QUALIFICATION, 0u));}
        qcm_F586MResult folded = qcm_f586m_fold(result.carry,completed.carry,raw,v1529,scene30_y);
        if (folded.issues!=0u||folded.computed!=1u) {return qcm_f586m_fail_result(folded.issues|select(folded.computed!=1u, qcm_F586M_QUALIFICATION, 0u));}
        result=folded;
        // Exact EXEC22-clear phi1168=prior713 on selected records.
            }
        }
    }
    result.computed=1u;return result;
}