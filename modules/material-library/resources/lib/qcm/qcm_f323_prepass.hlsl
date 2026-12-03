// Complete value records and forward-used function declarations.
struct qcm_F323PPUV { float2 value; uint issues; };
struct qcm_F323PPAddress { float2 screen; float2 uv; uint layer; uint issues; };
struct qcm_F323PPFade { bool discard_original; uint issues; };
struct qcm_F323PPCoverage { uint mask; float minimum; uint minimum_bit; uint issues; };
qcm_F323PPUV qcm_F323PPUV_make(float2 value, uint issues);
qcm_F323PPAddress qcm_F323PPAddress_make(float2 screen, float2 uv, uint layer, uint issues);
qcm_F323PPFade qcm_F323PPFade_make(bool discard_original, uint issues);
qcm_F323PPCoverage qcm_F323PPCoverage_make(uint mask, float minimum, uint minimum_bit, uint issues);
bool qcm_f323pp_finite(float x);
bool qcm_f323pp_finite2(float2 x);
bool qcm_f323pp_finite4(float4 x);
bool qcm_f323pp_i32(float x);
bool qcm_f323pp_u32(float x);
bool qcm_f323pp_gate(uint3 x);
qcm_F323PPUV qcm_f323pp_uv(float2 texcoord, uint4 r85, uint4 r86, uint4 r89, float time);
qcm_F323PPAddress qcm_f323pp_address(float3 ip, float4 camera6, float camera7x, float scene39z);
float qcm_f323pp_color_scalar(uint r8x, uint r85x, uint locator, uint packed_word);
uint qcm_f323pp_word71(uint pipeline_y, uint pipeline_z, uint prepared65);
float2 qcm_f323pp_tap(float2 uv, float2 dx, float2 dy, uint packed, uint i);
float4 qcm_f323pp_thresholds(float4 gather, float gate);
float qcm_f323pp_width(float2 dx, float2 dy, float scene379w, float scene369w);
float qcm_f323pp_d15_value(float sample_r, float width, float scalar);
qcm_F323PPCoverage qcm_f323pp_coverage(uint kind, float4 samples, float scalar, float4 t, float width);
float qcm_f323pp_hash_xy(float x, float y, bool reverse);
qcm_F323PPFade qcm_f323pp_fade(uint r8y, uint prepared68, uint word71, uint entity_index, uint entity260, uint entity268, float2 screen, float2 camera6zw, float4 scene20, uint scene20flags, float scene504z);
float qcm_f323pp_table(uint index);
// Own ace2/d15e + eeee prepass arithmetic; resource-free, finite reference.
// Qualification and context are caller obligations, not native GPU equivalence.
static const uint qcm_f323pp_missing =1u;
static const uint qcm_f323pp_qualification =2u;
static const uint qcm_f323pp_nonfinite =4u;
static const uint qcm_f323pp_integer =8u;
static const uint qcm_f323pp_domain =16u;
static const uint qcm_f323pp_unsupported =32u;

