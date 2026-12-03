// Private registered own PS582 finite source-order material leaf.
// requires: qcm_ps582_own_emission
// Native PS582 source-order formulas; branch eligibility uses semantic flags, not file snapshots.
// Original native runtime/descriptor/quad and final RT remain unverified.

struct qcm_ps582_ic_RawInput {
    uint4 r85; uint4 r86; uint4 r87;
    uint4 r88; uint4 r89; uint4 r90; uint4 r93;
    qcm_ps582_e_Gate gate;
};
qcm_ps582_ic_RawInput qcm_ps582_ic_RawInput_make(uint4 r85, uint4 r86, uint4 r87, uint4 r88, uint4 r89, uint4 r90, uint4 r93, qcm_ps582_e_Gate gate) { qcm_ps582_ic_RawInput result_struct = {r85, r86, r87, r88, r89, r90, r93, gate}; return result_struct; }
struct qcm_ps582_ic_Raw {
    uint issues; uint computed;
    uint alpha156; uint normal160; uint scalar164;
    float3 tint944; float tint1654; float3 packed1660;
    float half1636;
    // Decoded even when selected later branches do not consume them.
    float3 halves1568_1570_1574; float half1592;
    float3 halves1604_1608_1610; float2 halves1641_1643;
    float half1648; float2 baseline855_857;
};
struct qcm_ps582_ic_DescriptorPlan {
    uint issues; uint computed; uint requires_original_loop;
    uint source_offset; uint sampler_register; uint descriptor;
    uint source_reference; uint2 scene510; float2 uv;
};
struct qcm_ps582_ic_Sample {
    float4 value; uint source_offset; uint sampler_register;
    uint descriptor; float2 uv; qcm_ps582_e_Gate gate;
};
qcm_ps582_ic_Sample qcm_ps582_ic_Sample_make(float4 value, uint source_offset, uint sampler_register, uint descriptor, float2 uv, qcm_ps582_e_Gate gate) { qcm_ps582_ic_Sample result_struct = {value, source_offset, sampler_register, descriptor, uv, gate}; return result_struct; }
struct qcm_ps582_ic_Colour {
    uint issues; uint computed; float3 rgb1923; float s1926;
    float luma1927; float scalar1931;
};
struct qcm_ps582_ic_Normal {
    uint issues; uint computed; float2 xy2014;
    float g2013; float blue2016;
};
struct qcm_ps582_ic_Medium {
    uint issues; uint computed; float3 rgb2077; float3 rgb2081;
    float scalar2076; float scalar2080; float scalar2084; float scalar2085;
};
struct qcm_ps582_ic_Carry {
    uint issues; uint computed;
    float2 xy2409; float3 colour2411; float3 emission2414;
    float3 mfp2417; float3 rgb2420;
    float s2423; float coverage2424; float g2425; float blue2426;
    float scalar2427; float scalar2428; float scalar2429;
    float exec2430; float scalar2431; float scalar2432;
    float scalar2433; float scalar2434; float class2435;
};
struct qcm_ps582_ic_FrameInput {
    // Each member is a separate original t42/space1 reload, never material R42.
    qcm_ps582_e_Word reload2437_x;
    qcm_ps582_e_Word reload2469_y;
    qcm_ps582_e_Word reload2504_y;
    qcm_ps582_e_Word reload2550_z;
    qcm_ps582_e_Word reload2572_x;
    // t42 at source base +56, lanes0/1 are bitcast to F32 (not numeric casts).
    uint2 words2543_2544; qcm_ps582_e_Gate words2543_2544_gate;
    qcm_ps582_e_Scalar scene2502_x; qcm_ps582_e_Scalar scene2540_x;
    qcm_ps582_e_Scalar selected177; qcm_ps582_e_Scalar selected178;
};
qcm_ps582_ic_FrameInput qcm_ps582_ic_FrameInput_make(qcm_ps582_e_Word reload2437_x, qcm_ps582_e_Word reload2469_y, qcm_ps582_e_Word reload2504_y, qcm_ps582_e_Word reload2550_z, qcm_ps582_e_Word reload2572_x, uint2 words2543_2544, qcm_ps582_e_Gate words2543_2544_gate, qcm_ps582_e_Scalar scene2502_x, qcm_ps582_e_Scalar scene2540_x, qcm_ps582_e_Scalar selected177, qcm_ps582_e_Scalar selected178) { qcm_ps582_ic_FrameInput result_struct = {reload2437_x, reload2469_y, reload2504_y, reload2550_z, reload2572_x, words2543_2544, words2543_2544_gate, scene2502_x, scene2540_x, selected177, selected178}; return result_struct; }
struct qcm_ps582_ic_FramePlan {
    uint issues; uint computed; uint need104; uint need108; uint need112;
};
struct qcm_ps582_ic_Frame {
    uint issues; uint computed;
    float sample2467; float scalar2500;
    float sample2568; float scalar2569; float scalar2570; float scalar2579;
};

