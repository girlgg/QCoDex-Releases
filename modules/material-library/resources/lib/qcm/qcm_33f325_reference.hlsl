// requires: qcm_qtangent
// Complete value records and forward-used function declarations.
struct qcm_33f325_q_record {float3 normal;float4 tangent;};
struct qcm_33f325_layer_record {uint4 r85;uint4 r86;uint4 r87;uint4 r88;uint4 r89;uint4 r90;uint4 r91;uint4 r92;uint4 r93;uint4 r95;};
struct qcm_33f325_local_record {float3 color;float alpha_field;float2 normal_xy;float gloss;float ao;float3 scatter;float3 latent_tint;float field_thickness;float3 field_mfp;float height_edge;uint class_field;};
struct qcm_33f325_post_record {float3 diffuse;float3 f0;float3 mfp;};
struct qcm_33f325_weight_record {float weight;float edge;};
qcm_33f325_q_record qcm_33f325_q_record_make(float3 normal, float4 tangent);
qcm_33f325_layer_record qcm_33f325_layer_record_make(uint4 r85, uint4 r86, uint4 r87, uint4 r88, uint4 r89, uint4 r90, uint4 r91, uint4 r92, uint4 r93, uint4 r95);
qcm_33f325_local_record qcm_33f325_local_record_make(float3 color, float alpha_field, float2 normal_xy, float gloss, float ao, float3 scatter, float3 latent_tint, float field_thickness, float3 field_mfp, float height_edge, uint class_field);
qcm_33f325_post_record qcm_33f325_post_record_make(float3 diffuse, float3 f0, float3 mfp);
qcm_33f325_weight_record qcm_33f325_weight_record_make(float weight, float edge);
bool qcm_33f325_finite3(float3 v);
float3 qcm_33f325_safe_normal(float3 v, float3 fallback);
float qcm_33f325_byte(uint w, uint lane);
float3 qcm_33f325_rgb(uint w);
float3 qcm_33f325_packed3(uint w);
qcm_33f325_q_record qcm_33f325_q(uint word);
float2 qcm_33f325_rotate(float2 v, float a);
float2 qcm_33f325_pre_uv(float2 v, qcm_33f325_layer_record r);
float2 qcm_33f325_main_uv(float2 v, qcm_33f325_layer_record r, float time);
float qcm_33f325_bit_pow(float v, float p);
float qcm_33f325_rcp(float v);
float qcm_33f325_edge(float sample_value, uint word);
qcm_33f325_weight_record qcm_33f325_height(float gate, float sample_value, qcm_33f325_layer_record r, bool base);
float qcm_33f325_newton_sqrt(float v);
qcm_33f325_local_record qcm_33f325_local(qcm_33f325_layer_record r, float4 color_tex, float4 normal_tex, float4 scatter_tex);
float qcm_33f325_gloss_add(float a, float b);
qcm_33f325_local_record qcm_33f325_blend(qcm_33f325_local_record previous, qcm_33f325_local_record next, qcm_33f325_layer_record r, float weight, float edge, bool base);
qcm_33f325_post_record qcm_33f325_post(qcm_33f325_local_record c, uint4 prefix);
float3 qcm_33f325_post_normal(float3 n, float4 t, float2 xy, bool front);
float qcm_33f325_round_even(float v);
uint qcm_33f325_pre_normal(float3 n, bool front);
// Own PS33f325 and mainVSf242 math, tied to sealed original instruction windows.
// All exported library declarations are private to this family.

qcm_33f325_q_record qcm_33f325_q_record_make(float3 normal, float4 tangent) { qcm_33f325_q_record result_struct = {normal, tangent}; return result_struct; }

qcm_33f325_layer_record qcm_33f325_layer_record_make(uint4 r85, uint4 r86, uint4 r87, uint4 r88, uint4 r89, uint4 r90, uint4 r91, uint4 r92, uint4 r93, uint4 r95) { qcm_33f325_layer_record result_struct = {r85, r86, r87, r88, r89, r90, r91, r92, r93, r95}; return result_struct; }

