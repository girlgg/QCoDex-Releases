// Complete value records and forward-used function declarations.
struct qcm_67ef05da_q_record {float3 normal;float4 tangent;};
struct qcm_67ef05da_local_record {
 float3 color;float alpha_field;float2 normal_xy;float gloss;float ao;
 float3 scatter;float thickness;float3 latent_tint;float3 field_mfp;
};
struct qcm_67ef05da_post_record {float3 diffuse;float3 f0;float3 mfp;float3 diffusion;};
qcm_67ef05da_q_record qcm_67ef05da_q_record_make(float3 normal, float4 tangent);
qcm_67ef05da_local_record qcm_67ef05da_local_record_make(float3 color, float alpha_field, float2 normal_xy, float gloss, float ao, float3 scatter, float thickness, float3 latent_tint, float3 field_mfp);
qcm_67ef05da_post_record qcm_67ef05da_post_record_make(float3 diffuse, float3 f0, float3 mfp, float3 diffusion);
bool qcm_67ef05da_finite3(float3 v);
float3 qcm_67ef05da_safe_normal(float3 v, float3 fallback);
float qcm_67ef05da_byte(uint w, uint lane);
float2 qcm_67ef05da_half2(uint w);
float3 qcm_67ef05da_packed3(uint w);
qcm_67ef05da_q_record qcm_67ef05da_q(uint word);
float2 qcm_67ef05da_main_uv(float2 uv, uint4 r89, float time);
float2 qcm_67ef05da_pre_uv(float2 uv, uint4 r89, float time);
qcm_67ef05da_local_record qcm_67ef05da_local(uint flags, uint4 r86, uint4 r87, uint4 r88, uint4 r89, uint4 r93, float4 color_tex, float4 normal_tex, float4 scatter_tex);
qcm_67ef05da_post_record qcm_67ef05da_post(qcm_67ef05da_local_record c, uint4 prefix);
float3 qcm_67ef05da_post_normal(float3 n, float4 t, float2 xy, bool front);
bool qcm_67ef05da_pre_bit(float sample_value, float rho, float gate, float threshold);
// PS67ef/mainVS05da own consumers. Full source mapping is sealed beside this draft.
// Every exported library declaration is private to this family.

qcm_67ef05da_q_record qcm_67ef05da_q_record_make(float3 normal, float4 tangent) { qcm_67ef05da_q_record result_struct = {normal, tangent}; return result_struct; }

qcm_67ef05da_local_record qcm_67ef05da_local_record_make(float3 color, float alpha_field, float2 normal_xy, float gloss, float ao, float3 scatter, float thickness, float3 latent_tint, float3 field_mfp) { qcm_67ef05da_local_record result_struct = {color, alpha_field, normal_xy, gloss, ao, scatter, thickness, latent_tint, field_mfp}; return result_struct; }

