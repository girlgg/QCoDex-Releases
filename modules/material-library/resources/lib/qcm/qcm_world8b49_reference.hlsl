// Complete value records and forward-used function declarations.
struct qcm_world8b49_q_record {float3 normal;float4 tangent;};
struct qcm_world8b49_uv_record {float2 primary;float2 height;};
struct qcm_world8b49_gate_record {float weight;float edge;};
struct qcm_world8b49_layer_record {float3 rgb;float scalar;float2 normal_xy;float gloss;float ao;float3 emission;float3 scatter;float thin;float thin_shape;float3 tint;float anisotropy;float presence;float luma_control;float edge;float base_present;uint misc;bool valid;};
struct qcm_world8b49_split_record {float3 diffuse;float3 f0;};
bool qcm_world8b49_bit(uint w, uint b);
bool qcm_world8b49_finite(float v);
bool qcm_world8b49_finite3(float3 v);
bool qcm_world8b49_finite4(float4 v);
float4 qcm_world8b49_bytes(uint w);
float2 qcm_world8b49_half(uint w);
float3 qcm_world8b49_p111110(uint w);
float qcm_world8b49_recip(float x);
float qcm_world8b49_powfit(float x, float p);
float qcm_world8b49_newton_sqrt(float x);
float3 qcm_world8b49_newton_sqrt3(float3 x);
float qcm_world8b49_luma(float3 x);
qcm_world8b49_q_record qcm_world8b49_q_record_make(float3 normal, float4 tangent);
qcm_world8b49_q_record qcm_world8b49_q(uint q);
float3 qcm_world8b49_position21(uint2 w, float3 origin, float step);
uint3 qcm_world8b49_pre_ids(uint id);
uint qcm_world8b49_round_even(float x);
uint2 qcm_world8b49_pre_mrt(float3 n, bool front, uint tri_id);
qcm_world8b49_uv_record qcm_world8b49_uv_record_make(float2 primary, float2 height);
qcm_world8b49_uv_record qcm_world8b49_uv(float2 primary, float3 n, float3 t, float3 b, float3 v, uint4 w, uint4 r86, uint4 r88, uint4 r89, uint4 r90, uint4 r91, uint4 r95, float time);
float qcm_world8b49_edge(float height, uint word);
qcm_world8b49_gate_record qcm_world8b49_gate_record_make(float weight, float edge);
qcm_world8b49_gate_record qcm_world8b49_gate(bool base, float primary_gate, float height, float mask, float nv, uint4 w, uint4 r86, uint4 r90, uint4 r91);
qcm_world8b49_layer_record qcm_world8b49_layer_record_make(float3 rgb, float scalar, float2 normal_xy, float gloss, float ao, float3 emission, float3 scatter, float thin, float thin_shape, float3 tint, float anisotropy, float presence, float luma_control, float edge, float base_present, uint misc, bool valid);
qcm_world8b49_layer_record qcm_world8b49_local(uint4 w, uint4 r86, uint4 r87, uint4 r88, uint4 r89, uint4 r90, uint4 r93, float4 color, float4 normal, float4 emission, float4 grade, float4 medium, float edge, float2 emission_scales);
qcm_world8b49_layer_record qcm_world8b49_blend(qcm_world8b49_layer_record a, qcm_world8b49_layer_record b, float g, uint4 w);
float3 qcm_world8b49_normal(Surface s, qcm_world8b49_layer_record c, uint4 prefix);
float qcm_world8b49_coverage(qcm_world8b49_layer_record c, uint4 prefix);
qcm_world8b49_split_record qcm_world8b49_split_record_make(float3 diffuse, float3 f0);
qcm_world8b49_split_record qcm_world8b49_split(qcm_world8b49_layer_record c);
bool qcm_world8b49_carrier_finite(qcm_world8b49_layer_record c);
// Own World PS8b49 local math and own85079/44ee/d755 kernels.
// Four original SSA sources and exact line windows are in sourcecode-host-mapping.
// External scene/LMAP/pose/time/SamplerState/MSAA/MRT/fastFP services are Approx.
bool qcm_world8b49_bit(uint w, uint b) {return (w&(1u<<b))!=0u;}
bool qcm_world8b49_finite(float v) {return v==v&&abs(v)<=3.4028234663852886e38;}
bool qcm_world8b49_finite3(float3 v) {return all(v==v)&&all(abs(v)<=((float3)(3.4028234663852886e38)));}
bool qcm_world8b49_finite4(float4 v) {return all(v==v)&&all(abs(v)<=((float4)(3.4028234663852886e38)));}
float4 qcm_world8b49_bytes(uint w) {return float4(float(w&255u), float((w>>8u)&255u), float((w>>16u)&255u), float(w>>24u));}
float2 qcm_world8b49_half(uint w) {return float2(f16tof32((w) & 65535u), f16tof32((w) >> 16u));}
float3 qcm_world8b49_p111110(uint w) {return float3(float2(f16tof32(((w<<4u)&32752u) & 65535u), f16tof32(((w<<4u)&32752u) >> 16u)).x, float2(f16tof32(((w>>7u)&32752u) & 65535u), f16tof32(((w>>7u)&32752u) >> 16u)).x, float2(f16tof32(((w>>22u)<<5u) & 65535u), f16tof32(((w>>22u)<<5u) >> 16u)).x);}
float qcm_world8b49_recip(float x) {return asfloat(2129859010-asint(x));}
float qcm_world8b49_powfit(float x, float p) {return asfloat(int(p*(float(asint(x))-1065292416.0)+1065292416.0));}
float qcm_world8b49_newton_sqrt(float x) {precise float r = asfloat(1597463174-(asint(x)>>1u));precise float rx = r*x;return rx*(1.5-(r*0.5)*rx);}
float3 qcm_world8b49_newton_sqrt3(float3 x) {return float3(qcm_world8b49_newton_sqrt(x.x), qcm_world8b49_newton_sqrt(x.y), qcm_world8b49_newton_sqrt(x.z));}
float qcm_world8b49_luma(float3 x) {return dot(x,float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023));}

