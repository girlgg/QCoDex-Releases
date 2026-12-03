float2 qcm_9ef_half2(uint word) { return float2(f16tof32(word & 65535u), f16tof32(word >> 16u)); }
// Own PS 9ef5cafe..., source dcf3448d...; strict normative finite reference.
// Library-only namespace. Runtime/Native/quad/fast equivalence is not implied.
static const uint qcm_9ef_MISSING =1u;
static const uint qcm_9ef_UNQUALIFIED =2u;
static const uint qcm_9ef_ORIGIN =4u;
static const uint qcm_9ef_NONFINITE =8u;
static const uint qcm_9ef_DOMAIN =16u;
static const uint qcm_9ef_UNSUPPORTED =32u;
struct qcm_9ef_Log { float value; uint tag; uint issues; };
qcm_9ef_Log qcm_9ef_Log_make(float value, uint tag, uint issues) { qcm_9ef_Log result_struct = {value, tag, issues}; return result_struct; }
struct qcm_9ef_Scalar { float value; uint issues; };
qcm_9ef_Scalar qcm_9ef_Scalar_make(float value, uint issues) { qcm_9ef_Scalar result_struct = {value, issues}; return result_struct; }
struct qcm_9ef_Layer {
 float3 c; float s; float g; float2 xy; float o; float3 e;
 float3 mfp; float3 side_colour; float3 tx; float thickness;
 float threshold; float amount; float film; float side_weight; float coverage; uint issues;
};
struct qcm_9ef_Post { float3 cd; float3 f0; float3 n; float g; float o;
 float3 mfp; float3 t5217; float coverage; uint class4000; uint issues; };