qcm_67ef05da_post_record qcm_67ef05da_post_record_make(float3 diffuse, float3 f0, float3 mfp, float3 diffusion) { qcm_67ef05da_post_record result_struct = {diffuse, f0, mfp, diffusion}; return result_struct; }
bool qcm_67ef05da_finite3(float3 v) {return all(v==v)&&all(abs(v)<=((float3)(3.4028234663852886e38)));}
float3 qcm_67ef05da_safe_normal(float3 v, float3 fallback) {
 precise float d = dot(v,v);if (d>1e-20&&qcm_67ef05da_finite3(v)) {return v*rsqrt(d);}return fallback;
}
float qcm_67ef05da_byte(uint w, uint lane) {return float((w>>(8u*lane))&255u);}
float2 qcm_67ef05da_half2(uint w) {return float2(f16tof32((w) & 65535u), f16tof32((w) >> 16u));}
float3 qcm_67ef05da_packed3(uint w) {
 // Own raw half11/11/10 decode: shift before half conversion.
 return float3(float2(f16tof32(((w<<4u)&32752u) & 65535u), f16tof32(((w<<4u)&32752u) >> 16u)).x, float2(f16tof32(((w>>7u)&32752u) & 65535u), f16tof32(((w>>7u)&32752u) >> 16u)).x, float2(f16tof32(((w>>22u)<<5u) & 65535u), f16tof32(((w>>22u)<<5u) >> 16u)).x);
}
qcm_67ef05da_q_record qcm_67ef05da_q(uint word) {
 // Main05da %247 and own preba1f %207. Genuine Source +48 only.
 precise float3 a = float3(float(word&1023u)*0.0013824179768562317, float((word>>10u)&1023u)*0.0013824179768562317, float((word>>20u)&511u)*0.0027675412129610777)-((float3)(0.7071067690849304));
 precise float missing = sqrt(1.0-clamp(dot(a,a),0.0,1.0));precise float4 q = float4(a, missing);
 switch (word>>30u) {case 0u:{q=float4(missing, a.x, a.y, a.z); break; }case 1u:{q=float4(a.x, missing, a.y, a.z); break; }case 2u:{q=float4(a.x, a.y, missing, a.z); break; }default:{ break; }}
 precise float x = q.x;precise float y = q.y;precise float z = q.z;precise float w = q.w;
 precise float3 n = float3(2.0*(w*y+z*x), 2.0*(y*z-w*x), 1.0-2.0*x*x-2.0*y*y);
 precise float3 t = float3(1.0-2.0*y*y-2.0*z*z, 2.0*(w*z+y*x), 2.0*(z*x-w*y));
 return qcm_67ef05da_q_record_make(n,float4(t, select((word&536870912u)!=0u, -1.0, 1.0)));
}
float2 qcm_67ef05da_main_uv(float2 uv, uint4 r89, float time) {
 // Own current C85 pre-transform repeat1/rot0/offset0; atlas1/1.
 // Execution bit30 clear means SKIP saturate; signed wrapping remains live.
 precise float2 p = (uv-((float2)(0.5)))*qcm_67ef05da_half2(r89.w)+((float2)(0.5));
 precise float angle = frac(qcm_67ef05da_half2(r89.y).y*time)*6.2831854820251465;
 return float2(cos(angle)*p.x-sin(angle)*p.y, sin(angle)*p.x+cos(angle)*p.y)+frac(qcm_67ef05da_half2(r89.z)*time);
}
float2 qcm_67ef05da_pre_uv(float2 uv, uint4 r89, float time) {
 // Own preVSba1f independent identity fold then prePS7b41 consumer.
 precise float2 p = (uv-((float2)(0.5)))*qcm_67ef05da_half2(r89.w)+((float2)(0.5));
 precise float angle = frac(qcm_67ef05da_half2(r89.y).y*time)*6.2831854820251465;
 return float2(cos(angle)*p.x-sin(angle)*p.y, sin(angle)*p.x+cos(angle)*p.y)+frac(qcm_67ef05da_half2(r89.z)*time);
}
qcm_67ef05da_local_record qcm_67ef05da_local(uint flags, uint4 r86, uint4 r87, uint4 r88, uint4 r89, uint4 r93, float4 color_tex, float4 normal_tex, float4 scatter_tex) {
 // T76 flag12 clear => preAO1; T71 flag29 clear in every admitted class.
 // Own T71 colour coefficient is +376 C88.word0 bytes, not +364 emission.
 precise float pre_ao = 1.0;precise float3 packed_color = float3(qcm_67ef05da_byte(r88.x,0u), qcm_67ef05da_byte(r88.x,1u), qcm_67ef05da_byte(r88.x,2u))*0.003921568859368563;
 precise float3 color = color_tex.rgb*(((float3)(1.0))+pre_ao*(packed_color*packed_color-((float3)(1.0))));
 if ((flags&2147483648u)!=0u) {
  // One own class uses signed flag31; preserve its nonlinear colour branch.
  precise float3 m = ((float3)(0.5))+pre_ao*(sqrt(packed_color)-((float3)(0.5)));
  precise float3 root = sqrt(color_tex.rgb);precise float3 graded = (2.0*m+(((float3)(1.0))-2.0*m)*root)*root;
  color=graded*graded;
 }
 precise float alpha_field = (color_tex.a*qcm_67ef05da_byte(r86.x,0u)+qcm_67ef05da_byte(r86.x,1u))*0.003921568393707275;
 precise float gloss = (normal_tex.r*qcm_67ef05da_byte(r86.y,0u)+qcm_67ef05da_byte(r86.y,1u))*0.003921568393707275;
 // Flag30 remap clear. Its inactive original readset remains in sidecar/raw.
 precise float strength = qcm_67ef05da_byte(r86.y,2u)*0.003921568393707275;
 precise float2 ga = (normal_tex.ga-((float2)(0.5)))*strength;
 precise float2 d = (ga+((float2)(0.5)))*2.0-((float2)(1.0));precise float2 xy = float2((d.x+d.y)*0.5, (d.x-d.y)*0.5);
 precise float3 oct = qcm_67ef05da_safe_normal(float3(xy, 1.0-abs(xy.x)-abs(xy.y)),float3(0.0, 0.0, 1.0));
 // T78 mode24 actual RGB, flag16 set. Never replace with white or NoProbe0.
 precise float scatter_gain = qcm_67ef05da_byte(r86.z,2u)*0.007843137718737125;
 precise float3 scatter = scatter_tex.rgb*scatter_gain;
 precise float thickness = max(scatter_tex.a*qcm_67ef05da_packed3(r87.z).x,0.003921568859368563);
 precise float luma = dot(color,float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023));
 precise float3 ratio = ((float3)(1.0));if (luma>0.00000011899999918796311) {ratio=clamp(color/luma,((float3)(0.0)),((float3)(1.0)));}
 // Exact own base360 -> C87.word0.byte3, not C87.word2/C88/World.
 precise float coefficient = qcm_67ef05da_byte(r87.x,3u)*0.003921568859368563;
 precise float3 latent = qcm_67ef05da_packed3(r93.y)+(ratio-qcm_67ef05da_packed3(r93.y))*coefficient;
 // Own bit16 supplies scaled T78 RGB to the local material MFP carrier.
 // Bits17/18 control adjacent fields; their clear state does not zero this carrier.
 return qcm_67ef05da_local_record_make(color,alpha_field,oct.xy,gloss,normal_tex.b,scatter,thickness,latent,scatter);
}
qcm_67ef05da_post_record qcm_67ef05da_post(qcm_67ef05da_local_record c, uint4 prefix) {
 // %1490 -> %2073 -> %2105 -> %2139 -> %3175 is T71 A affine.
 // %3169..3171 belong to T77 ready phi; T72 R gloss must not drive this split.
 precise float k = clamp(c.alpha_field-0.10000000149011612,0.0,1.0)*1.1111111640930176;
 precise float3 diffuse = clamp(clamp(1.0-k,0.0,1.0)*c.color,((float3)(0.0)),((float3)(1.0)));
 precise float3 f0 = clamp(k*c.color+((float3)(min(c.alpha_field,0.10000000149011612))),((float3)(0.0)),((float3)(1.0)));
 precise float3 mfp = c.field_mfp;
 if ((prefix.x&131072u)!=0u) {
  precise float maximum = max(diffuse.x,max(diffuse.y,diffuse.z));precise float reciprocal = 0.0;
  if (maximum>0.0) {reciprocal=asfloat(2129859010u-asuint(maximum));}
  mfp=diffuse*c.field_mfp*reciprocal;
 }
 precise float3 diffusion = ((float3)(0.0));
 if ((prefix.y&4194304u)==0u) {
  precise float3 shifted = diffuse-((float3)(0.33000001311302185));precise float3 square = shifted*shifted;
  precise float3 ratio = (square*square*100.0+((float3)(3.5)))/max(mfp,((float3)(0.00006103515625)));
  diffusion=0.25*exp2(-1.4426950216293335*c.thickness*ratio)+0.75*exp2(-0.48089835047721863*c.thickness*ratio);
 }
 return qcm_67ef05da_post_record_make(diffuse,f0,mfp,diffusion);
}
float3 qcm_67ef05da_post_normal(float3 n, float4 t, float2 xy, bool front) {
 // Main %147 always flips N on backface. Current execution bit12 clear
 // keeps original T/B; flipping the entire basis would change own source.
 precise float3 b = cross(n,t.xyz)*t.w;precise float3 nf = n*select(front, 1.0, -1.0);
 precise float3 local = qcm_67ef05da_safe_normal(float3(xy, 1.0-0.6000000238418579*dot(xy,xy)),float3(0.0, 0.0, 1.0));
 return qcm_67ef05da_safe_normal(t.xyz*local.x+b*local.y+nf*local.z,float3(0.0, 0.0, 1.0));
}
bool qcm_67ef05da_pre_bit(float sample_value, float rho, float gate, float threshold) {
 precise float s = clamp((rho-0.0625+sample_value*0.125)/(2.0*rho),0.0,1.0);
 return clamp(s*s*(3.0-2.0*s),0.0,1.0)*gate>threshold;
}