qcm_world8b49_q_record qcm_world8b49_q_record_make(float3 normal, float4 tangent) { qcm_world8b49_q_record result_struct = {normal, tangent}; return result_struct; }
// Own VS85079 Q2c decode: no generic QTangent internal reference or normalization.
qcm_world8b49_q_record qcm_world8b49_q(uint q) {
 precise float3 xyz = float3(float(q&1023u)*0.0013824179768562317-0.7071067690849304, float((q>>10u)&1023u)*0.0013824179768562317-0.7071067690849304, float((q>>20u)&511u)*0.0027675412129610777-0.7071067690849304);
 uint omitted = q>>30u;precise float root = sqrt(1.0-clamp(dot(xyz,xyz),0.0,1.0));precise float4 v = float4(xyz, root);
 switch (omitted) {case 0u:{v=float4(root, xyz); break; }case 1u:{v=float4(xyz.x, root, xyz.y, xyz.z); break; }case 2u:{v=float4(xyz.xy, root, xyz.z); break; }default:{ break; }}
 precise float a = v.x;precise float b = v.y;precise float c = v.z;precise float d = v.w;
 precise float3 t = float3(1.0-2.0*b*b-2.0*c*c, 2.0*(a*b+d*c), 2.0*(a*c-d*b));
 precise float3 n = float3(2.0*(a*c+d*b), 2.0*(b*c-d*a), 1.0-2.0*a*a-2.0*b*b);
 return qcm_world8b49_q_record_make(n,float4(t, select(qcm_world8b49_bit(q,29u), -1.0, 1.0)));
}
// Own main85079 page position21 arithmetic. Current CPU World producer
// transports decoded source positions; this pure kernel does not assert live pages.
float3 qcm_world8b49_position21(uint2 w, float3 origin, float step) {uint3 q = uint3(w.x&2097151u, (w.x>>21u)|((w.y<<11u)&2095104u), (w.y>>10u)&2097151u);return origin+step*((float3)(q));}
// Own pre44ee identifier bit service is DISTINCT from main85079 >>16.
// Native page/remap data and live draw IDs are unknown; never preview-index guessed.
uint3 qcm_world8b49_pre_ids(uint id) {uint draw_id = id>>14u;uint tri_batch = (id>>2u)&4032u;return uint3(draw_id, id&255u, (draw_id<<12u)|tri_batch|1u);}
uint qcm_world8b49_round_even(float x) {precise float a = floor(x);precise float d = x-a;uint n = uint(a);return n+select(d>0.5||(d==0.5&&(n&1u)!=0u), 1u, 0u);}
// Own d755 no texture/CB/alpha/discard/depth: TRIID and oct16 to two MRTs.
uint2 qcm_world8b49_pre_mrt(float3 n, bool front, uint tri_id) {precise float3 v = select(front, n, -n);v=v/(abs(v.x)+abs(v.y)+abs(v.z));precise float2 xy = v.xy;if (v.z<0.0) {xy=(((float2)(1.0))-abs(xy.yx))*select(xy>=((float2)(0.0)), ((float2)(1.0)), ((float2)(-1.0)));}precise float2 b = xy*127.5+((float2)(127.5));return uint2(tri_id, qcm_world8b49_round_even(b.x)|(qcm_world8b49_round_even(b.y)<<8u));}