qcm_33f325_local_record qcm_33f325_local_record_make(float3 color, float alpha_field, float2 normal_xy, float gloss, float ao, float3 scatter, float3 latent_tint, float field_thickness, float3 field_mfp, float height_edge, uint class_field) { qcm_33f325_local_record result_struct = {color, alpha_field, normal_xy, gloss, ao, scatter, latent_tint, field_thickness, field_mfp, height_edge, class_field}; return result_struct; }

qcm_33f325_post_record qcm_33f325_post_record_make(float3 diffuse, float3 f0, float3 mfp) { qcm_33f325_post_record result_struct = {diffuse, f0, mfp}; return result_struct; }

qcm_33f325_weight_record qcm_33f325_weight_record_make(float weight, float edge) { qcm_33f325_weight_record result_struct = {weight, edge}; return result_struct; }
bool qcm_33f325_finite3(float3 v) {return all(v==v)&&all(abs(v)<=((float3)(3.4028234663852886e38)));}
float3 qcm_33f325_safe_normal(float3 v, float3 fallback) {precise float d = dot(v,v);if (d>1e-20&&qcm_33f325_finite3(v)) {return v*rsqrt(d);}return fallback;}
float qcm_33f325_byte(uint w, uint lane) {return float((w>>(8u*lane))&255u);}
float3 qcm_33f325_rgb(uint w) {return float3(qcm_33f325_byte(w,0u), qcm_33f325_byte(w,1u), qcm_33f325_byte(w,2u))*0.003921568859368563;}
float3 qcm_33f325_packed3(uint w) {return float3(float2(f16tof32(((w<<4u)&32752u) & 65535u), f16tof32(((w<<4u)&32752u) >> 16u)).x, float2(f16tof32(((w>>7u)&32752u) & 65535u), f16tof32(((w>>7u)&32752u) >> 16u)).x, float2(f16tof32(((w>>22u)<<5u) & 65535u), f16tof32(((w>>22u)<<5u) >> 16u)).x);}
qcm_33f325_q_record qcm_33f325_q(uint word) {
    qcm_Qtangent decoded = qcm_decode_qtangent(word);
    return qcm_33f325_q_record_make(decoded.normal, decoded.tangent);
}

