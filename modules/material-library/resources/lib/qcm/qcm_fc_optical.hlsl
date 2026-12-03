// requires: qcm_fc_log_reference
// FC single-layer material consumers with current file coefficients.
// Source text 4f01f34d...9859; source-map.json identifies every operation span.
// Scene/decal/weather/light production is not replaced by a finished RGB input.
static const uint qcm_fc_MISSING =1u;
static const uint qcm_fc_QUALIFICATION =2u;
static const uint qcm_fc_NONFINITE =4u;
static const uint qcm_fc_DOMAIN =8u;
static const uint qcm_fc_UNSUPPORTED =16u;
// File validation and renderer residency are separate from frame-input qualification.
// Conditional resources follow the native layer consumer bits in every FC pass.
bool qcm_fc_source_ready() {
    return engine_source_record_validated()
        && engine_l0_color_is_resident() && engine_l0_normal_is_resident()
        && engine_fc_gate_is_resident() && engine_fc_prefix_is_resident()
        && ((params.l0_words.x&507904u)==0u || engine_fc_side_is_resident())
        && ((params.l0_words.x&8192u)==0u || engine_fc_tx_is_resident())
        && engine_fc_brdf_energy_is_resident()
        && ((params.l0_words.x&32768u)==0u || engine_fc_thin_film_is_resident());
}
struct qcm_FcDecoded {
    float4 side_half; // 1603,1643,1652,1664
    float4 film_relative; // 1657,1659,1670,1646
    float3 relative_rgb; // 1676,1679,1682
    float3 normal_half; // 1615,1619,1621
    float3 packed_e;
    uint computed; uint issues;
};struct qcm_FcLocal {
    float3 colour; float2 normal_xy; float s; float g; float o;
    float3 mfp; float3 tx; float3 relative_rgb;
    float thickness; float film; float extra_amount; float amount; float side_scalar;
    float auxiliary; float luma; uint computed; uint issues;
};struct qcm_FcSplit {
    float3 cd; float3 f0; float3 mfp; float3 tx;
    float g; uint computed; uint issues;
};struct qcm_FcFrame { float3 n; uint computed; uint issues; };struct qcm_FcRho { float rho; float roughness; uint computed; uint issues; };struct qcm_FcLobe { float3 value; float escape; float multiscatter; uint computed; uint issues; };struct qcm_FcTransport { float3 value; float amount_weight; uint computed; uint issues; };bool qcm_fc_finite(float x) { return (asuint(x)&0x7f800000u)!=0x7f800000u; }
bool qcm_fc_finite2(float2 x) { return qcm_fc_finite(x.x)&&qcm_fc_finite(x.y); }
bool qcm_fc_finite3(float3 x) { return qcm_fc_finite(x.x)&&qcm_fc_finite(x.y)&&qcm_fc_finite(x.z); }
bool qcm_fc_finite4(float4 x) { return qcm_fc_finite3(x.xyz)&&qcm_fc_finite(x.w); }
uint qcm_fc_gate(uint3 g, uint origin) {
    uint i = 0u;
    if (g.x!=1u) { i=i|qcm_fc_MISSING; }
    if (g.y!=1u||g.z!=origin) { i=i|qcm_fc_QUALIFICATION; }
    return i;
}
bool qcm_fc_bit(uint w, uint b) { return (w&(1u<<b))!=0u; }
float qcm_fc_byte(uint w, uint b) { return float((w>>(8u*b))&255u); }
float qcm_fc_c(uint bits) { return asfloat(bits); }
float qcm_fc_half(uint w) { return float2(f16tof32((w&65535u) & 65535u), f16tof32((w&65535u) >> 16u)).x; }
float3 qcm_fc_packed3(uint w) {
    return float3(qcm_fc_half((w<<4u)&32752u), qcm_fc_half((w>>7u)&32752u), qcm_fc_half((w>>22u)<<5u));
}
qcm_FcDecoded qcm_fc_decode(uint4 r86, uint4 r87, uint4 r90, uint4 r91, uint4 r92, uint4 r93) {
    qcm_FcDecoded r = (qcm_FcDecoded)0;
    // Original unconditional LegacyF16ToF32 operations: no FLAGS shortcut.
    precise float v1603 = qcm_fc_half((r87.z>>22u)<<5u);
    precise float v1615 = qcm_fc_half(r92.x>>16u);
    precise float v1619 = qcm_fc_half(r91.x&65535u);
    precise float v1621 = qcm_fc_half(r92.x&65535u);
    precise float v1643 = qcm_fc_half((r87.z<<4u)&32752u);
    precise float v1646 = qcm_fc_byte(r86.z,3u)*qcm_fc_c(0x3b808081u);
    precise float v1652 = qcm_fc_half((r86.w>>22u)<<5u);
    precise float v1657 = qcm_fc_half(r87.w&65535u);
    precise float v1659 = qcm_fc_half(r87.w>>16u);
    precise float v1664 = qcm_fc_half(r90.w&65535u);
    precise float v1670 = qcm_fc_byte(r87.x,3u)*qcm_fc_c(0x3b808081u);
    precise float v1676 = qcm_fc_half((r93.y<<4u)&32752u);
    precise float v1679 = qcm_fc_half((r93.y>>7u)&32752u);
    precise float v1682 = qcm_fc_half((r93.y>>22u)<<5u);
    // Earlier packed local E decode is retained although accepted FLAGS bit9 is clear.
    precise float3 packed_e = qcm_fc_packed3(r87.y);
    r.side_half=float4(v1603, v1643, v1652, v1664);
    r.film_relative=float4(v1657, v1659, v1670, v1646);
    r.relative_rgb=float3(v1676, v1679, v1682);
    r.normal_half=float3(v1615, v1619, v1621); r.packed_e=packed_e;
    if (!qcm_fc_finite4(r.side_half)||!qcm_fc_finite4(r.film_relative)||!qcm_fc_finite3(r.relative_rgb)
        ||!qcm_fc_finite3(r.normal_half)||!qcm_fc_finite3(packed_e)) {
        r.issues=qcm_fc_NONFINITE; return r;
    }
    r.computed=1u; return r;
}
qcm_FcLocal qcm_fc_colour(uint4 words, uint4 r86, uint4 r88, float4 c) {
    qcm_FcLocal r = (qcm_FcLocal)0;
    uint flags = words.x;uint exec = words.y;
    // Basic C/N and the declared Side kernel are implemented. The masks
    // name missing material-role/UV/instance branches, not captured words.
    // EXEC21 is consumed by the real amount formula; later blend/update bits
    // do not choose a different mother shader in this single-layer program.
    if ((flags&0x00010180u)!=0x00010180u || (flags&0xf0241e00u)!=0u
        || (exec&8192u)==0u || (exec&0x4f420740u)!=0u) {r.issues=qcm_fc_UNSUPPORTED;return r;}
    if (!qcm_fc_finite4(c)) {r.issues=qcm_fc_NONFINITE;return r;}
    if (any(c<((float4)(0.0)))||any(c>((float4)(1.0)))) {r.issues=qcm_fc_DOMAIN;return r;}
    // FLAGS12 clear -> mask1818=1; EXEC25 clear -> actual selected R88.x tint.
    precise float3 tint = float3(qcm_fc_byte(r88.x,0u), qcm_fc_byte(r88.x,1u), qcm_fc_byte(r88.x,2u))*qcm_fc_c(0x3b808081u);
    precise float3 squared = tint*tint;
    precise float3 delta = squared-((float3)(1.0));
    precise float3 masked = 1.0*delta;
    precise float3 factor = masked+((float3)(1.0));
    r.colour=factor*c.rgb;
    precise float v1825 = c.a*qcm_fc_byte(r86.x,0u);
    precise float v1826 = v1825+qcm_fc_byte(r86.x,1u);
    r.s=v1826*qcm_fc_c(0x3b808080u);
    precise float luma = dot(r.colour,float3(qcm_fc_c(0x3e59b3d0u), qcm_fc_c(0x3f371759u), qcm_fc_c(0x3d93dd98u)));
    r.luma=luma;
    precise float aux_scaled = luma*qcm_fc_byte(r86.z,1u);
    precise float aux_bias = aux_scaled+qcm_fc_byte(r86.z,0u);
    r.auxiliary=clamp(aux_bias*qcm_fc_c(0x3b808081u),0.0,1.0);
    if (!qcm_fc_finite3(r.colour)||!qcm_fc_finite(r.s)||!qcm_fc_finite(luma)||!qcm_fc_finite(r.auxiliary)) {r.issues=qcm_fc_NONFINITE;return r;}
    r.computed=1u;return r;
}
qcm_FcLocal qcm_fc_normal(uint4 r86, float4 n, qcm_FcLocal incoming) {
    if (incoming.computed!=1u||incoming.issues!=0u) {return incoming;}
    qcm_FcLocal r = incoming;
    if (!qcm_fc_finite4(n)) {r.issues=qcm_fc_NONFINITE;return r;}
    if (any(n<((float4)(0.0)))||any(n>((float4)(1.0)))) {r.issues=qcm_fc_DOMAIN;return r;}
    precise float v1990 = qcm_fc_byte(r86.y,2u)*qcm_fc_c(0x3b808080u);
    precise float v1991 = n.r*qcm_fc_byte(r86.y,0u);
    precise float v1992 = v1991+qcm_fc_byte(r86.y,1u);
    precise float v1993 = v1992*qcm_fc_c(0x3b808080u);
    precise float v1994 = n.g-0.5; precise float v1995 = n.a-0.5;
    precise float v1996 = v1994*v1990; precise float v1997 = v1995*v1990;
    precise float v1998 = v1996+0.5; precise float v1999 = v1997+0.5;
    precise float v2000 = v1998*2.0; precise float v2001 = v2000-1.0;
    precise float v2002 = v1999*2.0; precise float v2003 = v2002-1.0;
    precise float v2004 = v2001+v2003; precise float v2005 = v2004*0.5;
    precise float v2006 = v2001-v2003; precise float v2007 = v2006*0.5;
    precise float v2009 = 1.0-abs(v2005); precise float v2011 = v2009-abs(v2007);
    precise float v2012 = dot(float3(v2005, v2007, v2011),float3(v2005, v2007, v2011));
    if (!qcm_fc_finite(v2012)||v2012<=0.0) { r.issues=qcm_fc_DOMAIN;return r; }
    precise float v2013 = rsqrt(v2012);
    precise float v2014 = v2005*v2013; precise float v2015 = v2007*v2013;
    r.normal_xy=float2(dot(float2(v2014, v2015),float2(1.0, 0.0)), dot(float2(v2014, v2015),float2(0.0, 1.0)));
    r.g=v1993; r.o=n.b;
    if (!qcm_fc_finite2(r.normal_xy)||!qcm_fc_finite(r.g)) {r.issues=qcm_fc_NONFINITE;return r;}
    r.computed=1u;return r;
}
qcm_FcLocal qcm_fc_side(uint4 words, uint4 r86, qcm_FcDecoded d, float4 side, qcm_FcLocal incoming) {
    if (incoming.computed!=1u||incoming.issues!=0u) {return incoming;}
    qcm_FcLocal r = incoming;
    uint flags = words.x;uint exec = words.y;
    if (d.computed!=1u||d.issues!=0u) {r.issues=d.issues|qcm_fc_MISSING;return r;}
    if (!qcm_fc_finite4(side)) {r.issues=qcm_fc_NONFINITE;return r;}
    if (any(side<((float4)(0.0)))||any(side>((float4)(1.0)))) {r.issues=qcm_fc_DOMAIN;return r;}
    precise float v2041 = select(qcm_fc_bit(flags,24u), 1.0, side.r);
    precise float v2042 = select(qcm_fc_bit(flags,24u), 1.0, side.b);
    precise float v2044 = select(qcm_fc_bit(flags,24u), side.b, side.g);
    precise float v2045 = select(qcm_fc_bit(flags,24u), side.r, side.g);
    precise float v2046 = qcm_fc_byte(r86.z,2u)*qcm_fc_c(0x3c008081u);
    r.mfp=float3(v2045*v2046, side.g*v2046, v2044*v2046);
    r.thickness=qcm_fc_c(0x3b808081u);
    if (qcm_fc_bit(flags,14u)) { r.thickness=max(side.a*d.side_half.y,qcm_fc_c(0x3b808081u)); }
    if (qcm_fc_bit(flags,17u)) {
        r.amount=d.film_relative.w*v2041;
        precise float v2061 = v2042*d.side_half.w;
        r.extra_amount=select(qcm_fc_bit(exec,21u), v2061, d.side_half.w);
    }
    precise float v2066 = v2042*d.side_half.z;
    r.side_scalar=select(qcm_fc_bit(flags,18u), v2066, 0.0);
    if (qcm_fc_bit(flags,15u)) {
        precise float v2070 = v2042*d.film_relative.x; precise float v2071 = v2070+d.film_relative.y;
        r.film=select(v2042>0.0, v2071, 0.0);
    }
    precise float luma = r.luma;
    precise float3 relative = ((float3)(1.0));
    if (luma>qcm_fc_c(0x33ff8cf1u)) {
        precise float v2077 = 1.0/luma;
        relative=clamp(float3(v2077*r.colour.r, v2077*r.colour.g, v2077*r.colour.b),((float3)(0.0)),((float3)(1.0)));
    }
    precise float3 v2088 = relative-d.relative_rgb;
    precise float3 v2091 = v2088*d.film_relative.z;
    r.relative_rgb=v2091+d.relative_rgb;
    if (!qcm_fc_finite3(r.mfp)||!qcm_fc_finite3(r.relative_rgb)||!qcm_fc_finite(r.thickness)||!qcm_fc_finite(r.amount)||!qcm_fc_finite(r.extra_amount)||!qcm_fc_finite(r.film)) {r.issues=qcm_fc_NONFINITE;return r;}
    r.computed=1u;return r;
}
qcm_FcLocal qcm_fc_tx(uint4 words, uint4 r87, uint4 prefix, float3 tx_sample, qcm_FcLocal incoming) {
    if (incoming.computed!=1u||incoming.issues!=0u) {return incoming;}
    qcm_FcLocal r = incoming;
    uint flags = words.x;
    if (!qcm_fc_finite3(tx_sample)) {r.issues=qcm_fc_NONFINITE;return r;}
    if (any(tx_sample<((float3)(0.0)))||any(tx_sample>((float3)(1.0)))) {r.issues=qcm_fc_DOMAIN;return r;}
    precise float3 v2162 = ((float3)(0.0));
    if (qcm_fc_bit(flags,13u)) {
        precise float3 t = float3(qcm_fc_byte(r87.x,0u), qcm_fc_byte(r87.x,1u), qcm_fc_byte(r87.x,2u))*qcm_fc_c(0x3b808081u);
        // Original t² then sampled Tx, not t*(sample*t).
        precise float3 t2 = t*t; v2162=t2*tx_sample;
    }
    precise float v2169 = select(qcm_fc_bit(prefix.y,22u), r.thickness, 1.0);
    precise float v2174 = qcm_fc_half((r87.z>>7u)&32752u);
    precise float v2175 = v2169*v2174;
    if (!qcm_fc_finite(v2175)||v2175<=0.0) { r.issues=qcm_fc_DOMAIN;return r; }
    // Approved reference always executes all three channel Log/multiply/Exp operations.
    qcm_FcLogReferenceRGB transformed = qcm_fc_lr_chain(v2162,v2175,1u,1u,1u);
    r.issues=transformed.issues;
    if (transformed.computed!=1u||r.issues!=0u) { return r; }
    r.tx=transformed.value;
    r.computed=1u;return r;
}
qcm_FcFrame qcm_fc_frame(float2 xy, float3 raw_n, float4 tangent, bool front, uint prefix_y) {
    qcm_FcFrame r = (qcm_FcFrame)0;
    if (!qcm_fc_finite2(xy)||!qcm_fc_finite3(raw_n)||!qcm_fc_finite4(tangent)) { r.issues=qcm_fc_NONFINITE;return r; }
    precise float face_sign = select(front, 1.0, -1.0);
    precise float3 source_n = raw_n*face_sign;
    precise float3 raw_b = cross(raw_n,tangent.xyz)*tangent.w;
    precise float v2820 = dot(xy,xy); precise float v2821 = v2820*qcm_fc_c(0x3f19999au); precise float v2822 = 1.0-v2821;
    precise float v2823 = dot(float3(xy, v2822),float3(xy, v2822));
    if (!qcm_fc_finite(v2823)||v2823<=0.0) { r.issues=qcm_fc_DOMAIN;return r; }
    precise float rs = rsqrt(v2823); precise float3 local = float3(xy.x*rs, xy.y*rs, v2822*rs);
    bool turn = qcm_fc_bit(prefix_y,12u)&&face_sign<0.0;
    precise float sign_t = select(turn, -1.0, 1.0);
    precise float3 t = tangent.xyz*sign_t; precise float3 b = raw_b*sign_t;
    precise float3 tx = t*local.x; precise float3 nz = source_n*local.z; precise float3 tn = tx+nz; precise float3 by = b*local.y;
    precise float3 world = tn+by; precise float len = dot(world,world);
    if (!qcm_fc_finite(len)||len<=0.0) { r.issues=qcm_fc_DOMAIN;return r; }
    r.n=world*rsqrt(len);
    if (!qcm_fc_finite3(r.n)) { r.issues=qcm_fc_NONFINITE;return r; }
    r.computed=1u;return r;
}
qcm_FcSplit qcm_fc_split(float3 c, float s, float g, float3 mfp, float3 tx, float thickness, uint4 prefix) {
    qcm_FcSplit r = (qcm_FcSplit)0;
    if (!qcm_fc_finite3(c)||!qcm_fc_finite(s)||!qcm_fc_finite(g)||!qcm_fc_finite3(mfp)||!qcm_fc_finite3(tx)||!qcm_fc_finite(thickness)) {
        r.issues=qcm_fc_NONFINITE;return r;
    }
    precise float v3743 = s+qcm_fc_c(0xbdcccccdu); precise float v3744 = clamp(v3743,0.0,1.0);
    precise float v3745 = v3744*qcm_fc_c(0x3f8e38e4u); precise float v3746 = min(s,qcm_fc_c(0x3dcccccdu));
    precise float v3747 = 1.0-v3745; precise float v3748 = clamp(v3747,0.0,1.0);
    r.cd=clamp(v3748*c,((float3)(0.0)),((float3)(1.0)));
    precise float3 v3755 = v3745*c; precise float3 v3758 = v3755+((float3)(v3746));
    r.f0=clamp(v3758,((float3)(0.0)),((float3)(1.0))); r.g=clamp(g,0.0,1.0);
    r.mfp=mfp;
    if (qcm_fc_bit(prefix.x,17u)) {
        precise float v3770 = max(r.cd.g,r.cd.b); precise float v3771 = max(r.cd.r,v3770); precise float v3778 = 0.0;
        if (v3771>0.0) {
            int bits = asint(v3771);
            // Accepted positive Cd <= 1 makes the original signed nsw subtraction defined.
            if (bits<0||bits>2129859010) { r.issues=qcm_fc_DOMAIN;return r; }
            v3778=asfloat(2129859010-bits);
        }
        precise float3 v3779 = r.cd*mfp; r.mfp=v3779*v3778;
    }
    r.tx=tx;
    if (!qcm_fc_bit(prefix.y,22u)) {
        precise float3 v3793 = r.cd+((float3)(qcm_fc_c(0xbea8f5c3u)));
        precise float3 v3796 = v3793*v3793; precise float3 v3799 = v3796*v3796;
        precise float3 v3800 = v3799*100.0; precise float3 v3805 = v3800+((float3)(3.5));
        precise float3 v3808 = max(r.mfp,((float3)(qcm_fc_c(0x38800000u))));
        precise float3 q = v3805/v3808;
        precise float v3814 = thickness*qcm_fc_c(0xbfb8aa3bu);
        precise float v3815 = q.r*v3814; precise float v3816 = exp2(v3815); precise float v3817 = v3816*0.25;
        precise float v3818 = thickness*qcm_fc_c(0xbef6384fu);
        precise float v3819 = q.r*v3818; precise float v3820 = exp2(v3819); precise float v3821 = v3820*0.75;
        precise float v3822 = q.g*v3814; precise float v3823 = exp2(v3822); precise float v3824 = v3823*0.25;
        precise float v3825 = q.g*v3818; precise float v3826 = exp2(v3825); precise float v3827 = v3826*0.75;
        precise float v3828 = q.b*v3814; precise float v3829 = exp2(v3828); precise float v3830 = v3829*0.25;
        precise float v3831 = q.b*v3818; precise float v3832 = exp2(v3831); precise float v3833 = v3832*0.75;
        r.tx=float3(v3821+v3817, v3827+v3824, v3833+v3830);
    }
    if (!qcm_fc_finite3(r.cd)||!qcm_fc_finite3(r.f0)||!qcm_fc_finite3(r.mfp)||!qcm_fc_finite3(r.tx)) {
        r.issues=qcm_fc_NONFINITE;return r;
    }
    r.computed=1u;return r;
}
qcm_FcRho qcm_fc_rho(float g, float3 raw_n, float3 normalised_n, float3 dx, float3 dy, float stable9_z) {
    qcm_FcRho r = (qcm_FcRho)0;
    if (!qcm_fc_finite(g)||!qcm_fc_finite3(raw_n)||!qcm_fc_finite3(normalised_n)||!qcm_fc_finite3(dx)||!qcm_fc_finite3(dy)||!qcm_fc_finite(stable9_z)
        ||dot(raw_n,raw_n)<=0.0) { r.issues=qcm_fc_NONFINITE;return r; }
    precise float v5716 = 1.0-g; precise float v5717 = max(v5716,qcm_fc_c(0x3cf5c28fu)); precise float v5718 = v5717*v5717;
    precise float v6374 = stable9_z*qcm_fc_c(0x3eb504f3u);
    precise float3 v6387 = abs(dy)+abs(dx); precise float3 v6390 = v6387*v6374; precise float3 v6393 = v6390+normalised_n;
    precise float len = dot(v6393,v6393);
    if (!qcm_fc_finite(len)||len<=0.0) { r.issues=qcm_fc_DOMAIN;return r; }
    precise float rs = rsqrt(len); precise float3 expanded = float3(rs*v6393.x, v6393.y*rs, v6393.z*rs);
    precise float v6401 = dot(expanded,normalised_n); precise float v6402 = v6401-1.0; precise float v6403 = v5718*v5718;
    precise float v6404 = v6402*qcm_fc_c(0x3c5e5bd8u); precise float v6405 = v6403-v6404; precise float v6406 = max(v6405,0.0);
    qcm_FcLogReferenceValue lg = qcm_fc_lr_log(v6406); qcm_FcLogReferenceValue mul = qcm_fc_lr_multiply(lg,0.25,true); qcm_FcLogReferenceValue ex = qcm_fc_lr_exp(mul);
    r.issues=ex.issues;
    if (r.issues!=0u) {return r;}
    r.rho=1.0-ex.value; r.roughness=ex.value;
    if (!qcm_fc_finite(r.rho)||!qcm_fc_finite(r.roughness)) {r.issues=qcm_fc_NONFINITE;return r;}
    r.computed=1u;return r;
}
qcm_FcLobe qcm_fc_lobe(float3 f0, float2 ba, float film, float3 film_rgb) {
    qcm_FcLobe r = (qcm_FcLobe)0;
    if (!qcm_fc_finite3(f0)||!qcm_fc_finite2(ba)||!qcm_fc_finite(film)||!qcm_fc_finite3(film_rgb)) {r.issues=qcm_fc_NONFINITE;return r;}
    precise float3 v7250 = ba.x*f0; precise float3 v7253 = v7250+((float3)(ba.y)); precise float v7256 = ba.x+ba.y;
    r.value=v7253;
    if (film>0.0) {
        precise float3 v7263 = film_rgb-((float3)(0.5)); precise float3 v7266 = ((float3)(1.0))-f0;
        precise float3 v7269 = f0*4.0; precise float3 v7270 = v7269*v7266; precise float3 v7271 = v7270*v7263;
        r.value=clamp(v7271+v7253,((float3)(0.0)),((float3)(1.0)));
    }
    if (v7256==0.0) {r.issues=qcm_fc_DOMAIN;return r;}
    precise float v7288 = 1.0/v7256; r.multiscatter=v7288-1.0;
    precise float v7290 = max(r.value.g,r.value.b); precise float v7291 = max(r.value.r,v7290); r.escape=1.0-v7291;
    if (!qcm_fc_finite3(r.value)||!qcm_fc_finite(r.escape)||!qcm_fc_finite(r.multiscatter)) {r.issues=qcm_fc_NONFINITE;return r;}
    r.computed=1u;return r;
}
qcm_FcTransport qcm_fc_transport(float3 tx, float ndv, float extra, float amount, float escape, float coverage, uint prefix_y) {
    qcm_FcTransport r = (qcm_FcTransport)0;
    if (!qcm_fc_finite3(tx)||!qcm_fc_finite(ndv)||!qcm_fc_finite(extra)||!qcm_fc_finite(amount)||!qcm_fc_finite(escape)||!qcm_fc_finite(coverage)) {
        r.issues=qcm_fc_NONFINITE;return r;
    }
    if (ndv<0.0||ndv>1.0) {r.issues=qcm_fc_DOMAIN;return r;}
    precise float v9819 = 1.0-ndv; int v9822 = asint(v9819); precise float v9823 = float(v9822);
    precise float v9927 = extra*4.0; precise float v9928 = 5.0-v9927;
    precise float v9929 = extra*qcm_fc_c(0x4f7dfc4au); precise float v9930 = v9929+qcm_fc_c(0xcf7dfc4au);
    precise float v9931 = v9823*v9928; precise float v9932 = v9930+v9931;
    // Mandatory fptosi is evaluated even when the real amount byte is zero.
    if (!qcm_fc_finite(v9932)||v9932< -2147483648.0||v9932>=2147483648.0) {r.issues=qcm_fc_DOMAIN;return r;}
    int v9933 = int(v9932); precise float v9934 = asfloat(v9933);
    if (!qcm_fc_finite(v9934)) {r.issues=qcm_fc_NONFINITE;return r;}
    precise float v9935 = clamp(v9934,0.0,1.0); precise float v9936 = v9935*amount; r.amount_weight=v9936;
    precise float v9943 = 1.0-v9936; precise float v9944 = v9943*escape;
    precise float3 transformed = tx;
    if (qcm_fc_bit(prefix_y,22u)) {
        precise float v9965 = max(ndv,qcm_fc_c(0x3a83126fu)); precise float v9966 = 1.0/v9965;
        if (!qcm_fc_finite(v9966)||v9966<=0.0) {r.issues=qcm_fc_DOMAIN;return r;}
        qcm_FcLogReferenceValue v9967 = qcm_fc_lr_log(tx.r);qcm_FcLogReferenceValue v9968 = qcm_fc_lr_log(tx.g);qcm_FcLogReferenceValue v9969 = qcm_fc_lr_log(tx.b);
        qcm_FcLogReferenceValue v9970 = qcm_fc_lr_multiply(v9967,v9966,true);qcm_FcLogReferenceValue v9971 = qcm_fc_lr_multiply(v9968,v9966,true);qcm_FcLogReferenceValue v9972 = qcm_fc_lr_multiply(v9969,v9966,true);
        qcm_FcLogReferenceValue v9973 = qcm_fc_lr_exp(v9970);qcm_FcLogReferenceValue v9974 = qcm_fc_lr_exp(v9971);qcm_FcLogReferenceValue v9975 = qcm_fc_lr_exp(v9972);
        r.issues=v9973.issues|v9974.issues|v9975.issues;
        if (r.issues!=0u) {return r;}
        transformed=float3(max(v9973.value,0.0), max(v9974.value,0.0), max(v9975.value,0.0));
    }
    precise float3 v9983 = transformed*v9944; precise float3 v9986 = v9983-((float3)(1.0)); precise float3 v9989 = v9986*coverage;
    r.value=v9989+((float3)(1.0));
    if (!qcm_fc_finite3(r.value)||!qcm_fc_finite(r.amount_weight)) {r.issues=qcm_fc_NONFINITE;return r;}
    r.computed=1u;return r;
}