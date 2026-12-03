// Complete value records and forward-used function declarations.
struct qcm_4730_q_record {float3 normal;float4 tangent;};
struct qcm_4730_local_record {
 float3 color;float f0;float2 normal_xy;float gloss;float ao;
 float3 scatter;float thickness;float3 latent_tint;
 float3 transmission;float luma_mask;
};
qcm_4730_q_record qcm_4730_q_record_make(float3 normal, float4 tangent);
qcm_4730_local_record qcm_4730_local_record_make(float3 color, float f0, float2 normal_xy, float gloss, float ao, float3 scatter, float thickness, float3 latent_tint, float3 transmission, float luma_mask);
bool qcm_4730_finite3(float3 v);
float3 qcm_4730_safe_normal(float3 v, float3 fallback);
float2 qcm_4730_half2(uint w);
float3 qcm_4730_packed3(uint w);
float qcm_4730_byte(uint w, uint lane);
float3 qcm_4730_rgb(uint w);
qcm_4730_q_record qcm_4730_q(uint word);
float qcm_4730_newton_sqrt(float v);
float2 qcm_4730_main_uv(float2 uv, uint4 r89, float time);
float2 qcm_4730_pre_uv(float2 uv, uint4 r89, float time);
qcm_4730_local_record qcm_4730_local(uint flags, uint4 r86, uint4 r87, uint4 r88, uint4 r93, float4 color_tex, float4 normal_tex, float4 scatter_tex, float brightness);
float3 qcm_4730_post_normal(float3 n, float4 t, float2 xy);
bool qcm_4730_pre_bit(float sample_value, float rho, float gate, float threshold);
// Own PS4730 local consumers; source anchors in sourcecode-host-mapping-v1.
// Raw packed bits remain uint4. Finite singular fallback is a named Approx.

qcm_4730_q_record qcm_4730_q_record_make(float3 normal, float4 tangent) { qcm_4730_q_record result_struct = {normal, tangent}; return result_struct; }

