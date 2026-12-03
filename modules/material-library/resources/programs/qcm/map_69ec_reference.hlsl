// Exact program IO and complete value records.
struct SixecResourceMap { uint4 first; uint4 second; };
struct sixec_vertex_input {
    [[vk::location(0)]] float3 position : TEXCOORD0; [[vk::location(3)]] float4 uv : TEXCOORD3; [[vk::location(4)]] float4 color : TEXCOORD4;
    [[vk::location(9)]] float4 instance0 : TEXCOORD9; [[vk::location(10)]] float4 instance1 : TEXCOORD10;
    [[vk::location(11)]] float4 instance2 : TEXCOORD11; [[vk::location(12)]] float4 instance3 : TEXCOORD12;
    [[vk::location(19)]] float4 raw_q : TEXCOORD19;
};
struct sixec_vertex_output {
    float4 clip_position : SV_Position;
    [[vk::location(0)]] sample float3 world_position : TEXCOORD0;
    [[vk::location(1)]] sample float3 normal : TEXCOORD1;
    [[vk::location(2)]] sample float4 tangent : TEXCOORD2;
    [[vk::location(3)]] sample float2 uv : TEXCOORD3;
    [[vk::location(4)]] sample float4 color : TEXCOORD4;
    [[vk::location(5)]] sample float3 selfvis_direction : TEXCOORD5;
    [[vk::location(6)]] nointerpolation float pose_valid : TEXCOORD6;
    [[vk::location(7)]] nointerpolation float pose_scale : TEXCOORD7;
};
struct sixec_fragment_output { [[vk::location(0)]] float4 color : SV_Target0; uint coverage : SV_Coverage; };
sixec_fragment_output sixec_fragment_output_make(float4 color, uint coverage);
bool sixec_finite(float x);
bool sixec_pose_valid(float4x4 m);
sixec_vertex_output sixec_vertex(sixec_vertex_input input);
Surface sixec_surface(sixec_vertex_output input, bool front);
qcm_69ec_raw sixec_raw(uint i);
SixecResourceMap sixec_map(uint i);
float4 sixec_sample(uint bank, float2 uv);
qcm_69ec_local sixec_local(Surface s);
float3 sixec_normal(Surface s, qcm_69ec_local c);
float2 sixec_filtered(Surface s, qcm_69ec_local c);
SurfaceLitAttributes evaluate_material(Surface s);
float3 sixec_fresnel(float3 f0, float cosine);
float3 sixec_lut_reference(qcm_69ec_local c, float cosine, float rough);
qcm_69ec_buckets sixec_response(qcm_69ec_local c, float3 n, float3 v, float3 l, float rough, float3 radiance);
qcm_69ec_buckets sixec_capped(qcm_69ec_local c, qcm_69ec_buckets b);
qcm_69ec_buckets sixec_area(Surface s, qcm_69ec_local c, float3 n, float rough, LightGpu light);
float3 sixec_lighting(Surface s, qcm_69ec_local c, float2 filtered);
bool sixec_policy_valid(Surface s);
sixec_fragment_output sixec_fragment(sixec_vertex_output input, bool front : SV_IsFrontFace);
sixec_fragment_output sixec_wireframe(sixec_vertex_output input, bool front : SV_IsFrontFace);
uint map_69ec_reference_texture_levels(Texture2D<float4> image) { uint w,h,levels; image.GetDimensions(0u,w,h,levels); return levels; }

SixecResourceMap SixecResourceMap_make(uint4 first,uint4 second) { SixecResourceMap result_map={first,second}; return result_map; }
// Own69ec full material-local scalar internal reference + native paired untextured pre/main finite reference.
// Named ReferenceNativeStaticGeometry/NoTerrain/SelfVisibility1/NoProfileVolume/NoWeather/NoGlint,
// DirectMappedResources/MaterialLOD0/ReferenceSampler9And11/OwnAnalyticEnergyLUTAndBRDF,
// FourRayArea/SHEnvironment/OrdinaryFrame/PortableOpaquePair. Native writers/MRT/frame unknown.