qcm_world8b49_uv_record qcm_world8b49_uv_record_make(float2 primary, float2 height) { qcm_world8b49_uv_record result_struct = {primary, height}; return result_struct; }
qcm_world8b49_uv_record qcm_world8b49_uv(float2 primary, float3 n, float3 t, float3 b, float3 v, uint4 w, uint4 r86, uint4 r88, uint4 r89, uint4 r90, uint4 r91, uint4 r95, float time) {
 uint f = w.y;precise float3 p = qcm_world8b49_p111110(w.z);precise float2 raw = primary;precise float nv = dot(n,v);
 // Actual SSA consumes EXECUTION C85.word1 bit8, not flags.word0 bit8.
 if (qcm_world8b49_bit(f,8u)&&nv>0.0) {precise float2 ratio = -float2(dot(v,t), dot(v,b))/nv;precise float2 u = clamp((ratio+((float2)(5.0)))*0.1,((float2)(0.0)),((float2)(1.0)));raw+=(10.0*u*u*(((float2)(3.0))-2.0*u)-((float2)(5.0)))*qcm_world8b49_half(r91.x).x;}
 precise float2 axis = qcm_world8b49_half(r89.w);precise float2 centred = (raw-((float2)(0.5)))*axis+((float2)(0.5));
 precise float2 scale = select(qcm_world8b49_bit(f,22u), ((float2)(1.0)), p.xy);precise float2 scaled = centred*scale;
 precise float rotation = p.z+6.2831854820251465*frac(time*qcm_world8b49_half(r89.y).y);precise float cs = cos(rotation);precise float sn = sin(rotation);
 precise float2 uv = float2(cs*scaled.x-sn*scaled.y, sn*scaled.x+cs*scaled.y)+qcm_world8b49_half(w.w)+frac(time*qcm_world8b49_half(r89.z));
 precise float2 tiles = qcm_world8b49_bytes(r86.x).zw;
 if (tiles.x>1.0||tiles.y>1.0) {precise float phase = frac(time*qcm_world8b49_half(r88.w).y+qcm_world8b49_half(r95.x).x);precise float idx = floor(tiles.x*tiles.y*phase);precise float q = idx/tiles.x;precise float signed_fraction = sign(q)*frac(abs(q));uv=(frac(uv)+float2(signed_fraction*tiles.x, floor(q)))/tiles;}
 if (qcm_world8b49_bit(f,30u)) {uv=clamp(uv,((float2)(0.0)),((float2)(1.0)));}
 precise float3 hp = qcm_world8b49_p111110(r90.x);precise float hc = cos(hp.z);precise float hs = sin(hp.z);precise float2 ht = primary*hp.xy;
 precise float2 huv = float2(hc*ht.x-hs*ht.y, hs*ht.x+hc*ht.y)+qcm_world8b49_half(r90.y);
 return qcm_world8b49_uv_record_make(uv,select(qcm_world8b49_bit(f,6u), huv, uv));
}
float qcm_world8b49_edge(float height, uint word) {precise float2 p = qcm_world8b49_half(word);if (p.x==0.0) {return -1.0;}precise float h = select(p.x<0.0, 1.0-height, height);precise float width = abs(p.x)*asfloat(int(1065292416.0-8327808.0*p.y));precise float lo = clamp(0.5-width,0.0,1.0);precise float hi = clamp(0.5+width,0.0,1.0);return clamp((h-lo)*qcm_world8b49_recip(hi-lo),0.0,1.0);}

