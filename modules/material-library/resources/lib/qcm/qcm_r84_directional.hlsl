// Own PS0439/9110 R84 consumer, finite source-ordered reference.
// CNS, final-prefix geometry and light/probe scheduling remain explicit preview cuts.
static const uint qcm_r84_MISSING =1u;static const uint qcm_r84_UNQUALIFIED =2u;static const uint qcm_r84_ORIGIN =4u;
static const uint qcm_r84_NONFINITE =8u;static const uint qcm_r84_DOMAIN =16u;static const uint qcm_r84_UNSUPPORTED =32u;
struct qcm_r84_Directions { float3 first;float3 second;float b;uint issues; };
qcm_r84_Directions qcm_r84_Directions_make(float3 first, float3 second, float b, uint issues) { qcm_r84_Directions result_struct = {first, second, b, issues}; return result_struct; }
struct qcm_r84_Vector { float3 value;uint issues; };
struct qcm_r84_Lobes { float first;float second;float3 weighted;uint issues; };
bool qcm_r84_finite(float x) {return (asuint(x)&0x7f800000u)!=0x7f800000u;}
bool qcm_r84_finite2(float2 x) {return qcm_r84_finite(x.x)&&qcm_r84_finite(x.y);}
bool qcm_r84_finite3(float3 x) {return qcm_r84_finite2(x.xy)&&qcm_r84_finite(x.z);}
bool qcm_r84_finite4(float4 x) {return qcm_r84_finite3(x.xyz)&&qcm_r84_finite(x.w);}
uint qcm_r84_gate(uint3 g, uint origin) {
 uint i = 0u;if (g.x!=1u) {i|=qcm_r84_MISSING;}if (g.y!=1u) {i|=qcm_r84_UNQUALIFIED;}if (g.z!=origin) {i|=qcm_r84_ORIGIN;}return i;
}
// Own R84 RG remain unscaled, R93 low/high LegacyF16ToF32 scale only B/A.
qcm_r84_Directions qcm_r84_directions(float4 direction_sample, uint r93, float3 n, float3 t, float3 b, float instance56_w) {
 qcm_r84_Directions o = (qcm_r84_Directions)0;
 if (!qcm_r84_finite4(direction_sample)||!qcm_r84_finite3(n)||!qcm_r84_finite3(t)||!qcm_r84_finite3(b)||!qcm_r84_finite(instance56_w)) {o.issues=qcm_r84_NONFINITE;return o;}
 precise float scale_b = float2(f16tof32((r93&65535u) & 65535u), f16tof32((r93&65535u) >> 16u)).x;precise float scale_a = float2(f16tof32((r93>>16u) & 65535u), f16tof32((r93>>16u) >> 16u)).x;
 o.b=scale_b*direction_sample.b;precise float sa = scale_a*direction_sample.a;
 precise float x2 = direction_sample.r*2.0;precise float y2 = direction_sample.g*2.0;
 precise float y = y2-1.0;precise float x = x2+asfloat(0xbf7ff972u);precise float q = dot(float2(x, y),float2(x, y));
 if (!qcm_r84_finite(q)||!qcm_r84_finite(o.b)||!qcm_r84_finite(sa)) {o.issues=qcm_r84_NONFINITE;return o;}
 if (q<=0.0) {o.issues=qcm_r84_DOMAIN;return o;}
 precise float rq = rsqrt(q);precise float ux = rq*x;precise float uy = rq*y;
 precise float3 xt = ux*t;precise float3 yb = uy*b;precise float3 basis = xt+yb;precise float bl = dot(basis,basis);
 if (!qcm_r84_finite(bl)) {o.issues=qcm_r84_NONFINITE;return o;}if (bl<=0.0) {o.issues=qcm_r84_DOMAIN;return o;}
 precise float br = rsqrt(bl);precise float3 basis_unit = basis*br;
 precise float offset = instance56_w+sa;precise float3 shifted = offset*n;precise float3 first = shifted+basis_unit;precise float fl = dot(first,first);
 if (!qcm_r84_finite(fl)) {o.issues=qcm_r84_NONFINITE;return o;}if (fl<=0.0) {o.issues=qcm_r84_DOMAIN;return o;}
 precise float fr = rsqrt(fl);o.first=first*fr;
 precise float3 second_offset = n*sa;precise float3 second = basis_unit+second_offset;precise float sl = dot(second,second);
 if (!qcm_r84_finite(sl)) {o.issues=qcm_r84_NONFINITE;return o;}if (sl<=0.0) {o.issues=qcm_r84_DOMAIN;return o;}
 precise float sr = rsqrt(sl);o.second=sr*second;
 if (!qcm_r84_finite3(o.first)||!qcm_r84_finite3(o.second)) {o.issues=qcm_r84_NONFINITE;}return o;
}
/** @brief 原生方向反射；保留各程序双叉积与法线减加的实际求值顺序。
 * @param subtract_normal_first 为真时按负法线先减后加，假时先求双叉积再减法线。
 */