qcm_F323PPUV qcm_F323PPUV_make(float2 value, uint issues) { qcm_F323PPUV result_struct = {value, issues}; return result_struct; }
qcm_F323PPAddress qcm_F323PPAddress_make(float2 screen, float2 uv, uint layer, uint issues) { qcm_F323PPAddress result_struct = {screen, uv, layer, issues}; return result_struct; }
qcm_F323PPFade qcm_F323PPFade_make(bool discard_original, uint issues) { qcm_F323PPFade result_struct = {discard_original, issues}; return result_struct; }
qcm_F323PPCoverage qcm_F323PPCoverage_make(uint mask, float minimum, uint minimum_bit, uint issues) { qcm_F323PPCoverage result_struct = {mask, minimum, minimum_bit, issues}; return result_struct; }bool qcm_f323pp_finite(float x) { return x==x&&abs(x)<=asfloat(0x7f7fffffu); }
bool qcm_f323pp_finite2(float2 x) {return qcm_f323pp_finite(x.x)&&qcm_f323pp_finite(x.y);}
bool qcm_f323pp_finite4(float4 x) {return qcm_f323pp_finite2(x.xy)&&qcm_f323pp_finite2(x.zw);}
bool qcm_f323pp_i32(float x) {return qcm_f323pp_finite(x)&&x>=asfloat(0xcf000000u)&&x<asfloat(0x4f000000u);}
bool qcm_f323pp_u32(float x) {return qcm_f323pp_finite(x)&&x>=0.0&&x<asfloat(0x4f800000u);}
bool qcm_f323pp_gate(uint3 x) {return x.x==1u&&x.y==1u&&x.z==1u;}
// F508..615. Own six profiles have tile bytes1/1, so the original atlas branch
// is not executed. Time*scroll, time*spin, Frc and trig still execute at zero.
qcm_F323PPUV qcm_f323pp_uv(float2 texcoord, uint4 r85, uint4 r86, uint4 r89, float time) {
    precise float2 scales = float2(f16tof32((r89.w) & 65535u), f16tof32((r89.w) >> 16u));
    precise float2 scroll = float2(f16tof32((r89.z) & 65535u), f16tof32((r89.z) >> 16u));
    precise float spin = float2(f16tof32((r89.y) & 65535u), f16tof32((r89.y) >> 16u)).y;
    precise float p340 = time*scroll.x;precise float p341 = frac(p340);
    precise float p342 = time*scroll.y;precise float p343 = frac(p342);
    precise float p344 = time*spin;precise float p345 = frac(p344);
    precise float p346 = p345*asfloat(0x40c90fdbu);
    precise float p347 = sin(p346);precise float p348 = cos(p346);precise float p349 = -p347;
    precise float p350 = texcoord.x-0.5;precise float p351 = texcoord.y-0.5;
    precise float p352 = scales.x*p350;precise float p353 = scales.y*p351;
    precise float p354 = p352+0.5;precise float p355 = p353+0.5;
    precise float p356 = p348*p354;precise float p357 = mad(p349,p355,p356);
    precise float p358 = p347*p354;precise float p359 = mad(p348,p355,p358);
    precise float p360 = p357+p341;precise float p361 = p359+p343;
    precise float2 uv = float2(p360, p361);
    if ((r85.y&1073741824u)!=0u) {uv=clamp(uv,((float2)(0.0)),((float2)(1.0)));}
    uint issues = 0u;
    if (((r86.x>>16u)&255u)!=1u||((r86.x>>24u)&255u)!=1u) {issues|=qcm_f323pp_unsupported;}
    if (!qcm_f323pp_finite2(texcoord)||!qcm_f323pp_finite(time)||!qcm_f323pp_finite2(scales)
        ||!qcm_f323pp_finite2(scroll)||!qcm_f323pp_finite(spin)||!qcm_f323pp_finite2(uv)) {issues|=qcm_f323pp_nonfinite;}
    return qcm_F323PPUV_make(uv,issues);
}
// F180..193,660..711: casts are permitted only in this original finite domain.
// Raw mathematical values stay in the packet; invalid UVs are not replaced by0.
qcm_F323PPAddress qcm_f323pp_address(float3 ip, float4 camera6, float camera7x, float scene39z) {
    precise float p26 = ip.x/ip.z;precise float p27 = ip.y/ip.z;
    precise float p28 = p26+1.0;precise float p29 = 1.0-p27;precise float p35 = camera7x*0.5;
    precise float p36 = camera6.x*p28;precise float p37 = p36*p35;
    precise float p38 = camera6.y*p29;precise float p39 = p38*p35;
    precise float p434 = ip.z*32.0;
    int p435 = int(p434);int p436 = int(p37);int p437 = int(p39);
    precise float p438 = float(p436);precise float p439 = float(p437);precise float p440 = float(p435);
    precise float p441 = p440*asfloat(0x42c13faau);precise float p442 = p440*asfloat(0x4291e10eu);
    precise float p443 = p438+p441;precise float p444 = p439+p442;
    precise float p445 = p443%128.0;precise float p446 = p444%128.0;precise float p451 = scene39z%64.0;
    int p447 = int(p445);int p448 = int(p446);uint p452 = uint(p451);
    precise float p453 = float(p447);precise float p454 = float(p448);
    precise float p455 = p453+0.5;precise float p456 = p454+0.5;
    precise float p457 = p455*0.0078125;precise float p458 = p456*0.0078125;
    uint issues = 0u;
    if (!qcm_f323pp_finite2(ip.xy)||!qcm_f323pp_finite(ip.z)||!qcm_f323pp_finite2(camera6.xy)
        ||!qcm_f323pp_finite(camera7x)||!qcm_f323pp_finite(scene39z)) {issues|=qcm_f323pp_nonfinite;}
    if (ip.z==0.0) {issues|=qcm_f323pp_domain;}
    if (!qcm_f323pp_i32(p434)||!qcm_f323pp_i32(p37)||!qcm_f323pp_i32(p39)
        ||!qcm_f323pp_i32(p445)||!qcm_f323pp_i32(p446)||!qcm_f323pp_u32(p451)) {issues|=qcm_f323pp_integer;}
    return qcm_F323PPAddress_make(float2(p37, p39),float2(p457, p458),p452,issues);
}
// eeee V310..332,V733..761. packed_word is the independently supplied t0
// indirection output when t26 locator!=0, not a fabricated absent-mesh default.
float qcm_f323pp_color_scalar(uint r8x, uint r85x, uint locator, uint packed_word) {
    precise float p154 = 1.0;
    if (locator!=0u) {uint p150 = packed_word>>24u;precise float p151 = float(p150);p154=p151*asfloat(0x3b808081u);}
    // Own six profiles bit21 clear: original depth fade p535 literal1.
    precise float p540 = select((r8x&134217728u)!=0u, 1.0, p154);
    precise float p545 = 1.0*p540;
    uint selector = (r85x>>4u)&7u;
    if (selector==5u) {return 1.0;}
    // selector4 maps to array index0, NOT scalar0. All four stored lanes=p14.
    return p545;
}
// F194..240: preserve the original pipeline flag/z selector rather than
// authoring its already-selected floatword71 as a completed producer.
uint qcm_f323pp_word71(uint pipeline_y, uint pipeline_z, uint prepared65) {
    uint p61 = 0u;
    if ((pipeline_y&1u)==0u) {p61=select(pipeline_z!=1048575u, 1u, 0u);}
    return select(p61!=0u, 0u, prepared65);
}
// F734..751 / d15 F745..766; same packed overlapping shift convention.
float2 qcm_f323pp_tap(float2 uv, float2 dx, float2 dy, uint packed, uint i) {
    uint shift = i<<2u;precise float x = float(int((packed>>shift)&3u)-1);
    precise float y = float(int((packed>>(shift|2u))&3u)-1);
    precise float a = x*dx.x;precise float b = x*dx.y;precise float c = a+uv.x;precise float d = b+uv.y;
    precise float e = y*dy.x;precise float f = y*dy.y;return float2(c+e, d+f);
}
float4 qcm_f323pp_thresholds(float4 gather, float gate) {
    if (gate>0.0) {
        precise float lo = asfloat(0x3b808081u);precise float hi = asfloat(0x3f7efeffu);
        precise float p468 = max(gather.x,lo);precise float p469 = max(gather.y,lo);
        precise float p470 = max(gather.z,lo);precise float p471 = max(gather.w,lo);
        return float4(min(p468,hi), min(p469,hi), min(p470,hi), min(p471,hi));
    }
    return ((float4)(asfloat(0x3f008081u)));
}
// d15 F724..736, p482/p483/p488/p489 are already scaled fine derivatives.
float qcm_f323pp_width(float2 dx, float2 dy, float scene379w, float scene369w) {
    precise float p492 = scene379w+1.0;precise float p495 = p492*scene369w;
    precise float p496 = p495*dx.x;precise float p497 = p495*dx.y;precise float p498 = p495*dy.x;precise float p499 = p495*dy.y;
    precise float p500 = dot(float2(p498, p499),float2(p498, p499));
    precise float p501 = dot(float2(p496, p497),float2(p496, p497));
    return sqrt(max(p501,p500));
}
float qcm_f323pp_d15_value(float sample_r, float width, float scalar) {
    precise float p531 = sample_r*0.125;precise float p532 = width*2.0;precise float p533 = width-0.0625;
    precise float p534 = p533+p531;precise float p535 = p534/p532;precise float p536 = clamp(p535,0.0,1.0);
    precise float p537 = p536*2.0;precise float p538 = 3.0-p537;precise float p539 = p536*p536;
    precise float p540 = p539*p538;precise float p541 = clamp(p540,0.0,1.0);return p541*scalar;
}
qcm_F323PPCoverage qcm_f323pp_coverage(uint kind, float4 samples, float scalar, float4 t, float width) {
    precise float4 values = samples*scalar;uint issues = 0u;
    if (kind==2u) {
        values=float4(qcm_f323pp_d15_value(samples.x,width,scalar), qcm_f323pp_d15_value(samples.y,width,scalar), qcm_f323pp_d15_value(samples.z,width,scalar), qcm_f323pp_d15_value(samples.w,width,scalar));
        if (!qcm_f323pp_finite(width)) {issues|=qcm_f323pp_nonfinite;}
        else if (width<=0.0) {issues|=qcm_f323pp_domain;}
    } else if (kind!=1u) {issues|=qcm_f323pp_qualification;}
    uint b0 = select(values.x>t.x, 1u, 0u);uint c0 = b0|0u;
    uint b1 = select(values.y>t.y, 2u, 0u);uint c1 = b1|c0;
    uint b2 = select(values.z>t.z, 4u, 0u);uint c2 = b2|c1;
    uint b3 = select(values.w>t.w, 8u, 0u);uint c3 = b3|c2;
    precise float minimum = 0.0;uint minimum_bit = 0u;
    if (kind==1u) {precise float m0 = min(values.x,1.0);precise float m1 = min(values.y,m0);
        precise float m2 = min(values.z,m1);minimum=min(values.w,m2);
        minimum_bit=select(minimum<asfloat(0x3f7efeffu), 8u, 0u);}
    if (!qcm_f323pp_finite4(samples)||!qcm_f323pp_finite(scalar)||!qcm_f323pp_finite4(t)
        ||!qcm_f323pp_finite4(values)) {issues|=qcm_f323pp_nonfinite;}
    return qcm_F323PPCoverage_make(c3,minimum,minimum_bit,issues);
}
// Dynamic original fade F252..487. This packet is consumed only after all
// caller derivatives/samples. The original early-discard/helper-lane schedule
// is not claimed equivalent to that explicit preview reconvergence policy.
// F239 and219 have opposite final multiply operand order; preserve separately.
float qcm_f323pp_hash_xy(float x, float y, bool reverse) {
    precise float a = x*1024.0;precise float b = y*1024.0;precise float c = a-512.0;precise float d = b-512.0;
    precise float e = x*asfloat(0x440df6f8u);precise float f = e+asfloat(0xc38df6f8u);
    precise float g = frac(f);precise float h = g*c;precise float j = h+d;
    precise float k = y*asfloat(0x439df5f1u);precise float l = k+asfloat(0xc31df5f1u);
    precise float m = frac(l);precise float n = m*d;precise float o = n+c;
    if (reverse) {return frac(j*o);}return frac(o*j);
}
qcm_F323PPFade qcm_f323pp_fade(uint r8y, uint prepared68, uint word71, uint entity_index, uint entity260, uint entity268, float2 screen, float2 camera6zw, float4 scene20, uint scene20flags, float scene504z) {
    uint p72 = prepared68&255u;precise float p73 = float(p72);uint p74 = uint(p73);
    bool p76 = (p74&2u)!=0u;
    if ((p74&6u)!=6u||(r8y&32u)==0u) {return qcm_F323PPFade_make(false,0u);}
    uint issues = 0u;
    if (!qcm_f323pp_u32(screen.x)||!qcm_f323pp_u32(screen.y)) {issues|=qcm_f323pp_integer;}
    uint p94 = uint(screen.x);uint p95 = uint(screen.y);uint p96 = entity_index+1u;
    precise float px = float(p94);precise float py = float(p95);
    if (!(p96>1u)) {
        if (!p76) {return qcm_F323PPFade_make(false,issues);}
        if (!qcm_f323pp_finite2(camera6zw)) {issues|=qcm_f323pp_nonfinite;}
        precise float h = float2(f16tof32((word71) & 65535u), f16tof32((word71) >> 16u)).y;precise float threshold = 1.0-h;
        precise float x = camera6zw.x*px;precise float y = camera6zw.y*py;
        precise float value = qcm_f323pp_hash_xy(x,y,true);
        if (!qcm_f323pp_finite(h)||!qcm_f323pp_finite(value)) {issues|=qcm_f323pp_nonfinite;}
        return qcm_F323PPFade_make(value<threshold,issues);
    }
    uint p103 = entity268&255u;precise float p104 = float(p103);precise float p105 = p104*asfloat(0x3b808081u);
    precise float p114 = p105;
    if (p76) {precise float p109 = float2(f16tof32((word71) & 65535u), f16tof32((word71) >> 16u)).y;precise float p110 = 1.0-p105;
        precise float p111 = p109*p110;p114=1.0-p111;if (!qcm_f323pp_finite(p109)) {issues|=qcm_f323pp_nonfinite;}}
    precise float p117 = py;precise float p120 = camera6zw.y*p117;precise float p121 = px;
    if (!qcm_f323pp_finite2(camera6zw)) {issues|=qcm_f323pp_nonfinite;}
    if ((entity260&131072u)==0u) {
        precise float p241 = camera6zw.x*p121;precise float value = qcm_f323pp_hash_xy(p241,p120,false);
        if (!qcm_f323pp_finite(value)||!qcm_f323pp_finite(p114)) {issues|=qcm_f323pp_nonfinite;}
        return qcm_F323PPFade_make(value<p114,issues);
    }
    precise float p131 = p120*2.0;precise float p132 = p131-1.0;precise float p133 = scene20.y*p132;
    precise float p134 = scene20.y+p114;precise float p135 = p134+p133;precise float p136 = clamp(p135,0.0,1.0);
    precise float p137 = p114-scene20.y;precise float p138 = p137+p133;precise float p139 = clamp(p138,0.0,1.0);
    precise float p140 = p136-p139;precise float p141 = p120-p139;precise float p142 = p141/p140;
    precise float p143 = clamp(p142,0.0,1.0);precise float p144 = p143*2.0;precise float p145 = 3.0-p144;
    precise float p146 = p143*p143;precise float p147 = p146*p145;precise float p148 = 1.0-p147;
    precise float p149 = select((entity260&1048576u)!=0u, p148, p147);
    if (!qcm_f323pp_finite(scene20.y)) {issues|=qcm_f323pp_nonfinite;}
    if (!qcm_f323pp_finite(p140)||!qcm_f323pp_finite(p149)) {issues|=qcm_f323pp_nonfinite;}
    if (p140==0.0) {issues|=qcm_f323pp_domain;}
    if ((scene20flags&4u)==0u) {
        precise float p221 = camera6zw.x*p121;precise float value = qcm_f323pp_hash_xy(p221,p120,true);
        if (!qcm_f323pp_finite(value)) {issues|=qcm_f323pp_nonfinite;}
        return qcm_F323PPFade_make(value<p149,issues);
    }
    precise float p153 = p121*0.015625;precise float p154 = p117*0.015625;
    precise float p155 = floor(p153);precise float p156 = floor(p154);
    precise float p157 = p155*16.0;precise float p158 = p156*16.0;
    precise float p159 = p157-512.0;precise float p160 = p158-512.0;
    precise float p161 = p155*asfloat(0x410df6f8u);precise float p162 = p161+asfloat(0xc38df6f8u);
    precise float p163 = frac(p162);precise float p164 = p159*p163;precise float p165 = p164+p160;
    precise float p166 = p156*asfloat(0x409df5f1u);precise float p167 = p166+asfloat(0xc31df5f1u);
    precise float p168 = frac(p167);precise float p169 = p160*p168;precise float p170 = p169+p159;
    precise float p171 = p170*p165;precise float p172 = frac(p171);precise float p179 = p172;
    if ((scene20flags&8u)!=0u) {precise float p176 = scene504z+p172;p179=p176*0.5;
        if (!qcm_f323pp_finite(scene504z)) {issues|=qcm_f323pp_nonfinite;}}
    precise float p180 = p179*64.0;
    if (!qcm_f323pp_i32(p180)) {return qcm_F323PPFade_make(false,issues|qcm_f323pp_integer);}
    int p181 = int(p180);
    if (p181<(-1)||p181>63) {return qcm_F323PPFade_make(false,issues|qcm_f323pp_integer);}
    int p182 = p181+1;precise float p184 = qcm_f323pp_table(uint(p182));
    precise float p188 = scene20.w-scene20.z;precise float p189 = p188*p184;precise float p190 = p189+scene20.z;
    if (!qcm_f323pp_finite2(scene20.zw)) {issues|=qcm_f323pp_nonfinite;}
    precise float p191 = p121/p190;precise float p192 = p117/p190;
    precise float p193 = floor(p191);precise float p194 = floor(p192);
    precise float p195 = p190*p193;precise float p196 = p194*p190;
    precise float p200 = p195*camera6zw.x;precise float p201 = p196*camera6zw.y;
    precise float p202 = p200*1024.0;precise float p203 = p201*1024.0;
    precise float p204 = p202-512.0;precise float p205 = p203-512.0;
    precise float p206 = p200*asfloat(0x440df6f8u);precise float p207 = p206+asfloat(0xc38df6f8u);
    precise float p208 = frac(p207);precise float p209 = p204*p208;precise float p210 = p209+p205;
    precise float p211 = p201*asfloat(0x439df5f1u);precise float p212 = p211+asfloat(0xc31df5f1u);
    precise float p213 = frac(p212);precise float p214 = p205*p213;precise float p215 = p214+p204;
    precise float p216 = p210*p215;precise float p217 = frac(p216);
    if (!qcm_f323pp_finite(p190)||!qcm_f323pp_finite(p217)) {issues|=qcm_f323pp_nonfinite;}
    if (p190==0.0) {issues|=qcm_f323pp_domain;}
    return qcm_F323PPFade_make(p217<p149,issues);
}