qcm_world8b49_gate_record qcm_world8b49_gate_record_make(float weight, float edge) { qcm_world8b49_gate_record result_struct = {weight, edge}; return result_struct; }
qcm_world8b49_gate_record qcm_world8b49_gate(bool base, float primary_gate, float height, float mask, float nv, uint4 w, uint4 r86, uint4 r90, uint4 r91) {
 precise float g = primary_gate;
 if (qcm_world8b49_bit(w.y,9u)) {precise float2 p = qcm_world8b49_half(r91.x);precise float d = select(qcm_world8b49_bit(w.y,10u), 1.0-nv, nv);g=clamp(g*pow(clamp(d,0.0,1.0),p.y)*qcm_world8b49_half(r91.y).x,0.0,1.0);}
 precise float edge = -1.0;
 if (qcm_world8b49_bit(w.x,11u)) {edge=qcm_world8b49_edge(height,r91.w);}
 if (!base) {
  if (qcm_world8b49_bit(w.x,28u)) {g*=nv;}
  if (qcm_world8b49_bit(w.x,11u)) {
   if (qcm_world8b49_bit(w.y,16u)) {g=height*g;}
   else{precise float3 p = qcm_world8b49_p111110(r86.w);precise float oldg = g;precise float inv = max(1.0-oldg,0.00000011899999918796311);precise float h = height;if (qcm_world8b49_bit(w.y,6u)&&r90.z!=0u) {h=1.0-h;}precise float lo = clamp(inv-qcm_world8b49_powfit(oldg,p.y)*p.x,0.0,1.0);precise float hi = clamp(qcm_world8b49_powfit(inv,p.y)*p.x+inv,0.0,1.0);g=clamp((h-lo)*qcm_world8b49_recip(hi-lo),0.0,1.0);}
  }else{edge=0.5;}
 }
 if (qcm_world8b49_bit(w.x,10u)) {precise float m = select(qcm_world8b49_bit(w.x,23u), select(mask>0.5019608130455017, 1.0, 0.0), mask);if (!base) {g*=m;}edge*=m;}
 if (!qcm_world8b49_bit(w.x,11u)) {edge=-1.0;}
 // Base T75/T74 changes EDGE only; original base T81 gate remains g.
 return qcm_world8b49_gate_record_make(g,edge);
}