qcm_r84_Vector qcm_r84_reflection(qcm_r84_Directions d, float3 n, float3 incident, bool subtract_normal_first) {
 qcm_r84_Vector o = (qcm_r84_Vector)0;o.issues=d.issues;if (o.issues!=0u) {return o;}
 if (!qcm_r84_finite3(n)||!qcm_r84_finite3(incident)) {o.issues=qcm_r84_NONFINITE;return o;}
 precise float3 c1 = cross(incident,d.first);
 precise float3 delta;
 if (subtract_normal_first) {
  // Own628fe keeps (-N - one cross product) + the other product.
  precise float3 negative_normal = -n;
  delta.x = (negative_normal.x-c1.z*d.first.y)+c1.y*d.first.z;
  delta.y = (negative_normal.y-c1.x*d.first.z)+c1.z*d.first.x;
  delta.z = (negative_normal.z-c1.y*d.first.x)+c1.x*d.first.y;
 } else {
  precise float3 c2 = cross(c1,d.first);delta=c2-n;
 }
 precise float3 scaled = delta*d.b;precise float3 blend = scaled+n;precise float bl = dot(blend,blend);
 if (!qcm_r84_finite(bl)) {o.issues=qcm_r84_NONFINITE;return o;}if (bl<=0.0) {o.issues=qcm_r84_DOMAIN;return o;}
 precise float br = rsqrt(bl);precise float3 unit = blend*br;precise float dot_in = dot(incident,unit);precise float twice = dot_in*2.0;
 precise float3 subtract = twice*unit;o.value=incident-subtract;
 if (!qcm_r84_finite3(o.value)) {o.issues=qcm_r84_NONFINITE;}return o;
}
/** @brief 保留已核实的先求双叉积、再减法线的原有调用顺序。 */
qcm_r84_Vector qcm_r84_reflection(qcm_r84_Directions d, float3 n, float3 incident) {
 return qcm_r84_reflection(d,n,incident,false);
}
// Original direct cap-adjusted reflection producer; threshold/support inputs are independent.
qcm_r84_Vector qcm_r84_cap(float3 n, float3 incident, float3 light, float threshold) {
 qcm_r84_Vector o = (qcm_r84_Vector)0;
 if (!qcm_r84_finite3(n)||!qcm_r84_finite3(incident)||!qcm_r84_finite3(light)||!qcm_r84_finite(threshold)) {o.issues=qcm_r84_NONFINITE;return o;}
 precise float sq = threshold*threshold;precise float root_arg = 1.0-sq;
 if (!qcm_r84_finite(root_arg)) {o.issues=qcm_r84_NONFINITE;return o;}if (root_arg<0.0) {o.issues=qcm_r84_DOMAIN;return o;}
 precise float cap_root = sqrt(root_arg);precise float nv = dot(incident,n);precise float3 reflect_n = (nv*2.0)*n;precise float3 reflected = incident-reflect_n;
 precise float test = dot(light,reflected);
 if (test>threshold) {o.value=reflected;return o;}
 precise float3 axial = threshold*light;precise float3 first_cross = cross(reflected,light);precise float3 orthogonal = cross(light,first_cross);precise float ol = dot(orthogonal,orthogonal);
 if (!qcm_r84_finite(ol)) {o.issues=qcm_r84_NONFINITE;return o;}if (ol<=0.0) {o.issues=qcm_r84_DOMAIN;return o;}
 precise float oroot = rsqrt(ol);precise float sized = oroot*cap_root;o.value=sized*orthogonal+axial;
 if (!qcm_r84_finite3(o.value)) {o.issues=qcm_r84_NONFINITE;}return o;
}
// Exact two original reflection lobe chains. No log/pow or GGX substitute.
qcm_r84_Lobes qcm_r84_lobes(qcm_r84_Directions d, float3 n, float3 incident, float3 light, float2 g_pair, float scene84_z, float cap_w, float4 instance72, float3 cd) {
 qcm_r84_Lobes o = (qcm_r84_Lobes)0;o.issues=d.issues;if (o.issues!=0u) {return o;}
 if (!qcm_r84_finite2(g_pair)||!qcm_r84_finite(scene84_z)||!qcm_r84_finite4(instance72)||!qcm_r84_finite3(cd)) {o.issues=qcm_r84_NONFINITE;return o;}
 qcm_r84_Vector cap = qcm_r84_cap(n,incident,light,cap_w);o.issues|=cap.issues;if (o.issues!=0u) {return o;}
 precise float3 hraw = cap.value-incident;precise float nl2 = dot(n,n);precise float hl2 = dot(hraw,hraw);
 if (!qcm_r84_finite(nl2)||!qcm_r84_finite(hl2)) {o.issues=qcm_r84_NONFINITE;return o;}if (nl2<=0.0||hl2<=0.0) {o.issues=qcm_r84_DOMAIN;return o;}
 precise float nr = rsqrt(nl2);precise float3 nu = nr*n;precise float hr = rsqrt(hl2);precise float3 h = hr*hraw;
 precise float nh = dot(nu,h);precise float nh2 = nh*nh;precise float abs_nl = abs(dot(light,n));precise float nv = clamp(dot(n,-incident),0.0,1.0);
 precise float r0 = max(1.0-g_pair.x,asfloat(0x3cf5c28fu));precise float r02 = r0*r0;precise float r04 = r02*r02;
 precise float dh0 = dot(d.first,h);precise float width = max(1.0-d.b,asfloat(0x3c23d70au));precise float width2 = width*width;
 precise float wide0 = width2*r04;precise float wide02 = wide0*r04;precise float dh02 = dh0*dh0;precise float nh_remainder = 1.0-nh2;
 precise float remainder0 = nh_remainder-dh02;precise float term0a = r04*dh02;precise float term0b = wide0*remainder0;
 precise float sum0 = term0b+term0a;precise float term0c = wide02*nh2;precise float shape0 = sum0+term0c;
 precise float minus0 = 1.0-r04;precise float nv2 = nv*nv;precise float arg0a = minus0*nv2+r04;
 if (!qcm_r84_finite(arg0a)) {o.issues=qcm_r84_NONFINITE;return o;}
 precise float root0a = asfloat((asint(arg0a)>>1u)+532487669);precise float v0a = root0a*abs_nl;
 precise float abs_nl2 = abs_nl*abs_nl;precise float arg0b = minus0*abs_nl2+r04;
 if (!qcm_r84_finite(arg0b)) {o.issues=qcm_r84_NONFINITE;return o;}
 precise float root0b = asfloat((asint(arg0b)>>1u)+532487669);precise float v0b = root0b*nv;
 precise float visibility0 = v0a+v0b;precise float denom0a = shape0*shape0;precise float denom0b = denom0a*2.0;
 precise float denominator0 = max(denom0b*visibility0,asfloat(0x00800000u));precise float inverse0 = 1.0/denominator0;
 int word0 = asint(r04);precise float float_word0 = float(word0);precise float affine0a = float_word0*asfloat(0x3f3fb98cu);precise float affine0 = affine0a+asfloat(0x4d7f13e2u);
 if (!qcm_r84_finite(affine0)) {o.issues=qcm_r84_NONFINITE;return o;}if (affine0< -2147483648.0||affine0>=2147483648.0) {o.issues=qcm_r84_DOMAIN;return o;}
 precise float power0 = asfloat(int(affine0));precise float width_term = scene84_z*asfloat(0x3ec074ebu);precise float reciprocal_arg0 = power0+width_term;
 if (!qcm_r84_finite(reciprocal_arg0)) {o.issues=qcm_r84_NONFINITE;return o;}int reciprocal_word0 = asint(reciprocal_arg0);
 if (reciprocal_word0< -17624637) {o.issues=qcm_r84_DOMAIN;return o;}
 precise float reciprocal0 = asfloat(2129859010-reciprocal_word0);
 precise float product0a = width*r04;precise float product0b = product0a*inverse0;precise float product0c = product0b*wide02;
 precise float product0d = product0c*power0;o.first=product0d*reciprocal0;
 precise float r1 = max(1.0-g_pair.y,asfloat(0x3cf5c28fu));precise float r12 = r1*r1;precise float r14 = r12*r12;precise float dh1 = dot(d.second,h);
 precise float wide1 = r14*width2;precise float wide12 = wide1*r14;precise float dh12 = dh1*dh1;precise float remainder1 = nh_remainder-dh12;
 precise float term1a = r14*dh12;precise float term1b = wide1*remainder1;precise float sum1 = term1b+term1a;
 precise float term1c = wide12*nh2;precise float shape1 = sum1+term1c;precise float minus1 = 1.0-r14;
 precise float arg1a = minus1*nv2+r14;
 if (!qcm_r84_finite(arg1a)) {o.issues=qcm_r84_NONFINITE;return o;}
 precise float root1a = asfloat((asint(arg1a)>>1u)+532487669);precise float v1a = root1a*abs_nl;
 precise float arg1b = minus1*abs_nl2+r14;
 if (!qcm_r84_finite(arg1b)) {o.issues=qcm_r84_NONFINITE;return o;}
 precise float root1b = asfloat((asint(arg1b)>>1u)+532487669);precise float v1b = root1b*nv;
 precise float visibility1 = v1a+v1b;precise float denom1a = shape1*shape1;precise float denom1b = denom1a*2.0;
 precise float denominator1 = max(denom1b*visibility1,asfloat(0x00800000u));precise float inverse1 = 1.0/denominator1;
 int word1 = asint(r14);precise float float_word1 = float(word1);precise float affine1a = float_word1*asfloat(0x3f3fb98cu);precise float affine1 = affine1a+asfloat(0x4d7f13e2u);
 if (!qcm_r84_finite(affine1)) {o.issues=qcm_r84_NONFINITE;return o;}if (affine1< -2147483648.0||affine1>=2147483648.0) {o.issues=qcm_r84_DOMAIN;return o;}
 precise float power1 = asfloat(int(affine1));precise float reciprocal_arg1 = power1+width_term;
 if (!qcm_r84_finite(reciprocal_arg1)) {o.issues=qcm_r84_NONFINITE;return o;}int reciprocal_word1 = asint(reciprocal_arg1);
 if (reciprocal_word1< -17624637) {o.issues=qcm_r84_DOMAIN;return o;}
 precise float reciprocal1 = asfloat(2129859010-reciprocal_word1);
 precise float product1a = r14*width;precise float product1b = product1a*inverse1;precise float product1c = product1b*wide12;
 precise float product1d = product1c*power1;o.second=product1d*reciprocal1;
 precise float3 colour_term = instance72.w*cd;precise float3 gain = colour_term+instance72.xyz;
 precise float3 weighted_first = gain*o.first;o.weighted=((float3)(o.second))+weighted_first;
 if (!qcm_r84_finite(o.first)||!qcm_r84_finite(o.second)||!qcm_r84_finite3(o.weighted)) {o.issues=qcm_r84_NONFINITE;}return o;
}

