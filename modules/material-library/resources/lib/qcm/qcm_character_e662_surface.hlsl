// Own e6626482 finite static-layer/no-camo-match material reference.
// Source anchors E refer only to the frozen own DXIL text. No native GPU claim.
// Actual file words and authored runtime inputs have independent qualifications.
static const uint qcm_e662_MISSING = 1u;
static const uint qcm_e662_NONFINITE = 2u;
static const uint qcm_e662_DOMAIN = 4u;
static const uint qcm_e662_UNSUPPORTED = 8u;
bool qcm_e662_finite(float x) { return (asuint(x)&0x7f800000u)!=0x7f800000u; }
bool qcm_e662_finite2(float2 x) { return qcm_e662_finite(x.x)&&qcm_e662_finite(x.y); }
bool qcm_e662_finite3(float3 x) { return qcm_e662_finite2(x.xy)&&qcm_e662_finite(x.z); }
bool qcm_e662_finite4(float4 x) { return qcm_e662_finite3(x.xyz)&&qcm_e662_finite(x.w); }
uint qcm_e662_authored(uint3 g) {
    if (g.x!=1u || g.y!=1u) { return qcm_e662_MISSING; }
    if (g.z!=1u) { return qcm_e662_UNSUPPORTED; }
    return 0u;
}
// Strict normal/zero half domain; subnormal/native-fast behavior stays open.
uint qcm_e662_half_issue(uint bits) {
    uint e = (bits>>10u)&31u;
    if (e==31u) { return qcm_e662_NONFINITE; }
    if (e==0u && (bits&1023u)!=0u) { return qcm_e662_DOMAIN; }
    return 0u;
}
float qcm_e662_half(uint bits) { return float2(f16tof32((bits&65535u) & 65535u), f16tof32((bits&65535u) >> 16u)).x; }
float2 qcm_e662_h2(uint word) { return float2(qcm_e662_half(word), qcm_e662_half(word>>16u)); }
float3 qcm_e662_h3(uint word) {
    return float3(qcm_e662_half((word<<4u)&32752u), qcm_e662_half((word>>7u)&32752u), qcm_e662_half((word>>22u)<<5u));
}
float3 qcm_e662_byte3(uint word) {
    return float3(float(word&255u), float((word>>8u)&255u), float((word>>16u)&255u));
}
struct qcm_E662Plan {
    uint4 words; uint4 r86; uint4 r87; uint4 r88; uint4 r89;
    uint4 r90; uint4 r91; uint4 r93; uint4 r95;
    float3 tint2129; float3 packed_e1994; float2 uv_offset2147;
    float3 colour_reference2724; float3 tint2739; float3 colour_slopes2754;
    float e_red2778; float g_threshold2790; float g_bias2794; float g_gain2796;
    float film2822; float2 aux2827; float threshold2834; float3 side_colour2846;
    uint computed; uint issues;
};
qcm_E662Plan qcm_e662_prepare(uint4 words, uint4 r86, uint4 r87, uint4 r88, uint4 r89, uint4 r90, uint4 r91, uint4 r93, uint4 r95, float cb30_x, uint4 raw77_first, uint4 raw77_second, uint selected195, uint overlay199) {
    qcm_E662Plan p = (qcm_E662Plan)0;
    p.words=words; p.r86=r86; p.r87=r87; p.r88=r88; p.r89=r89;
    p.r90=r90; p.r91=r91; p.r93=r93; p.r95=r95;
    // Original E2515..2997: nonlinear weight, instance emission/tint/offset,
    // auxiliary source coordinates and alternate UV frame need independent
    // producers. E3037..3229 UV scale/angle/offset/atlas/clamp are implemented;
    // neutral authored values and unused execution bits do not qualify a child.
    if ((words.y&8192u)==0u || (words.y&0x0f400340u)!=0u
        || (words.x&0xe0601200u)!=0u || (words.x&384u)!=384u) {
        p.issues=qcm_e662_UNSUPPORTED; return p;
    }
    if (!qcm_e662_finite(cb30_x)) { p.issues=qcm_e662_NONFINITE; return p; }
    // E2560..2576 packed E decode then scene cb30.x scale, even flags bit9 clear.
    p.packed_e1994=qcm_e662_h3(r87.y);
    precise float3 e1996 = p.packed_e1994*cb30_x;
    p.packed_e1994=e1996;
    // E2579..2605 and E2674..2699 are distinct executed raw reloads.
    if (overlay199>1u) { p.issues=qcm_e662_DOMAIN; return p; }
    if (overlay199==1u) {
        precise float h2000 = qcm_e662_half(selected195);
        precise float raw2004 = asfloat(raw77_first.w);
        precise float scalar2005 = raw2004*h2000;
        precise float3 rgb2009 = asfloat(raw77_first.xyz);
        precise float3 rgb2012 = scalar2005*rgb2009;
        precise float3 rgb2015 = rgb2012+e1996;
        precise float h2086 = qcm_e662_half(selected195);
        precise float raw2090 = asfloat(raw77_second.w);
        precise float scalar2091 = raw2090*h2086;
        precise float3 rgb2095 = asfloat(raw77_second.xyz);
        precise float3 rgb2098 = scalar2091*rgb2095;
        p.packed_e1994=rgb2098+rgb2015;
        p.issues|=qcm_e662_half_issue(selected195);
        if (!qcm_e662_finite4(asfloat(raw77_first))
            ||!qcm_e662_finite4(asfloat(raw77_second))
            ||!qcm_e662_finite(scalar2005)||!qcm_e662_finite3(rgb2012)||!qcm_e662_finite3(rgb2015)
            ||!qcm_e662_finite(scalar2091)||!qcm_e662_finite3(rgb2098)||!qcm_e662_finite3(p.packed_e1994)) {
            p.issues|=qcm_e662_NONFINITE;
        }
    }
    // E2596..2607 static tint; instance overrides are inactive for exec0x2000.
    p.tint2129=qcm_e662_byte3(r88.x)*asfloat(0x3b808081u);
    p.uv_offset2147=qcm_e662_h2(words.w);
    // Mandatory decodes E3425..3502 and E3523..3558.
    p.colour_reference2724=qcm_e662_byte3(r88.y)*asfloat(0x3b808081u);
    p.tint2739=qcm_e662_byte3(r88.x)*asfloat(0x3b808081u);
    p.colour_slopes2754=float3(qcm_e662_h2(r88.z), qcm_e662_half(r88.w));
    p.e_red2778=qcm_e662_half((r87.z>>22u)<<5u);
    p.g_threshold2790=qcm_e662_half(r89.x>>16u);
    p.g_bias2794=qcm_e662_half(r89.y);
    p.g_gain2796=qcm_e662_half(r89.x);
    p.film2822=qcm_e662_half((r86.w>>22u)<<5u);
    p.aux2827=qcm_e662_h2(r87.w);
    p.threshold2834=qcm_e662_half(r90.w);
    p.side_colour2846=qcm_e662_h3(r93.y);
    uint hi = qcm_e662_half_issue((r87.y<<4u)&32752u)|qcm_e662_half_issue((r87.y>>7u)&32752u)
        |qcm_e662_half_issue((r87.y>>22u)<<5u)|qcm_e662_half_issue(words.w)|qcm_e662_half_issue(words.w>>16u)
        |qcm_e662_half_issue(r88.z)|qcm_e662_half_issue(r88.z>>16u)|qcm_e662_half_issue(r88.w)
        |qcm_e662_half_issue((r87.z>>22u)<<5u)|qcm_e662_half_issue(r89.x>>16u)
        |qcm_e662_half_issue(r89.y)|qcm_e662_half_issue(r89.x)|qcm_e662_half_issue((r86.w>>22u)<<5u)
        |qcm_e662_half_issue(r87.w)|qcm_e662_half_issue(r87.w>>16u)|qcm_e662_half_issue(r90.w)
        |qcm_e662_half_issue((r93.y<<4u)&32752u)|qcm_e662_half_issue((r93.y>>7u)&32752u)
        |qcm_e662_half_issue((r93.y>>22u)<<5u);
    p.issues|=hi;
    if (!qcm_e662_finite3(e1996)) { p.issues|=qcm_e662_NONFINITE; }
    if (p.issues==0u) { p.computed=1u; }
    return p;
}
struct qcm_E662UV { float2 coordinate2571; uint issues;};
// Pure UV math preserves true output storage on a varying failure. The caller
// performs every selected implicit sample before consuming these issues.
qcm_E662UV qcm_e662_uv(qcm_E662Plan p, float2 uv95, float time504w, uint control2047, int index2151) {
    qcm_E662UV r = (qcm_E662UV)0;
    r.issues=p.issues;
    precise float converted2154 = float(index2151);
    precise float index2155 = select((control2047&32u)!=0u, converted2154, -1.0);
    // E3043..3102: every original half decode stays executed, including unused
    // atlas/time/parallax controls for the selected unit-atlas/no-parallax path.
    precise float3 packed2412 = qcm_e662_h3(p.words.z);
    precise float2 scale2412 = packed2412.xy;
    precise float angle2418 = packed2412.z;
    precise float2 centred2423 = qcm_e662_h2(p.r89.w);
    precise float2 atlas2432 = float2(float((p.r86.x>>16u)&255u), float(p.r86.x>>24u));
    precise float2 scroll2438 = qcm_e662_h2(p.r89.z);
    precise float rate2445 = qcm_e662_half(p.r88.w>>16u);
    precise float phase2450 = qcm_e662_half(p.r95.x);
    precise float angular2455 = qcm_e662_half(p.r89.y>>16u);
    precise float parallax2460 = qcm_e662_half(p.r91.x);
    r.issues|=qcm_e662_half_issue((p.words.z<<4u)&32752u)|qcm_e662_half_issue((p.words.z>>7u)&32752u)
        |qcm_e662_half_issue((p.words.z>>22u)<<5u)|qcm_e662_half_issue(p.r89.w)|qcm_e662_half_issue(p.r89.w>>16u)
        |qcm_e662_half_issue(p.r89.z)|qcm_e662_half_issue(p.r89.z>>16u)|qcm_e662_half_issue(p.r88.w>>16u)
        |qcm_e662_half_issue(p.r95.x)|qcm_e662_half_issue(p.r89.y>>16u)|qcm_e662_half_issue(p.r91.x);
    precise float2 time_scroll2467 = time504w*scroll2438;
    precise float2 fract2468 = frac(time_scroll2467);
    precise float2 offset2469 = fract2468+p.uv_offset2147;
    precise float angular2473 = time504w*angular2455;
    precise float phase2474 = frac(angular2473);
    precise float radians2475 = phase2474*asfloat(0x40c90fdbu);
    precise float angle2476 = radians2475+angle2418;
    precise float sine2477 = sin(angle2476);
    precise float cosine2478 = cos(angle2476);
    precise float negative2479 = -sine2477;
    precise float2 centred2521 = uv95-((float2)(0.5));
    precise float2 scaled2523 = centred2521*centred2423;
    precise float2 restored2525 = scaled2523+((float2)(0.5));
    precise float2 tiled2527 = restored2525*scale2412;
    precise float x2529 = tiled2527.x*cosine2478;
    precise float x2530 = mad(negative2479,tiled2527.y,x2529);
    precise float y2531 = tiled2527.x*sine2477;
    precise float y2532 = mad(cosine2478,tiled2527.y,y2531);
    precise float2 coordinate2533 = offset2469+float2(x2530, y2532);
    precise float2 coordinate2565 = coordinate2533;
    if (atlas2432.x>1.0 || atlas2432.y>1.0) {
        precise float selected2548 = index2155;
        if (index2155<0.0) {
            precise float time2541 = time504w*rate2445;
            precise float phase2542 = time2541+phase2450;
            precise float cycle2543 = frac(phase2542);
            precise float count2544 = atlas2432.x*atlas2432.y;
            precise float index2545 = count2544*cycle2543;
            selected2548=floor(index2545);
            if (!qcm_e662_finite(time2541)||!qcm_e662_finite(phase2542)||!qcm_e662_finite(count2544)
                ||!qcm_e662_finite(index2545)) { r.issues|=qcm_e662_NONFINITE; }
        }
        // Original quotient/rem-sign expression, not a generic integer mod.
        if (atlas2432.x<=0.0 || atlas2432.y<=0.0) { r.issues|=qcm_e662_DOMAIN; }
        precise float quotient2549 = selected2548/atlas2432.x;
        precise float neg2550 = -quotient2549;
        bool sign2551 = quotient2549>=neg2550;
        precise float abs2552 = abs(quotient2549);
        precise float frac2553 = frac(abs2552);
        precise float signed2555 = select(sign2551, frac2553, -frac2553);
        precise float column2556 = signed2555*atlas2432.x;
        precise float row2557 = floor(quotient2549);
        precise float2 frac2558 = frac(coordinate2533);
        precise float2 shifted2560 = frac2558+float2(column2556, row2557);
        coordinate2565=shifted2560/atlas2432;
        if (!qcm_e662_finite(quotient2549)||!qcm_e662_finite2(shifted2560)) { r.issues|=qcm_e662_NONFINITE; }
    }
    // Original E3225..3229 consumes current EXEC30 after the atlas operation.
    r.coordinate2571=select((p.words.y&1073741824u)!=0u, saturate(coordinate2565), coordinate2565);
    if (!qcm_e662_finite2(uv95)||!qcm_e662_finite(time504w)||!qcm_e662_finite(index2155)
        ||!qcm_e662_finite2(time_scroll2467)||!qcm_e662_finite(angular2473)||!qcm_e662_finite(angle2476)
        ||!qcm_e662_finite2(scaled2523)||!qcm_e662_finite2(restored2525)||!qcm_e662_finite2(tiled2527)
        ||!qcm_e662_finite(x2529)||!qcm_e662_finite(x2530)||!qcm_e662_finite(y2531)||!qcm_e662_finite(y2532)
        ||!qcm_e662_finite2(coordinate2533)||!qcm_e662_finite2(coordinate2565)) { r.issues|=qcm_e662_NONFINITE; }
    return r;
}
struct qcm_E662Surface {
    float3 colour3109; float s3112; float luminance3113; float occlusion3117;
    float3 e3143; float g3199; float2 xy3200; float visibility3202;
    float aux3262; float3 mfp3263; float threshold3266; float3 side3267;
    float amount3270; float film3271; float coverage3612; float coverage_mode3276;
    uint computed; uint issues;
};
qcm_E662Surface qcm_e662_surface(qcm_E662Plan p, float4 c, float4 n, float3 side) {
    qcm_E662Surface r = (qcm_E662Surface)0;
    r.issues=p.issues;
    // E3766..3898 actual basic colour branch: flags bit29 and bit31 clear.
    precise float inv255 = asfloat(0x3b808080u);
    precise float unit255 = asfloat(0x3b808081u);
    precise float s_gain2991 = float(p.r86.x&255u);
    precise float s_bias2994 = float((p.r86.x>>8u)&255u);
    precise float s_scaled2995 = c.a*s_gain2991;
    precise float s_biased2996 = s_scaled2995+s_bias2994;
    r.s3112=s_biased2996*inv255;
    precise float3 tint_square3093 = p.tint2129*p.tint2129;
    precise float3 tint_minus3096 = tint_square3093-((float3)(1.0));
    precise float3 tint_mask3099 = 1.0*tint_minus3096; // inactive bit12 phi1, no hidden sample.
    precise float3 tint_factor3102 = tint_mask3099+((float3)(1.0));
    r.colour3109=tint_factor3102*c.rgb;
    r.luminance3113=dot(r.colour3109,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    precise float luma3114 = r.luminance3113*float((p.r86.z>>8u)&255u);
    precise float luma3115 = luma3114+float(p.r86.z&255u);
    precise float luma3116 = luma3115*unit255;
    r.occlusion3117=clamp(luma3116,0.0,1.0);
    // E3936..3939: original inactive bit9 branch emits literal zero.
    r.e3143=((float3)(0.0));
    // E3943..4004 actual normal/G branch; no generic octahedral folding.
    precise float normal_strength3160 = float((p.r86.y>>16u)&255u)*inv255;
    precise float g_scaled3161 = n.r*float(p.r86.y&255u);
    precise float g_biased3162 = g_scaled3161+float((p.r86.y>>8u)&255u);
    r.g3199=g_biased3162*inv255;
    precise float2 ga3164 = n.ga-((float2)(0.5));
    precise float2 ga_scaled3166 = ga3164*normal_strength3160;
    precise float2 ga_restored3168 = ga_scaled3166+((float2)(0.5));
    precise float2 signed3171 = ga_restored3168*2.0-((float2)(1.0));
    precise float sum3174 = signed3171.x+signed3171.y;
    precise float nx3175 = sum3174*0.5;
    precise float difference3176 = signed3171.x-signed3171.y;
    precise float ny3177 = difference3176*0.5;
    precise float z3179 = 1.0-abs(nx3175);
    precise float z3181 = z3179-abs(ny3177);
    precise float length3182 = dot(float3(nx3175, ny3177, z3181),float3(nx3175, ny3177, z3181));
    if (!qcm_e662_finite(length3182)) { r.issues|=qcm_e662_NONFINITE; }
    else if (length3182<=0.0) { r.issues|=qcm_e662_DOMAIN; }
    if (r.issues!=0u) { return r; }
    precise float invlength3183 = rsqrt(length3182);
    precise float2 xy3184 = float2(nx3175, ny3177)*invlength3183;
    // E3996..3997 original identity rotation selects, retain both dot products.
    r.xy3200=float2(dot(xy3184,float2(1.0, 0.0)), dot(xy3184,float2(0.0, 1.0)));
    r.visibility3202=n.b;
    if ((p.words.x&507904u)!=0u) {
        // E4010 sample executed by caller even bit24 selects literal R/B1.
        bool bit24 = (p.words.x&16777216u)!=0u;
        precise float r3210 = select(bit24, 1.0, side.r);
        precise float b3211 = select(bit24, 1.0, side.b);
        if ((p.words.x&65536u)!=0u) {
            precise float b3213 = select(bit24, side.b, side.g);
            precise float r3214 = select(bit24, side.r, side.g);
            precise float coefficient3215 = float((p.r86.z>>16u)&255u)*asfloat(0x3c008081u);
            r.mfp3263=float3(r3214*coefficient3215, side.g*coefficient3215, b3213*coefficient3215);
        }
        if ((p.words.x&131072u)!=0u) {
            precise float amount2816 = float(p.r86.z>>24u)*unit255;
            r.amount3270=amount2816*r3210;
            precise float sampled3225 = b3211*p.threshold2834;
            r.threshold3266=select((p.words.y&2097152u)!=0u, sampled3225, p.threshold2834);
        }
        // E4042: multiply remains executed when film bit18 clear.
        precise float film3230 = b3211*p.film2822;
        r.film3271=select((p.words.x&262144u)!=0u, film3230, 0.0);
        if ((p.words.x&32768u)!=0u) {
            precise float aux3234 = b3211*p.aux2827.x;
            precise float aux3235 = aux3234+p.aux2827.y;
            r.aux3262=select(b3211>0.0, aux3235, 0.0);
        }
        precise float3 ratio3249 = ((float3)(1.0));
        if (r.luminance3113>asfloat(0x33ff8cf1u)) {
            precise float reciprocal3241 = 1.0/r.luminance3113;
            precise float3 unit3242 = reciprocal3241*r.colour3109;
            ratio3249=clamp(unit3242,((float3)(0.0)),((float3)(1.0)));
            if (!qcm_e662_finite(reciprocal3241)||!qcm_e662_finite3(unit3242)) { r.issues|=qcm_e662_NONFINITE; }
        }
        precise float3 side_difference3252 = ratio3249-p.side_colour2846;
        precise float3 side_mix3255 = side_difference3252*(float(p.r87.x>>24u)*unit255);
        r.side3267=side_mix3255+p.side_colour2846;
        bool side_finite = true;
        if ((p.words.x&65536u)!=0u) {
            side_finite=qcm_e662_finite(side.g);
            if (bit24) { side_finite=side_finite&&qcm_e662_finite(side.r)&&qcm_e662_finite(side.b); }
        }
        if (!bit24) { side_finite=side_finite&&qcm_e662_finite(side.b);
            if ((p.words.x&(65536u|131072u))!=0u) { side_finite=side_finite&&qcm_e662_finite(side.r); }
        }
        if (!side_finite||!qcm_e662_finite(film3230)||!qcm_e662_finite3(side_difference3252)
            ||!qcm_e662_finite3(side_mix3255)) { r.issues|=qcm_e662_NONFINITE; }
    }
    // E4094..4100 and E3261→first-layer phi: material coverage is not opacity.
    r.coverage_mode3276=select((p.words.y&131072u)!=0u, 1.0, 0.0);
    r.coverage3612=1.0;
    if (!qcm_e662_finite4(c)||!qcm_e662_finite4(n)||!qcm_e662_finite(s_scaled2995)
        ||!qcm_e662_finite(s_biased2996)||!qcm_e662_finite3(tint_square3093)||!qcm_e662_finite3(tint_minus3096)
        ||!qcm_e662_finite3(tint_mask3099)||!qcm_e662_finite3(tint_factor3102)||!qcm_e662_finite3(r.colour3109)
        ||!qcm_e662_finite(r.luminance3113)||!qcm_e662_finite(luma3114)||!qcm_e662_finite(luma3115)
        ||!qcm_e662_finite(luma3116)||!qcm_e662_finite(g_scaled3161)||!qcm_e662_finite(g_biased3162)
        ||!qcm_e662_finite2(ga_scaled3166)||!qcm_e662_finite2(ga_restored3168)||!qcm_e662_finite2(signed3171)
        ||!qcm_e662_finite3(r.mfp3263)||!qcm_e662_finite(r.amount3270)||!qcm_e662_finite(r.threshold3266)
        ||!qcm_e662_finite(r.film3271)||!qcm_e662_finite(r.aux3262)||!qcm_e662_finite3(r.side3267)
        ||!qcm_e662_finite(r.s3112)||!qcm_e662_finite(r.g3199)||!qcm_e662_finite2(r.xy3200)) { r.issues|=qcm_e662_NONFINITE; }
    if (r.issues==0u) { r.computed=1u; }
    return r;
}
struct qcm_E662Post {
    float3 colour3831; float3 e3848; float3 normal3887;
    float s4731; float g4733; float visibility4734; float occlusion4741;
    float field3757; float field3758; float coverage3767;
    float3 diffuse4751; float3 f04760; float g4763;
    uint computed; uint issues;
};
// E4577..4829 then selected no-global phi E4896..4899→E5752..5797.
// Native dynamic descriptor remaps and the later wet/lighting remain outside.
qcm_E662Post qcm_e662_post(qcm_E662Surface a, uint4 prefix8, uint4 raw36, uint4 raw77, uint4 selected_words192, uint class_word293, uint overlay199, float2 overlay179180, uint scene20x, float scene23x, float4 target574577, float mask3724, float3 tangent88, float3 bitangent218, float3 front_normal206, float frontsign205) {
    qcm_E662Post r = (qcm_E662Post)0;
    r.issues=a.issues;
    if (a.computed!=1u) { r.issues|=qcm_e662_MISSING; return r; }
    // Actual file profiles have no signbit31 prefix or R8.y bit0; these must
    // request original separate R3/R4 samples if later admitted.
    if ((prefix8.x&0x80000000u)!=0u || (prefix8.y&1u)!=0u) { r.issues|=qcm_e662_UNSUPPORTED; return r; }
    r.occlusion4741=a.occlusion3117;
    r.field3757=scene23x; r.field3758=1.0;
    precise float prefix_mask3756 = 0.0;
    if ((prefix8.y&4u)!=0u) {
        if ((prefix8.y&2u)!=0u) { prefix_mask3756=mask3724; }
        precise float raw3733 = asfloat(raw36.x);
        precise float raw3734 = asfloat(raw36.y);
        precise float selected3736 = select(raw3733>=0.0, raw3733, scene23x);
        precise float scale3749 = raw3734;
        precise float amount3750 = 1.0;
        if ((prefix8.z&268435456u)!=0u) {
            precise float delta3742 = overlay179180.x-scene23x;
            precise float offset3743 = delta3742+selected3736;
            precise float scaled3744 = offset3743*overlay179180.y;
            selected3736=scaled3744+scene23x;
            scale3749=raw3734*overlay179180.y;
            amount3750=overlay179180.y;
            if (!qcm_e662_finite(delta3742)||!qcm_e662_finite(offset3743)||!qcm_e662_finite(scaled3744)) { r.issues|=qcm_e662_NONFINITE; }
        }
        precise float complement3751 = 1.0-amount3750;
        r.field3758=clamp(complement3751,0.0,1.0);
        precise float sampled3753 = scale3749*prefix_mask3756;
        r.field3757=sampled3753+selected3736;
        if (!qcm_e662_finite(raw3733)||!qcm_e662_finite(raw3734)||!qcm_e662_finite(scale3749)
            ||!qcm_e662_finite(sampled3753)||!qcm_e662_finite(complement3751)) { r.issues|=qcm_e662_NONFINITE; }
    }
    switch ((prefix8.x>>7u)&7u) {
        case 2u: { r.coverage3767=0.0;  break; }
        case 3u: { r.coverage3767=a.coverage3612;  break; }
        case 4u: { r.coverage3767=prefix_mask3756;  break; }
        default: { r.coverage3767=1.0;  break; }
    }
    precise float3 colour3804 = a.colour3109;
    precise float3 emission3807 = a.e3143;
    bool class297 = (class_word293&6u)==6u;
    if (class297 && (prefix8.y&32u)!=0u) {
        if ((scene20x&16u)!=0u) {
            precise float3 delta3778 = target574577.rgb-a.colour3109;
            precise float3 scaled3781 = delta3778*target574577.w;
            colour3804=scaled3781+a.colour3109;
            if (!qcm_e662_finite3(delta3778)||!qcm_e662_finite3(scaled3781)) { r.issues|=qcm_e662_NONFINITE; }
        }
        if ((scene20x&32u)!=0u) {
            precise float3 delta3794 = target574577.rgb-a.e3143;
            precise float3 scaled3797 = delta3794*target574577.w;
            emission3807=scaled3797+a.e3143;
            if (!qcm_e662_finite3(delta3794)||!qcm_e662_finite3(scaled3797)) { r.issues|=qcm_e662_NONFINITE; }
        }
    }
    // Mandatory selected instance half conversions E4744..4764, even no E.
    precise float3 colour3813 = float3(qcm_e662_h2(selected_words192.x), qcm_e662_half(selected_words192.y));
    precise float3 e3821 = qcm_e662_h3(selected_words192.z);
    precise float e3830 = qcm_e662_half(selected_words192.w);
    r.issues|=qcm_e662_half_issue(selected_words192.x)|qcm_e662_half_issue(selected_words192.x>>16u)
        |qcm_e662_half_issue(selected_words192.y)|qcm_e662_half_issue((selected_words192.z<<4u)&32752u)
        |qcm_e662_half_issue((selected_words192.z>>7u)&32752u)|qcm_e662_half_issue((selected_words192.z>>22u)<<5u)
        |qcm_e662_half_issue(selected_words192.w);
    r.colour3831=colour3813*colour3804;
    r.e3848=emission3807;
    if (overlay199==1u && asfloat(raw77.w)==0.0) {
        precise float3 scaled3841 = e3821*emission3807;
        r.e3848=scaled3841*e3830;
        if (!qcm_e662_finite3(scaled3841)) { r.issues|=qcm_e662_NONFINITE; }
    }
    precise float lengthxy3851 = dot(a.xy3200,a.xy3200);
    precise float scaled3852 = lengthxy3851*asfloat(0x3f19999au);
    precise float z3853 = 1.0-scaled3852;
    precise float3 local3854 = float3(a.xy3200, z3853);
    precise float length3854 = dot(local3854,local3854);
    if (!qcm_e662_finite(length3854)) { r.issues|=qcm_e662_NONFINITE; }
    else if (length3854<=0.0) { r.issues|=qcm_e662_DOMAIN; }
    if (r.issues!=0u) { return r; }
    precise float inv3855 = rsqrt(length3854);
    precise float3 local3856 = local3854*inv3855;
    precise float flip3863 = select((prefix8.y&4096u)!=0u && frontsign205<0.0, -1.0, 1.0);
    precise float3 tangent3864 = flip3863*tangent88;
    precise float3 bitangent3867 = flip3863*bitangent218;
    precise float3 normal3870 = local3856.z*front_normal206;
    precise float3 tangent3873 = local3856.x*tangent3864;
    precise float3 nt3876 = tangent3873+normal3870;
    precise float3 bitangent3879 = local3856.y*bitangent3867;
    precise float3 world3882 = nt3876+bitangent3879;
    precise float length3885 = dot(world3882,world3882);
    if (!qcm_e662_finite(length3885)) { r.issues|=qcm_e662_NONFINITE; }
    else if (length3885<=0.0) { r.issues|=qcm_e662_DOMAIN; }
    if (r.issues!=0u) { return r; }
    r.normal3887=world3882*rsqrt(length3885);
    r.s4731=a.s3112; r.g4733=a.g3199; r.visibility4734=a.visibility3202;
    if (!qcm_e662_finite(scene23x)||!qcm_e662_finite2(overlay179180)||!qcm_e662_finite4(target574577)
        ||!qcm_e662_finite(mask3724)||!qcm_e662_finite3(tangent88)||!qcm_e662_finite3(bitangent218)
        ||!qcm_e662_finite3(front_normal206)||!qcm_e662_finite(frontsign205)
        ||!qcm_e662_finite3(r.colour3831)||!qcm_e662_finite3(r.e3848)||!qcm_e662_finite(r.field3757)
        ||!qcm_e662_finite3(world3882)||!qcm_e662_finite3(r.normal3887)) { r.issues|=qcm_e662_NONFINITE; }
    if (overlay199==1u && !qcm_e662_finite(asfloat(raw77.w))) { r.issues|=qcm_e662_NONFINITE; }
    if (r.issues==0u) { r.computed=1u; }
    return r;
}
// The caller executes the selected R18 implicit sample only after the preceding
// post-loop N producer, then consumes its result here. Both helpers execute once.
qcm_E662Post qcm_e662_finish(qcm_E662Post p, uint4 prefix8, uint selected166, float scene5x, uint scene248z, float global_mask3929) {
    qcm_E662Post r = p;
    r.computed=0u;
    if (p.computed!=1u) { r.issues|=qcm_e662_MISSING; }
    // E4830..4899: the sentinel must not skip the scene predicate or R18 sample.
    if ((prefix8.x&536870912u)==0u) {
        bool activity3899 = (scene5x!=0.0)&&(scene248z!=0u);
        bool mask3932 = true;
        if ((prefix8.x&1073741824u)!=0u) {
            mask3932=global_mask3929>0.0;
            if (!qcm_e662_finite(global_mask3929)) { r.issues|=qcm_e662_NONFINITE; }
        }
        if (!qcm_e662_finite(scene5x)) { r.issues|=qcm_e662_NONFINITE; }
        bool active3935 = (selected166!=65535u)&&(activity3899||mask3932);
        if (active3935) { r.issues|=qcm_e662_UNSUPPORTED; }
    }
    if (r.issues!=0u) { return r; }
    // Own response E5776..5797. These RGB values are not 00874 scalar F0.
    precise float minus4742 = r.s4731-asfloat(0x3dcccccdu);
    precise float sat4743 = clamp(minus4742,0.0,1.0);
    precise float metal4744 = sat4743*asfloat(0x3f8e38e4u);
    precise float dielectric4745 = min(r.s4731,asfloat(0x3dcccccdu));
    precise float complement4746 = 1.0-metal4744;
    precise float diffuse4747 = clamp(complement4746,0.0,1.0);
    precise float3 diffuse4748 = diffuse4747*r.colour3831;
    r.diffuse4751=clamp(diffuse4748,((float3)(0.0)),((float3)(1.0)));
    precise float3 colour4754 = metal4744*r.colour3831;
    precise float3 f04757 = colour4754+((float3)(dielectric4745));
    r.f04760=clamp(f04757,((float3)(0.0)),((float3)(1.0)));
    r.g4763=clamp(r.g4733,0.0,1.0);
    if (!qcm_e662_finite3(diffuse4748)||!qcm_e662_finite3(colour4754)
        ||!qcm_e662_finite3(f04757)) { r.issues|=qcm_e662_NONFINITE; }
    if (r.issues==0u) { r.computed=1u; }
    return r;
}

// E1028..1036 original mandatory negative-view normalization and front-N dot.
// The caller supplies the renderer camera ray as an origin1 preview endpoint.
uint qcm_e662_view_prelude(float3 view276, float3 front206) {
    precise float length666 = dot(view276,view276);
    if (!qcm_e662_finite3(view276)||!qcm_e662_finite3(front206)||!qcm_e662_finite(length666)) { return qcm_e662_NONFINITE; }
    if (length666<=0.0) { return qcm_e662_DOMAIN; }
    precise float reciprocal667 = rsqrt(length666);
    precise float3 unit668 = reciprocal667*view276;
    precise float3 negative669 = -unit668;
    precise float dot674 = dot(negative669,front206);
    if (!qcm_e662_finite(reciprocal667)||!qcm_e662_finite3(unit668)||!qcm_e662_finite(dot674)) { return qcm_e662_NONFINITE; }
    return 0u;
}