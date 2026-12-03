// requires: qcm_af43_uv
// Complete value records and forward-used function declarations.
struct qcm_af43_SideValues {
    float thin;
    float3 medium;
    float coefficient;
    float3 relative_rgb;
    float rho;
    float extra;
};
struct qcm_af43_SideResult { qcm_af43_SideValues value; uint computed; uint issues; };
struct qcm_af43_WordScalar { float value; uint computed; uint issues; };
struct qcm_af43_SideDecoded {
    float intensity1628; float rho1631; float extra1637;
    float thin_scale1642; float thin_bias1644; float coefficient1649;
    float palette_weight1655; float3 palette; uint computed; uint issues;
};
struct qcm_af43_AANormal { float3 value; uint computed; uint issues; };
struct qcm_af43_SurfaceSplit {
    float3 diffuse3564; float3 f0_3573; float3 medium3598;
    uint computed; uint issues;
};
struct qcm_af43_InitialColour { float3 colour2644; uint computed; uint issues; };
qcm_af43_SideValues qcm_af43_SideValues_make(float thin, float3 medium, float coefficient, float3 relative_rgb, float rho, float extra);
qcm_af43_SideResult qcm_af43_SideResult_make(qcm_af43_SideValues value, uint computed, uint issues);
qcm_af43_WordScalar qcm_af43_WordScalar_make(float value, uint computed, uint issues);
qcm_af43_SideDecoded qcm_af43_SideDecoded_make(float intensity1628, float rho1631, float extra1637, float thin_scale1642, float thin_bias1644, float coefficient1649, float palette_weight1655, float3 palette, uint computed, uint issues);
qcm_af43_AANormal qcm_af43_AANormal_make(float3 value, uint computed, uint issues);
qcm_af43_SurfaceSplit qcm_af43_SurfaceSplit_make(float3 diffuse3564, float3 f0_3573, float3 medium3598, uint computed, uint issues);
qcm_af43_SideValues qcm_af43_side_zero();
bool qcm_af43_side_finite(qcm_af43_SideValues v);
qcm_af43_SideDecoded qcm_af43_side_decode(uint raw260, uint raw264, uint raw268, uint raw280, uint raw328, uint raw368);
qcm_af43_SideResult qcm_af43_side_local(uint flags, uint flags_reload, qcm_af43_SideDecoded p, float3 colour1924, float luma1928, float3 sample2021);
qcm_af43_SideResult qcm_af43_side_fold(qcm_af43_SideValues prev, qcm_af43_SideValues cur, uint flags2093, float weight1519);
qcm_af43_WordScalar qcm_af43_colour_luma(float3 colour1924);
qcm_af43_SurfaceSplit qcm_af43_surface_split(float3 colour3535, float scalar3544, float3 medium3541, uint r8_x_reload3578);
qcm_af43_AANormal qcm_af43_antialias_normal(float3 face_normal205);
qcm_af43_WordScalar qcm_af43_antialias_smoothness(float3 raw_unit_normal6114, float3 coarse_dx6118, float3 coarse_dy6124, float pixel_scale5428, float smoothness5420, uint3 derivative_tags);
qcm_af43_InitialColour qcm_af43_InitialColour_make(float3 colour2644, uint computed, uint issues);
qcm_af43_InitialColour qcm_af43_initial_colour(float3 colour2617, uint4 selected191_194);
// Registered bounded own af43 Side/local surface primitives.
// Exact subset of sealed own source304e3d2e; lighting/medium terminal is not restored.
// Dependency qcm_af43_uv: finite, half-domain, gate, half decode.


qcm_af43_SideValues qcm_af43_SideValues_make(float thin, float3 medium, float coefficient, float3 relative_rgb, float rho, float extra) { qcm_af43_SideValues result_struct = {thin, medium, coefficient, relative_rgb, rho, extra}; return result_struct; }

qcm_af43_SideResult qcm_af43_SideResult_make(qcm_af43_SideValues value, uint computed, uint issues) { qcm_af43_SideResult result_struct = {value, computed, issues}; return result_struct; }

qcm_af43_WordScalar qcm_af43_WordScalar_make(float value, uint computed, uint issues) { qcm_af43_WordScalar result_struct = {value, computed, issues}; return result_struct; }

qcm_af43_SideDecoded qcm_af43_SideDecoded_make(float intensity1628, float rho1631, float extra1637, float thin_scale1642, float thin_bias1644, float coefficient1649, float palette_weight1655, float3 palette, uint computed, uint issues) { qcm_af43_SideDecoded result_struct = {intensity1628, rho1631, extra1637, thin_scale1642, thin_bias1644, coefficient1649, palette_weight1655, palette, computed, issues}; return result_struct; }

