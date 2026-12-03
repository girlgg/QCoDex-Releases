// requires: qcm_card_geometry
uint qcm_card735e_reference_texture_levels(Texture2D<float4> image) { uint w,h,levels; image.GetDimensions(0u,w,h,levels); return levels; }
uint2 qcm_card735e_reference_texture_dimensions(Texture2D<float4> image,uint mip) { uint w,h,levels; image.GetDimensions(mip,w,h,levels); return uint2(w,h); }
// Complete value records and forward-used function declarations.
struct qcm_Card735eBasis { float3 c0; float3 c1; float3 c2; };
struct qcm_Card735eSelection { float2 tile; qcm_Card735eBasis basis; bool valid; };
struct qcm_Card735eLocal {
    float3 cd; float3 f0; float encoded_s; float gloss;
    float ao; float3 normal; float depth_delta; bool valid;
};
struct qcm_Card735eBuckets { float3 diffuse; float3 specular; };
qcm_Card735eBasis qcm_Card735eBasis_make(float3 c0, float3 c1, float3 c2);
qcm_Card735eSelection qcm_Card735eSelection_make(float2 tile, qcm_Card735eBasis basis, bool valid);
qcm_Card735eLocal qcm_Card735eLocal_make(float3 cd, float3 f0, float encoded_s, float gloss, float ao, float3 normal, float depth_delta, bool valid);
qcm_Card735eBuckets qcm_Card735eBuckets_make(float3 diffuse, float3 specular);
bool qcm_card735e_finite3(float3 v);
bool qcm_card735e_finite4(float4 v);
float3 qcm_card735e_apply(qcm_Card735eBasis b, float3 v);
float3 qcm_card735e_transpose_apply(qcm_Card735eBasis b, float3 v);
qcm_Card735eBasis qcm_card735e_card_basis(float3 bytes_minus128);
float3 qcm_card735e_raw_normal(float2 parts);
float qcm_card735e_round_even(float x);
qcm_Card735eSelection qcm_card735e_select(qcm_Card735eBasis b, float3 eye_minus_centre, float3 c62);
bool qcm_card735e_policies();
float2 qcm_card735e_dimensions();
int qcm_card735e_lod(float2 uv_dx, float2 uv_dy, float2 dims, float scale);
uint qcm_card735e_coverage(float2 uv, float2 tile, float2 uv_dx, float2 uv_dy);
qcm_Card735eLocal qcm_card735e_local(float2 uv, float depth, qcm_Card735eBasis basis, float3 raw_n, bool front);
SurfaceLitAttributes qcm_card735e_attributes(qcm_Card735eLocal local);
qcm_Card735eBuckets qcm_card735e_buckets(Surface s, qcm_Card735eLocal local);
float3 qcm_card735e_composite(qcm_Card735eLocal local, qcm_Card735eBuckets buckets);
// requires: mat_core
// Own735e c2ef/aed0/e69f/735e original cuts. No whole donor stage is aliased.
// Reference pose/camera and lighting services are deliberately authored leaves.

qcm_Card735eBasis qcm_Card735eBasis_make(float3 c0, float3 c1, float3 c2) { qcm_Card735eBasis result_struct = {c0, c1, c2}; return result_struct; }

qcm_Card735eSelection qcm_Card735eSelection_make(float2 tile, qcm_Card735eBasis basis, bool valid) { qcm_Card735eSelection result_struct = {tile, basis, valid}; return result_struct; }

qcm_Card735eLocal qcm_Card735eLocal_make(float3 cd, float3 f0, float encoded_s, float gloss, float ao, float3 normal, float depth_delta, bool valid) { qcm_Card735eLocal result_struct = {cd, f0, encoded_s, gloss, ao, normal, depth_delta, valid}; return result_struct; }

qcm_Card735eBuckets qcm_Card735eBuckets_make(float3 diffuse, float3 specular) { qcm_Card735eBuckets result_struct = {diffuse, specular}; return result_struct; }