qcm_ps582_ic_Raw qcm_ps582_ic_raw(qcm_ps582_e_ProfileInput p, qcm_ps582_ic_RawInput x) {
    qcm_ps582_ic_Raw r = (qcm_ps582_ic_Raw)0;
    qcm_ps582_e_Profile profile = qcm_ps582_e_profile(p);
    r.issues = profile.issues | qcm_ps582_e_gate(x.gate);
    if ((profile.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    // Implemented native branch, recovered from PS582 %1523..%1624.
    // Colour/basic tint, ordinary GA normal and encoded medium are implemented;
    // tint-mask/remap/nonlinear/basis and other medium branches remain unsupported.
    // Coefficients are current file inputs rather than a selected material tuple.
    uint flags_set = 128u | 256u | 512u | 65536u | 16777216u;
    uint flags_clear = 4096u | 32768u | 131072u | 262144u | 2097152u
        | 536870912u | 1073741824u | 2147483648u;
    uint exec_clear = 16777216u | 33554432u | 67108864u;
    if (((x.r85.x & flags_set) != flags_set || (x.r85.x & flags_clear) != 0u
        || (x.r85.y & exec_clear) != 0u)) {
        r.issues = qcm_ps582_e_UNSUPPORTED; return r;
    }
    // These inputs describe the same current source record, not independent overlays.
    if ((any(x.r85.xy != p.flags_exec) || x.r87.y != p.packed176 || x.r87.z != p.packed180)) {
        r.issues = qcm_ps582_e_PROFILE; return r;
    }
    r.alpha156 = x.r86.x; r.normal160 = x.r86.y; r.scalar164 = x.r86.z;
    precise float unit = asfloat(0x3b808081u);
    // %842/%846/%850 -> %944/%945/%946: EXEC bits24/25/26 clear in this supported branch.
    r.tint944 = float3(float(x.r88.x & 255u) * unit, float((x.r88.x >> 8u) & 255u) * unit, float((x.r88.x >> 16u) & 255u) * unit);
    // F1239..1242: the UV half decode precedes selected colour/normal work.
    r.issues = r.issues | qcm_ps582_e_half_issues(x.r85.w & 65535u)
        | qcm_ps582_e_half_issues(x.r85.w >> 16u);
    // F2074..2173: ALL fourteen half conversions execute before selected samples.
    uint h1568 = x.r88.z & 65535u; uint h1570 = x.r88.z >> 16u;
    uint h1574 = x.r88.w & 65535u; uint h1592 = (x.r87.z >> 22u) << 5u;
    uint h1604 = x.r89.x >> 16u; uint h1608 = x.r89.y & 65535u;
    uint h1610 = x.r89.x & 65535u; uint h1636 = (x.r86.w >> 22u) << 5u;
    uint h1641 = x.r87.w & 65535u; uint h1643 = x.r87.w >> 16u;
    uint h1648 = x.r90.w & 65535u; // physical +232 = R90 lane3, NOT R89 lane3 (+216).
    uint3 hp = qcm_ps582_e_packed_halfwords(x.r93.y);
    r.issues = r.issues | qcm_ps582_e_half_issues(h1568) | qcm_ps582_e_half_issues(h1570)
        | qcm_ps582_e_half_issues(h1574) | qcm_ps582_e_half_issues(h1592)
        | qcm_ps582_e_half_issues(h1604) | qcm_ps582_e_half_issues(h1608)
        | qcm_ps582_e_half_issues(h1610) | qcm_ps582_e_half_issues(h1636)
        | qcm_ps582_e_half_issues(h1641) | qcm_ps582_e_half_issues(h1643)
        | qcm_ps582_e_half_issues(h1648) | qcm_ps582_e_half_issues(hp.x)
        | qcm_ps582_e_half_issues(hp.y) | qcm_ps582_e_half_issues(hp.z);
    if ((r.issues != 0u)) { return r; }
    r.baseline855_857 = qcm_ps582_e_half2(x.r85.w);
    r.halves1568_1570_1574 = float3(qcm_ps582_e_half2(x.r88.z), qcm_ps582_e_half2(x.r88.w).x);
    r.half1592 = qcm_ps582_e_half2(h1592).x;
    r.halves1604_1608_1610 = float3(qcm_ps582_e_half2(x.r89.x).y, qcm_ps582_e_half2(x.r89.y).x, qcm_ps582_e_half2(x.r89.x).x);
    r.half1636 = qcm_ps582_e_half2(h1636).x;
    r.halves1641_1643 = qcm_ps582_e_half2(x.r87.w);
    r.half1648 = qcm_ps582_e_half2(x.r90.w).x;
    r.tint1654 = float(x.r87.x >> 24u) * unit;
    r.packed1660 = float3(qcm_ps582_e_half2(hp.x).x, qcm_ps582_e_half2(hp.y).x, qcm_ps582_e_half2(hp.z).x);
    r.computed = 1u; return r;
}

qcm_ps582_ic_DescriptorPlan qcm_ps582_ic_descriptor_plan(uint source_offset, uint sampler_register,
    qcm_ps582_e_Word source_reference, uint2 scene510, qcm_ps582_e_Gate scene510_gate,
    qcm_ps582_e_Vec2 uv) {
    qcm_ps582_ic_DescriptorPlan r = (qcm_ps582_ic_DescriptorPlan)0;
    r.issues = qcm_ps582_e_gate(source_reference.gate) | qcm_ps582_e_gate(scene510_gate)
        | qcm_ps582_e_gate(uv.gate);
    if ((!qcm_ps582_e_finite2(uv.value))) { r.issues = r.issues | qcm_ps582_e_NONFINITE; }
    r.source_offset = source_offset; r.sampler_register = sampler_register;
    r.source_reference = source_reference.value; r.scene510 = scene510; r.uv = uv.value;
    if ((r.issues != 0u)) { return r; }
    // Original createHandle remapping at F2174..2355 and F3099..3240.
    if ((source_reference.value < scene510.x)) { r.descriptor = source_reference.value; }
    else if ((asint(scene510.y) >= 0 || source_reference.value == 0u)) { r.descriptor = 0u; }
    else {
        // Original unbounded XOR/add loop is NOT replaced by a guessed descriptor or bounded loop.
        r.requires_original_loop = 1u; r.issues = qcm_ps582_e_UNSUPPORTED; return r;
    }
    r.computed = 1u; return r;
}

uint qcm_ps582_ic_sample_issues(qcm_ps582_ic_DescriptorPlan plan, qcm_ps582_ic_Sample x,
    uint offset, uint sampler_register) {
    uint i = plan.issues | qcm_ps582_e_gate(x.gate);
    if ((plan.computed != 1u)) { i = i | qcm_ps582_e_UPSTREAM; }
    if ((plan.source_offset != offset || x.source_offset != offset
        || plan.sampler_register != sampler_register || x.sampler_register != sampler_register
        || x.descriptor != plan.descriptor
        || !all(asuint(x.uv) == asuint(plan.uv)))) {
        i = i | qcm_ps582_e_PROFILE;
    }
    return i;
}

qcm_ps582_ic_Colour qcm_ps582_ic_colour(qcm_ps582_ic_Raw x, qcm_ps582_ic_DescriptorPlan plan,
    qcm_ps582_ic_Sample colour) {
    qcm_ps582_ic_Colour r = (qcm_ps582_ic_Colour)0;
    r.issues = x.issues | qcm_ps582_ic_sample_issues(plan,colour,300u,9u);
    if ((x.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((!qcm_ps582_e_finite4(colour.value))) { r.issues = r.issues | qcm_ps582_e_NONFINITE; }
    if ((r.issues != 0u)) { return r; }
    // F2377: %1802 is the ORIGINAL literal1 only because own FLAGS4096 is clear.
    precise float v1802 = 1.0;
    precise float v1805 = float(x.alpha156 & 255u);
    precise float v1808 = float((x.alpha156 >> 8u) & 255u);
    precise float v1809 = colour.value.w * v1805;
    precise float v1810 = v1809 + v1808;
    precise float v1811 = v1810 * asfloat(0x3b808080u);
    precise float3 v1907 = x.tint944 * x.tint944;
    precise float3 v1910 = v1907 + ((float3)(-1.0));
    precise float3 v1913 = v1802 * v1910;
    precise float3 v1916 = v1913 + ((float3)(1.0));
    precise float3 v1919 = v1916 * colour.value.xyz;
    precise float v1927 = dot(v1919,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    precise float v1928 = v1927 * float((x.scalar164 >> 8u) & 255u);
    precise float v1929 = v1928 + float(x.scalar164 & 255u);
    precise float v1930 = v1929 * asfloat(0x3b808081u);
    precise float v1931 = clamp(v1930,0.0,1.0); // Original SAT, not a new input clamp.
    if ((!qcm_ps582_e_finite(v1809) || !qcm_ps582_e_finite(v1810) || !qcm_ps582_e_finite(v1811)
        || !qcm_ps582_e_finite3(v1907) || !qcm_ps582_e_finite3(v1910)
        || !qcm_ps582_e_finite3(v1913) || !qcm_ps582_e_finite3(v1916)
        || !qcm_ps582_e_finite3(v1919) || !qcm_ps582_e_finite(v1927)
        || !qcm_ps582_e_finite(v1928) || !qcm_ps582_e_finite(v1929)
        || !qcm_ps582_e_finite(v1930) || !qcm_ps582_e_finite(v1931))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    r.rgb1923 = v1919; r.s1926 = v1811; r.luma1927 = v1927; r.scalar1931 = v1931;
    r.computed = 1u; return r;
}

qcm_ps582_ic_Normal qcm_ps582_ic_normal(qcm_ps582_ic_Raw x, qcm_ps582_ic_DescriptorPlan plan,
    qcm_ps582_ic_Sample normal_sample, qcm_ps582_e_RgbResult emission_predecessor) {
    qcm_ps582_ic_Normal r = (qcm_ps582_ic_Normal)0;
    // The normal block follows actual E1933..1959 execution: do not skip E because unused here.
    r.issues = x.issues | qcm_ps582_ic_sample_issues(plan,normal_sample,304u,9u)
        | emission_predecessor.issues;
    if ((x.computed != 1u || emission_predecessor.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((!qcm_ps582_e_finite4(normal_sample.value))) { r.issues = r.issues | qcm_ps582_e_NONFINITE; }
    if ((r.issues != 0u)) { return r; }
    precise float v1967 = float(x.normal160 & 255u);
    precise float v1970 = float((x.normal160 >> 8u) & 255u);
    precise float v1973 = float((x.normal160 >> 16u) & 255u);
    precise float v1974 = v1973 * asfloat(0x3b808080u);
    precise float v1975 = normal_sample.value.x * v1967;
    precise float v1976 = v1975 + v1970;
    precise float v1977 = v1976 * asfloat(0x3b808080u);
    precise float v1978 = normal_sample.value.y + -0.5;
    precise float v1979 = normal_sample.value.w + -0.5;
    precise float v1980 = v1978 * v1974;
    precise float v1981 = v1979 * v1974;
    precise float v1982 = v1980 + 0.5;
    precise float v1983 = v1981 + 0.5;
    precise float v1984 = v1982 * 2.0;
    precise float v1985 = v1984 + -1.0;
    precise float v1986 = v1983 * 2.0;
    precise float v1987 = v1986 + -1.0;
    precise float v1988 = v1985 + v1987;
    precise float v1989 = v1988 * 0.5;
    precise float v1990 = v1985 - v1987;
    precise float v1991 = v1990 * 0.5;
    precise float v1992 = abs(v1989);
    precise float v1993 = 1.0 - v1992;
    precise float v1994 = abs(v1991);
    precise float v1995 = v1993 - v1994;
    precise float v1996 = dot(float3(v1989, v1991, v1995),float3(v1989, v1991, v1995));
    if ((!qcm_ps582_e_finite(v1974) || !qcm_ps582_e_finite(v1975) || !qcm_ps582_e_finite(v1976)
        || !qcm_ps582_e_finite(v1977) || !qcm_ps582_e_finite(v1978) || !qcm_ps582_e_finite(v1979)
        || !qcm_ps582_e_finite(v1980) || !qcm_ps582_e_finite(v1981) || !qcm_ps582_e_finite(v1982)
        || !qcm_ps582_e_finite(v1983) || !qcm_ps582_e_finite(v1984) || !qcm_ps582_e_finite(v1985)
        || !qcm_ps582_e_finite(v1986) || !qcm_ps582_e_finite(v1987) || !qcm_ps582_e_finite(v1988)
        || !qcm_ps582_e_finite(v1989) || !qcm_ps582_e_finite(v1990) || !qcm_ps582_e_finite(v1991)
        || !qcm_ps582_e_finite(v1992) || !qcm_ps582_e_finite(v1993) || !qcm_ps582_e_finite(v1994)
        || !qcm_ps582_e_finite(v1995) || !qcm_ps582_e_finite(v1996))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    if ((v1996 <= 0.0)) { r.issues = qcm_ps582_e_DOMAIN; return r; }
    precise float v1997 = rsqrt(v1996);
    precise float v1998 = v1989 * v1997;
    precise float v1999 = v1991 * v1997;
    // F2611..12 identity basis selected by own FLAGS2097152 clear: retain original dot2.
    precise float v2010 = dot(float2(v1998, v1999),float2(1.0, 0.0));
    precise float v2011 = dot(float2(v1998, v1999),float2(0.0, 1.0));
    if ((!qcm_ps582_e_finite(v1997) || !qcm_ps582_e_finite(v1998) || !qcm_ps582_e_finite(v1999)
        || !qcm_ps582_e_finite(v2010) || !qcm_ps582_e_finite(v2011))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    r.xy2014 = float2(v2010, v2011); r.g2013 = v1977; r.blue2016 = normal_sample.value.z;
    r.computed = 1u; return r;
}

qcm_ps582_ic_Medium qcm_ps582_ic_medium(qcm_ps582_ic_Raw x, qcm_ps582_ic_Colour c,
    qcm_ps582_ic_Normal n, qcm_ps582_ic_DescriptorPlan plan,
    qcm_ps582_ic_Sample medium_sample) {
    qcm_ps582_ic_Medium r = (qcm_ps582_ic_Medium)0;
    r.issues = x.issues | c.issues | n.issues | qcm_ps582_ic_sample_issues(plan,medium_sample,328u,11u);
    if ((x.computed != 1u || c.computed != 1u || n.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    // Original sample consumes RGB only; its unused A is not an extra finite guard.
    if ((!qcm_ps582_e_finite3(medium_sample.value.xyz))) { r.issues = r.issues | qcm_ps582_e_NONFINITE; }
    if ((r.issues != 0u)) { return r; }
    precise float v2024 = 1.0; precise float v2025 = 1.0; // Actual own FLAGS16777216 selects these literals.
    precise float v2027 = medium_sample.value.z; precise float v2028 = medium_sample.value.x;
    precise float v2029 = float((x.scalar164 >> 16u) & 255u) * asfloat(0x3c008081u);
    precise float v2030 = v2028 * v2029;
    precise float v2031 = medium_sample.value.y * v2029;
    precise float v2032 = v2027 * v2029;
    precise float v2042 = 0.0; precise float v2043 = 0.0; // Original FLAGS131072-clear inactive branch.
    precise float v2044 = v2025 * x.half1636; // EXECUTES even with FLAGS262144 clear.
    precise float v2045 = 0.0; precise float v2052 = 0.0;
    if ((!qcm_ps582_e_finite(v2029) || !qcm_ps582_e_finite(v2030)
        || !qcm_ps582_e_finite(v2031) || !qcm_ps582_e_finite(v2032)
        || !qcm_ps582_e_finite(v2044))) { r.issues = qcm_ps582_e_NONFINITE; return r; }
    precise float3 v2063 = ((float3)(1.0));
    if ((c.luma1927 > asfloat(0x33ff8cf1u))) {
        precise float v2055 = 1.0 / c.luma1927;
        precise float3 v2056 = v2055 * c.rgb1923;
        if ((!qcm_ps582_e_finite(v2055) || !qcm_ps582_e_finite3(v2056))) {
            r.issues = qcm_ps582_e_NONFINITE; return r;
        }
        v2063 = clamp(v2056,((float3)(0.0)),((float3)(1.0)));
    }
    precise float3 v2066 = v2063 - x.packed1660;
    precise float3 v2069 = v2066 * x.tint1654;
    precise float3 v2072 = v2069 + x.packed1660;
    if ((!qcm_ps582_e_finite3(v2063) || !qcm_ps582_e_finite3(v2066)
        || !qcm_ps582_e_finite3(v2069) || !qcm_ps582_e_finite3(v2072))) {
        r.issues = qcm_ps582_e_NONFINITE; return r;
    }
    r.rgb2077 = float3(v2030, v2031, v2032); r.rgb2081 = v2072;
    r.scalar2076 = v2052; r.scalar2080 = v2043; r.scalar2084 = v2042; r.scalar2085 = v2045;
    r.computed = 1u; return r;
}

qcm_ps582_ic_Carry qcm_ps582_ic_first_slot(qcm_ps582_ic_Colour c, qcm_ps582_ic_Normal n,
    qcm_ps582_ic_Medium m, qcm_ps582_e_RgbResult emission1957,
    qcm_ps582_e_Word runtime_count663, qcm_ps582_e_Word reload2087_exec,
    qcm_ps582_e_Gate prelude_and_class1157) {
    qcm_ps582_ic_Carry r = (qcm_ps582_ic_Carry)0;
    r.issues = c.issues | n.issues | m.issues | emission1957.issues
        | qcm_ps582_e_gate(runtime_count663.gate) | qcm_ps582_e_gate(reload2087_exec.gate)
        | qcm_ps582_e_gate(prelude_and_class1157);
    if ((c.computed != 1u || n.computed != 1u || m.computed != 1u || emission1957.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((runtime_count663.value != 1u || (reload2087_exec.value & 4194304u) != 0u)) {
        r.issues = r.issues | qcm_ps582_e_PROFILE;
    }
    if ((!qcm_ps582_e_finite3(emission1957.rgb))) { r.issues = r.issues | qcm_ps582_e_NONFINITE; }
    if ((r.issues != 0u)) { return r; }
    // F2745 first slot -> %2377; F3031..3092 copy before any later overlay/wet loop.
    r.xy2409 = n.xy2014; r.colour2411 = c.rgb1923; r.emission2414 = emission1957.rgb;
    r.mfp2417 = m.rgb2077; r.rgb2420 = m.rgb2081;
    r.s2423 = c.s1926; r.coverage2424 = 1.0; r.g2425 = n.g2013; r.blue2426 = n.blue2016;
    r.scalar2427 = m.scalar2076; r.scalar2428 = m.scalar2080; r.scalar2429 = m.scalar2084;
    r.exec2430 = select((reload2087_exec.value & 131072u) != 0u, 1.0, 0.0);
    r.scalar2431 = m.scalar2085; r.scalar2432 = c.scalar1931;
    r.scalar2433 = 0.0; r.scalar2434 = 0.0;
    // Exact EXEC bit22-clear path preserves initial %702 literal0 in %1157, not a guessed class input.
    r.class2435 = 0.0; r.computed = 1u; return r;
}

qcm_ps582_ic_FramePlan qcm_ps582_ic_frame_plan(qcm_ps582_ic_FrameInput x) {
    qcm_ps582_ic_FramePlan r = (qcm_ps582_ic_FramePlan)0;
    r.issues = qcm_ps582_e_gate(x.reload2437_x.gate) | qcm_ps582_e_gate(x.reload2469_y.gate)
        | qcm_ps582_e_gate(x.reload2504_y.gate) | qcm_ps582_e_gate(x.reload2572_x.gate);
    if ((r.issues != 0u)) { return r; }
    r.need104 = select(asint(x.reload2437_x.value) < 0, 1u, 0u);
    r.need108 = select((x.reload2469_y.value & 1u) != 0u, 1u, 0u);
    r.need112 = select((x.reload2504_y.value & 4u) != 0u && (x.reload2504_y.value & 2u) != 0u, 1u, 0u);
    r.computed = 1u; return r;
}

qcm_ps582_ic_Frame qcm_ps582_ic_frame_finish(qcm_ps582_ic_Carry c, qcm_ps582_ic_FrameInput x,
    qcm_ps582_ic_DescriptorPlan plan104, qcm_ps582_ic_Sample sample104,
    qcm_ps582_ic_DescriptorPlan plan108, qcm_ps582_ic_Sample sample108,
    qcm_ps582_ic_DescriptorPlan plan112, qcm_ps582_ic_Sample sample112) {
    qcm_ps582_ic_Frame r = (qcm_ps582_ic_Frame)0;
    qcm_ps582_ic_FramePlan p = qcm_ps582_ic_frame_plan(x);
    r.issues = c.issues | p.issues;
    if ((c.computed != 1u || p.computed != 1u)) { r.issues = r.issues | qcm_ps582_e_UPSTREAM; }
    if ((r.issues != 0u)) { return r; }
    // F3093..3140 executes before both requested scalar endpoints.
    precise float v2467 = 0.0;
    if ((p.need104 == 1u)) {
        r.issues = r.issues | qcm_ps582_ic_sample_issues(plan104,sample104,104u,11u);
        if ((!qcm_ps582_e_finite(sample104.value.x))) { r.issues = r.issues | qcm_ps582_e_NONFINITE; }
        if ((r.issues != 0u)) { return r; }
        v2467 = sample104.value.x;
    }
    precise float v2500 = c.scalar2432;
    if ((p.need108 == 1u)) {
        r.issues = r.issues | qcm_ps582_ic_sample_issues(plan108,sample108,108u,11u);
        if ((!qcm_ps582_e_finite(sample108.value.x))) { r.issues = r.issues | qcm_ps582_e_NONFINITE; }
        if ((r.issues != 0u)) { return r; }
        v2500 = sample108.value.x;
    }
    // %2502 always executes: cannot replace it by zero when the later bit is clear.
    r.issues = r.issues | qcm_ps582_e_gate(x.scene2502_x.gate);
    if ((!qcm_ps582_e_finite(x.scene2502_x.value))) { r.issues = r.issues | qcm_ps582_e_NONFINITE; }
    if ((r.issues != 0u)) { return r; }
    precise float v2568 = 0.0; precise float v2569 = x.scene2502_x.value; precise float v2570 = 1.0;
    if (((x.reload2504_y.value & 4u) != 0u)) {
        precise float v2538 = 0.0;
        if ((p.need112 == 1u)) {
            r.issues = r.issues | qcm_ps582_ic_sample_issues(plan112,sample112,112u,11u);
            if ((!qcm_ps582_e_finite(sample112.value.x))) { r.issues = r.issues | qcm_ps582_e_NONFINITE; }
            if ((r.issues != 0u)) { return r; }
            v2538 = sample112.value.x;
        }
        r.issues = r.issues | qcm_ps582_e_gate(x.scene2540_x.gate)
            | qcm_ps582_e_gate(x.words2543_2544_gate) | qcm_ps582_e_gate(x.reload2550_z.gate);
        precise float v2545 = asfloat(x.words2543_2544.x);
        precise float v2546 = asfloat(x.words2543_2544.y);
        if ((!qcm_ps582_e_finite(x.scene2540_x.value) || !qcm_ps582_e_finite(v2545)
            || !qcm_ps582_e_finite(v2546))) { r.issues = r.issues | qcm_ps582_e_NONFINITE; }
        if ((r.issues != 0u)) { return r; }
        precise float v2548 = select(v2545 >= 0.0, v2545, x.scene2540_x.value);
        precise float v2560 = v2548; precise float v2561 = v2546; precise float v2562 = 1.0;
        if (((x.reload2550_z.value & 268435456u) != 0u)) {
            r.issues = r.issues | qcm_ps582_e_gate(x.selected177.gate) | qcm_ps582_e_gate(x.selected178.gate);
            if ((!qcm_ps582_e_finite(x.selected177.value) || !qcm_ps582_e_finite(x.selected178.value))) {
                r.issues = r.issues | qcm_ps582_e_NONFINITE;
            }
            if ((r.issues != 0u)) { return r; }
            precise float v2554 = x.selected177.value - x.scene2540_x.value;
            precise float v2555 = v2554 + v2548;
            precise float v2556 = v2555 * x.selected178.value;
            precise float v2557 = v2556 + x.scene2540_x.value;
            precise float v2558 = v2546 * x.selected178.value;
            if ((!qcm_ps582_e_finite(v2554) || !qcm_ps582_e_finite(v2555) || !qcm_ps582_e_finite(v2556)
                || !qcm_ps582_e_finite(v2557) || !qcm_ps582_e_finite(v2558))) {
                r.issues = qcm_ps582_e_NONFINITE; return r;
            }
            v2560 = v2557; v2561 = v2558; v2562 = x.selected178.value;
        }
        precise float v2563 = 1.0 - v2562;
        precise float v2564 = clamp(v2563,0.0,1.0);
        precise float v2565 = v2561 * v2538;
        precise float v2566 = v2565 + v2560;
        if ((!qcm_ps582_e_finite(v2548) || !qcm_ps582_e_finite(v2563) || !qcm_ps582_e_finite(v2564)
            || !qcm_ps582_e_finite(v2565) || !qcm_ps582_e_finite(v2566))) {
            r.issues = qcm_ps582_e_NONFINITE; return r;
        }
        v2568 = v2538; v2569 = v2566; v2570 = v2564;
    }
    uint v2574 = (x.reload2572_x.value >> 7u) & 7u;
    precise float v2579 = 1.0;
    switch (v2574) {
        case 2u: { v2579 = 0.0;  break; }
        case 3u: { v2579 = c.coverage2424;  break; }
        case 4u: { v2579 = v2568;  break; }
        default: { break; }
    }
    r.sample2467 = v2467; r.scalar2500 = v2500;
    r.sample2568 = v2568; r.scalar2569 = v2569; r.scalar2570 = v2570; r.scalar2579 = v2579;
    r.computed = 1u; return r;
}