float2 qcm_33f325_rotate(float2 v, float a) {precise float sn = sin(a);precise float cs = cos(a);return float2(cs*v.x-sn*v.y, sn*v.x+cs*v.y);}
float2 qcm_33f325_pre_uv(float2 v, qcm_33f325_layer_record r) {if ((r.r85.y&64u)!=0u) {precise float3 p = qcm_33f325_packed3(r.r90.x);return qcm_33f325_rotate(v,p.z)*p.xy+float2(f16tof32((r.r90.y) & 65535u), f16tof32((r.r90.y) >> 16u));}return v;}
float2 qcm_33f325_main_uv(float2 v, qcm_33f325_layer_record r, float time) {
 // Current F21 secondary clear, E8 parallax clear, atlas1/1, E30 clamp clear.
 // Native3333 byte296 is C89.w center-stretch, not C90.w byte312.
 precise float2 p = (v-((float2)(0.5)))*float2(f16tof32((r.r89.w) & 65535u), f16tof32((r.r89.w) >> 16u))+((float2)(0.5));
 precise float3 packed = qcm_33f325_packed3(r.r85.z);precise float2 scale = packed.xy;if ((r.r85.y&4194304u)!=0u) {scale=((float2)(1.0));}
 precise float angle = packed.z+frac(time*float2(f16tof32((r.r89.y) & 65535u), f16tof32((r.r89.y) >> 16u)).y)*6.283185005187988;
 precise float2 offset = float2(f16tof32((r.r85.w) & 65535u), f16tof32((r.r85.w) >> 16u))+frac(time*float2(f16tof32((r.r89.z) & 65535u), f16tof32((r.r89.z) >> 16u)));
 return qcm_33f325_rotate(p*scale,angle)+offset;
}
float qcm_33f325_bit_pow(float v, float p) {precise float n = (float(asint(v))-1065292416.0)*p+1065292416.0;return asfloat(int(n));}
float qcm_33f325_rcp(float v) {return asfloat(2129859010u-asuint(v));}
float qcm_33f325_edge(float sample_value, uint word) {
 precise float2 p = float2(f16tof32((word) & 65535u), f16tof32((word) >> 16u));if (p.x==0.0) {return -1.0;}
 precise float v = select(p.x<0.0, 1.0-sample_value, sample_value);precise float width = abs(p.x)*asfloat(int(1065292416.0-p.y*8327808.0));
 precise float lo = clamp(0.5-width,0.0,1.0);precise float hi = clamp(0.5+width,0.0,1.0);
 return clamp((v-lo)*qcm_33f325_rcp(hi-lo),0.0,1.0);
}
qcm_33f325_weight_record qcm_33f325_height(float gate, float sample_value, qcm_33f325_layer_record r, bool base) {
 precise float weight = gate;precise float edge = select(base, -1.0, 0.5);
 if ((r.r85.x&2048u)==0u) {return qcm_33f325_weight_record_make(weight,edge);}
 edge=qcm_33f325_edge(sample_value,r.r91.w);
 // Base source keeps T81.R*ARGB.A independently from T75 edge.
 if (base) {return qcm_33f325_weight_record_make(weight,edge);}
 if ((r.r85.y&65536u)!=0u) {weight=sample_value*gate;}else{
  precise float value = sample_value;if ((r.r85.y&64u)!=0u&&r.r90.z!=0u) {value=1.0-sample_value;}
  precise float3 p = qcm_33f325_packed3(r.r86.w);precise float other = max(1.0-gate,1.1899999918796311e-7);
  precise float lo = clamp(other-qcm_33f325_bit_pow(gate,p.y)*p.x,0.0,1.0);
  precise float hi = clamp(other+qcm_33f325_bit_pow(other,p.y)*p.x,0.0,1.0);
  weight=clamp((value-lo)*qcm_33f325_rcp(hi-lo),0.0,1.0);
 }
 return qcm_33f325_weight_record_make(weight,edge);
}
float qcm_33f325_newton_sqrt(float v) {precise float first = asfloat(1597463174-(asint(v)>>1u));precise float product = first*v;return (1.5-(first*0.5)*product)*product;}
qcm_33f325_local_record qcm_33f325_local(qcm_33f325_layer_record r, float4 color_tex, float4 normal_tex, float4 scatter_tex) {
 uint f = r.r85.x;precise float3 color = ((float3)(1.0));precise float alpha_field = 0.035614367574453354;
 // F12 T76 clear in every complete own class: native mask1, not sampled.
 if ((f&128u)!=0u) {
  alpha_field=(color_tex.a*qcm_33f325_byte(r.r86.x,0u)+qcm_33f325_byte(r.r86.x,1u))*0.003921568393707275;
  if ((f&536870912u)!=0u) {
   precise float3 root = float3(qcm_33f325_newton_sqrt(color_tex.r), qcm_33f325_newton_sqrt(color_tex.g), qcm_33f325_newton_sqrt(color_tex.b));
   precise float3 gains = float3(float2(f16tof32((r.r88.z) & 65535u), f16tof32((r.r88.z) >> 16u)), float2(f16tof32((r.r88.w) & 65535u), f16tof32((r.r88.w) >> 16u)).x);
   precise float3 graded = clamp((root-qcm_33f325_rgb(r.r88.y))*gains+qcm_33f325_rgb(r.r88.x),((float3)(0.0)),((float3)(1.0)));color=graded*graded;
   alpha_field=clamp(alpha_field+(qcm_33f325_byte(r.r88.x,3u)-qcm_33f325_byte(r.r88.y,3u))*0.003921568859368563,0.0,1.0);
  }else{precise float3 tint = qcm_33f325_rgb(r.r88.x);color=color_tex.rgb*tint*tint;}
 }
 precise float gloss = (normal_tex.r*qcm_33f325_byte(r.r86.y,0u)+qcm_33f325_byte(r.r86.y,1u))*0.003921568393707275;
 if ((f&1073741824u)!=0u) {gloss=clamp((gloss-float2(f16tof32((r.r89.x) & 65535u), f16tof32((r.r89.x) >> 16u)).y)*float2(f16tof32((r.r89.x) & 65535u), f16tof32((r.r89.x) >> 16u)).x+float2(f16tof32((r.r89.y) & 65535u), f16tof32((r.r89.y) >> 16u)).x,0.0,1.0);}
 precise float2 ga = (normal_tex.ga-((float2)(0.5)))*qcm_33f325_byte(r.r86.y,2u)*0.003921568393707275;
 precise float2 d = ga*2.0;precise float2 xy = float2((d.x+d.y)*0.5, (d.x-d.y)*0.5);
 precise float3 oct = qcm_33f325_safe_normal(float3(xy, 1.0-abs(xy.x)-abs(xy.y)),float3(0.0, 0.0, 1.0));
 precise float3 scatter = ((float3)(0.0));precise float3 latent = ((float3)(0.0));
 if ((f&475136u)!=0u) {
  // 27 true fetches; only21 F16 layers have RGB output. F24 RGB set all.
  if ((f&65536u)!=0u) {scatter=scatter_tex.rgb*qcm_33f325_byte(r.r86.z,2u)*0.007843137718737125;}
  precise float luma = dot(color,float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023));precise float3 ratio = ((float3)(1.0));
  if (luma>1.1899999918796311e-7) {ratio=clamp(color/luma,((float3)(0.0)),((float3)(1.0)));}
  precise float3 packed = qcm_33f325_packed3(r.r93.y);precise float coefficient = qcm_33f325_byte(r.r87.x,3u)*0.003921568859368563;latent=packed+(ratio-packed)*coefficient;
 }
 // Own F17/F18 clear in every class: additional thickness/MFP fields0.
 return qcm_33f325_local_record_make(color,alpha_field,oct.xy,gloss,normal_tex.b,scatter,latent,0.0,((float3)(0.0)),-1.0,r.r92.w);
}
float qcm_33f325_gloss_add(float a, float b) {precise float sum = a+b;precise float squares = a*a+b*b;precise float product = a*b;precise float num = -0.5378680229187012-0.2197120040655136*product+1.2011669874191284*sum-0.6588339805603027*squares;precise float den = 1.0-0.9708290100097656*product-0.10325700044631958*sum+0.2540990114212036*squares;return clamp(num/den,0.0,1.0);}
qcm_33f325_local_record qcm_33f325_blend(qcm_33f325_local_record previous, qcm_33f325_local_record next, qcm_33f325_layer_record r, float weight, float edge, bool base) {
 if (base) {qcm_33f325_local_record o = next;o.height_edge=edge;return o;}
 qcm_33f325_local_record o = previous;uint f = r.r85.x;precise float color_weight = select((f&128u)!=0u, weight, 0.0);uint nm = (f>>2u)&3u;
 switch (f&3u) {
 case 0u:{o.color=previous.color+(next.color-previous.color)*color_weight;o.alpha_field=previous.alpha_field+(next.alpha_field-previous.alpha_field)*color_weight; break; }
 case 1u:{o.color=previous.color*(((float3)(1.0))+(next.color-((float3)(1.0)))*color_weight); break; }
 case 2u:{precise float3 m = 2.0*(((float3)(0.5))+(sqrt(next.color)-((float3)(0.5)))*color_weight);o.color=(m+(((float3)(1.0))-m)*previous.color)*previous.color; break; }
 default:{ break; }
 }
 precise float nw = select((f&33554432u)!=0u&&(f&256u)!=0u, weight, 0.0);precise float aw = select((f&67108864u)!=0u&&(f&256u)!=0u, weight, 0.0);precise float gw = select((f&134217728u)!=0u&&(f&256u)!=0u, weight, 0.0);precise float sw = select((f&65536u)!=0u, weight, 0.0);
 if (nm==0u) {o.normal_xy=previous.normal_xy+(next.normal_xy-previous.normal_xy)*nw;o.ao=previous.ao+(next.ao-previous.ao)*aw;o.gloss=previous.gloss+(next.gloss-previous.gloss)*gw;o.scatter=previous.scatter+(next.scatter-previous.scatter)*sw;}
 if (nm==1u||nm==2u) {o.normal_xy=previous.normal_xy+next.normal_xy*nw;o.ao=previous.ao+(min(previous.ao,next.ao)-previous.ao)*aw;o.scatter=previous.scatter+next.scatter*sw;precise float gloss = select(nm==1u, qcm_33f325_gloss_add(previous.gloss,next.gloss), next.gloss);o.gloss=previous.gloss+(gloss-previous.gloss)*gw;}
 // F17/F18 clear: retain base latent/MFP fields; no borrowed blend mask.
 o.height_edge=max(previous.height_edge,edge);if (next.class_field!=0u) {o.class_field=next.class_field;}return o;
}
qcm_33f325_post_record qcm_33f325_post(qcm_33f325_local_record c, uint4 prefix) {
 precise float k = clamp(c.alpha_field-0.10000000149011612,0.0,1.0)*1.1111111640930176;
 precise float3 diffuse = clamp(clamp(1.0-k,0.0,1.0)*c.color,((float3)(0.0)),((float3)(1.0)));precise float3 f0 = clamp(k*c.color+((float3)(min(c.alpha_field,0.10000000149011612))),((float3)(0.0)),((float3)(1.0)));
 precise float3 mfp = c.field_mfp;if ((prefix.x&131072u)!=0u) {precise float maximum = max(diffuse.x,max(diffuse.y,diffuse.z));precise float rcp = 0.0;if (maximum>0.0) {rcp=qcm_33f325_rcp(maximum);}mfp=diffuse*c.field_mfp*rcp;}
 return qcm_33f325_post_record_make(diffuse,f0,mfp);
}
float3 qcm_33f325_post_normal(float3 n, float4 t, float2 xy, bool front) {precise float3 b = cross(n,t.xyz)*t.w;precise float3 nf = n*select(front, 1.0, -1.0);precise float3 local = qcm_33f325_safe_normal(float3(xy, 1.0-0.6000000238418579*dot(xy,xy)),float3(0.0, 0.0, 1.0));return qcm_33f325_safe_normal(t.xyz*local.x+b*local.y+nf*local.z,float3(0.0, 0.0, 1.0));}
float qcm_33f325_round_even(float v) {precise float lo = floor(v);precise float d = v-lo;if (d<0.5) {return lo;}if (d>0.5) {return lo+1.0;}return lo+float(uint(lo)&1u);}
uint qcm_33f325_pre_normal(float3 n, bool front) {
 // Own prePS6da has no material textures, alpha test or T74 samples.
 precise float3 v = n*select(front, 1.0, -1.0);precise float2 xy = v.xy/(abs(v.x)+abs(v.y)+abs(v.z));
 if (v.z<0.0) {xy=(((float2)(1.0))-abs(xy.yx))*select(xy>=((float2)(0.0)), ((float2)(1.0)), ((float2)(-1.0)));}
 precise float2 p = xy*127.5+((float2)(127.5));return uint(qcm_33f325_round_even(p.x))|(uint(qcm_33f325_round_even(p.y))<<8u);
}