qcm_world8b49_layer_record qcm_world8b49_layer_record_make(float3 rgb, float scalar, float2 normal_xy, float gloss, float ao, float3 emission, float3 scatter, float thin, float thin_shape, float3 tint, float anisotropy, float presence, float luma_control, float edge, float base_present, uint misc, bool valid) { qcm_world8b49_layer_record result_struct = {rgb, scalar, normal_xy, gloss, ao, emission, scatter, thin, thin_shape, tint, anisotropy, presence, luma_control, edge, base_present, misc, valid}; return result_struct; }
qcm_world8b49_layer_record qcm_world8b49_local(uint4 w, uint4 r86, uint4 r87, uint4 r88, uint4 r89, uint4 r90, uint4 r93, float4 color, float4 normal, float4 emission, float4 grade, float4 medium, float edge, float2 emission_scales) {
 uint f = w.x;precise float inv = 0.003921568859368563;precise float inv2 = 0.003921568393707275;precise float4 cb = qcm_world8b49_bytes(r86.x);precise float4 nb = qcm_world8b49_bytes(r86.y);precise float4 aux = qcm_world8b49_bytes(r86.z);
 precise float3 rgb = ((float3)(1.0));precise float scalar = 0.035614367574453354;precise float gw = select(qcm_world8b49_bit(f,12u), grade.r, 1.0);precise float4 tint_target = qcm_world8b49_bytes(r88.x)*inv;precise float4 start = qcm_world8b49_bytes(r88.y)*inv;
 if (qcm_world8b49_bit(f,7u)) {rgb=color.rgb;scalar=(color.a*cb.x+cb.y)*inv2;
  if (qcm_world8b49_bit(f,29u)) {precise float3 gain = float3(qcm_world8b49_half(r88.z), qcm_world8b49_half(r88.w).x);precise float3 graded = clamp((qcm_world8b49_newton_sqrt3(rgb)-start.xyz)*gain+tint_target.xyz,((float3)(0.0)),((float3)(1.0)));rgb+=(graded*graded-rgb)*gw;precise float shift = (qcm_world8b49_bytes(r88.x).w-qcm_world8b49_bytes(r88.y).w)*inv;scalar+=(clamp(scalar+shift,0.0,1.0)-scalar)*gw;}
  else if (qcm_world8b49_bit(f,31u)) {precise float3 tint = ((float3)(0.5))+(sqrt(tint_target.rgb)-((float3)(0.5)))*gw;precise float3 root = sqrt(rgb);precise float3 p = ((((float3)(1.0))-2.0*tint)*root+2.0*tint)*root;rgb=p*p;}
  else{rgb*=((float3)(1.0))+gw*(tint_target.rgb*tint_target.rgb-((float3)(1.0)));}
 }
 precise float2 xy = ((float2)(0.0));precise float gloss = 0.3499999940395355;precise float ao = 1.0;
 if (qcm_world8b49_bit(f,8u)) {gloss=(normal.r*nb.x+nb.y)*inv2;precise float2 ga = ((normal.ga-((float2)(0.5)))*(nb.z*inv2)+((float2)(0.5)))*2.0-((float2)(1.0));precise float3 dec = float3((ga.x+ga.y)*0.5, (ga.x-ga.y)*0.5, 1.0-abs((ga.x+ga.y)*0.5)-abs((ga.x-ga.y)*0.5));xy=normalize(dec).xy;ao=normal.b;if (qcm_world8b49_bit(f,30u)) {precise float2 p = qcm_world8b49_half(r89.x);gloss+=(clamp((gloss-p.y)*p.x+qcm_world8b49_half(r89.y).x,0.0,1.0)-gloss)*gw;}}
 precise float3 emit = ((float3)(0.0));if (qcm_world8b49_bit(f,9u)) {emit=emission.rgb*qcm_world8b49_p111110(r87.y)*emission_scales.x;if (qcm_world8b49_bit(f,20u)) {emit*=emission_scales.y;}}
 precise float luma = qcm_world8b49_luma(rgb);precise float lumactrl = clamp((luma*aux.y+aux.x)*inv,0.0,1.0);precise float3 scat = ((float3)(0.0));precise float thin = 0.0;precise float shape = 0.0;precise float3 tint = ((float3)(0.0));precise float aniso = 0.0;
 if ((f&475136u)!=0u) {bool rearrange = qcm_world8b49_bit(f,24u);precise float red = select(rearrange, 1.0, medium.r);precise float blue = select(rearrange, 1.0, medium.b);
  if (qcm_world8b49_bit(f,16u)) {scat=float3(select(rearrange, medium.r, medium.g), medium.g, select(rearrange, medium.b, medium.g))*aux.z*0.007843137718737126;}
  if (qcm_world8b49_bit(f,17u)) {thin=red*aux.w*inv;shape=qcm_world8b49_half(r90.w).x*select(qcm_world8b49_bit(w.y,21u), blue, 1.0);}
  if (qcm_world8b49_bit(f,18u)) {aniso=blue*qcm_world8b49_p111110(r86.w).z;}
  precise float3 ratio = ((float3)(1.0));if (luma>0.00000011899999918796311) {ratio=clamp(rgb/luma,((float3)(0.0)),((float3)(1.0)));}precise float3 start_tint = qcm_world8b49_p111110(r93.y);tint=start_tint+(ratio-start_tint)*(qcm_world8b49_bytes(r87.x).w*inv);
 }
 return qcm_world8b49_layer_record_make(rgb,scalar,xy,gloss,ao,emit,scat,thin,shape,tint,aniso,select(qcm_world8b49_bit(w.y,17u), 1.0, 0.0),lumactrl,edge,1.0,0u,qcm_world8b49_finite4(color)&&qcm_world8b49_finite4(normal)&&qcm_world8b49_finite4(emission)&&qcm_world8b49_finite4(grade)&&qcm_world8b49_finite4(medium));
}
// Admitted classes have both selector pairs0. No formulas from other families.
qcm_world8b49_layer_record qcm_world8b49_blend(qcm_world8b49_layer_record a, qcm_world8b49_layer_record b, float g, uint4 w) {qcm_world8b49_layer_record c = a;uint f = w.x;
 if (qcm_world8b49_bit(f,7u)) {c.rgb+=(b.rgb-c.rgb)*g;c.scalar+=(b.scalar-c.scalar)*g;c.presence+=(b.presence-c.presence)*g;c.luma_control+=(b.luma_control-c.luma_control)*g;}
 if (qcm_world8b49_bit(f,9u)) {c.emission+=(b.emission-c.emission)*g;}
 if (qcm_world8b49_bit(f,8u)&&qcm_world8b49_bit(f,25u)) {c.normal_xy+=(b.normal_xy-c.normal_xy)*g;}
 if (qcm_world8b49_bit(f,8u)&&qcm_world8b49_bit(f,26u)) {c.ao+=(b.ao-c.ao)*g;}
 if (qcm_world8b49_bit(f,8u)&&qcm_world8b49_bit(f,27u)) {c.gloss+=(b.gloss-c.gloss)*g;}
 if (qcm_world8b49_bit(f,16u)) {c.scatter+=(b.scatter-c.scatter)*g;}
 if (qcm_world8b49_bit(f,17u)) {c.thin+=(b.thin-c.thin)*g;c.thin_shape+=(b.thin_shape-c.thin_shape)*g;c.tint+=(b.tint-c.tint)*g;}
 if (qcm_world8b49_bit(f,18u)) {c.anisotropy+=(b.anisotropy-c.anisotropy)*g;}
 c.edge=max(c.edge,b.edge);if (b.misc!=0u) {c.misc=b.misc;}c.valid=c.valid&&b.valid;return c;
}
float3 qcm_world8b49_normal(Surface s, qcm_world8b49_layer_record c, uint4 prefix) {precise float face = select(s.front_facing, 1.0, -1.0);precise float3 n = s.world_normal*face;precise float3 t = s.world_tangent.xyz*face;precise float3 b = cross(s.world_normal,s.world_tangent.xyz)*s.world_tangent.w*face;precise float signfix = select(!s.front_facing&&qcm_world8b49_bit(prefix.y,12u), -1.0, 1.0);precise float z = 1.0-0.6000000238418579*dot(c.normal_xy,c.normal_xy);precise float3 tn = normalize(float3(c.normal_xy, z));return normalize(n*tn.z+(t*tn.x+b*tn.y)*signfix);}
float qcm_world8b49_coverage(qcm_world8b49_layer_record c, uint4 prefix) {uint selector = (prefix.x>>7u)&7u;if (selector==2u) {return 0.0;}if (selector==3u) {return c.base_present;}if (selector==4u) {return 0.0;}return 1.0;}
// Own3634..3654 Cd/F0, componentwise own RGB. No00874 scalar-green formula.