sixec_fragment_output sixec_fragment_output_make(float4 color, uint coverage) { sixec_fragment_output result_struct = {color, coverage}; return result_struct; }
bool sixec_finite(float x) { return x==x && abs(x)<=3.402823466e38; }
bool sixec_pose_valid(float4x4 m) {
    precise float3 x = engine_column4(m, 0u).xyz;precise float3 y = engine_column4(m, 1u).xyz;precise float3 z = engine_column4(m, 2u).xyz;precise float a = dot(x,x);precise float b = dot(y,y);precise float c = dot(z,z);
    return all(engine_column4(m, 0u)==engine_column4(m, 0u))&&all(engine_column4(m, 1u)==engine_column4(m, 1u))&&all(engine_column4(m, 2u)==engine_column4(m, 2u))&&all(engine_column4(m, 3u)==engine_column4(m, 3u))
        &&all(abs(engine_column4(m, 0u))<=((float4)(3.402823466e38)))&&all(abs(engine_column4(m, 1u))<=((float4)(3.402823466e38)))&&all(abs(engine_column4(m, 2u))<=((float4)(3.402823466e38)))&&all(abs(engine_column4(m, 3u))<=((float4)(3.402823466e38)))
        &&sixec_finite(a)&&sixec_finite(b)&&sixec_finite(c)&&a>0.0&&b>0.0&&c>0.0
        &&abs(a-b)<=a*0.00001&&abs(a-c)<=a*0.00001&&abs(dot(x,y))<=a*0.00001&&abs(dot(x,z))<=a*0.00001&&abs(dot(y,z))<=a*0.00001
        &&dot(cross(x,y),z)>0.0&&all(float3(engine_column4(m, 0u).w, engine_column4(m, 1u).w, engine_column4(m, 2u).w)==((float3)(0.0)))&&engine_column4(m, 3u).w==1.0;
}
sixec_vertex_output sixec_vertex(sixec_vertex_input input) {
    qcm_69ec_qframe source = qcm_69ec_qframe_decode(uint(input.raw_q.x)|(uint(input.raw_q.y)<<16u));
    float4x4 instance = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);float4x4 model = mul(frame.model, instance);
    bool valid = sixec_pose_valid(frame.model)&&sixec_pose_valid(instance)&&sixec_pose_valid(model)&&params.reference_geometry.x==1.0;
    precise float scale = length(engine_column4(model, 0u).xyz);float3x3 rotation = engine_columns3(float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0));
    if (valid) { rotation=engine_columns3(engine_column4(model, 0u).xyz/scale, engine_column4(model, 1u).xyz/scale, engine_column4(model, 2u).xyz/scale); }
    precise float4 world = mul(model, float4(input.position, 1.0));sixec_vertex_output result = (sixec_vertex_output)0;
    result.clip_position=mul(frame.view_projection, world);result.world_position=world.xyz;
    result.normal=mul(rotation, source.normal);result.tangent=float4(mul(rotation, source.tangent), source.handedness);
    result.uv=input.uv.xy;result.color=input.color;
    // Own output is all four ARGB components. Source absent FF branch yields literal white;
    // own classifier guarantees both C8 source-color override bits clear.
    result.selfvis_direction=mul(rotation, source.normal);result.pose_valid=select(valid, 1.0, 0.0);result.pose_scale=scale;
    return result;
}
Surface sixec_surface(sixec_vertex_output input, bool front) {
    float2 source_uv_layers[4] = {input.uv, input.uv, input.uv, input.uv};
    float4 source_normal_transforms[3] = {(float4)0, (float4)0, (float4)0};
    float4 source_material_values[8] = {float4(input.selfvis_direction, input.pose_valid), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0)), ((float4)(0.0))};
    return engine_stage_surface(input.world_position, input.normal, input.tangent, input.uv, source_uv_layers, source_normal_transforms, source_material_values, input.color, normalize(frame.camera_exposure.xyz-input.world_position), front, engine_columns3(float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0)), input.pose_scale);
}
qcm_69ec_raw sixec_raw(uint i) {
 switch (i) {
 case 0u: { uint4 source_record_values[10] = {params.constant_registers[85], params.constant_registers[86], params.constant_registers[87], params.constant_registers[88], params.constant_registers[89], params.constant_registers[90], params.constant_registers[91], params.constant_registers[92], params.constant_registers[93], params.constant_registers[95]}; return qcm_69ec_raw_make(source_record_values); }
 case 1u: { uint4 source_record_values[10] = {params.constant_registers[96], params.constant_registers[97], params.constant_registers[98], params.constant_registers[99], params.constant_registers[100], params.constant_registers[101], params.constant_registers[102], params.constant_registers[103], params.constant_registers[104], params.constant_registers[106]}; return qcm_69ec_raw_make(source_record_values); }
 case 2u: { uint4 source_record_values[10] = {params.constant_registers[107], params.constant_registers[108], params.constant_registers[109], params.constant_registers[110], params.constant_registers[111], params.constant_registers[112], params.constant_registers[113], params.constant_registers[114], params.constant_registers[115], params.constant_registers[117]}; return qcm_69ec_raw_make(source_record_values); }
 default: { uint4 source_record_values[10] = {(uint4)0, (uint4)0, (uint4)0, (uint4)0, (uint4)0, (uint4)0, (uint4)0, (uint4)0, (uint4)0, (uint4)0}; return qcm_69ec_raw_make(source_record_values); }
 }
}
SixecResourceMap sixec_map(uint i) {
 switch (i) {
 case 0u: {return SixecResourceMap_make(params.l0_map0, params.l0_map1);}
 case 1u: {return SixecResourceMap_make(params.l1_map0, params.l1_map1);}
 case 2u: {return SixecResourceMap_make(params.l2_map0, params.l2_map1);}
 default: {return SixecResourceMap_make((uint4)0, (uint4)0);}
 }
}
float4 sixec_sample(uint bank, float2 uv) {
 switch (bank) {
 case 0u: { return sample_bank0_level(uv,0.0); }
 case 1u: { return sample_bank1_level(uv,0.0); }
 case 2u: { return sample_bank2_level(uv,0.0); }
 case 3u: { return sample_bank3_level(uv,0.0); }
 case 4u: { return sample_bank4_level(uv,0.0); }
 case 5u: { return sample_bank5_level(uv,0.0); }
 case 6u: { return sample_bank6_level(uv,0.0); }
 case 7u: { return sample_bank7_level(uv,0.0); }
 case 8u:{return sample_bank8_level(uv,0.0);}
 case 9u:{return sample_bank9_level(uv,0.0);}
 case 10u:{return sample_bank10_level(uv,0.0);}
 default: { return ((float4)(0.0)); }
 }
}