qcm_af43_AANormal qcm_af43_AANormal_make(float3 value, uint computed, uint issues) { qcm_af43_AANormal result_struct = {value, computed, issues}; return result_struct; }

qcm_af43_SurfaceSplit qcm_af43_SurfaceSplit_make(float3 diffuse3564, float3 f0_3573, float3 medium3598, uint computed, uint issues) { qcm_af43_SurfaceSplit result_struct = {diffuse3564, f0_3573, medium3598, computed, issues}; return result_struct; }

qcm_af43_SideValues qcm_af43_side_zero() {
    return qcm_af43_SideValues_make(0.0,((float3)(0.0)),0.0,((float3)(0.0)),0.0,0.0);
}

bool qcm_af43_side_finite(qcm_af43_SideValues v) {
    return qcm_af43_finite(v.thin) && qcm_af43_finite3(v.medium)
        && qcm_af43_finite(v.coefficient) && qcm_af43_finite3(v.relative_rgb)
        && qcm_af43_finite(v.rho) && qcm_af43_finite(v.extra);
}

qcm_af43_SideDecoded qcm_af43_side_decode(uint raw260, uint raw264, uint raw268, uint raw280, uint raw328, uint raw368) {
    qcm_af43_SideDecoded r = qcm_af43_SideDecoded_make(0.0,0.0,0.0,0.0,0.0,0.0,0.0,((float3)(0.0)),0u,0u);
    uint h1637 = (raw264>>22u)<<5u;
    uint h1642 = raw280&65535u; uint h1644 = raw280>>16u;
    uint h1649 = raw328&65535u;
    uint h1661 = (raw368<<4u)&32752u;
    uint h1664 = (raw368>>7u)&32752u;
    uint h1667 = (raw368>>22u)<<5u;
    if (!qcm_af43_half_domain(h1637) || !qcm_af43_half_domain(h1642)
        || !qcm_af43_half_domain(h1644) || !qcm_af43_half_domain(h1649)
        || !qcm_af43_half_domain(h1661) || !qcm_af43_half_domain(h1664)
        || !qcm_af43_half_domain(h1667)) { r.issues=8u; return r; }
    precise float v1628 = float((raw260>>16u)&255u);
    precise float v1631 = float(raw260>>24u)*asfloat(0x3b808081u);
    precise float v1637 = qcm_af43_half(h1637);
    precise float v1642 = qcm_af43_half(h1642); precise float v1644 = qcm_af43_half(h1644);
    precise float v1649 = qcm_af43_half(h1649);
    precise float v1655 = float(raw268>>24u)*asfloat(0x3b808081u);
    precise float v1661 = qcm_af43_half(h1661); precise float v1664 = qcm_af43_half(h1664);
    precise float v1667 = qcm_af43_half(h1667);
    r.intensity1628=v1628; r.rho1631=v1631; r.extra1637=v1637;
    r.thin_scale1642=v1642; r.thin_bias1644=v1644; r.coefficient1649=v1649;
    r.palette_weight1655=v1655; r.palette=float3(v1661, v1664, v1667);
    r.computed=1u; return r;
}

