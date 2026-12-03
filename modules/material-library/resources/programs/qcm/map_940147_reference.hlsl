// Exact program IO and complete value records.
struct ninefour_vertex_input {
    [[vk::location(0)]] float3 position : TEXCOORD0; [[vk::location(3)]] float4 uv : TEXCOORD3; [[vk::location(4)]] float4 color : TEXCOORD4;
    [[vk::location(9)]] float4 instance0 : TEXCOORD9; [[vk::location(10)]] float4 instance1 : TEXCOORD10;
    [[vk::location(11)]] float4 instance2 : TEXCOORD11; [[vk::location(12)]] float4 instance3 : TEXCOORD12;
    [[vk::location(19)]] float4 raw_q : TEXCOORD19;
};
struct ninefour_vertex_output {
    float4 clip_position : SV_Position;
    [[vk::location(0)]] sample float3 world_position : TEXCOORD0;
    [[vk::location(1)]] sample float3 normal : TEXCOORD1;
    [[vk::location(2)]] sample float4 tangent : TEXCOORD2;
    [[vk::location(3)]] sample float2 uv : TEXCOORD3;
    [[vk::location(4)]] sample float4 color : TEXCOORD4;
    [[vk::location(5)]] nointerpolation float pose_valid : TEXCOORD5;
    [[vk::location(6)]] nointerpolation float pose_scale : TEXCOORD6;
};
struct ninefour_fragment_output { [[vk::location(0)]] float4 color : SV_Target0; uint coverage : SV_Coverage; };
ninefour_fragment_output ninefour_fragment_output_make(float4 color, uint coverage);
bool ninefour_finite(float x);
bool ninefour_pose_valid(float4x4 m);
ninefour_vertex_output ninefour_vertex(ninefour_vertex_input input);
Surface ninefour_surface(ninefour_vertex_output input, bool front);
qcm_940147_raw ninefour_raw();
float4 ninefour_sample(uint bank, float2 uv);
qcm_940147_local ninefour_local(Surface s);
float3 ninefour_normal(Surface s, qcm_940147_local c);
float2 ninefour_filtered(Surface s, qcm_940147_local c);
SurfaceLitAttributes evaluate_material(Surface s);
float3 ninefour_fresnel(float3 f0, float cosine);
float3 ninefour_energy(qcm_940147_local c, float cosine, float rough);
qcm_940147_buckets ninefour_response(qcm_940147_local c, float3 n, float3 v, float3 l, float rough, float3 radiance);
qcm_940147_buckets ninefour_area(Surface s, qcm_940147_local c, float3 n, float rough, LightGpu light);
float3 ninefour_lighting(Surface s, qcm_940147_local c, float2 filtered);
bool ninefour_policy_valid(Surface s, qcm_940147_local c);
ninefour_fragment_output ninefour_fragment(ninefour_vertex_output input, bool front : SV_IsFrontFace);
ninefour_fragment_output ninefour_wireframe(ninefour_vertex_output input, bool front : SV_IsFrontFace);
uint map_940147_reference_texture_levels(Texture2D<float4> image) { uint w,h,levels; image.GetDimensions(0u,w,h,levels); return levels; }
// Own940147 finite paired preOpaque/mainAdditive projection, material locals reconstructed from own PS only.
// NoWeather/NoProfileVolume/NoGlint/OrdinaryFrame/SeasonEnabled/SourceAffinePose/DirectMappedNativeBanks.
// IncomingPreviewLightingAndAnalyticLUTReference, FourRayArea, ReferenceFogIdentityAndCategoryContexts,
// portable single opaque depth projection. No original Native MRT/frame/writer/Scene residency equivalence.