struct qcm_9ef_View { float roughness; float2 lut_uv; float nv; uint issues; };
struct qcm_9ef_Energy { float3 transport; float energy9946; uint issues; };
bool qcm_9ef_finite(float x) { return (asuint(x)&0x7f800000u)!=0x7f800000u; }
bool qcm_9ef_finite2(float2 x) { return qcm_9ef_finite(x.x)&&qcm_9ef_finite(x.y); }
bool qcm_9ef_finite3(float3 x) { return qcm_9ef_finite(x.x)&&qcm_9ef_finite(x.y)&&qcm_9ef_finite(x.z); }
bool qcm_9ef_finite4(float4 x) { return qcm_9ef_finite3(x.xyz)&&qcm_9ef_finite(x.w); }
uint qcm_9ef_gate(uint3 x,uint origin) {
 uint i = 0u;
 if (x.x!=1u) { i|=qcm_9ef_MISSING; }
 if (x.y!=1u) { i|=qcm_9ef_UNQUALIFIED; }
 if (x.z!=origin) { i|=qcm_9ef_ORIGIN; }
 return i;
}
float qcm_9ef_byte(uint x,uint k) { return float((x>>(k*8u))&255u)*asfloat(0x3b808081u); }
float qcm_9ef_half(uint x) { return qcm_9ef_half2(x&65535u).x; }
float3 qcm_9ef_packed3(uint x) {
 return float3(qcm_9ef_half((x<<4u)&32752u), qcm_9ef_half((x>>7u)&32752u), qcm_9ef_half((x>>22u)<<5u));
}
// The two authorized consumers only. ZERO_LOG is not a finite float proxy.
qcm_9ef_Log qcm_9ef_log(float x) {
 if (!qcm_9ef_finite(x)) { return qcm_9ef_Log_make(0.0,2u,qcm_9ef_NONFINITE); }
 if (x<0.0) { return qcm_9ef_Log_make(0.0,2u,qcm_9ef_DOMAIN); }
 if (x==0.0) { return qcm_9ef_Log_make(0.0,1u,0u); }
 precise float v = log2(x);
 if (!qcm_9ef_finite(v)) { return qcm_9ef_Log_make(0.0,2u,qcm_9ef_NONFINITE); }
 return qcm_9ef_Log_make(v,0u,0u);
}
qcm_9ef_Log qcm_9ef_log_product(qcm_9ef_Log x,float e) {
 if (x.issues!=0u) { return x; }
 if (!qcm_9ef_finite(e)) { return qcm_9ef_Log_make(0.0,2u,qcm_9ef_NONFINITE); }
 if (e<=0.0) { return qcm_9ef_Log_make(0.0,2u,qcm_9ef_DOMAIN); }
 if (x.tag==1u) { return x; }
 precise float v = x.value*e;
 if (!qcm_9ef_finite(v)) { return qcm_9ef_Log_make(0.0,2u,qcm_9ef_NONFINITE); }
 return qcm_9ef_Log_make(v,0u,0u);
}
qcm_9ef_Scalar qcm_9ef_log_exp(qcm_9ef_Log x) {
 if (x.issues!=0u) { return qcm_9ef_Scalar_make(0.0,x.issues); }
 if (x.tag==1u) { return qcm_9ef_Scalar_make(0.0,0u); }
 if (x.tag!=0u) { return qcm_9ef_Scalar_make(0.0,qcm_9ef_DOMAIN); }
 precise float v = exp2(x.value);
 if (!qcm_9ef_finite(v)) { return qcm_9ef_Scalar_make(0.0,qcm_9ef_NONFINITE); }
 return qcm_9ef_Scalar_make(max(v,0.0),0u);
}
qcm_9ef_Layer qcm_9ef_layer(float4 c,float4 n,float4 side,float3 tx,float weight,
 uint4 r85,uint4 r86,uint4 r87,uint4 r88,uint4 r89,uint4 r91,uint4 r93,uint4 prefix8) {
 qcm_9ef_Layer o = (qcm_9ef_Layer)0;
 if (!qcm_9ef_finite4(c)||!qcm_9ef_finite4(n)||!qcm_9ef_finite(side.a)||!qcm_9ef_finite3(tx)||!qcm_9ef_finite(weight)) {
  o.issues=qcm_9ef_NONFINITE;return o;
 }
 // F2196..2343 raw scalar decodes are retained at their original pre-sample_value stage in the caller contract.
 // Current kernel consumes basic C/N, Tx and Side.A; other branches need
 // their own role inputs or formulas. These are implementation capabilities,
 // not complete FLAGS/EXEC/UV values belonging to a captured instance.
 uint flags = r85.x; uint exec = r85.y;
 if ((flags&0x01006180u)!=0x01006180u || (flags&0xf0279e00u)!=0u
     || (exec&8192u)==0u || (exec&0x4f520740u)!=0u
     || (r86.x>>16u)!=257u || ((flags>>4u)&7u)>5u
     || (prefix8.y&4194304u)==0u) {
  o.issues=qcm_9ef_UNSUPPORTED;return o;
 }
 precise float3 tint = float3(qcm_9ef_byte(r88.x,0u), qcm_9ef_byte(r88.x,1u), qcm_9ef_byte(r88.x,2u));
 // F2556..58, 2662..76: literal mask1, basic square tint; no vertex-colour RGB multiply.
 o.s=(c.a*float(r86.x&255u)+float((r86.x>>8u)&255u))*asfloat(0x3b808080u);
 precise float3 squared = tint*tint;
 precise float3 minus_one = squared-((float3)(1.0));
 precise float3 masked = 1.0*minus_one;
 o.c=(masked+((float3)(1.0)))*c.rgb;
 precise float luma = dot(o.c,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
 o.side_weight=clamp((luma*float((r86.z>>8u)&255u)+float(r86.z&255u))*asfloat(0x3b808081u),0.0,1.0);
 // E is original literal zero because bit9 is clear. Original N/G/O F2728..2782.
 o.e=((float3)(0.0));
 o.g=(n.r*float(r86.y&255u)+float((r86.y>>8u)&255u))*asfloat(0x3b808080u);
 precise float strength = float((r86.y>>16u)&255u)*asfloat(0x3b808080u);
 precise float ux = ((n.g-0.5)*strength+0.5)*2.0-1.0;
 precise float uy = ((n.a-0.5)*strength+0.5)*2.0-1.0;
 precise float2 diamond = float2((ux+uy)*0.5, (ux-uy)*0.5);
 precise float nz = 1.0-abs(diamond.x)-abs(diamond.y);
 precise float3 nn = float3(diamond, nz);precise float nn2 = dot(nn,nn);
 if (!qcm_9ef_finite(nn2)) {o.issues=qcm_9ef_NONFINITE;return o;}
 if (nn2<=0.0) {o.issues=qcm_9ef_DOMAIN;return o;}
 precise float3 unit = nn*rsqrt(nn2);
 o.xy=float2(dot(unit.xy,float2(1.0, 0.0)), dot(unit.xy,float2(0.0, 1.0)));
 o.o=n.b;
 // F2800: bit24 forces R/B selections to1, never removes the actual Side.A sample_value.
 // bit16/17/18/15 clear imply original MFP, film, amount, threshold zero phi.
 o.mfp=((float3)(0.0));o.film=0.0;o.amount=0.0;o.threshold=0.0;
 o.thickness=max(side.a*qcm_9ef_half((r87.z<<4u)&32752u),asfloat(0x3b808081u));
 precise float3 colour_normalized = ((float3)(1.0));
 if (luma>asfloat(0x33ff8cf1u)) {colour_normalized=clamp((1.0/luma)*o.c,((float3)(0.0)),((float3)(1.0)));}
 precise float3 side_reference = qcm_9ef_packed3(r93.y);
 o.side_colour=(colour_normalized-side_reference)*qcm_9ef_byte(r87.x,3u)+side_reference;
 // F2937..2984: raw tint squared, actual Tx RGB, raw prefix Beer exponent.
 precise float3 tc = float3(qcm_9ef_byte(r87.x,0u), qcm_9ef_byte(r87.x,1u), qcm_9ef_byte(r87.x,2u));
 precise float3 base = (tc*tc)*tx;
 precise float exponent = o.thickness*qcm_9ef_half((r87.z>>7u)&32752u);
 qcm_9ef_Log lr = qcm_9ef_log(base.r);qcm_9ef_Log lg = qcm_9ef_log(base.g);qcm_9ef_Log lb = qcm_9ef_log(base.b);
 qcm_9ef_Log mr = qcm_9ef_log_product(lr,exponent);qcm_9ef_Log mg = qcm_9ef_log_product(lg,exponent);qcm_9ef_Log mb = qcm_9ef_log_product(lb,exponent);
 qcm_9ef_Scalar er = qcm_9ef_log_exp(mr);qcm_9ef_Scalar eg = qcm_9ef_log_exp(mg);qcm_9ef_Scalar eb = qcm_9ef_log_exp(mb);
 o.issues=er.issues|eg.issues|eb.issues;o.tx=float3(er.value, eg.value, eb.value);
 o.coverage=weight;
 if (!qcm_9ef_finite3(o.c)||!qcm_9ef_finite(o.s)||!qcm_9ef_finite(o.g)||!qcm_9ef_finite3(o.side_colour)||!qcm_9ef_finite(o.thickness)) {o.issues|=qcm_9ef_NONFINITE;}
 return o;
}
// Own prefix finite branch: selected184 sentinel, selected185 sentinel, no frame class/field request.
// Separate source reloads are passed independently; success does not restore their original producer.
qcm_9ef_Post qcm_9ef_post(qcm_9ef_Layer l,float3 geometric_n,float3 t,float3 b,float front_sign,
 float scene23_x,uint scene24_initial,uint scene24_reload,uint instance198,float camera5_x_reload,uint scene248_z,
 uint selected184,uint frame3961,uint selected185,float3 camera6_reload,float3 position272,
 float3 position_dx,float3 position_dy,float2 uv_dx,float2 uv_dy,uint4 prefix8) {
 qcm_9ef_Post o = (qcm_9ef_Post)0;o.issues=l.issues;
 if (o.issues!=0u) {return o;}
 if (!qcm_9ef_finite3(geometric_n)||!qcm_9ef_finite3(t)||!qcm_9ef_finite3(b)||!qcm_9ef_finite(front_sign)||!qcm_9ef_finite(scene23_x)) {o.issues=qcm_9ef_NONFINITE;return o;}
 // Native prefix image/height and wet/decal producers are not inputs of
 // this bounded program. Reject their live requests rather than pinning C8.y.
 uint category = (prefix8.x>>7u)&7u;
 if ((prefix8.y&0x0f000007u)!=0u || (prefix8.x&536870912u)==0u
     || (category>=2u && category<=4u) || (instance198&6u)==6u) {
  o.issues=qcm_9ef_UNSUPPORTED;return o;
 }
 precise float local_z = 1.0-asfloat(0x3f19999au)*dot(l.xy,l.xy);
 precise float3 local_n = float3(l.xy, local_z);precise float local_length = dot(local_n,local_n);
 if (!qcm_9ef_finite(local_length)) {o.issues=qcm_9ef_NONFINITE;return o;}
 if (local_length<=0.0) {o.issues=qcm_9ef_DOMAIN;return o;}
 precise float3 local_unit = local_n*rsqrt(local_length);
 precise float sign = select(front_sign<0.0&&(prefix8.y&4096u)!=0u, -1.0, 1.0);
 precise float3 signed_t = sign*t;precise float3 signed_b = sign*b;
 precise float3 normal = (local_unit.x*signed_t+local_unit.z*geometric_n)+local_unit.y*signed_b;
 precise float length = dot(normal,normal);
 if (!qcm_9ef_finite(length)) {o.issues=qcm_9ef_NONFINITE;return o;}
 if (length<=0.0) {o.issues=qcm_9ef_DOMAIN;return o;}
 o.n=normal*rsqrt(length);
 // F3751..3806: both camera/scene reloads precede the sentinel branch.
 if (!qcm_9ef_finite(camera5_x_reload)) {o.issues=qcm_9ef_NONFINITE;return o;}
 bool spatial_enabled = (camera5_x_reload!=0.0&&scene248_z!=0u)||(prefix8.x&1073741824u)==0u;
 if (selected184!=65535u&&spatial_enabled) {o.issues=qcm_9ef_UNSUPPORTED;return o;}
 precise float m = clamp(l.s+asfloat(0xbdcccccdu),0.0,1.0)*asfloat(0x3f8e38e4u);
 precise float d = min(l.s,asfloat(0x3dcccccdu));
 o.cd=clamp(clamp(1.0-m,0.0,1.0)*l.c,((float3)(0.0)),((float3)(1.0)));
 o.f0=clamp(m*l.c+((float3)(d)),((float3)(0.0)),((float3)(1.0)));o.g=clamp(l.g,0.0,1.0);o.o=l.o;
 // MFP is zero in this implemented material branch; normalization retains zero.
 precise float cd_max = max(o.cd.r,max(o.cd.g,o.cd.b));precise float reciprocal = 0.0;
 if (cd_max>0.0) {reciprocal=asfloat(2129859010u-asuint(cd_max));}
 precise float3 cd_mfp = o.cd*l.mfp;o.mfp=cd_mfp*reciprocal;
 // F3936 phi from3827 under own Beer flag; no alias across global/wet branches.
 o.t5217=l.tx;
 bool special = ((scene24_initial&12u)!=4u)&&((scene24_initial&3u)!=0u);
 if ((scene24_initial&12u)==4u&&(scene24_initial&3u)!=0u) {o.issues=qcm_9ef_UNSUPPORTED;return o;}
 precise float c3939 = l.c.x+0.0;precise float cd_luma = dot(o.cd,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
 if (special) {o.cd=float3(c3939, cd_luma, 1.0);precise float mfp_luma = dot(o.mfp,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));o.mfp=((float3)(mfp_luma));}
 if ((scene24_reload&16u)!=0u) {o.cd=max(clamp(clamp(1.0-m,0.0,1.0)*l.c,((float3)(0.0)),((float3)(1.0))),((float3)(c3939)));}
 o.class4000=select(special, 1u, 0u);
 // t94 is a runtime frame word, not material R8. class mask != field mask.
 if ((frame3961&229376u)!=0u||(frame3961&237632u)!=0u) {o.issues=qcm_9ef_UNSUPPORTED;return o;}
 // Inactive original class produces4001=0, so rain predicate5241 is false.
 precise float3 absolute_position = camera6_reload+position272;
 precise float2 uv_min = float2(min(uv_dx.x,uv_dy.x), min(uv_dx.y,uv_dy.y));
 if (!qcm_9ef_finite3(absolute_position)||!qcm_9ef_finite3(position_dx)||!qcm_9ef_finite3(position_dy)||!qcm_9ef_finite2(uv_min)) {o.issues=qcm_9ef_NONFINITE;return o;}
 if (selected185!=65535u) {o.issues=qcm_9ef_UNSUPPORTED;return o;}
 // F5207 phi: no global, actual class coverage0 ->5788 original no-rain incoming.
 o.coverage=l.coverage; // F4723 %3831 incoming2733; not category2874.
 if (!qcm_9ef_finite3(o.cd)||!qcm_9ef_finite3(o.f0)||!qcm_9ef_finite3(o.mfp)||!qcm_9ef_finite3(o.n)) {o.issues=qcm_9ef_NONFINITE;}
 return o;
}
qcm_9ef_View qcm_9ef_view(qcm_9ef_Post p,float3 original_unit_n,float3 dx,float3 dy,float3 negative_view,float camera9_z) {
 qcm_9ef_View o = (qcm_9ef_View)0;o.issues=p.issues;
 if (o.issues!=0u) {return o;}
 if (!qcm_9ef_finite3(original_unit_n)||!qcm_9ef_finite3(dx)||!qcm_9ef_finite3(dy)||!qcm_9ef_finite3(negative_view)||!qcm_9ef_finite(camera9_z)) {o.issues=qcm_9ef_NONFINITE;return o;}
 precise float rough = max(1.0-p.g,asfloat(0x3cf5c28fu));precise float square = rough*rough;
 precise float scale = camera9_z*asfloat(0x3eb504f3u);
 precise float3 sum = abs(dy)+abs(dx);precise float3 corrected = sum*scale+original_unit_n;
 precise float length = dot(corrected,corrected);
 if (!qcm_9ef_finite(length)) {o.issues=qcm_9ef_NONFINITE;return o;}
 if (length<=0.0) {o.issues=qcm_9ef_DOMAIN;return o;}
 precise float3 normalized = corrected*rsqrt(length);precise float error = dot(normalized,original_unit_n)-1.0;
 precise float fourth = square*square;precise float delta = error*asfloat(0x3c5e5bd8u);precise float base = max(fourth-delta,0.0);
 // Third Log consumer is not covered by the two-chain ZERO_LOG authorization.
 if (!qcm_9ef_finite(base)) {o.issues=qcm_9ef_NONFINITE;return o;}
 if (base<=0.0) {o.issues=qcm_9ef_DOMAIN;return o;}
 precise float logarithm = log2(base);precise float exponent = logarithm*0.25;o.roughness=exp2(exponent);
 precise float filtered_g = 1.0-o.roughness;o.nv=clamp(dot(p.n,negative_view),0.0,1.0);
 o.lut_uv=float2(o.nv*0.984375+0.0078125, filtered_g*0.984375+0.0078125);
 if (!qcm_9ef_finite(o.roughness)||!qcm_9ef_finite2(o.lut_uv)) {o.issues=qcm_9ef_NONFINITE;}
 return o;
}
qcm_9ef_Energy qcm_9ef_energy(qcm_9ef_Post p,qcm_9ef_Layer l,qcm_9ef_View v,float2 lut_rg) {
 qcm_9ef_Energy o = (qcm_9ef_Energy)0;o.issues=p.issues|v.issues;
 if (o.issues!=0u) {return o;}
 if (!qcm_9ef_finite2(lut_rg)) {o.issues=qcm_9ef_NONFINITE;return o;}
 precise float f0_b = select((p.class4000&1u)!=0u, 0.0, p.f0.b);
 precise float3 products = lut_rg.x*float3(p.f0.r, p.f0.g, f0_b);
 precise float3 energy = products+((float3)(lut_rg.y));precise float denominator = lut_rg.x+lut_rg.y;
 if (!qcm_9ef_finite(denominator)) {o.issues=qcm_9ef_NONFINITE;return o;}
 if (denominator==0.0) {o.issues=qcm_9ef_DOMAIN;return o;}
 precise float reciprocal = 1.0/denominator;precise float reciprocal_minus_one = reciprocal-1.0;
 if (!qcm_9ef_finite(reciprocal_minus_one)||!qcm_9ef_finite3(energy)) {o.issues=qcm_9ef_NONFINITE;return o;}
 precise float e7172 = 1.0-max(energy.r,max(energy.g,energy.b));
 // Actual raw threshold0 suppresses t32, not the signed conversion9935 below.
 if (l.threshold>0.0) {o.issues=qcm_9ef_UNSUPPORTED;return o;}
 precise float one_minus_nv = 1.0-v.nv;precise float signed_bits = float(asint(one_minus_nv));
 precise float k = 5.0-l.amount*4.0;precise float a = l.amount*asfloat(0x4f7dfc4au)+asfloat(0xcf7dfc4au);
 precise float product = signed_bits*k;precise float converted = a+product;
 if (!qcm_9ef_finite(converted)) {o.issues=qcm_9ef_NONFINITE;return o;}
 if (converted < -2147483648.0 || converted >= 2147483648.0) {o.issues=qcm_9ef_DOMAIN;return o;}
 int integer = int(converted);precise float reinterpreted = asfloat(integer);
 if (!qcm_9ef_finite(reinterpreted)) {o.issues=qcm_9ef_NONFINITE;return o;}
 precise float s9937 = clamp(reinterpreted,0.0,1.0);precise float s9938 = s9937*l.film;
 o.energy9946=(1.0-s9938)*e7172;
 precise float denominator_nv = max(v.nv,asfloat(0x3a83126fu));precise float e = 1.0/denominator_nv;
 qcm_9ef_Log lr = qcm_9ef_log(p.t5217.r);qcm_9ef_Log lg = qcm_9ef_log(p.t5217.g);qcm_9ef_Log lb = qcm_9ef_log(p.t5217.b);
 qcm_9ef_Log mr = qcm_9ef_log_product(lr,e);qcm_9ef_Log mg = qcm_9ef_log_product(lg,e);qcm_9ef_Log mb = qcm_9ef_log_product(lb,e);
 qcm_9ef_Scalar er = qcm_9ef_log_exp(mr);qcm_9ef_Scalar eg = qcm_9ef_log_exp(mg);qcm_9ef_Scalar eb = qcm_9ef_log_exp(mb);
 o.issues=er.issues|eg.issues|eb.issues;
 precise float3 viewed = float3(er.value, eg.value, eb.value);precise float3 products_view = viewed*o.energy9946;
 precise float3 minus_one = products_view-((float3)(1.0));precise float3 weighted = minus_one*p.coverage;
 o.transport=weighted+((float3)(1.0));
 if (!qcm_9ef_finite3(o.transport)||!qcm_9ef_finite(o.energy9946)) {o.issues|=qcm_9ef_NONFINITE;}
 return o;
}

// Own F1770..2017 plain actual1x1/bit8off/bit30off domain. Neutral words do not skip arithmetic.
float2 qcm_9ef_uv(float2 input_uv,float time504_w,uint4 r85,uint4 r86,uint4 r89) {
 precise float2 scale = qcm_9ef_packed3(r85.z).xy;
 precise float angle = qcm_9ef_half((r85.z>>22u)<<5u);
 precise float2 offset = qcm_9ef_half2(r85.w);
 precise float2 centre = qcm_9ef_half2(r89.w);
 precise float2 scroll = qcm_9ef_half2(r89.z);
 precise float speed = qcm_9ef_half(r89.y>>16u);
 precise float phase_x = frac(time504_w*scroll.x)+offset.x;
 precise float phase_y = frac(time504_w*scroll.y)+offset.y;
 precise float phase = frac(time504_w*speed);
 precise float radians = phase*asfloat(0x40c90fdbu)+angle;
 precise float sn = sin(radians);precise float cs = cos(radians);precise float minus_sn = -sn;
 precise float2 centred = (input_uv-((float2)(0.5)))*centre+((float2)(0.5));
 precise float2 scaled = centred*scale;
 precise float x = mad(minus_sn,scaled.y,scaled.x*cs);
 precise float y = mad(cs,scaled.y,scaled.x*sn);
 return float2(phase_x+x, phase_y+y);
}