// Own original F152 immutable65-value table; explicit switch avoids array ABI.
float qcm_f323pp_table(uint index) {
    switch (index) {
        case 0u: {return asfloat(0x3ed80000u);}
        case 1u: {return asfloat(0x3e100000u);}
        case 2u: {return asfloat(0x3f680000u);}
        case 3u: {return asfloat(0x3f000000u);}
        case 4u: {return asfloat(0x3e400000u);}
        case 5u: {return asfloat(0x3f340000u);}
        case 6u: {return asfloat(0x3f4c0000u);}
        case 7u: {return asfloat(0x3ea80000u);}
        case 8u: {return asfloat(0x3d400000u);}
        case 9u: {return asfloat(0x3f7c0000u);}
        case 10u: {return asfloat(0x3e980000u);}
        case 11u: {return asfloat(0x3f600000u);}
        case 12u: {return asfloat(0x3e000000u);}
        case 13u: {return asfloat(0x3f700000u);}
        case 14u: {return asfloat(0x3ed00000u);}
        case 15u: {return asfloat(0x3f140000u);}
        case 16u: {return asfloat(0x3de00000u);}
        case 17u: {return asfloat(0x3f300000u);}
        case 18u: {return asfloat(0x3ec80000u);}
        case 19u: {return asfloat(0x3f1c0000u);}
        case 20u: {return asfloat(0x3dc00000u);}
        case 21u: {return asfloat(0x3f400000u);}
        case 22u: {return asfloat(0x3eb00000u);}
        case 23u: {return asfloat(0x3f040000u);}
        case 24u: {return asfloat(0x3da00000u);}
        case 25u: {return asfloat(0x3f440000u);}
        case 26u: {return asfloat(0x3f740000u);}
        case 27u: {return asfloat(0x3f5c0000u);}
        case 28u: {return asfloat(0x3ef80000u);}
        case 29u: {return asfloat(0x3e200000u);}
        case 30u: {return asfloat(0x3e880000u);}
        case 31u: {return asfloat(0x3f2c0000u);}
        case 32u: {return asfloat(0x3e800000u);}
        case 33u: {return asfloat(0x3ec00000u);}
        case 34u: {return asfloat(0x3f100000u);}
        case 35u: {return asfloat(0x3e700000u);}
        case 36u: {return asfloat(0x3f780000u);}
        case 37u: {return asfloat(0x3f200000u);}
        case 38u: {return asfloat(0x3f240000u);}
        case 39u: {return asfloat(0x3f580000u);}
        case 40u: {return asfloat(0x3f480000u);}
        case 41u: {return asfloat(0x3ef00000u);}
        case 42u: {return asfloat(0x3d800000u);}
        case 43u: {return asfloat(0x3e900000u);}
        case 44u: {return asfloat(0x3f0c0000u);}
        case 45u: {return asfloat(0x3f540000u);}
        case 46u: {return asfloat(0x3f180000u);}
        case 47u: {return asfloat(0x3c800000u);}
        case 48u: {return asfloat(0x3f380000u);}
        case 49u: {return asfloat(0x3ee00000u);}
        case 50u: {return asfloat(0x3e600000u);}
        case 51u: {return asfloat(0x3f6c0000u);}
        case 52u: {return asfloat(0x3f080000u);}
        case 53u: {return asfloat(0x3d000000u);}
        case 54u: {return asfloat(0x3f3c0000u);}
        case 55u: {return asfloat(0x3e500000u);}
        case 56u: {return asfloat(0x3ea00000u);}
        case 57u: {return asfloat(0x3f280000u);}
        case 58u: {return asfloat(0x3f500000u);}
        case 59u: {return asfloat(0x3ee80000u);}
        case 60u: {return asfloat(0x3f640000u);}
        case 61u: {return asfloat(0x3e300000u);}
        case 62u: {return asfloat(0x3eb80000u);}
        case 63u: {return asfloat(0x3d400000u);}
        case 64u: {return asfloat(0x3f800000u);}
        default: {return 0.0;}
    }
}