qcm_69ec_local sixec_local(Surface s) {
    float source_record_values[24] = {(float)0, (float)0, (float)0, (float)0, (float)0, (float)0, (float)0, (float)0, (float)0, (float)0, (float)0, (float)0, (float)0, (float)0, (float)0, (float)0, (float)0, (float)0, (float)0, (float)0, (float)0, (float)0, (float)0, (float)0}; qcm_69ec_local result = qcm_69ec_local_make(source_record_values,-1.0,0u,0.0);
    for(uint i = 0u;i<params.layer_count;i++){
        qcm_69ec_raw r = sixec_raw(i);SixecResourceMap map = sixec_map(i);
        // Exactly own eager T81 at rawprimary before execution.bit13 skip; active weights use ARGB[i].
        precise float eager = sixec_sample(map.first.x,s.uv).r*s.color[i];result.eager_gate=eager;
        if ((r.w[0].y&8192u)==0u) {continue;}
        precise float2 uv = qcm_69ec_uv(s.uv,r);
        float4 samples[7] = {((float4)(eager)), sixec_sample(map.first.y,uv), sixec_sample(map.first.z,uv), sixec_sample(map.first.w,uv), ((float4)(0.0)), ((float4)(1.0)), ((float4)(1.0))};
        if ((r.w[0].y&128u)!=0u) {samples[4]=sixec_sample(map.second.x,uv);}
        if ((r.w[0].x&1024u)!=0u) {samples[5]=sixec_sample(map.second.y,uv);}
        if ((r.w[0].x&2048u)!=0u) {samples[6]=sixec_sample(map.second.z,uv);}
        precise float2 weight = float2(eager, -1.0);
        if (i>0u) {weight=qcm_69ec_weight(r,samples,uv,eager);}
        if (i==0u || weight.x>=asfloat(0x3b808081u)) {
            result=qcm_69ec_apply_layer(r,samples,uv,result,i==0u,weight.x,weight.y);
        }
    }
    return qcm_69ec_prefix_post(result,params.constant_registers[8]);
}
float3 sixec_normal(Surface s, qcm_69ec_local c) {
    precise float face = select(s.front_facing, 1.0, -1.0);precise float3 n = s.world_normal*face;
    precise float3 t = s.world_tangent.xyz;precise float3 b = cross(s.world_normal,t)*s.world_tangent.w;
    precise float2 xy = float2(c.v[0], c.v[1]);precise float z = 1.0-asfloat(0x3f19999au)*dot(xy,xy);
    precise float3 local_n = normalize(float3(xy, z));return normalize(t*local_n.x+b*local_n.y+n*local_n.z);
}
float2 sixec_filtered(Surface s, qcm_69ec_local c) {
    // Own PS11870..11911; x=11910 filtered roughness, y=11911 filteredG.
    // CB2[12].z derivative scale is named1; glint/weather external writers cut explicitly.
    precise float3 n = normalize(s.world_normal);precise float3 derivative = (abs(ddy_coarse(n))+abs(ddx_coarse(n)))*asfloat(0x3eb504f3u);
    precise float3 displaced = normalize(n+derivative);precise float rough = max(1.0-c.v[16],asfloat(0x3cf5c28fu));precise float square = rough*rough;
    precise float operand = max(square*square-(dot(displaced,n)-1.0)*asfloat(0x3cde5bd8u),0.0);
    precise float filtered = 0.0;if (operand>0.0) {filtered=exp2(log2(operand)*0.25);}
    return float2(filtered, 1.0-filtered);
}
SurfaceLitAttributes evaluate_material(Surface s) {
    qcm_69ec_local c = sixec_local(s);precise float3 n = sixec_normal(s,c);
    // Loader/debug ABI only; own private D/S mapper performs actual reference output.
    return SurfaceLitAttributes_make(qcm_69ec_diffuse(c),c.v[14],c.v[16],n,true,c.v[17],float3(c.v[5], c.v[6], c.v[7]),c.v[15],((float3)(0.0)),1.0,
        ((float3)(0.0)),((float3)(0.0)),((float3)(0.0)),((float4)(0.0)),float4(qcm_69ec_f0(c), 1.0),
        SurfaceLitSide_make(qcm_69ec_latent(c),c.v[18],c.v[19],c.v[20],c.v[21],true));
}
float3 sixec_fresnel(float3 f0, float cosine) {
    precise float x = 1.0-qcm_69ec_sat(cosine);precise float x2 = x*x;precise float x5 = x2*x2*x;return f0+(((float3)(1.0))-f0)*x5;
}
float3 sixec_lut_reference(qcm_69ec_local c, float cosine, float rough) {
    // OwnAnalyticEnergyLUTAndBRDF: explicit replacement of range27/T27@s3 native table and services.
    // Authored finite NoV/F0 energy leaf; no claim of Native LUT values.
    // Original NoScreen CB273=(0,1) cancels MFP before lighting, so MFP cannot re-enter energy.
    // Filtered roughness stays in the angular/GGX/specular paths; raw local carriers are preserved.
    precise float3 f = sixec_fresnel(qcm_69ec_f0(c),cosine);
    return max(((float3)(1.0))-f,((float3)(0.0)));
}
qcm_69ec_buckets sixec_response(qcm_69ec_local c, float3 n, float3 v, float3 l, float rough, float3 radiance) {
    precise float signed_nl = dot(n,l);precise float nl = qcm_69ec_sat(signed_nl);precise float back = qcm_69ec_sat(-signed_nl);precise float nv = max(abs(dot(n,v)),0.000001);
    precise float3 sum = v+l;precise float3 h = n;if (dot(sum,sum)>0.0) {h=normalize(sum);}precise float nh = max(dot(n,h),0.0);precise float vh = qcm_69ec_sat(dot(v,h));
    precise float3 f = sixec_fresnel(qcm_69ec_f0(c),vh);precise float alpha = max(rough*rough,0.000001);precise float a2 = alpha*alpha;
    precise float den = nh*nh*(a2-1.0)+1.0;precise float distribution = a2/max(3.1415927410125732*den*den,0.00000001);
    precise float k = (rough+1.0)*(rough+1.0)*0.125;precise float geometry = (nv/(nv*(1.0-k)+k))*(nl/max(nl*(1.0-k)+k,0.00000001));
    precise float3 energy = sixec_lut_reference(c,qcm_69ec_sat(dot(n,v)),rough);
    // Own execution presence/Side/latent carriers stay distinct. Actual Side-scale gate17 is clear;
    // an incoming back term always multiplies original local scale and incoming radiance, never emission.
    precise float presence = qcm_69ec_sat(c.v[20]);precise float back_reference_gate = presence;
    precise float angular = 1.0+presence*(1.0-nl)*(1.0-nv)*rough;
    precise float3 back_factor = qcm_69ec_latent(c)*(c.v[19]*back_reference_gate*back);
    precise float3 d = (energy*(nl*angular*c.v[17]/3.1415927410125732)+back_factor)*radiance;
    precise float3 spec = distribution*geometry*f*(nl/max(4.0*nv*nl,0.00000001))*radiance;
    return qcm_69ec_buckets_make(d,spec);
}
qcm_69ec_buckets sixec_capped(qcm_69ec_local c, qcm_69ec_buckets b) {
    // Own PS17126..37 /18115..23: separate light buckets cap BEFORE O and accumulation.
    return qcm_69ec_buckets_make(min(b.diffuse,((float3)(32255.0)))*c.v[15],min(b.specular,((float3)(32255.0)))*c.v[15]);
}
qcm_69ec_buckets sixec_area(Surface s, qcm_69ec_local c, float3 n, float rough, LightGpu light) {
    // FourRayAreaReference replaces external integrated emitter/visibility tables; every ray has its own NL.
    qcm_69ec_buckets sum = qcm_69ec_buckets_make(((float3)(0.0)),((float3)(0.0)));
    for(uint i = 0u;i<4u;i++){
        precise float x = select((i&1u)!=0u, 0.5, -0.5);precise float y = select((i&2u)!=0u, 0.5, -0.5);
        precise float3 delta = light.source.xyz+light.axis_u.xyz*x+light.axis_v.xyz*y-s.world_position;precise float r2 = dot(delta,delta);
        if (r2>0.0) {qcm_69ec_buckets value = sixec_response(c,n,s.view_dir,delta*rsqrt(r2),rough,light.radiance.rgb*(0.25/max(r2,0.000001)));sum.diffuse+=value.diffuse;sum.specular+=value.specular;}
    }
    return sixec_capped(c,sum);
}
float3 sixec_lighting(Surface s, qcm_69ec_local c, float2 filtered) {
    precise float3 n = sixec_normal(s,c);precise float3 v = s.view_dir;precise float rough = filtered.x;precise float nv = qcm_69ec_sat(dot(n,v));qcm_69ec_buckets result = qcm_69ec_buckets_make(((float3)(0.0)),((float3)(0.0)));
    if (frame.environment.y>0.0) {
        precise float3 energy = sixec_lut_reference(c,nv,rough);precise float3 incoming = sh_irradiance(n);precise float3 behind = sh_irradiance(-n);
        precise float3 front = energy*(c.v[17]*(1.0+c.v[20]*(1.0-nv)*rough))*incoming;
        precise float3 back = qcm_69ec_latent(c)*(c.v[19]*c.v[20])*behind;
        result.diffuse=(front+back)*(c.v[15]*frame.environment.y);
        precise float maxlevel = min(max(frame.environment.z,0.0),float(map_69ec_reference_texture_levels(environment_specular)-1u));
        precise float3 incoming_spec = environment_specular.SampleLevel(environment_sampler, latlong(reflect(-v,n)), rough*maxlevel).rgb;
        result.specular=incoming_spec*sixec_fresnel(qcm_69ec_f0(c),nv)*(c.v[15]*frame.environment.y);
    }
    for(uint i = 0u;i<frame.light_count.x;i++){
        LightGpu light = lights[i];qcm_69ec_buckets value = (qcm_69ec_buckets)0;
        if (light.source.w>0.5) {value=sixec_area(s,c,n,rough,light);}
        else {precise float r2 = dot(light.source.xyz,light.source.xyz);if (r2<=0.0) {continue;}value=sixec_capped(c,sixec_response(c,n,v,light.source.xyz*rsqrt(r2),rough,light.radiance.rgb));}
        result.diffuse+=value.diffuse;result.specular+=value.specular;
    }
    return qcm_69ec_merge(c,result);
}
bool sixec_policy_valid(Surface s) {
    return params.layer_count>=1u&&params.layer_count<=3u&&all(params.reference_services==((uint4)(0u)))&&all(params.reference_frame==((uint4)(0u)))
        &&all(params.reference_visibility==((float4)(1.0)))&&all(params.reference_weather==((float4)(0.0)))&&all(params.reference_sampler==uint4(9u, 11u, 0u, 1u))
        &&all(params.reference_lighting==float4(1.0, 0.03, 0.000001, 1.0))&&all(params.reference_geometry==float4(1.0, -3.0, 0.0, 0.0))
        &&all(params.reference_composition==uint4(1u, 0u, 0u, 0u))&&all(params.reference_clock==((float4)(0.0)))&&s.material_values[0].w==1.0;
}
sixec_fragment_output sixec_fragment(sixec_vertex_output input, bool front : SV_IsFrontFace) {
    Surface s = sixec_surface(input,front);qcm_69ec_local c = sixec_local(s);precise float2 filtered = sixec_filtered(s,c);precise float3 color = sixec_lighting(s,c,filtered);
    if (!sixec_policy_valid(s)||!all(color==color)||any(abs(color)>((float3)(3.402823466e38)))||!sixec_finite(c.eager_gate)) {discard;}
    precise float mode = frame.environment.w;precise float3 output = select(mode>=1.0&&mode<=6.0, engine_debug(s,evaluate_material(s),mode), color);
    return sixec_fragment_output_make(float4(engine_highlight(output), 1.0),0xffffffffu);
}
sixec_fragment_output sixec_wireframe(sixec_vertex_output input, bool front : SV_IsFrontFace) {
    Surface s = sixec_surface(input,front);qcm_69ec_local c = sixec_local(s);precise float2 filtered = sixec_filtered(s,c);precise float3 color = sixec_lighting(s,c,filtered);
    if (!sixec_policy_valid(s)||!all(color==color)||any(abs(color)>((float3)(3.402823466e38)))||!sixec_finite(c.eager_gate)) {discard;}
    return sixec_fragment_output_make(float4(engine_highlight(color), 1.0),0xffffffffu);
}