qcm_world8b49_split_record qcm_world8b49_split_record_make(float3 diffuse, float3 f0) { qcm_world8b49_split_record result_struct = {diffuse, f0}; return result_struct; }
qcm_world8b49_split_record qcm_world8b49_split(qcm_world8b49_layer_record c) {precise float metal = clamp(c.scalar-0.10000000149011612,0.0,1.0)*1.1111111640930176;return qcm_world8b49_split_record_make(clamp(clamp(1.0-metal,0.0,1.0)*c.rgb,((float3)(0.0)),((float3)(1.0))),clamp(metal*c.rgb+((float3)(min(c.scalar,0.10000000149011612))),((float3)(0.0)),((float3)(1.0))));}
bool qcm_world8b49_carrier_finite(qcm_world8b49_layer_record c) {return c.valid&&qcm_world8b49_finite3(c.rgb)&&qcm_world8b49_finite(c.scalar)&&all(c.normal_xy==c.normal_xy)&&qcm_world8b49_finite(c.gloss)&&qcm_world8b49_finite(c.ao)&&qcm_world8b49_finite3(c.emission)&&qcm_world8b49_finite3(c.scatter)&&qcm_world8b49_finite(c.thin)&&qcm_world8b49_finite(c.thin_shape)&&qcm_world8b49_finite3(c.tint)&&qcm_world8b49_finite(c.anisotropy);}