qcm_af43_SideResult qcm_af43_side_local(uint flags, uint flags_reload, qcm_af43_SideDecoded p, float3 colour1924, float luma1928, float3 sample2021) {
    qcm_af43_SideResult r = qcm_af43_SideResult_make(qcm_af43_side_zero(),0u,0u);
    if (p.computed!=1u || p.issues!=0u) { r.issues=p.issues|32u; return r; }
    precise float v1628 = p.intensity1628; precise float v1631 = p.rho1631; precise float v1637 = p.extra1637;
    precise float v1642 = p.thin_scale1642; precise float v1644 = p.thin_bias1644; precise float v1649 = p.coefficient1649;
    precise float v1655 = p.palette_weight1655;
    precise float v1661 = p.palette.x; precise float v1664 = p.palette.y; precise float v1667 = p.palette.z;
    if ((flags&507904u)==0u) { r.computed=1u; return r; }
    if (!qcm_af43_finite3(sample2021) || !qcm_af43_finite3(colour1924)
        || !qcm_af43_finite(luma1928)) { r.issues=4u; return r; }
    bool swap = (flags&16777216u)!=0u;
    precise float v2025 = select(swap, 1.0, sample2021.x);
    precise float v2026 = select(swap, 1.0, sample2021.z);
    precise float3 v2035 = ((float3)(0.0));
    if ((flags&65536u)!=0u) {
        precise float v2028 = select(swap, sample2021.z, sample2021.y);
        precise float v2029 = select(swap, sample2021.x, sample2021.y);
        precise float v2030 = v1628*asfloat(0x3c008081u);
        v2035=float3(v2029*v2030, sample2021.y*v2030, v2028*v2030);
    }
    precise float v2043 = 0.0; precise float v2044 = 0.0;
    if ((flags&131072u)!=0u) {
        v2043=v1631*v2025;
        precise float v2040 = v2026*v1649;
        v2044=select((flags_reload&2097152u)!=0u, v2040, v1649);
    }
    precise float v2045 = v2026*v1637;
    precise float v2046 = select((flags&262144u)!=0u, v2045, 0.0);
    precise float v2053 = 0.0;
    if ((flags&32768u)!=0u) {
        precise float v2049 = v2026*v1642;
        precise float v2050 = v2049+v1644;
        v2053=select(v2026>0.0, v2050, 0.0);
    }
    precise float3 v2064 = ((float3)(1.0));
    if (luma1928>asfloat(0x33ff8cf1u)) {
        precise float v2056 = 1.0/luma1928;
        precise float v2057 = v2056*colour1924.x;
        precise float v2058 = v2056*colour1924.y;
        precise float v2059 = v2056*colour1924.z;
        v2064=float3(clamp(v2057,0.0,1.0), clamp(v2058,0.0,1.0), clamp(v2059,0.0,1.0));
        if (!qcm_af43_finite(v2056) || !qcm_af43_finite3(float3(v2057, v2058, v2059))) {
            r.issues=4u; return r;
        }
    }
    precise float v2067 = v2064.x-v1661; precise float v2068 = v2064.y-v1664; precise float v2069 = v2064.z-v1667;
    precise float v2070 = v2067*v1655; precise float v2071 = v2068*v1655; precise float v2072 = v2069*v1655;
    precise float v2073 = v2070+v1661; precise float v2074 = v2071+v1664; precise float v2075 = v2072+v1667;
    qcm_af43_SideValues result_value = qcm_af43_SideValues_make(v2053,v2035,v2044,float3(v2073, v2074, v2075),v2043,v2046);
    if (!qcm_af43_side_finite(result_value) || !qcm_af43_finite(v2045)) { r.issues=4u; return r; }
    r.value=result_value; r.computed=1u; return r;
}

qcm_af43_SideResult qcm_af43_side_fold(qcm_af43_SideValues prev, qcm_af43_SideValues cur, uint flags2093, float weight1519) {
    qcm_af43_SideResult r = qcm_af43_SideResult_make(qcm_af43_side_zero(),0u,0u);
    if (!qcm_af43_side_finite(prev) || !qcm_af43_side_finite(cur)
        || !qcm_af43_finite(weight1519)) { r.issues=4u; return r; }
    uint mode = (flags2093>>2u)&3u;
    if (mode==3u) { r.value=prev; r.computed=1u; return r; }
    precise float w_thin = select((flags2093&32768u)!=0u, weight1519, 0.0);
    precise float w_medium = select((flags2093&65536u)!=0u, weight1519, 0.0);
    precise float w_relative = select((flags2093&131072u)!=0u, weight1519, 0.0);
    precise float w_extra = select((flags2093&262144u)!=0u, weight1519, 0.0);
    qcm_af43_SideValues result_value = prev;
    if (mode==0u) {
        result_value.thin=w_thin*(cur.thin-prev.thin)+prev.thin;
        result_value.medium=w_medium*(cur.medium-prev.medium)+prev.medium;
        result_value.coefficient=w_relative*(cur.coefficient-prev.coefficient)+prev.coefficient;
        result_value.relative_rgb=w_relative*(cur.relative_rgb-prev.relative_rgb)+prev.relative_rgb;
        result_value.rho=w_relative*(cur.rho-prev.rho)+prev.rho;
        result_value.extra=w_extra*(cur.extra-prev.extra)+prev.extra;
    } else {
        if (mode==1u) { result_value.thin=w_thin*cur.thin+prev.thin; }
        else { result_value.thin=w_thin*(cur.thin-prev.thin)+prev.thin; }
        result_value.medium=w_medium*cur.medium+prev.medium;
        result_value.coefficient=w_relative*(cur.coefficient-prev.coefficient)+prev.coefficient;
        result_value.relative_rgb=w_relative*cur.relative_rgb+prev.relative_rgb;
        result_value.rho=w_relative*cur.rho+prev.rho;
        result_value.extra=w_extra*cur.extra+prev.extra;
    }
    if (!qcm_af43_side_finite(result_value)) { r.issues=4u; return r; }
    r.value=result_value; r.computed=1u; return r;
}