ninefour_fragment_output ninefour_fragment_output_make(float4 color, uint coverage) { ninefour_fragment_output result_struct = {color, coverage}; return result_struct; }
bool ninefour_finite(float x) { return x==x && abs(x)<=3.402823466e38; }
bool ninefour_pose_valid(float4x4 m) {
    precise float3 x = engine_column4(m, 0u).xyz;precise float3 y = engine_column4(m, 1u).xyz;precise float3 z = engine_column4(m, 2u).xyz;precise float a = dot(x,x);precise float b = dot(y,y);precise float c = dot(z,z);
    return all(engine_column4(m, 0u)==engine_column4(m, 0u))&&all(engine_column4(m, 1u)==engine_column4(m, 1u))&&all(engine_column4(m, 2u)==engine_column4(m, 2u))&&all(engine_column4(m, 3u)==engine_column4(m, 3u))
        &&all(abs(engine_column4(m, 0u))<=((float4)(3.402823466e38)))&&all(abs(engine_column4(m, 1u))<=((float4)(3.402823466e38)))&&all(abs(engine_column4(m, 2u))<=((float4)(3.402823466e38)))&&all(abs(engine_column4(m, 3u))<=((float4)(3.402823466e38)))
        &&ninefour_finite(a)&&ninefour_finite(b)&&ninefour_finite(c)&&a>0.0&&b>0.0&&c>0.0
        &&abs(a-b)<=a*0.00001&&abs(a-c)<=a*0.00001&&abs(dot(x,y))<=a*0.00001&&abs(dot(x,z))<=a*0.00001&&abs(dot(y,z))<=a*0.00001
        &&dot(cross(x,y),z)>0.0&&all(float3(engine_column4(m, 0u).w, engine_column4(m, 1u).w, engine_column4(m, 2u).w)==((float3)(0.0)))&&engine_column4(m, 3u).w==1.0;
}
ninefour_vertex_output ninefour_vertex(ninefour_vertex_input input) {
    qcm_940147_qframe source = qcm_940147_qframe_decode(uint(input.raw_q.x)|(uint(input.raw_q.y)<<16u));
    float4x4 instance = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);float4x4 model = mul(frame.model, instance);
    bool valid = ninefour_pose_valid(frame.model)&&ninefour_pose_valid(instance)&&ninefour_pose_valid(model)&&params.reference_geometry.x==1.0;
    precise float scale = length(engine_column4(model, 0u).xyz);float3x3 rotation = engine_columns3(float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0));
    if (valid) { rotation=engine_columns3(engine_column4(model, 0u).xyz/scale, engine_column4(model, 1u).xyz/scale, engine_column4(model, 2u).xyz/scale); }
    precise float4 world = mul(model, float4(input.position, 1.0));ninefour_vertex_output result = (ninefour_vertex_output)0;
    result.clip_position=mul(frame.view_projection, world);result.world_position=world.xyz;
    result.normal=mul(rotation, source.normal);result.tangent=float4(mul(rotation, source.tangent), source.handedness);
    result.uv=input.uv.xy;result.color=input.color;
    // Own output is all four ARGB components. Source absent FF branch yields literal white;
    // own classifier guarantees both C8 source-color override bits clear.
    result.pose_valid=select(valid, 1.0, 0.0);result.pose_scale=scale;
    return result;
}
Surface ninefour_surface(ninefour_vertex_output input, bool front) {
    float2 source_uv_layers[4] = {input.uv, input.uv, input.uv, input.uv};
    float4 source_normal_transforms[3] = {(float4)0, (float4)0, (float4)0};
    float4 source_material_values[8] = {float4(0.0, 0.0, 0.0, input.pose_valid), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0))};
    return engine_stage_surface(input.world_position, input.normal, input.tangent, input.uv, source_uv_layers, source_normal_transforms, source_material_values, input.color, normalize(frame.camera_exposure.xyz-input.world_position), front, engine_columns3(float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0)), input.pose_scale);
}
qcm_940147_raw ninefour_raw() {uint4 source_record_values[13] = {params.p_c8, params.p_c36, params.p_c83, params.l0_c85, params.l0_c86, params.l0_c87, params.l0_c88, params.l0_c89, params.l0_c90, params.l0_c91, params.l0_c92, params.l0_c93, params.l0_c95}; return qcm_940147_raw_make(source_record_values);}
float4 ninefour_sample(uint bank, float2 uv) {switch (bank) {
 case 0u:{return sample_bank0_level(uv,0.0);}
 case 1u:{return sample_bank1_level(uv,0.0);}
 case 2u:{return sample_bank2_level(uv,0.0);}
 case 3u:{return sample_bank3_level(uv,0.0);}
 case 4u:{return sample_bank4_level(uv,0.0);}
 case 5u:{return sample_bank5_level(uv,0.0);}
 case 6u:{return sample_bank6_level(uv,0.0);}
 case 7u:{return sample_bank7_level(uv,0.0);}
 default:{return ((float4)(0.0));}
}}
qcm_940147_local ninefour_local(Surface s) {
 qcm_940147_raw r = ninefour_raw();uint4 m0 = params.role_map0;uint4 m1 = params.role_map1;
 // Native T81 s11 eagerly uses raw primary UV. Private UV equation applies only to the later layer reads.
 precise float4 gate = ninefour_sample(m0.x,s.uv);precise float2 uv = qcm_940147_uv(s.uv,r);
 precise float4 emission = ((float4)(0.0));if ((params.l0_c85.x&512u)!=0u) {emission=ninefour_sample(m1.y,uv);}
 precise float season = params.reference_season.x;precise float complement = 1.0;
 if ((params.p_c8.y&6u)==6u) {
  precise float4 c36 = asfloat(params.p_c36);
  if (c36.x>=0.0 && params.reference_season.y==1.0) {
   precise float t5 = ninefour_sample(m1.z,s.uv).r;precise float scaled = c36.y*t5;
   precise float difference = scaled-params.reference_season.x;precise float offset = difference+c36.x;
   season=params.reference_season.x+offset;complement=1.0-params.reference_season.y;
  }
 }
 float4 samples[6] = {gate, ninefour_sample(m0.y,uv), ninefour_sample(m0.z,uv), ninefour_sample(m0.w,uv), ninefour_sample(m1.x,uv), emission};
 // Public packed codec ARGB[0] is physical A; native VS output's col1 reaches PS selector4 %131.
 return qcm_940147_apply_layer(r,samples,s.color.x,season,complement);
}
float3 ninefour_normal(Surface s, qcm_940147_local c) {
 // Own %2205..2242. C8 word1 back-normal override clear: retain raster face orientation.
 precise float face = select(s.front_facing, 1.0, -1.0);precise float3 n = s.world_normal*face;precise float3 t = s.world_tangent.xyz;
 precise float3 b = cross(s.world_normal,t)*s.world_tangent.w;precise float2 xy = float2(c.v[0], c.v[1]);
 precise float z = 1.0-asfloat(0x3f19999au)*dot(xy,xy);precise float3 local_n = normalize(float3(xy, z));
 return normalize(t*local_n.x+b*local_n.y+n*local_n.z);
}
float2 ninefour_filtered(Surface s, qcm_940147_local c) {
 // Own %8449/8450/%9101..9142; x is filtered roughness, y is filtered G.
 // CB2[12].z is named derivative scale1. Never use F0 green as this roughness.
 precise float3 n = normalize(s.world_normal);precise float3 derivative = (abs(ddy_coarse(n))+abs(ddx_coarse(n)))*asfloat(0x3eb504f3u);
 precise float3 displaced = normalize(n+derivative);precise float rough = max(1.0-c.v[19],asfloat(0x3cf5c28fu));precise float square = rough*rough;
 precise float operand = max(square*square-(dot(displaced,n)-1.0)*asfloat(0x3cde5bd8u),0.0);
 precise float filtered = 0.0;if (operand>0.0) {filtered=exp2(log2(operand)*0.25);}return float2(filtered, 1.0-filtered);
}
SurfaceLitAttributes evaluate_material(Surface s) {
 qcm_940147_local c = ninefour_local(s);precise float3 n = ninefour_normal(s,c);
 // Loader/debug ABI. The private mapper, rather than common constant direct_back, evaluates per-light angles.
 return SurfaceLitAttributes_make(qcm_940147_diffuse(c),c.v[17],c.v[19],n,true,c.v[20],qcm_940147_emission(c),c.v[18],((float3)(0.0)),1.0,
  ((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),((float4)(0.0)),float4(qcm_940147_f0(c), 1.0),
  SurfaceLitSide_make(qcm_940147_latent(c),c.v[22],c.v[23],c.v[25],c.v[21],true));
}
float3 ninefour_fresnel(float3 f0, float cosine) {
 precise float x = 1.0-qcm_940147_sat(cosine);precise float x2 = x*x;precise float x5 = x2*x2*x;return f0+(((float3)(1.0))-f0)*x5;
}
float3 ninefour_energy(qcm_940147_local c, float cosine, float rough) {
 // IncomingPreviewLightingAndAnalyticLUTReference: authored analytic replacement of own range14/T31,
 // range15/T14 array and range16/T13 volume services. This is not a recovered original LUT.
 // Live local inputs remain distinct: own F0/G, optical thickness/MFP, latent color and side fields.
 precise float3 f = ninefour_fresnel(qcm_940147_f0(c),cosine);
 precise float3 optical = max(qcm_940147_mfp(c),((float3)(0.0)))*(c.v[21]*(1.0-qcm_940147_sat(cosine)+rough));
 precise float3 side = qcm_940147_latent(c)*(c.v[23]*c.v[24]);
 return max(((float3)(1.0))-f,((float3)(0.0)))*exp2(-optical)+side;
}
qcm_940147_buckets ninefour_response(qcm_940147_local c, float3 n, float3 v, float3 l, float rough, float3 radiance) {
 precise float signed_nl = dot(n,l);precise float nl = qcm_940147_sat(signed_nl);precise float behind = qcm_940147_sat(-signed_nl);precise float nv = max(abs(dot(n,v)),0.000001);
 precise float3 sum = v+l;precise float3 h = n;if (dot(sum,sum)>0.0) {h=normalize(sum);}precise float nh = max(dot(n,h),0.0);precise float vh = qcm_940147_sat(dot(v,h));
 precise float3 f = ninefour_fresnel(qcm_940147_f0(c),vh);precise float alpha = max(rough*rough,0.000001);precise float a2 = alpha*alpha;
 precise float den = nh*nh*(a2-1.0)+1.0;precise float distribution = a2/max(3.1415927410125732*den*den,0.00000001);
 precise float k = (rough+1.0)*(rough+1.0)*0.125;precise float geometry = (nv/(nv*(1.0-k)+k))*(nl/max(nl*(1.0-k)+k,0.00000001));
 precise float3 energy = ninefour_energy(c,nv,rough);
 // Every direct/area incoming evaluates the original set22 scalar-angle tint leaf at absNoL, not an env constant.
 precise float3 tint = qcm_940147_incoming_tint(c,abs(signed_nl));
 precise float presence = qcm_940147_sat(c.v[25]);precise float angular = 1.0+presence*(1.0-nl)*(1.0-nv)*rough;
 precise float3 local_back = qcm_940147_latent(c)*(c.v[23]*c.v[24]*behind);
 precise float3 d = ((energy*(nl*angular*c.v[20]/3.1415927410125732)+local_back)*tint)*radiance;
 precise float3 spec = ((distribution*geometry*f)*(nl/max(4.0*nv*nl,0.00000001)))*tint*radiance;
 return qcm_940147_buckets_make(d,spec);
}
qcm_940147_buckets ninefour_area(Surface s, qcm_940147_local c, float3 n, float rough, LightGpu light) {
 // FourRayAreaReference replaces integrated native emitter tables; each ray preserves its own absNoL leaf.
 qcm_940147_buckets sum = qcm_940147_buckets_make(((float3)(0.0)),((float3)(0.0)));
 for(uint i = 0u;i<4u;i++){
  precise float x = select((i&1u)!=0u, 0.5, -0.5);precise float y = select((i&2u)!=0u, 0.5, -0.5);
  precise float3 delta = light.source.xyz+light.axis_u.xyz*x+light.axis_v.xyz*y-s.world_position;precise float r2 = dot(delta,delta);
  if (r2>0.0) {qcm_940147_buckets value = ninefour_response(c,n,s.view_dir,delta*rsqrt(r2),rough,light.radiance.rgb*(0.25/max(r2,0.000001)));sum.diffuse+=value.diffuse;sum.specular+=value.specular;}
 }
 return qcm_940147_capped(c,sum);
}
float3 ninefour_lighting(Surface s, qcm_940147_local c, float2 filtered) {
 precise float3 n = ninefour_normal(s,c);precise float3 v = s.view_dir;precise float rough = filtered.x;precise float nv = qcm_940147_sat(dot(n,v));
 qcm_940147_buckets result = qcm_940147_buckets_make(((float3)(0.0)),((float3)(0.0)));
 if (frame.environment.y>0.0) {
  precise float3 energy = ninefour_energy(c,nv,rough);precise float3 tint = qcm_940147_incoming_tint(c,nv);
  // Own %13885..13896 ordered transmission weight; preserve the two O appearances separately.
  precise float3 product = tint*energy;precise float3 difference = product-((float3)(1.0));precise float3 weighted = difference*c.v[18];precise float3 transmission = weighted+((float3)(1.0));
  precise float3 front = energy*(c.v[20]*c.v[18])*sh_irradiance(n);
  precise float3 back = transmission*sh_irradiance(-n)*(c.v[23]*c.v[24]);
  result.diffuse=(front+back)*frame.environment.y;
  precise float maxlevel = min(max(frame.environment.z,0.0),float(map_940147_reference_texture_levels(environment_specular)-1u));
  precise float3 incoming = environment_specular.SampleLevel(environment_sampler, latlong(reflect(-v,n)), rough*maxlevel).rgb;
  result.specular=(incoming*ninefour_fresnel(qcm_940147_f0(c),nv))*transmission*(c.v[18]*frame.environment.y);
 }
 for(uint i = 0u;i<frame.light_count.x;i++){
  LightGpu light = lights[i];qcm_940147_buckets value = (qcm_940147_buckets)0;
  if (light.source.w>0.5) {value=ninefour_area(s,c,n,rough,light);}
  else {precise float r2 = dot(light.source.xyz,light.source.xyz);if (r2<=0.0) {continue;}value=qcm_940147_capped(c,ninefour_response(c,n,v,light.source.xyz*rsqrt(r2),rough,light.radiance.rgb));}
  result.diffuse+=value.diffuse;result.specular+=value.specular;
 }
 // Private split D/S reference composition. Native global LUT/MRT/fog post-producer is an explicit finite boundary.
 precise float3 diffuse = result.diffuse*qcm_940147_diffuse(c);precise float3 local_emission = qcm_940147_emission(c)*c.v[18];
 return min((diffuse+result.specular)+local_emission,((float3)(32255.0)));
}
// OrdinaryFrame mode selector reference_frame=0 maps to the named finite classifier
// leaf CB3[24].x=16u: bit4 set selects the direct diffuse arm, low2 clear makes
// early classification false. The selector is not a copy of native CB3 bytes.
// Native %3198/%3200/%3201 and %265 require these independent classifications;
// NoScreen and NoProfileVolume do not derive these bits. The native writer is unknown.
bool ninefour_policy_valid(Surface s, qcm_940147_local c) {
 // Original local season driver remains evaluated at %2194→3090→19728→19735. The global fog service is identity,
 // with zero incoming fog radiance in this ReferenceFogIdentityAndCategoryContexts projection.
 precise float fog_driver = c.season*c.v[26];
 return params.layer_count==1u&&all(params.reference_services==((uint4)(0u)))&&all(params.reference_frame==((uint4)(0u)))
  &&all(params.reference_visibility==((float4)(1.0)))&&all(params.reference_weather==((float4)(0.0)))&&all(params.reference_sampler==uint4(9u, 11u, 0u, 1u))
  &&all(params.reference_lighting==float4(1.0, 0.03, 0.000001, 1.0))&&all(params.reference_geometry==float4(1.0, 0.0, 0.0, 0.0))
  &&all(params.reference_composition==uint4(1u, 0u, 0u, 0u))&&all(params.reference_clock==((float4)(0.0)))&&all(params.reference_season==float4(0.0, 1.0, 0.0, 0.0))
  &&s.material_values[0].w==1.0&&ninefour_finite(fog_driver)&&ninefour_finite(c.season_complement)&&c.mode==1.0;
}
ninefour_fragment_output ninefour_fragment(ninefour_vertex_output input, bool front : SV_IsFrontFace) {
 Surface s = ninefour_surface(input,front);qcm_940147_local c = ninefour_local(s);precise float2 filtered = ninefour_filtered(s,c);precise float3 color = ninefour_lighting(s,c,filtered);
 if (!ninefour_policy_valid(s,c)||!all(color==color)||any(abs(color)>((float3)(3.402823466e38)))||!ninefour_finite(c.v[18])) {discard;}
 // Own OrdinaryFrame main late threshold compares max(originalRGB,1), not a donor late-loss alpha formula.
 precise float threshold = max(max(color.r,max(color.g,color.b)),1.0);if (!(threshold>asfloat(0x38800000u))) {discard;}
 precise float mode = frame.environment.w;precise float3 output = select(mode>=1.0&&mode<=6.0, engine_debug(s,evaluate_material(s),mode), color);
 return ninefour_fragment_output_make(float4(engine_highlight(output), 1.0),0xffffffffu);
}
ninefour_fragment_output ninefour_wireframe(ninefour_vertex_output input, bool front : SV_IsFrontFace) {
 Surface s = ninefour_surface(input,front);qcm_940147_local c = ninefour_local(s);precise float2 filtered = ninefour_filtered(s,c);precise float3 color = ninefour_lighting(s,c,filtered);
 if (!ninefour_policy_valid(s,c)||!all(color==color)||any(abs(color)>((float3)(3.402823466e38)))||!ninefour_finite(c.v[18])) {discard;}
 precise float threshold = max(max(color.r,max(color.g,color.b)),1.0);if (!(threshold>asfloat(0x38800000u))) {discard;}
 return ninefour_fragment_output_make(float4(engine_highlight(color), 1.0),0xffffffffu);
}