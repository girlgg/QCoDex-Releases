// requires: qcm_card_geometry
uint qcm_carddec411_reference_texture_levels(Texture2D<float4> image) { uint w,h,levels; image.GetDimensions(0u,w,h,levels); return levels; }
uint2 qcm_carddec411_reference_texture_dimensions(Texture2D<float4> image,uint mip) { uint w,h,levels; image.GetDimensions(mip,w,h,levels); return uint2(w,h); }
// Complete value records and forward-used function declarations.
struct qcm_CardDec411Basis { float3 c0; float3 c1; float3 c2; };
struct qcm_CardDec411Selection { float2 tile; qcm_CardDec411Basis basis; bool valid; };
struct qcm_CardDec411Buckets { float3 diffuse; float3 specular; };
struct qcm_CardDec411Local {
    float3 cd; float3 f0; float encoded_s; float gloss;
    float3 back_rgb; float3 normal; float depth_delta;
    float opacity; float weather_presence; bool valid;
};
qcm_CardDec411Basis qcm_CardDec411Basis_make(float3 c0, float3 c1, float3 c2);
qcm_CardDec411Selection qcm_CardDec411Selection_make(float2 tile, qcm_CardDec411Basis basis, bool valid);
qcm_CardDec411Buckets qcm_CardDec411Buckets_make(float3 diffuse, float3 specular);
bool qcm_carddec411_finite3(float3 v);
bool qcm_carddec411_finite4(float4 v);
float3 qcm_carddec411_apply(qcm_CardDec411Basis b, float3 v);
float3 qcm_carddec411_transpose_apply(qcm_CardDec411Basis b, float3 v);
qcm_CardDec411Basis qcm_carddec411_card_basis(float3 bytes_minus128);
float3 qcm_carddec411_raw_normal(float2 parts);
float qcm_carddec411_round_even(float x);
qcm_CardDec411Selection qcm_carddec411_select(qcm_CardDec411Basis b, float3 eye_minus_centre, float3 c62);
qcm_CardDec411Local qcm_CardDec411Local_make(float3 cd, float3 f0, float encoded_s, float gloss, float3 back_rgb, float3 normal, float depth_delta, float opacity, float weather_presence, bool valid);
bool qcm_carddec411_policies();
float2 qcm_carddec411_dimensions();
int qcm_carddec411_lod(float2 uv_dx, float2 uv_dy, float2 dims, float scale);
uint qcm_carddec411_coverage(float2 uv, float2 tile, float2 uv_dx, float2 uv_dy);
float4 qcm_carddec411_primary_q(float2 parts);
float3 qcm_carddec411_pre_normal(float2 parts);
uint qcm_carddec411_oct_pack(float3 n);
qcm_CardDec411Local qcm_carddec411_local(float2 uv, float depth, qcm_CardDec411Basis basis, float3 raw_n, bool front);
SurfaceLitAttributes qcm_carddec411_attributes(qcm_CardDec411Local local);
float qcm_carddec411_pow5_fit(float x);
float qcm_carddec411_sqrt_fit(float x);
float qcm_carddec411_inverse_fit(float x);
float qcm_carddec411_environment_angular(float nv, float gloss, float presence);
float qcm_carddec411_direct_angular(float3 n, float3 v, float3 l, float3 h, float gloss, float presence);
float3 qcm_carddec411_energy(qcm_CardDec411Local local, float cosine, float gloss);
float qcm_carddec411_energy_loss(float3 energy);
float3 qcm_carddec411_specular(qcm_CardDec411Local local, float3 n, float3 v, float3 l, float3 h, float gloss, float front_factor);
qcm_CardDec411Buckets qcm_carddec411_response(qcm_CardDec411Local local, float3 n, float3 v, float3 l, float gloss);
qcm_CardDec411Buckets qcm_carddec411_direct(qcm_CardDec411Local local, float3 n, float3 v, float3 l, float3 radiance);
qcm_CardDec411Buckets qcm_carddec411_area(qcm_CardDec411Local local, float3 n, float3 v, float3 position, LightGpu light);
qcm_CardDec411Buckets qcm_carddec411_buckets(Surface s, qcm_CardDec411Local local);
float3 qcm_carddec411_composite(qcm_CardDec411Local local, qcm_CardDec411Buckets buckets);
// requires: mat_core
// Own DEC411 local/pre/CARD cuts and named finite external service leaves.