// Own0439 only: authorized normative reference for the four exact Log chains.
// ZERO_LOG is an integer semantic tag; no floating -Inf is materialized.
// Positive finite original exponent and source-order operations are mandatory.
struct qcm_r84_Log { float value;uint zero_log;uint issues; };
struct qcm_r84_Tx { float3 value;uint3 zero_log;uint issues; };
qcm_r84_Tx qcm_r84_Tx_make(float3 value, uint3 zero_log, uint issues) { qcm_r84_Tx result_struct = {value, zero_log, issues}; return result_struct; }
struct qcm_r84_Thickness { float value;uint issues; };
qcm_r84_Log qcm_r84_tx_log(float x) {
 qcm_r84_Log o = (qcm_r84_Log)0;
 if (!qcm_r84_finite(x)) {o.issues=qcm_r84_NONFINITE;return o;}
 if (x<0.0) {o.issues=qcm_r84_DOMAIN;return o;}
 if (x==0.0) {o.zero_log=1u;return o;}
 o.value=log2(x);if (!qcm_r84_finite(o.value)) {o.issues=qcm_r84_NONFINITE;}return o;
}
qcm_r84_Log qcm_r84_tx_exp(qcm_r84_Log x, float exponent, bool exponent_first) {
 qcm_r84_Log o = (qcm_r84_Log)0;o.issues=x.issues;
 if (!qcm_r84_finite(exponent)) {o.issues|=qcm_r84_NONFINITE;return o;}
 if (exponent<=0.0) {o.issues|=qcm_r84_DOMAIN;return o;}if (o.issues!=0u) {return o;}
 if (x.zero_log==1u) {o.zero_log=1u;return o;}
 precise float product = x.value*exponent;if (exponent_first) {product=exponent*x.value;}
 if (!qcm_r84_finite(product)) {o.issues=qcm_r84_NONFINITE;return o;}
 precise float e = exp2(product);if (!qcm_r84_finite(e)) {o.issues=qcm_r84_NONFINITE;return o;}
 o.value=max(e,0.0);return o;
}
// F2668..76: actual Side alpha thickness executes before the R77 direction_sample.
// Bit14 controls its product/minimum, independently from bit13 Tx request.
qcm_r84_Thickness qcm_r84_tx_thickness(float side_alpha, uint flags, uint r87_z) {
 qcm_r84_Thickness o = (qcm_r84_Thickness)0;o.value=asfloat(0x3b808081u);
 precise float scale = float2(f16tof32(((r87_z<<4u)&32752u) & 65535u), f16tof32(((r87_z<<4u)&32752u) >> 16u)).x;
 if ((flags&16384u)!=0u) {
  if (!qcm_r84_finite(side_alpha)||!qcm_r84_finite(scale)) {o.issues=qcm_r84_NONFINITE;return o;}
  precise float scaled = side_alpha*scale;if (!qcm_r84_finite(scaled)) {o.issues=qcm_r84_NONFINITE;return o;}
  o.value=max(scaled,asfloat(0x3b808081u));
 }
 return o;
}
// F2784..2835: original R77 RGB and tint squares; then packed coefficient/Beer.
qcm_r84_Tx qcm_r84_tx_initial(float3 sample_rgb, qcm_r84_Thickness thickness, uint flags, uint r8_y, uint r87_x, uint r87_z) {
 qcm_r84_Tx o = (qcm_r84_Tx)0;o.issues=thickness.issues;
 if (!qcm_r84_finite3(sample_rgb)) {o.issues|=qcm_r84_NONFINITE;return o;}
 if ((flags&8192u)==0u) {o.issues|=qcm_r84_UNSUPPORTED;return o;}
 if (o.issues!=0u) {return o;}
 precise float tint_r = float(r87_x&255u)*asfloat(0x3b808081u);
 precise float tint_g = float((r87_x>>8u)&255u)*asfloat(0x3b808081u);
 precise float tint_b = float((r87_x>>16u)&255u)*asfloat(0x3b808081u);
 precise float r2 = tint_r*tint_r;precise float base_r = r2*sample_rgb.r;
 precise float g2 = tint_g*tint_g;precise float base_g = g2*sample_rgb.g;
 precise float b2 = tint_b*tint_b;precise float base_b = b2*sample_rgb.b;
 precise float chosen = select((r8_y&4194304u)!=0u, thickness.value, 1.0);
 precise float coefficient = float2(f16tof32(((r87_z>>7u)&32752u) & 65535u), f16tof32(((r87_z>>7u)&32752u) >> 16u)).x;
 if (!qcm_r84_finite(coefficient)) {o.issues=qcm_r84_NONFINITE;return o;}precise float exponent = chosen*coefficient;
 qcm_r84_Log lr = qcm_r84_tx_log(base_r);qcm_r84_Log lg = qcm_r84_tx_log(base_g);qcm_r84_Log lb = qcm_r84_tx_log(base_b);
 qcm_r84_Log er = qcm_r84_tx_exp(lr,exponent,true);qcm_r84_Log eg = qcm_r84_tx_exp(lg,exponent,true);qcm_r84_Log eb = qcm_r84_tx_exp(lb,exponent,false);
 o.issues=er.issues|eg.issues|eb.issues;o.value=float3(er.value, eg.value, eb.value);
 o.zero_log=uint3(lr.zero_log, lg.zero_log, lb.zero_log);return o;
}
// F11671..11732: view chain uses saturated N.V, then energy and coverage.
qcm_r84_Tx qcm_r84_tx_view(qcm_r84_Tx tx5253, uint r8_y, float nv6802, float energy10082, float coverage3827) {
 qcm_r84_Tx o = tx5253;if (o.issues!=0u) {return o;}
 if (!qcm_r84_finite(nv6802)||!qcm_r84_finite(energy10082)||!qcm_r84_finite(coverage3827)) {o.issues=qcm_r84_NONFINITE;return o;}
 if ((r8_y&4194304u)!=0u) {
  precise float bounded = max(nv6802,asfloat(0x3a83126fu));precise float exponent = 1.0/bounded;
  qcm_r84_Log lr = qcm_r84_tx_log(tx5253.value.r);qcm_r84_Log lg = qcm_r84_tx_log(tx5253.value.g);qcm_r84_Log lb = qcm_r84_tx_log(tx5253.value.b);
  qcm_r84_Log er = qcm_r84_tx_exp(lr,exponent,false);qcm_r84_Log eg = qcm_r84_tx_exp(lg,exponent,false);qcm_r84_Log eb = qcm_r84_tx_exp(lb,exponent,false);
  o.issues|=er.issues|eg.issues|eb.issues;o.value=float3(er.value, eg.value, eb.value);o.zero_log=uint3(lr.zero_log, lg.zero_log, lb.zero_log);
 }
 precise float3 scaled = o.value*energy10082;precise float3 minus_one = scaled-((float3)(1.0));
 precise float3 covered = minus_one*coverage3827;o.value=covered+((float3)(1.0));
 if (!qcm_r84_finite3(o.value)) {o.issues|=qcm_r84_NONFINITE;}return o;
}
// F11763..11781: K multiplies only independent backward SH, then coverage.
// The two source accumulators are distinct; this pure function is not an MRT
// writer or a final background coefficient. backward_sh7367 already includes
// its source visibility/scene scale; no extra Cd/F0/occlusion factor belongs here.
struct qcm_r84_ViewSH { float3 target0;float3 target1;uint issues; };
qcm_r84_ViewSH qcm_r84_tx_view_sh(qcm_r84_Tx factor, float3 backward_sh7367, float coverage3827, float target1_weight10178, uint r8_y) {
 qcm_r84_ViewSH o = (qcm_r84_ViewSH)0;o.issues=factor.issues;if (o.issues!=0u) {return o;}
 if (!qcm_r84_finite3(backward_sh7367)||!qcm_r84_finite(coverage3827)) {o.issues=qcm_r84_NONFINITE;return o;}
 if ((r8_y&4194304u)!=0u) {
  precise float3 weighted = factor.value*backward_sh7367;o.target0=weighted*coverage3827;
 }else{
  if (!qcm_r84_finite(target1_weight10178)) {o.issues=qcm_r84_NONFINITE;return o;}
  precise float source10187 = target1_weight10178*coverage3827;
  precise float3 weighted = factor.value*backward_sh7367;o.target1=weighted*source10187;
 }
 if (!qcm_r84_finite3(o.target0)||!qcm_r84_finite3(o.target1)) {o.issues=qcm_r84_NONFINITE;}return o;
}