qcm_4730_local_record qcm_4730_local_record_make(float3 color, float f0, float2 normal_xy, float gloss, float ao, float3 scatter, float thickness, float3 latent_tint, float3 transmission, float luma_mask) { qcm_4730_local_record result_struct = {color, f0, normal_xy, gloss, ao, scatter, thickness, latent_tint, transmission, luma_mask}; return result_struct; }
bool qcm_4730_finite3(float3 v) {return all(v==v)&&all(abs(v)<=((float3)(3.4028234663852886e38)));}
float3 qcm_4730_safe_normal(float3 v, float3 fallback) {
 precise float d = dot(v,v);if (d>1e-20&&qcm_4730_finite3(v)) {return v*rsqrt(d);}return fallback;
}
float2 qcm_4730_half2(uint w) {return float2(f16tof32((w) & 65535u), f16tof32((w) >> 16u));}
float3 qcm_4730_packed3(uint w) {
 // Shift BEFORE half conversion, own main3244..3253/4004..4006.
 return float3(float2(f16tof32(((w<<4u)&32752u) & 65535u), f16tof32(((w<<4u)&32752u) >> 16u)).x, float2(f16tof32(((w>>7u)&32752u) & 65535u), f16tof32(((w>>7u)&32752u) >> 16u)).x, float2(f16tof32(((w>>22u)<<5u) & 65535u), f16tof32(((w>>22u)<<5u) >> 16u)).x);
}
float qcm_4730_byte(uint w, uint lane) {return float((w>>(8u*lane))&255u);}
float3 qcm_4730_rgb(uint w) {return float3(qcm_4730_byte(w,0u), qcm_4730_byte(w,1u), qcm_4730_byte(w,2u))*0.003921568859368563;}
qcm_4730_q_record qcm_4730_q(uint word) {
 // Own mainVS508..571 and preVS411..460. Source Q must be genuine +48.
 precise float3 a = float3(float(word&1023u)*0.0013824179768562317, float((word>>10u)&1023u)*0.0013824179768562317, float((word>>20u)&511u)*0.0027675412129610777)-((float3)(0.7071067690849304));
 precise float m = sqrt(1.0-clamp(dot(a,a),0.0,1.0));precise float4 q = float4(a, m);
 switch (word>>30u) {case 0u:{q=float4(m, a.x, a.y, a.z); break; }case 1u:{q=float4(a.x, m, a.y, a.z); break; }case 2u:{q=float4(a.x, a.y, m, a.z); break; }default:{ break; }}
 precise float x = q.x;precise float y = q.y;precise float z = q.z;precise float w = q.w;
 // Main native NORMAL=(%302,%310,%316), TANGENT=(%298,%306,%313).
 precise float3 n = float3(2.0*(w*y+z*x), 2.0*(y*z-w*x), 1.0-2.0*x*x-2.0*y*y);
 precise float3 t = float3(1.0-2.0*y*y-2.0*z*z, 2.0*(w*z+y*x), 2.0*(z*x-w*y));
 return qcm_4730_q_record_make(n,float4(t, select((word&536870912u)!=0u, -1.0, 1.0)));
}
float qcm_4730_newton_sqrt(float v) {
 // Own main4257..4283, not a generic sqrt replacement.
 uint b = 1597463174u-(asuint(v)>>1u);precise float a = asfloat(b);
 precise float av = a*v;return (1.5-(a*0.5)*av)*av;
}
float2 qcm_4730_main_uv(float2 uv, uint4 r89, float time) {
 // Complete own current class proves C85.w2 repeat1/rotation0,w3 offset0;
 // exec6/8/22/30 clear. C89.w3 scale about0.5 remains an own consumer.
 precise float2 scale = qcm_4730_half2(r89.w);precise float2 drift = frac(qcm_4730_half2(r89.z)*time);
 precise float angle = frac(qcm_4730_half2(r89.y).y*time)*6.2831854820251465;
 precise float2 p = (uv-((float2)(0.5)))*scale+((float2)(0.5));
 return float2(cos(angle)*p.x-sin(angle)*p.y, sin(angle)*p.x+cos(angle)*p.y)+drift;
}
float2 qcm_4730_pre_uv(float2 uv, uint4 r89, float time) {
 // Own preVS C85.w2/w3 is current identity before this prePS211..266.
 precise float2 p = (uv-((float2)(0.5)))*qcm_4730_half2(r89.w)+((float2)(0.5));
 precise float angle = frac(qcm_4730_half2(r89.y).y*time)*6.2831854820251465;
 return float2(cos(angle)*p.x-sin(angle)*p.y, sin(angle)*p.x+cos(angle)*p.y)+frac(qcm_4730_half2(r89.z)*time);
}
qcm_4730_local_record qcm_4730_local(uint flags, uint4 r86, uint4 r87, uint4 r88, uint4 r93, float4 color_tex, float4 normal_tex, float4 scatter_tex, float brightness) {
 precise float3 tint = qcm_4730_rgb(r88.x);precise float3 color = color_tex.rgb*tint*tint;
 precise float f0 = (color_tex.a*qcm_4730_byte(r86.x,0u)+qcm_4730_byte(r86.x,1u))*0.003921568393707275;
 // Current flag29 clear/signed flag31 clear follows main3544..3559.
 // Preserve own inactive alternate math only, with no broadened admission.
 if ((flags&536870912u)!=0u) {
  precise float3 low = qcm_4730_rgb(r88.y);precise float3 gain = float3(qcm_4730_half2(r88.z), qcm_4730_half2(r88.w).x);
  precise float3 root = float3(qcm_4730_newton_sqrt(color_tex.r), qcm_4730_newton_sqrt(color_tex.g), qcm_4730_newton_sqrt(color_tex.b));
  precise float3 graded = clamp((root-low)*gain+tint,((float3)(0.0)),((float3)(1.0)));
  color=graded*graded;
  f0=clamp(f0+(qcm_4730_byte(r88.x,3u)-qcm_4730_byte(r88.y,3u))*0.003921568859368563,0.0,1.0);
 }
 precise float luma = dot(color,float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023));
 precise float luma_mask = clamp((luma*qcm_4730_byte(r86.z,1u)+qcm_4730_byte(r86.z,0u))*0.003921568859368563,0.0,1.0);
 precise float gloss = (normal_tex.r*qcm_4730_byte(r86.y,0u)+qcm_4730_byte(r86.y,1u))*0.003921568393707275;
 precise float2 ga = (normal_tex.ga-((float2)(0.5)))*qcm_4730_byte(r86.y,2u)*0.003921568393707275;
 precise float2 d = ga*2.0;precise float2 xy = float2((d.x+d.y)*0.5, (d.x-d.y)*0.5);
 precise float nz = 1.0-abs(xy.x)-abs(xy.y);precise float3 normal = qcm_4730_safe_normal(float3(xy, nz),float3(0.0, 0.0, 1.0));
 // Own mainT78 RGB mode/f16 active; f17/f18 clear. Never multiply
 // this actual RGB scatter by the NoProbe0 external service.
 precise float3 scatter = scatter_tex.rgb*qcm_4730_byte(r86.z,2u)*0.007843137718737125;
 precise float thickness = max(scatter_tex.a*qcm_4730_packed3(r87.z).x,0.003921568859368563);
 precise float3 ratio = ((float3)(1.0));if (luma>1.19e-7) {ratio=clamp(color/luma,((float3)(0.0)),((float3)(1.0)));}
 precise float3 latent = lerp(qcm_4730_packed3(r93.y),ratio,qcm_4730_byte(r87.x,3u)*0.003921568859368563);
 // Native T77 branch clear: source3776..78 are0 and positive exponent5.
 // Its transmission0 is separate from T78 scatter; do not invent a color donor.
 precise float3 transmission = ((float3)(0.0));
 return qcm_4730_local_record_make(color,f0,normal.xy,gloss,normal_tex.b,scatter,thickness,latent,transmission,luma_mask);
}
float3 qcm_4730_post_normal(float3 n, float4 t, float2 xy) {
 // Own main5343..5380. Native front-face normal flip exec12 is clear.
 precise float z = 1.0-0.6000000238418579*dot(xy,xy);
 precise float3 local = qcm_4730_safe_normal(float3(xy, z),float3(0.0, 0.0, 1.0));
 precise float3 b = cross(n,t.xyz)*t.w;
 return qcm_4730_safe_normal(t.xyz*local.x+b*local.y+n*local.z,float3(0.0, 0.0, 1.0));
}
bool qcm_4730_pre_bit(float sample_value, float rho, float gate, float threshold) {
 // Own prePS464..491 smooth coverage, strict >; no alpha shortcut.
 precise float s = clamp((rho-0.0625+sample_value*0.125)/(2.0*rho),0.0,1.0);
 return clamp(s*s*(3.0-2.0*s),0.0,1.0)*gate>threshold;
}