qcm_CardDec411Basis qcm_CardDec411Basis_make(float3 c0, float3 c1, float3 c2) { qcm_CardDec411Basis result_struct = {c0, c1, c2}; return result_struct; }

qcm_CardDec411Selection qcm_CardDec411Selection_make(float2 tile, qcm_CardDec411Basis basis, bool valid) { qcm_CardDec411Selection result_struct = {tile, basis, valid}; return result_struct; }


qcm_CardDec411Buckets qcm_CardDec411Buckets_make(float3 diffuse, float3 specular) { qcm_CardDec411Buckets result_struct = {diffuse, specular}; return result_struct; }

bool qcm_carddec411_finite3(float3 v) {
    return all(abs(v) <= ((float3)(asfloat(0x7f7fffffu))));
}
bool qcm_carddec411_finite4(float4 v) {
    return all(abs(v) <= ((float4)(asfloat(0x7f7fffffu))));
}
float3 qcm_carddec411_apply(qcm_CardDec411Basis b, float3 v) {
    precise float3 first = v.x * b.c0;
    precise float3 second = mad(((float3)(v.y)), b.c1, first);
    return mad(((float3)(v.z)), b.c2, second);
}
float3 qcm_carddec411_transpose_apply(qcm_CardDec411Basis b, float3 v) {
    return float3(mad(v.z,b.c0.z,mad(v.y,b.c0.y,v.x*b.c0.x)), mad(v.z,b.c1.z,mad(v.y,b.c1.y,v.x*b.c1.x)), mad(v.z,b.c2.z,mad(v.y,b.c2.y,v.x*b.c2.x)));
}
qcm_CardDec411Basis qcm_carddec411_card_basis(float3 bytes_minus128) {
    // Own colourVS L509..549: raw +5c card quaternion, no normalization.
    precise float3 q = bytes_minus128 * asfloat(0x3c010204u);
    precise float w = sqrt(max(1.0-dot(q,q),0.0));
    precise float dy = q.y*2.0; precise float yy = q.y*dy; precise float dz = q.z*2.0; precise float zz = q.z*dz;
    precise float dx = q.x*2.0; precise float xy = dx*q.y; precise float zw = dz*w; precise float xz = dx*q.z;
    precise float yw = dy*w; precise float xx = q.x*dx; precise float yz = q.z*dy; precise float xw = dx*w;
    return qcm_CardDec411Basis_make(float3((1.0-yy)-zz, xy+zw, xz-yw),
        float3(xy-zw, (1.0-xx)-zz, yz+xw),
        float3(xz+yw, yz-xw, (1.0-xx)-yy));
}
float3 qcm_carddec411_raw_normal(float2 parts) {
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
float qcm_carddec411_round_even(float x) {
    precise float low = floor(x);precise float fraction = x-low;
    if (fraction<0.5) {return low;}
    if (fraction>0.5) {return low+1.0;}
    return low+float(uint(low)&1u);
}
qcm_CardDec411Selection qcm_carddec411_select(qcm_CardDec411Basis b, float3 eye_minus_centre, float3 c62) {
    // Own mainVS L678..795: transpose SCALED B, not normalized0940 C.
    precise float3 raw = qcm_carddec411_transpose_apply(b,eye_minus_centre)-c62;
    precise float3 clamped = float3(raw.xy, max(raw.z,asfloat(0x358637bdu)));
    precise float length_squared = dot(clamped,clamped);
    qcm_CardDec411Basis zero_basis = qcm_CardDec411Basis_make(((float3)(0.0)),((float3)(0.0)),((float3)(0.0)));
    if (!qcm_carddec411_finite3(clamped) || !(length_squared>0.0)) {
        return qcm_CardDec411Selection_make(((float2)(0.0)),zero_basis,false);
    }
    precise float3 direction = clamped*rsqrt(length_squared);
    precise float2 xy = direction.xy*asfloat(0x3f7ff972u);
    precise float radius = sqrt(xy.x*xy.x+xy.y*xy.y);
    if (!(radius>0.0) || !(radius<=1.0)) {
        // Native pole has a divide-zero; no invented identity/tile fallback.
        return qcm_CardDec411Selection_make(((float2)(0.0)),zero_basis,false);
    }
    precise float disk_radius = sqrt(1.0-sqrt(1.0-radius*radius));
    precise float ratio = disk_radius/radius;
    precise float2 disk = xy*ratio;
    precise float radius_again = radius*ratio;
    precise float2 square = disk*(radius_again/max(abs(disk.x),abs(disk.y)));
    precise float span = asfloat(params.c61.w)-1.0;
    precise float2 tile = float2(qcm_carddec411_round_even((square.x*0.5+0.5)*span), qcm_carddec411_round_even((square.y*0.5+0.5)*span));
    if (!qcm_carddec411_finite3(float3(tile, 0.0)) || any(tile<((float2)(0.0))) || any(tile>((float2)(span)))) {
        return qcm_CardDec411Selection_make(tile,zero_basis,false);
    }
    if (qcm_card_grid_center(tile, asfloat(params.c61.w))) {
        return qcm_CardDec411Selection_make(tile,qcm_CardDec411Basis_make(float3(1.0, 0.0, 0.0),float3(0.0, 1.0, 0.0),float3(0.0, 0.0, 1.0)),true);
    }
    precise float2 q = (tile*2.0)/span-((float2)(1.0));
    precise float maximum = max(abs(q.x),abs(q.y));
    precise float q_length = sqrt(q.x*q.x+q.y*q.y);
    if (!(q_length>0.0)) {return qcm_CardDec411Selection_make(tile,zero_basis,false);}
    precise float qratio = maximum/q_length;
    precise float2 zxy = (q*qratio)*sqrt(2.0-maximum*maximum);
    precise float3 z = float3(zxy, 1.0-maximum*maximum);
    precise float3 xraw = float3(z.z*0.0-z.y, z.x-z.z*0.0, z.y*0.0-z.x*0.0);
    precise float3 x = xraw*rsqrt(dot(xraw,xraw));
    precise float3 y = float3(z.y*x.z-z.z*x.y, z.z*x.x-z.x*x.z, z.x*x.y-z.y*x.x);
    return qcm_CardDec411Selection_make(tile,qcm_CardDec411Basis_make(x,y,z),
        qcm_carddec411_finite3(x)&&qcm_carddec411_finite3(y)&&qcm_carddec411_finite3(z));
}


qcm_CardDec411Local qcm_CardDec411Local_make(float3 cd, float3 f0, float encoded_s, float gloss, float3 back_rgb, float3 normal, float depth_delta, float opacity, float weather_presence, bool valid) { qcm_CardDec411Local result_struct = {cd, f0, encoded_s, gloss, back_rgb, normal, depth_delta, opacity, weather_presence, valid}; return result_struct; }
bool qcm_carddec411_policies() {
    return params.layer_count==1u && params.reference_pose_policy==1u
        && params.reference_frame_policy==1u && params.reference_weather_policy==1u
        && params.reference_lighting_policy==1u && params.reference_coverage_policy==1u
        && params.reference_sampler_policy==1u && params.reference_composition_policy==1u
        && params.reference_profile_policy==1u && params.reference_feedback_policy==1u
        && params.reference_area_policy==1u && params.reference_glint_policy==1u
        && (mat_finite4(((float4)(params.reference_light_gloss))) && params.reference_light_gloss >= 0.0)
        && mat_finite4(params.reference_footprint);
}
float2 qcm_carddec411_dimensions() {
    // Selected resident mip0 extent, padding removed. Host requires native0,
    // not a 64px preview. Original unexported mip residency stays unknown.
    return ((float2)(qcm_carddec411_reference_texture_dimensions(card_t45_texture, 0)))*engine_texture_metrics.values[1].xy;
}
int qcm_carddec411_lod(float2 uv_dx, float2 uv_dy, float2 dims, float scale) {
    // Own main L526..572 / pre L211..261: exact signed bit quotient fit.
    precise float u0 = (dims.x*params.reference_footprint.x)*scale;
    precise float v0 = (dims.y*params.reference_footprint.x)*scale;
    precise float ax = u0*uv_dx.x;precise float ay = u0*uv_dy.x;precise float bx = v0*uv_dx.y;precise float by = v0*uv_dy.y;
    precise float a = by*by+bx*bx;precise float b = by*ay+bx*ax;precise float c = ay*ay+ax*ax;
    precise float determinant = a*c-b*b;
    uint bits = 0x00800000u-asuint(a+c)+asuint(determinant);
    return asint(bits)>>24u;
}
uint qcm_carddec411_coverage(float2 uv, float2 tile, float2 uv_dx, float2 uv_dy) {
    // Own pre e69f L211..399. Original four packed sample positions unknown;
    // authored engine4 pattern preserves four samples/bounds/threshold, not
    // a claim of native CB2[15].w. Main sampleUV is never reused here.
    precise float2 dims = qcm_carddec411_dimensions();
    int mip = qcm_carddec411_lod(uv_dx,uv_dy,dims,params.reference_footprint.y);
    uint margin_base = (asuint(mip)<<23u)+0x7f000000u;
    precise float2 margin = float2(asfloat(margin_base-asuint(dims.x)), asfloat(margin_base-asuint(dims.y)));
    precise float2 centre = (tile+((float2)(0.5)))*(1.0/asfloat(params.c61.w));
    precise float2 extent = ((float2)((1.0/asfloat(params.c61.w))*0.5))-margin;
    if (!qcm_carddec411_finite4(float4(margin, extent))) {return 0u;}
    uint mask = 0u;
    for(uint i = 0u;i<4u;i+=1u){
        precise float2 offset = engine_sample_offset(4u,i);
        precise float2 first = uv+(params.reference_footprint.y*offset.x)*uv_dx;
        precise float2 shifted = first+(params.reference_footprint.y*offset.y)*uv_dy;
        // Native0-only exported chain: original computed mip is retained in
        // margin; the physical sample level0 is an explicit sampling cap.
        precise float4 sample_value = sample_card_t45_level(shifted,0.0);
        precise float alpha = select(any(abs(shifted-centre)>extent), 0.0, sample_value.a);
        if (!qcm_carddec411_finite4(sample_value)) {return 0u;}
        if (alpha>=asfloat(0x3f008081u)) {mask|=1u<<i;}
    }
    uint count = max(frame.light_count.z,1u);
    if (count==4u) {return mask;}
    if (count==1u) {return select(mask!=0u, 0xffffffffu, 0u);}
    return 0u;
}

float4 qcm_carddec411_primary_q(float2 parts) {
    uint packed = uint(parts.x)|(uint(parts.y)<<16u);
    precise float a = float(packed&1023u)*asfloat(0x3ab53240u)+asfloat(0xbf3504f3u);
    precise float b = float((packed>>10u)&1023u)*asfloat(0x3ab53240u)+asfloat(0xbf3504f3u);
    precise float c = float((packed>>20u)&511u)*asfloat(0x3b355fa3u)+asfloat(0xbf3504f3u);
    precise float d = sqrt(1.0-saturate(dot(float3(a, b, c),float3(a, b, c))));
    switch (packed>>30u) {
        case 0u: {return float4(d, a, b, c);}
        case 1u: {return float4(a, d, b, c);}
        case 2u: {return float4(a, b, d, c);}
        default: {return float4(a, b, c, d);}
    }
}
float3 qcm_carddec411_pre_normal(float2 parts) {
    // Own preVS %238/%243/%247: THIRD column, unlike colour first column.
    precise float4 q = qcm_carddec411_primary_q(parts); precise float twice_x = q.x*2.0; precise float twice_y = q.y*2.0;
    return float3((q.z*twice_x)+(q.w*twice_y), (twice_y*q.z)-(q.w*twice_x), (1.0-twice_x*q.x)-twice_y*q.y);
}
uint qcm_carddec411_oct_pack(float3 n) {
    // Own prePS %214..246 normal oct packing is kept separate from coverage.
    // Portable composition does not emit the original integer normal RT.
    precise float2 p = n.xy/(abs(n.x)+abs(n.y)+abs(n.z));
    precise float2 sign_xy = select(p>=((float2)(0.0)), ((float2)(1.0)), ((float2)(-1.0)));
    precise float2 folded = select(n.z<0.0, (((float2)(1.0))-abs(p.yx))*sign_xy, p);
    uint2 encoded = uint2(uint(qcm_carddec411_round_even(folded.x*127.5+127.5)), uint(qcm_carddec411_round_even(folded.y*127.5+127.5)));
    return encoded.x|(encoded.y<<8u);
}
qcm_CardDec411Local qcm_carddec411_local(float2 uv, float depth, qcm_CardDec411Basis basis, float3 raw_n, bool front) {
    // Own PS %321/%377/%406/%435/%461. Resident0 sampling cap is named.
    precise float4 color = sample_card_t44_level(uv,0.0);precise float4 encoded_normal = sample_card_t45_level(uv,0.0);
    precise float4 back = sample_card_t46_level(uv,0.0);precise float encoded_s = sample_card_t47_level(uv,0.0).r;
    precise float encoded_depth = sample_card_t48_level(uv,0.0).r;
    precise float metal = saturate(encoded_s-asfloat(0x3dcccccdu))*asfloat(0x3f8e38e4u);
    precise float3 cd = saturate(saturate(1.0-metal)*color.rgb);
    precise float3 f0 = saturate(metal*color.rgb+((float3)(min(encoded_s,asfloat(0x3dcccccdu)))));
    precise float3 shading = qcm_carddec411_apply(basis,encoded_normal.rgb*2.0-((float3)(1.0)));
    precise float3 face_n = select(front, raw_n, -raw_n);
    precise float3 reflected = shading-(dot(face_n,shading)*2.0)*face_n;
    precise float3 normal = select(front, shading, reflected);
    precise float delta = asfloat(params.c61.z)*((depth+1.0)-encoded_depth*2.0);
    // NoWeather CB638.x=0 and CB625.w=0 restore own %1932..1946.
    // Gloss T44.A is not the eager weather-only CB637 affine fit; O1 is not AO.
    bool valid = qcm_carddec411_finite4(color)&&qcm_carddec411_finite4(encoded_normal)
        && qcm_carddec411_finite4(back)&&qcm_carddec411_finite3(normal)&&dot(normal,normal)>0.0
        && qcm_carddec411_finite4(float4(encoded_s, encoded_depth, delta, color.a));
    return qcm_CardDec411Local_make(cd,f0,encoded_s,color.a,back.rgb,normal,delta,1.0,0.0,valid);
}
SurfaceLitAttributes qcm_carddec411_attributes(qcm_CardDec411Local local) {
    // Engine inspection ABI only. BackRGB is never emitted as unlit emissive.
    return SurfaceLitAttributes_make(local.cd,local.encoded_s,local.gloss,normalize(local.normal),true,1.0,
        ((float3)(0.0)),local.opacity,((float3)(0.0)),1.0,((float3)(0.0)),((float3)(0.0)),
        ((float3)(0.0)),((float4)(0.0)),float4(local.f0, 1.0),surface_lit_side_defaults());
}
float qcm_carddec411_pow5_fit(float x) {
    if (x<=0.0) {return 0.0;}
    return saturate(asfloat(int(float(asint(x))*5.0-4261169664.0)));
}
float qcm_carddec411_sqrt_fit(float x) {
    return asfloat((asint(x)>>1u)+532487669);
}
float qcm_carddec411_inverse_fit(float x) {
    return asfloat(2129859010-asint(x));
}
float qcm_carddec411_environment_angular(float nv, float gloss, float presence) {
    // Own %5584..5621, in original order; presence0 retains the p0 baseline.
    precise float a = nv*0.5+0.5;precise float rough = 1.0-gloss;precise float r2 = rough*rough;
    precise float root = qcm_carddec411_sqrt_fit(a);
    precise float fit = max(0.550000011920929-rough*0.20000000298023224,1.25-rough*1.600000023841858);
    precise float first = ((min(r2*4.0,1.0)+root)*fit/(root+0.02500000037252903))*a;
    precise float second = (1.0-qcm_carddec411_pow5_fit(1.0-nv))*1.0499999523162842;
    precise float p0 = (second+r2*0.3799999952316284)+(first-second)*rough;
    return (1.0-p0)*presence+p0;
}
float qcm_carddec411_direct_angular(float3 n, float3 v, float3 l, float3 h, float gloss, float presence) {
    // Own %5736..5781, independently evaluated at each incoming light.
    precise float rough = 1.0-gloss;precise float r2 = rough*rough;precise float nh = abs(dot(n,h));precise float vh = dot(v,h);
    precise float fit = max(0.550000011920929-rough*0.20000000298023224,1.25-rough*1.600000023841858);
    precise float first = (vh*vh)*((min(r2*4.0,1.0)+nh)*fit/(nh+0.02500000037252903));
    precise float second = ((1.0-qcm_carddec411_pow5_fit(1.0-dot(n,l)))*1.0499999523162842)
        *(1.0-qcm_carddec411_pow5_fit(0.9999899864196777-abs(dot(n,v))));
    precise float p0 = (second+r2*0.3799999952316284)+(first-second)*rough;
    return (1.0-p0)*presence+p0;
}
float3 qcm_carddec411_energy(qcm_CardDec411Local local, float cosine, float gloss) {
    // AnalyticBAEnergyReference replaces GLOBAL range8/T8 at t31,space2,
    // LLVM handle%35. Own LUT coordinate/F0 dependencies remain live. This
    // analytic B/A is a named service, not a recovered table or material T8.
    precise float2 lookup = float2(cosine, gloss)*0.984375+((float2)(0.0078125));
    precise float tail = pow(1.0-saturate(lookup.x),5.0);
    precise float a = tail*(1.0-0.5*(1.0-saturate(lookup.y)));
    precise float b = (1.0-a)*(0.5+0.5*saturate(lookup.y));
    return b*local.f0+((float3)(a));
}
float qcm_carddec411_energy_loss(float3 energy) {
    return 1.0-max(energy.x,max(energy.y,energy.z));
}
float3 qcm_carddec411_specular(qcm_CardDec411Local local, float3 n, float3 v, float3 l, float3 h, float gloss, float front_factor) {
    // Own %5827..5896/%5930..5938 under NoNativeGlint. Directional reference
    // omits uncaptured native cone-adjusted half-vector writer; local absNV/NL,
    // raw gloss, reciprocal/sqrt fits and RGB Fresnel remain independently live.
    precise float nh = clamp(dot(n,h),-1.0,1.0);precise float nh2 = nh*nh;precise float nl = abs(dot(n,l));precise float nv = saturate(dot(n,v));
    precise float rough = max(1.0-gloss,0.029999999329447746);precise float r2 = rough*rough;precise float r4 = r2*r2;
    precise float den0 = r4*nh2+(1.0-nh2);precise float complement = 1.0-r4;
    precise float left = qcm_carddec411_sqrt_fit((nv*nv)*complement+r4)*nl;
    precise float right = qcm_carddec411_sqrt_fit((nl*nl)*complement+r4)*nv;
    precise float scale = r4/max(((den0*den0)*2.0)*(left+right),asfloat(0x00800000u));
    precise float spread = asfloat(int(float(asint(r4))*asfloat(0x3f3fb98cu)+asfloat(0x4d7f13e2u)));
    // ReferenceDirectionalCone0: original external %5663 is zero only in
    // this named reference service, not cleared from any material raw word.
    precise float reciprocal = qcm_carddec411_inverse_fit(spread+asfloat(0x3ec074ebu)*0.0);
    precise float3 f = local.f0+(((float3)(1.0))-local.f0)*qcm_carddec411_pow5_fit(1.0-abs(dot(v,h)));
    return ((spread*front_factor)*reciprocal)*scale*f;
}
qcm_CardDec411Buckets qcm_carddec411_response(qcm_CardDec411Local local, float3 n, float3 v, float3 l, float gloss) {
    precise float3 sum = v+l;precise float squared = dot(sum,sum);
    precise float3 h = v;if (squared>0.0) {h=sum*rsqrt(squared);}
    precise float signed_nl = dot(n,l);precise float front = saturate(signed_nl);precise float back = saturate(-signed_nl);
    // Own O1 path %5728..5735 retains the reciprocal-fit front multiplier.
    precise float front_factor = saturate((front*front)*qcm_carddec411_inverse_fit(1.0-local.opacity))*front;
    precise float angular = qcm_carddec411_direct_angular(n,v,l,h,gloss,local.weather_presence);
    precise float loss = qcm_carddec411_energy_loss(qcm_carddec411_energy(local,signed_nl,gloss));
    // Direct %5917..5920: loss applies to FRONT, then add back*T46.
    // Environment instead applies loss AFTER combining front/back; do not merge.
    precise float3 diffuse = ((float3)((angular*front_factor)*loss))+local.back_rgb*back;
    return qcm_CardDec411Buckets_make(diffuse,qcm_carddec411_specular(local,n,v,l,h,gloss,front_factor));
}
qcm_CardDec411Buckets qcm_carddec411_direct(qcm_CardDec411Local local, float3 n, float3 v, float3 l, float3 radiance) {
    qcm_CardDec411Buckets response = qcm_carddec411_response(local,n,v,l,params.reference_light_gloss*local.gloss);
    // Own %5927..5947: independent D/S cap BEFORE accumulation; O1 unchanged.
    return qcm_CardDec411Buckets_make(min(response.diffuse*radiance,((float3)(32255.0)))*local.opacity,
        min(response.specular*radiance,((float3)(32255.0)))*local.opacity);
}
qcm_CardDec411Buckets qcm_carddec411_area(qcm_CardDec411Local local, float3 n, float3 v, float3 position, LightGpu light) {
    // OwnFiniteRectangleIntegral: four point incoming services replace native
    // plane/solid-angle/back integrals/cone writer; T46 remains incoming-driven.
    // The own local geometric caps %6524..6536 are kept after integration.
    qcm_CardDec411Buckets response = qcm_CardDec411Buckets_make(((float3)(0.0)),((float3)(0.0)));
    precise float gloss = params.reference_light_gloss*local.gloss;
    for(uint k = 0u;k<4u;k+=1u){
        precise float x = select((k&1u)!=0u, 0.5, -0.5);precise float y = select((k&2u)!=0u, 0.5, -0.5);
        precise float3 delta = light.source.xyz+light.axis_u.xyz*x+light.axis_v.xyz*y-position;
        precise float squared = dot(delta,delta);
        if (squared>0.0) {
            qcm_CardDec411Buckets sample_value = qcm_carddec411_response(local,n,v,delta*rsqrt(squared),gloss);
            precise float weight = 0.25;
            response.diffuse+=sample_value.diffuse*weight;response.specular+=sample_value.specular*weight;
        }
    }
    // LightGpu axis-derived radius is an explicit reference mapping, not native
    // CB/table radius units inferred from a name or source identifier.
    precise float radius = sqrt(max(length(cross(light.axis_u.xyz,light.axis_v.xyz)),0.0));
    precise float3 delta = light.source.xyz-position;precise float distance = length(delta);
    if (!(radius>0.0) || !(distance>0.0)) {return qcm_CardDec411Buckets_make(((float3)(0.0)),((float3)(0.0)));}
    precise float bound = radius/(distance+radius);
    precise float3 direction = delta/distance;precise float3 sum = v+direction;precise float3 h = v;
    if (dot(sum,sum)>0.0) {h=normalize(sum);}
    precise float3 fresnel = local.f0+(((float3)(1.0))-local.f0)*qcm_carddec411_pow5_fit(1.0-abs(dot(v,h)));
    precise float3 d = min(response.diffuse,((float3)(bound)));
    precise float3 sp = min(response.specular,saturate(fresnel)*bound);
    return qcm_CardDec411Buckets_make(min(d*light.radiance.rgb,((float3)(32255.0)))*local.opacity,
        min(sp*light.radiance.rgb,((float3)(32255.0)))*local.opacity);
}
qcm_CardDec411Buckets qcm_carddec411_buckets(Surface s, qcm_CardDec411Local local) {
    // NoWeather %2383..2385 is the literal mapped/back-reflected normal,
    // without an additional normalization. Its magnitudes remain live in dots.
    precise float3 n = local.normal;precise float3 v = s.view_dir;precise float nv = saturate(dot(n,v));
    precise float rough = max(1.0-local.gloss,0.029999999329447746);
    qcm_CardDec411Buckets result = qcm_CardDec411Buckets_make(((float3)(0.0)),((float3)(0.0)));
    if (frame.environment.y>0.0) {
        precise float3 energy = qcm_carddec411_energy(local,nv,local.gloss);
        precise float loss = qcm_carddec411_energy_loss(energy);
        precise float angular = qcm_carddec411_environment_angular(nv,local.gloss,local.weather_presence);
        precise float3 front = sh_irradiance(n);precise float3 back = sh_irradiance(-n);
        // Own %5630..5639: env back is combined BEFORE overall loss.
        result.diffuse=(front*angular+back*local.back_rgb)*loss*frame.environment.y;
        precise float levels = max(float(qcm_carddec411_reference_texture_levels(environment_specular))-1.0,0.0);
        precise float3 incoming = environment_specular.SampleLevel(environment_sampler, latlong(reflect(-v,n)), rough*levels).rgb;
        result.specular=incoming*energy*local.opacity*frame.environment.y;
    }
    for(uint i = 0u;i<frame.light_count.x;i+=1u){
        LightGpu light = lights[i];qcm_CardDec411Buckets addition = (qcm_CardDec411Buckets)0;
        if (light.source.w>0.5) {addition=qcm_carddec411_area(local,n,v,s.world_position,light);}
        else{
            precise float squared = dot(light.source.xyz,light.source.xyz);if (squared<=0.0) {continue;}
            addition=qcm_carddec411_direct(local,n,v,light.source.xyz*rsqrt(squared),light.radiance.rgb);
        }
        result.diffuse+=addition.diffuse;result.specular+=addition.specular;
    }
    return result;
}
float3 qcm_carddec411_composite(qcm_CardDec411Local local, qcm_CardDec411Buckets buckets) {
    // Own %6588..6667: distinct cap(sqrtCd*D)*sqrtCd + cap(S), native alpha0.
    precise float3 root_cd = sqrt(local.cd);precise float3 encoded_d = min(root_cd*buckets.diffuse,((float3)(32255.0)));
    precise float3 encoded_s = min(buckets.specular,((float3)(32255.0)));
    return encoded_s+encoded_d*root_cd;
}