// F12470..12503: independent first/direct signed N.L root and branch-selected bit22.
qcm_r84_Tx qcm_r84_tx_direct(qcm_r84_Tx tx5253, bool angular_enabled, float nl10309, float visibility10836, float channel10834) {
 qcm_r84_Tx o = tx5253;if (o.issues!=0u) {return o;}
 if (!qcm_r84_finite(nl10309)||!qcm_r84_finite(visibility10836)||!qcm_r84_finite(channel10834)) {o.issues=qcm_r84_NONFINITE;return o;}
 precise float absolute = abs(nl10309);
 if (angular_enabled) {
  precise float bounded = max(absolute,asfloat(0x3a83126fu));precise float exponent = 1.0/bounded;
  qcm_r84_Log lr = qcm_r84_tx_log(tx5253.value.r);qcm_r84_Log lg = qcm_r84_tx_log(tx5253.value.g);qcm_r84_Log lb = qcm_r84_tx_log(tx5253.value.b);
  qcm_r84_Log er = qcm_r84_tx_exp(lr,exponent,false);qcm_r84_Log eg = qcm_r84_tx_exp(lg,exponent,false);qcm_r84_Log eb = qcm_r84_tx_exp(lb,exponent,false);
  o.issues|=er.issues|eg.issues|eb.issues;o.value=float3(er.value, eg.value, eb.value);o.zero_log=uint3(lr.zero_log, lg.zero_log, lb.zero_log);
 }
 precise float backwards = clamp(-nl10309,0.0,1.0);precise float weight = visibility10836*backwards;
 precise float3 weighted = o.value*weight;o.value=weighted*channel10834;
 if (!qcm_r84_finite3(o.value)) {o.issues|=qcm_r84_NONFINITE;}return o;
}
// F13943..13980: independent local signed N.L and ordered A*B*energy products.
qcm_r84_Tx qcm_r84_tx_local(qcm_r84_Tx tx5253, uint r8_y, float nl11560, float weight11603, float weight11583, float energy12184, float channel12182) {
 qcm_r84_Tx o = tx5253;if (o.issues!=0u) {return o;}
 if (!qcm_r84_finite(nl11560)||!qcm_r84_finite(weight11603)||!qcm_r84_finite(weight11583)||!qcm_r84_finite(energy12184)||!qcm_r84_finite(channel12182)) {o.issues=qcm_r84_NONFINITE;return o;}
 precise float absolute = abs(nl11560);
 if ((r8_y&4194304u)!=0u) {
  precise float bounded = max(absolute,asfloat(0x3a83126fu));precise float exponent = 1.0/bounded;
  qcm_r84_Log lr = qcm_r84_tx_log(tx5253.value.r);qcm_r84_Log lg = qcm_r84_tx_log(tx5253.value.g);qcm_r84_Log lb = qcm_r84_tx_log(tx5253.value.b);
  qcm_r84_Log er = qcm_r84_tx_exp(lr,exponent,false);qcm_r84_Log eg = qcm_r84_tx_exp(lg,exponent,false);qcm_r84_Log eb = qcm_r84_tx_exp(lb,exponent,false);
  o.issues|=er.issues|eg.issues|eb.issues;o.value=float3(er.value, eg.value, eb.value);o.zero_log=uint3(lr.zero_log, lg.zero_log, lb.zero_log);
 }
 precise float ab = weight11603*weight11583;precise float weight = ab*energy12184;
 precise float3 weighted = o.value*weight;o.value=weighted*channel12182;
 if (!qcm_r84_finite3(o.value)) {o.issues|=qcm_r84_NONFINITE;}return o;
}