bool qcm_card735e_finite3(float3 v) {
    return all(abs(v) <= ((float3)(asfloat(0x7f7fffffu))));
}
bool qcm_card735e_finite4(float4 v) {
    return all(abs(v) <= ((float4)(asfloat(0x7f7fffffu))));
}
float3 qcm_card735e_apply(qcm_Card735eBasis b, float3 v) {
    precise float3 first = v.x * b.c0;
    precise float3 second = mad(((float3)(v.y)), b.c1, first);
    return mad(((float3)(v.z)), b.c2, second);
}
float3 qcm_card735e_transpose_apply(qcm_Card735eBasis b, float3 v) {
    return float3(mad(v.z,b.c0.z,mad(v.y,b.c0.y,v.x*b.c0.x)), mad(v.z,b.c1.z,mad(v.y,b.c1.y,v.x*b.c1.x)), mad(v.z,b.c2.z,mad(v.y,b.c2.y,v.x*b.c2.x)));
}
qcm_Card735eBasis qcm_card735e_card_basis(float3 bytes_minus128) {
    // Own colourVS L509..549: raw +5c card quaternion, no normalization.
    precise float3 q = bytes_minus128 * asfloat(0x3c010204u);
    precise float w = sqrt(max(1.0-dot(q,q),0.0));
    precise float dy = q.y*2.0; precise float yy = q.y*dy; precise float dz = q.z*2.0; precise float zz = q.z*dz;
    precise float dx = q.x*2.0; precise float xy = dx*q.y; precise float zw = dz*w; precise float xz = dx*q.z;
    precise float yw = dy*w; precise float xx = q.x*dx; precise float yz = q.z*dy; precise float xw = dx*w;
    return qcm_Card735eBasis_make(float3((1.0-yy)-zz, xy+zw, xz-yw),
        float3(xy-zw, (1.0-xx)-zz, yz+xw),
        float3(xz+yw, yz-xw, (1.0-xx)-yy));
}
float3 qcm_card735e_raw_normal(float2 parts) {
    // Own rawQT +48 decode L405..469; first column %237/%245/%252.
    uint packed = uint(parts.x) | (uint(parts.y)<<16u);
    precise float a = float(packed&1023u)*asfloat(0x3ab53240u)+asfloat(0xbf3504f3u);
    precise float b = float((packed>>10u)&1023u)*asfloat(0x3ab53240u)+asfloat(0xbf3504f3u);
    precise float c = float((packed>>20u)&511u)*asfloat(0x3b355fa3u)+asfloat(0xbf3504f3u);
    precise float d = sqrt(1.0-saturate(dot(float3(a, b, c),float3(a, b, c))));
    precise float4 q = float4(a, b, c, d);
    switch (packed>>30u) {
        case 0u: {q=float4(d, a, b, c); break; }
        case 1u: {q=float4(a, d, b, c); break; }
        case 2u: {q=float4(a, b, d, c); break; }
        default: { break; }
    }
    precise float twice_y = 2.0*q.y;
    precise float yy = twice_y*q.y;
    precise float m00 = (1.0-yy)-(q.z*q.z)*2.0;
    precise float m10 = ((q.w*q.z)+(q.y*q.x))*2.0;
    precise float m20 = (q.z*(q.x*2.0))-(q.w*twice_y);
    return float3(m00, m10, m20);
}
float qcm_card735e_round_even(float x) {
    precise float low = floor(x);precise float fraction = x-low;
    if (fraction<0.5) {return low;}
    if (fraction>0.5) {return low+1.0;}
    return low+float(uint(low)&1u);
}
qcm_Card735eSelection qcm_card735e_select(qcm_Card735eBasis b, float3 eye_minus_centre, float3 c62) {
    // Own mainVS L678..795: transpose SCALED B, not normalized0940 C.
    precise float3 raw = qcm_card735e_transpose_apply(b,eye_minus_centre)-c62;
    precise float3 clamped = float3(raw.xy, max(raw.z,asfloat(0x358637bdu)));
    precise float length_squared = dot(clamped,clamped);
    qcm_Card735eBasis zero_basis = qcm_Card735eBasis_make(((float3)(0.0)),((float3)(0.0)),((float3)(0.0)));
    if (!qcm_card735e_finite3(clamped) || !(length_squared>0.0)) {
        return qcm_Card735eSelection_make(((float2)(0.0)),zero_basis,false);
    }
    precise float3 direction = clamped*rsqrt(length_squared);
    precise float2 xy = direction.xy*asfloat(0x3f7ff972u);
    precise float radius = sqrt(xy.x*xy.x+xy.y*xy.y);
    if (!(radius>0.0) || !(radius<=1.0)) {
        // Native pole has a divide-zero; no invented identity/tile fallback.
        return qcm_Card735eSelection_make(((float2)(0.0)),zero_basis,false);
    }
    precise float disk_radius = sqrt(1.0-sqrt(1.0-radius*radius));
    precise float ratio = disk_radius/radius;
    precise float2 disk = xy*ratio;
    precise float radius_again = radius*ratio;
    precise float2 square = disk*(radius_again/max(abs(disk.x),abs(disk.y)));
    precise float span = asfloat(params.c61.w)-1.0;
    precise float2 tile = float2(qcm_card735e_round_even((square.x*0.5+0.5)*span), qcm_card735e_round_even((square.y*0.5+0.5)*span));
    if (!qcm_card735e_finite3(float3(tile, 0.0)) || any(tile<((float2)(0.0))) || any(tile>((float2)(span)))) {
        return qcm_Card735eSelection_make(tile,zero_basis,false);
    }
    if (qcm_card_grid_center(tile, asfloat(params.c61.w))) {
        return qcm_Card735eSelection_make(tile,qcm_Card735eBasis_make(float3(1.0, 0.0, 0.0),float3(0.0, 1.0, 0.0),float3(0.0, 0.0, 1.0)),true);
    }
    precise float2 q = (tile*2.0)/span-((float2)(1.0));
    precise float maximum = max(abs(q.x),abs(q.y));
    precise float q_length = sqrt(q.x*q.x+q.y*q.y);
    if (!(q_length>0.0)) {return qcm_Card735eSelection_make(tile,zero_basis,false);}
    precise float qratio = maximum/q_length;
    precise float2 zxy = (q*qratio)*sqrt(2.0-maximum*maximum);
    precise float3 z = float3(zxy, 1.0-maximum*maximum);
    precise float3 xraw = float3(z.z*0.0-z.y, z.x-z.z*0.0, z.y*0.0-z.x*0.0);
    precise float3 x = xraw*rsqrt(dot(xraw,xraw));
    precise float3 y = float3(z.y*x.z-z.z*x.y, z.z*x.x-z.x*x.z, z.x*x.y-z.y*x.x);
    return qcm_Card735eSelection_make(tile,qcm_Card735eBasis_make(x,y,z),
        qcm_card735e_finite3(x)&&qcm_card735e_finite3(y)&&qcm_card735e_finite3(z));
}
bool qcm_card735e_policies() {
    return params.layer_count==1u && params.reference_pose_policy==1u
        && params.reference_frame_policy==1u && params.reference_weather_policy==1u
        && params.reference_glint_policy==1u && params.reference_lighting_policy==1u
        && params.reference_coverage_policy==1u && params.reference_sampler_policy==1u
        && params.reference_composition_policy==1u && params.reference_feedback_policy==1u
        && params.reference_mono_policy==1u && (mat_finite4(((float4)(params.reference_ao_strength))) && params.reference_ao_strength >= 0.0)
        && mat_finite4(params.reference_footprint);
}
float2 qcm_card735e_dimensions() {
    // Selected resident mip0 extent, padding removed. Host requires native0,
    // not a 64px preview. Original unexported mip residency stays unknown.
    return ((float2)(qcm_card735e_reference_texture_dimensions(card_t45_texture, 0)))*engine_texture_metrics.values[1].xy;
}
int qcm_card735e_lod(float2 uv_dx, float2 uv_dy, float2 dims, float scale) {
    // Own main L526..572 / pre L211..261: exact signed bit quotient fit.
    precise float u0 = (dims.x*params.reference_footprint.x)*scale;
    precise float v0 = (dims.y*params.reference_footprint.x)*scale;
    precise float ax = u0*uv_dx.x;precise float ay = u0*uv_dy.x;precise float bx = v0*uv_dx.y;precise float by = v0*uv_dy.y;
    precise float a = by*by+bx*bx;precise float b = by*ay+bx*ax;precise float c = ay*ay+ax*ax;
    precise float determinant = a*c-b*b;
    uint bits = 0x00800000u-asuint(a+c)+asuint(determinant);
    return asint(bits)>>24u;
}
uint qcm_card735e_coverage(float2 uv, float2 tile, float2 uv_dx, float2 uv_dy) {
    // Own pre e69f L211..399. Original four packed sample positions unknown;
    // authored engine4 pattern preserves four samples/bounds/threshold, not
    // a claim of native CB2[15].w. Main sampleUV is never reused here.
    precise float2 dims = qcm_card735e_dimensions();
    int mip = qcm_card735e_lod(uv_dx,uv_dy,dims,params.reference_footprint.y);
    uint margin_base = (asuint(mip)<<23u)+0x7f000000u;
    precise float2 margin = float2(asfloat(margin_base-asuint(dims.x)), asfloat(margin_base-asuint(dims.y)));
    precise float2 centre = (tile+((float2)(0.5)))*(1.0/asfloat(params.c61.w));
    precise float2 extent = ((float2)((1.0/asfloat(params.c61.w))*0.5))-margin;
    if (!qcm_card735e_finite4(float4(margin, extent))) {return 0u;}
    uint mask = 0u;
    for(uint i = 0u;i<4u;i+=1u){
        precise float2 offset = engine_sample_offset(4u,i);
        precise float2 first = uv+(params.reference_footprint.y*offset.x)*uv_dx;
        precise float2 shifted = first+(params.reference_footprint.y*offset.y)*uv_dy;
        // Native0-only exported chain: original computed mip is retained in
        // margin; the physical sample level0 is an explicit sampling cap.
        precise float4 sample_value = sample_card_t45_level(shifted,0.0);
        precise float alpha = select(any(abs(shifted-centre)>extent), 0.0, sample_value.a);
        if (!qcm_card735e_finite4(sample_value)) {return 0u;}
        if (alpha>=asfloat(0x3f008081u)) {mask|=1u<<i;}
    }
    uint count = max(frame.light_count.z,1u);
    if (count==4u) {return mask;}
    if (count==1u) {return select(mask!=0u, 0xffffffffu, 0u);}
    return 0u;
}
qcm_Card735eLocal qcm_card735e_local(float2 uv, float depth, qcm_Card735eBasis basis, float3 raw_n, bool front) {
    // Main735e L608..884. SampleLevel mip0 cap explicitly authored; caller
    // separately retains original derivative bitLOD. All six real inputs live.
    precise float4 color = sample_card_t44_level(uv,0.0);
    precise float4 encoded_normal = sample_card_t45_level(uv,0.0);
    precise float ao_input = sample_card_t46_level(uv,0.0).a;
    precise float encoded_s = sample_card_t47_level(uv,0.0).r;
    precise float encoded_depth = sample_card_t48_level(uv,0.0).r;
    precise float metal = saturate(encoded_s-asfloat(0x3dcccccdu))*asfloat(0x3f8e38e4u);
    precise float3 cd = saturate(saturate(1.0-metal)*color.rgb);
    precise float3 f0 = saturate(metal*color.rgb+((float3)(min(encoded_s,asfloat(0x3dcccccdu)))));
    precise float3 shading = qcm_card735e_apply(basis,encoded_normal.rgb*2.0-((float3)(1.0)));
    precise float3 face_n = select(front, raw_n, -raw_n);
    precise float3 reflected = shading-(dot(face_n,shading)*2.0)*face_n;
    precise float3 normal = select(front, shading, reflected);
    precise float ao = ao_input;
    if (((params.c64.w>>8u)&255u)!=0u) {ao=1.0+params.reference_ao_strength*(ao_input-1.0);}
    precise float delta = asfloat(params.c61.z)*((depth+1.0)-encoded_depth*2.0);
    // NoWeather CFG1918 phi1929=%381: raw T44.A, not eagerfit1425.
    bool valid = qcm_card735e_finite4(color)&&qcm_card735e_finite4(encoded_normal)
        && qcm_card735e_finite3(normal)&&dot(normal,normal)>0.0
        && qcm_card735e_finite4(float4(ao, encoded_s, encoded_depth, delta));
    return qcm_Card735eLocal_make(cd,f0,encoded_s,color.a,ao,normal,delta,valid);
}
SurfaceLitAttributes qcm_card735e_attributes(qcm_Card735eLocal local) {
    // Existing ABI used only for debug/numerical inspection. No invented
    // ready/back/MFP/Side/E channels. Actual shade uses private split buckets.
    return SurfaceLitAttributes_make(local.cd,local.encoded_s,local.gloss,normalize(local.normal),true,local.ao,
        ((float3)(0.0)),1.0,((float3)(0.0)),1.0,((float3)(0.0)),((float3)(0.0)),
        ((float3)(0.0)),((float4)(0.0)),float4(local.f0, 1.0),surface_lit_side_defaults());
}
qcm_Card735eBuckets qcm_card735e_buckets(Surface s, qcm_Card735eLocal local) {
    // Finite preview direct/GGX/SH/rectangle-centroid services replace own
    // cached native SH/probe/LUT/visibility/cluster/area inputs. No wholepost
    // equivalence. D/S stay separate through the original late cap operation.
    precise float3 n = normalize(local.normal);precise float3 v = s.view_dir;
    precise float rough = max(1.0-local.gloss,IW_LIT_ROUGHNESS_FLOOR);
    precise float3 diffuse = ((float3)(0.0));precise float3 specular = ((float3)(0.0));
    for(uint i = 0u;i<frame.light_count.x;i+=1u){
        LightGpu light = lights[i];precise float3 l = normalize(light.source.xyz);precise float attenuation = 1.0;
        if (light.source.w>0.5) {
            precise float3 delta = light.source.xyz-s.world_position;
            precise float squared = max(dot(delta,delta),0.0001);l=delta*rsqrt(squared);
            attenuation=max(length(cross(light.axis_u.xyz,light.axis_v.xyz)),0.0001)/squared;
        }
        precise float3 h = v+l;precise float3 fresnel = local.f0;
        if (dot(h,h)>0.0) {fresnel=local.f0+(((float3)(1.0))-local.f0)*pow(1.0-max(dot(v,normalize(h)),0.0),5.0);}
        precise float3 radiance = light.radiance.xyz*attenuation;
        diffuse+=((((float3)(1.0))-fresnel)/PI)*max(dot(n,l),0.0)*radiance;
        specular+=surface_lit_brdf(n,v,l,((float3)(0.0)),rough,local.f0)*radiance;
    }
    if (frame.environment.y>0.0) {
        precise float3 reflection = reflect(-v,n);
        precise float levels = float(qcm_card735e_reference_texture_levels(environment_specular));
        precise float3 environment = environment_specular.SampleLevel(environment_sampler, latlong(reflection), rough*max(levels-1.0,0.0)).rgb;
        diffuse+=sh_irradiance(n)*local.ao*frame.environment.y;
        specular+=environment*local.f0*frame.environment.y;
    }
    return qcm_Card735eBuckets_make(diffuse,specular);
}
float3 qcm_card735e_composite(qcm_Card735eLocal local, qcm_Card735eBuckets buckets) {
    // Own main735e L7556..7618: RT0 cap(sqrtCd*D)*sqrtCd+cap(S).
    // Original RT1 allocation/alpha0/CB24 mono/UAV effects remain unmodeled.
    precise float3 root_cd = sqrt(local.cd);
    precise float3 scaled = buckets.diffuse*root_cd;
    precise float3 capped = min(scaled,((float3)(32255.0)));
    precise float3 diffuse = capped*root_cd;
    precise float3 specular = min(buckets.specular,((float3)(32255.0)));
    return diffuse+specular;
}