qcm_af43_WordScalar qcm_af43_colour_luma(float3 colour1924) {
    qcm_af43_WordScalar r = qcm_af43_WordScalar_make(0.0,0u,0u);
    if (!qcm_af43_finite3(colour1924)) { r.issues=4u; return r; }
    precise float value = dot(colour1924,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    if (!qcm_af43_finite(value)) { r.issues=4u; return r; }
    r.value=value; r.computed=1u; return r;
}

qcm_af43_SurfaceSplit qcm_af43_surface_split(float3 colour3535, float scalar3544, float3 medium3541, uint r8_x_reload3578) {
    qcm_af43_SurfaceSplit r = qcm_af43_SurfaceSplit_make(((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),0u,0u);
    if (!qcm_af43_finite3(colour3535) || !qcm_af43_finite(scalar3544)
        || !qcm_af43_finite3(medium3541)) { r.issues=4u; return r; }
    precise float v3555 = scalar3544+asfloat(0xbdcccccdu);
    precise float v3556 = clamp(v3555,0.0,1.0);
    precise float v3557 = v3556*asfloat(0x3f8e38e4u);
    precise float v3558 = min(scalar3544,asfloat(0x3dcccccdu));
    precise float v3559 = 1.0-v3557; precise float v3560 = clamp(v3559,0.0,1.0);
    precise float3 v3561 = v3560*colour3535;
    precise float3 v3564 = clamp(v3561,((float3)(0.0)),((float3)(1.0)));
    precise float3 v3567 = v3557*colour3535;
    precise float3 v3570 = v3567+((float3)(v3558));
    precise float3 v3573 = clamp(v3570,((float3)(0.0)),((float3)(1.0)));
    precise float3 medium = medium3541;
    if ((r8_x_reload3578&131072u)!=0u) {
        precise float v3582 = max(v3564.y,v3564.z); precise float v3583 = max(v3564.x,v3582);
        precise float v3590 = 0.0;
        if (v3583>0.0) {
            int v3586 = asint(v3583);
            // Saturated positive v3583 has a nonnegative word in this branch.
            int v3587 = 2129859010-v3586;
            v3590=asfloat(v3587);
        }
        precise float3 v3591 = v3564*medium3541;
        medium=v3591*v3590;
        if (!qcm_af43_finite(v3590) || !qcm_af43_finite3(v3591)) { r.issues=4u; return r; }
    }
    if (!qcm_af43_finite(v3555) || !qcm_af43_finite(v3557)
        || !qcm_af43_finite3(v3561) || !qcm_af43_finite3(v3567)
        || !qcm_af43_finite3(v3570) || !qcm_af43_finite3(medium)) { r.issues=4u; return r; }
    r.diffuse3564=v3564; r.f0_3573=v3573; r.medium3598=medium;
    r.computed=1u; return r;
}

qcm_af43_AANormal qcm_af43_antialias_normal(float3 face_normal205) {
    qcm_af43_AANormal r = qcm_af43_AANormal_make(((float3)(0.0)),0u,0u);
    if (!qcm_af43_finite3(face_normal205)) { r.issues=4u; return r; }
    precise float v6112 = dot(face_normal205,face_normal205);
    if (!qcm_af43_finite(v6112) || v6112<=0.0) { r.issues=8u; return r; }
    precise float v6113 = rsqrt(v6112);
    precise float3 v6114 = v6113*face_normal205;
    if (!qcm_af43_finite(v6113) || !qcm_af43_finite3(v6114)) { r.issues=4u; return r; }
    r.value=v6114; r.computed=1u; return r;
}

qcm_af43_WordScalar qcm_af43_antialias_smoothness(float3 raw_unit_normal6114, float3 coarse_dx6118, float3 coarse_dy6124, float pixel_scale5428, float smoothness5420, uint3 derivative_tags) {
    qcm_af43_WordScalar r = qcm_af43_WordScalar_make(0.0,0u,0u);
    uint gate = qcm_af43_gate(derivative_tags,1u);
    if (gate!=0u) { r.issues=gate; return r; }
    if (!qcm_af43_finite3(raw_unit_normal6114) || !qcm_af43_finite3(coarse_dx6118)
        || !qcm_af43_finite3(coarse_dy6124) || !qcm_af43_finite(pixel_scale5428)
        || !qcm_af43_finite(smoothness5420)) { r.issues=4u; return r; }
    precise float v5459 = 1.0-smoothness5420;
    precise float v5460 = max(v5459,asfloat(0x3cf5c28fu));
    precise float v5461 = v5460*v5460;
    precise float v6117 = pixel_scale5428*asfloat(0x3eb504f3u);
    precise float3 v6130 = abs(coarse_dy6124)+abs(coarse_dx6118);
    precise float3 v6133 = v6130*v6117;
    precise float3 v6136 = v6133+raw_unit_normal6114;
    precise float v6139 = dot(v6136,v6136);
    if (!qcm_af43_finite(v6139) || v6139<=0.0) { r.issues=8u; return r; }
    precise float v6140 = rsqrt(v6139);
    precise float3 v6141 = v6140*v6136;
    precise float v6144 = dot(v6141,raw_unit_normal6114);
    precise float v6145 = v6144-1.0;
    precise float v6146 = v5461*v5461;
    precise float v6147 = v6145*asfloat(0x3c5e5bd8u);
    precise float v6148 = v6146-v6147;
    precise float v6149 = max(v6148,0.0);
    if (!qcm_af43_finite(v6149)) { r.issues=4u; return r; }
    if (v6149<=0.0) { r.issues=8u; return r; }
    precise float v6150 = log2(v6149);
    precise float v6151 = v6150*0.25;
    precise float v6152 = exp2(v6151);
    precise float v6153 = 1.0-v6152;
    if (!qcm_af43_finite(v5459) || !qcm_af43_finite(v5461)
        || !qcm_af43_finite(v6117) || !qcm_af43_finite3(v6130)
        || !qcm_af43_finite3(v6133) || !qcm_af43_finite3(v6136)
        || !qcm_af43_finite3(v6141) || !qcm_af43_finite(v6144)
        || !qcm_af43_finite(v6146) || !qcm_af43_finite(v6147)
        || !qcm_af43_finite(v6150) || !qcm_af43_finite(v6152)
        || !qcm_af43_finite(v6153)) { r.issues=4u; return r; }
    r.value=v6153; r.computed=1u; return r;
}


qcm_af43_InitialColour qcm_af43_InitialColour_make(float3 colour2644, uint computed, uint issues) { qcm_af43_InitialColour result_struct = {colour2644, computed, issues}; return result_struct; }
// A3358..3381: all seven Legacy half decodes execute, including packed E halves.
// E selection is not claimed here: admitted FLAGS9-clear leaves E phi zero.
qcm_af43_InitialColour qcm_af43_initial_colour(float3 colour2617, uint4 selected191_194) {
    qcm_af43_InitialColour r = qcm_af43_InitialColour_make(((float3)(0.0)),0u,0u);
    uint h2625 = selected191_194.x&65535u; uint h2627 = selected191_194.x>>16u;
    uint h2629 = selected191_194.y&65535u;
    uint h2633 = (selected191_194.z<<4u)&32752u;
    uint h2636 = (selected191_194.z>>7u)&32752u;
    uint h2639 = (selected191_194.z>>22u)<<5u;
    uint h2642 = selected191_194.w&65535u;
    if (!qcm_af43_half_domain(h2625) || !qcm_af43_half_domain(h2627)
        || !qcm_af43_half_domain(h2629) || !qcm_af43_half_domain(h2633)
        || !qcm_af43_half_domain(h2636) || !qcm_af43_half_domain(h2639)
        || !qcm_af43_half_domain(h2642)) { r.issues=16u; return r; }
    precise float v2626 = qcm_af43_half(h2625); precise float v2628 = qcm_af43_half(h2627);
    precise float v2630 = qcm_af43_half(h2629); precise float v2634 = qcm_af43_half(h2633);
    precise float v2637 = qcm_af43_half(h2636); precise float v2640 = qcm_af43_half(h2639);
    precise float v2643 = qcm_af43_half(h2642);
    precise float v2644 = v2626*colour2617.x; precise float v2645 = v2628*colour2617.y;
    precise float v2646 = v2630*colour2617.z;
    if (!qcm_af43_finite3(colour2617) || !qcm_af43_finite(v2634)
        || !qcm_af43_finite(v2637) || !qcm_af43_finite(v2640)
        || !qcm_af43_finite(v2643) || !qcm_af43_finite3(float3(v2644, v2645, v2646))) {
        r.issues=4u; return r;
    }
    r.colour2644=float3(v2644, v2645, v2646); r.computed=1u; return r;
}