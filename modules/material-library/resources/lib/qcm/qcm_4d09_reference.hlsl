uint qcm_cod_4d09_reference_texture_levels(Texture2D<float4> image) { uint w,h,levels; image.GetDimensions(0u,w,h,levels); return levels; }
// Complete value records and forward-used function declarations.
struct qcm_4d09_local_record {
    float3 rgb; float s; float g; float2 normal_xy; float ao;
    float3 mfp; float thickness; float3 side_rgb;
    float eager_gate; float4 eager_weather;
};
struct qcm_4d09_post_record {
    float3 cd; float3 f0; float3 transport; float3 normal;
    float roughness;
};
struct qcm_4d09_split_record { float3 d; float3 s; };
struct qcm_4d09_frame_record { float3 n; float3 t; float sign; };
qcm_4d09_local_record qcm_4d09_local_record_make(float3 rgb, float s, float g, float2 normal_xy, float ao, float3 mfp, float thickness, float3 side_rgb, float eager_gate, float4 eager_weather);
qcm_4d09_post_record qcm_4d09_post_record_make(float3 cd, float3 f0, float3 transport, float3 normal, float roughness);
qcm_4d09_split_record qcm_4d09_split_record_make(float3 d, float3 s);
qcm_4d09_frame_record qcm_4d09_frame_record_make(float3 n, float3 t, float sign);
float qcm_4d09_sat(float x);
float3 qcm_4d09_sat3(float3 x);
float qcm_4d09_half(uint x);
float qcm_4d09_byte(uint x, uint shift);
float3 qcm_4d09_bytes(uint x);
float3 qcm_4d09_compressed3(uint x);
float3 qcm_4d09_unit(float3 x, float3 fallback);
float qcm_4d09_fast_sqrt(float x);
float qcm_4d09_bits_pow5(float x);
qcm_4d09_frame_record qcm_4d09_raw_frame(float4 raw);
float2 qcm_4d09_main_uv(float2 primary);
float2 qcm_4d09_pre_uv(float2 primary);
qcm_4d09_local_record qcm_4d09_local(float2 uv, float2 dx, float2 dy);
qcm_4d09_post_record qcm_4d09_post(Surface s, qcm_4d09_local_record a);
float qcm_4d09_angular_environment(float r, float nv);
float qcm_4d09_angular_direct(float r, float nl, float nv, float nh, float vh);
qcm_4d09_split_record qcm_4d09_light(Surface s, qcm_4d09_post_record p, float3 direction, float3 radiance);
float3 qcm_4d09_lighting(Surface s, qcm_4d09_local_record a, qcm_4d09_post_record p);
float qcm_4d09_coverage_sample(float2 uv, float2 dx, float2 dy, float2 offset, float width);
uint qcm_4d09_coverage_mask(float2 uv, float2 dx, float2 dy);
// Own PS4d09 single-layer local and post contract. No shared material BRDF.
// Dynamic native writers, LUT, filtering, area geometry and screen compositor
// have explicitly finite preview leaves. Raw material words are never rewritten.

qcm_4d09_local_record qcm_4d09_local_record_make(float3 rgb, float s, float g, float2 normal_xy, float ao, float3 mfp, float thickness, float3 side_rgb, float eager_gate, float4 eager_weather) { qcm_4d09_local_record result_struct = {rgb, s, g, normal_xy, ao, mfp, thickness, side_rgb, eager_gate, eager_weather}; return result_struct; }

qcm_4d09_post_record qcm_4d09_post_record_make(float3 cd, float3 f0, float3 transport, float3 normal, float roughness) { qcm_4d09_post_record result_struct = {cd, f0, transport, normal, roughness}; return result_struct; }

qcm_4d09_split_record qcm_4d09_split_record_make(float3 d, float3 s) { qcm_4d09_split_record result_struct = {d, s}; return result_struct; }

qcm_4d09_frame_record qcm_4d09_frame_record_make(float3 n, float3 t, float sign) { qcm_4d09_frame_record result_struct = {n, t, sign}; return result_struct; }

float qcm_4d09_sat(float x) { return clamp(x, 0.0, 1.0); }
float3 qcm_4d09_sat3(float3 x) { return clamp(x, ((float3)(0.0)), ((float3)(1.0))); }
float qcm_4d09_half(uint x) { return float2(f16tof32((x & 65535u) & 65535u), f16tof32((x & 65535u) >> 16u)).x; }
float qcm_4d09_byte(uint x, uint shift) { return float((x >> shift) & 255u); }
float3 qcm_4d09_bytes(uint x) {
    return float3(qcm_4d09_byte(x, 0u), qcm_4d09_byte(x, 8u), qcm_4d09_byte(x, 16u));
}
float3 qcm_4d09_compressed3(uint x) {
    return float3(qcm_4d09_half((x << 4u) & 32752u), qcm_4d09_half((x >> 7u) & 32752u), qcm_4d09_half((x >> 22u) << 5u));
}
float3 qcm_4d09_unit(float3 x, float3 fallback) {
    precise float q = dot(x, x);
    if (q > 0.000000000001) { return x * rsqrt(q); }
    return fallback;
}
// Original inverse-square-root Newton operation order, not hardware sqrt.
float qcm_4d09_fast_sqrt(float x) {
    precise float inv = asfloat(1597463174 - (asint(x) >> 1));
    precise float p = inv * x;
    return (1.5 - (inv * 0.5) * p) * p;
}
// Original exponent-bit fit. Finite reference policy for native out-of-range
// fptosi/bitcast; normal positive finite [0,1] fit inputs keep original order.
float qcm_4d09_bits_pow5(float x) {
    if (x <= 0.0) { return 0.0; }
    precise float encoded = float(asint(x)) * 5.0 + asfloat(0xcf7dfc4au);
    if (encoded <= -2147483520.0) { return 0.0; }
    if (encoded >= 2147483520.0) { return 1.0; }
    return qcm_4d09_sat(asfloat(int(encoded)));
}

// Own VS4056 raw +48 QT. Host validates the original integer float4 transport.
// Quaternion lane order and native normal/tangent columns are intentionally
// spelled out; generic normalized CPU normals cannot replace this internal reference.
qcm_4d09_frame_record qcm_4d09_raw_frame(float4 raw) {
    uint word = uint(raw.x) | (uint(raw.y) << 16u);
    precise float a = float(word & 1023u) * asfloat(0x3ab53240u) - asfloat(0x3f3504f3u);
    precise float b = float((word >> 10u) & 1023u) * asfloat(0x3ab53240u) - asfloat(0x3f3504f3u);
    precise float c = float((word >> 20u) & 511u) * asfloat(0x3b355fa3u) - asfloat(0x3f3504f3u);
    precise float d = sqrt(1.0 - qcm_4d09_sat(dot(float3(a, b, c), float3(a, b, c))));
    precise float4 q = float4(d, a, b, c);
    switch (word >> 30u) {
        case 1u: { q = float4(a, d, b, c);  break; }
        case 2u: { q = float4(a, b, d, c);  break; }
        case 3u: { q = float4(a, b, c, d);  break; }
        default: { break; }
    }
    precise float w = q.x; precise float x = q.y; precise float y = q.z; precise float z = q.w;
    precise float x2 = x*2.0; precise float y2 = y*2.0; precise float w2 = w*2.0;
    precise float3 n = float3((z*x+y*w)*2.0, x2*y-z*w2, 1.0-w2*w-x2*x);
    precise float3 t = float3(1.0-x2*x-y2*y, (z*y+x*w)*2.0, y*w2-z*x2);
    return qcm_4d09_frame_record_make(n, t, select((word & 536870912u)!=0u, -1.0, 1.0));
}
// Own material UV and independently paired pre-VS UV. Current exact domain
// has 1/1 scale, angle0, zero scroll, 1x1 atlas and authored time0.
float2 qcm_4d09_main_uv(float2 primary) {
    // Native conditional packed scale and centring operands are file words.
    // Former CPU-derived material_uv duplicated these same inputs.
    precise float3 packed = qcm_4d09_compressed3(params.constant_registers[85].z);
    precise float2 scale = select((params.constant_registers[85].x & 4194304u) != 0u, packed.xy, ((float2)(1.0)));
    precise float2 centered = primary * (scale * float2(f16tof32((params.constant_registers[89].w) & 65535u), f16tof32((params.constant_registers[89].w) >> 16u)));
    precise float angle = qcm_4d09_half((params.constant_registers[85].z >> 22u) << 5u);
    precise float2 rotated = float2(centered.x*cos(angle)-centered.y*sin(angle), centered.x*sin(angle)+centered.y*cos(angle));
    return rotated + float2(f16tof32((params.constant_registers[85].w) & 65535u), f16tof32((params.constant_registers[85].w) >> 16u));
}
float2 qcm_4d09_pre_uv(float2 primary) {
    precise float3 packed = qcm_4d09_compressed3(params.constant_registers[85].z);
    precise float2 scaled = primary * packed.xy;
    return float2(scaled.x*cos(packed.z)-scaled.y*sin(packed.z), scaled.x*sin(packed.z)+scaled.y*cos(packed.z)) + float2(f16tof32((params.constant_registers[85].w) & 65535u), f16tof32((params.constant_registers[85].w) >> 16u));
}

qcm_4d09_local_record qcm_4d09_local(float2 uv, float2 dx, float2 dy) {
    uint flags = params.constant_registers[85].x;
    // Original count1 base enters directly. GateR is eager but not opacity.
    precise float eager_gate = sample_l0_gate_grad(uv, dx, dy).r * 1.0;
    // Own NoWeather clears writer values, not the eager T74 dependency.
    precise float4 eager_weather = sample_l0_coverage_grad(uv, dx, dy);
    precise float4 color = sample_l0_color_grad(uv, dx, dy);
    precise float tint = 1.0;
    if ((flags & 4096u)!=0u) { tint = sample_l0_tint_grad(uv, dx, dy).r; }
    precise float3 gain = qcm_4d09_bytes(params.constant_registers[88].x) * asfloat(0x3b808081u);
    precise float3 lower = qcm_4d09_bytes(params.constant_registers[88].y) * asfloat(0x3b808081u);
    precise float3 rgb = color.rgb;
    precise float reflectance = (color.a*qcm_4d09_byte(params.constant_registers[86].x,0u)+qcm_4d09_byte(params.constant_registers[86].x,8u))*asfloat(0x3b808080u);
    if ((flags & 536870912u)==0u) {
        precise float3 root = float3(qcm_4d09_fast_sqrt(color.r), qcm_4d09_fast_sqrt(color.g), qcm_4d09_fast_sqrt(color.b));
        precise float3 scale = float3(float2(f16tof32((params.constant_registers[88].z) & 65535u), f16tof32((params.constant_registers[88].z) >> 16u)), qcm_4d09_half(params.constant_registers[88].w));
        precise float3 curve = qcm_4d09_sat3((root-lower)*scale+gain);
        rgb = color.rgb+(curve*curve-color.rgb)*tint;
        precise float adjusted = qcm_4d09_sat(reflectance+(qcm_4d09_byte(params.constant_registers[88].x,24u)-qcm_4d09_byte(params.constant_registers[88].y,24u))*asfloat(0x3b808081u));
        reflectance = reflectance+(adjusted-reflectance)*tint;
    } else if ((flags & 2147483648u)!=0u) {
        precise float3 u = (sqrt(gain)-((float3)(0.5)))*tint+((float3)(0.5));
        precise float3 r = sqrt(max(color.rgb,((float3)(0.0))));
        precise float3 product = ((((float3)(1.0))-2.0*u)*r+2.0*u)*r;
        rgb = product*product;
    } else {
        rgb = ((gain*gain-((float3)(1.0)))*tint+((float3)(1.0)))*color.rgb;
    }
    precise float4 normal = sample_l0_normal_grad(uv, dx, dy);
    precise float smoothness = (normal.r*qcm_4d09_byte(params.constant_registers[86].y,0u)+qcm_4d09_byte(params.constant_registers[86].y,8u))*asfloat(0x3b808080u);
    if ((flags & 1073741824u)!=0u) {
        precise float adjusted = qcm_4d09_sat((smoothness-qcm_4d09_half(params.constant_registers[89].x>>16u))*qcm_4d09_half(params.constant_registers[89].x)+qcm_4d09_half(params.constant_registers[89].y));
        smoothness = smoothness+(adjusted-smoothness)*tint;
    }
    precise float strength = qcm_4d09_byte(params.constant_registers[86].y,16u)*asfloat(0x3b808080u);
    precise float2 encoded = (normal.ga-((float2)(0.5)))*strength+((float2)(0.5));
    precise float2 diamond = encoded*2.0-((float2)(1.0));
    precise float2 xy = float2((diamond.x+diamond.y)*0.5, (diamond.x-diamond.y)*0.5);
    precise float z = 1.0-abs(xy.x)-abs(xy.y);
    precise float2 normal_xy = xy*rsqrt(max(dot(xy,xy)+z*z,0.000000000001));
    precise float4 side = sample_l0_side_grad(uv, dx, dy);
    precise float3 mfp = ((float3)(0.0));
    if ((flags & 65536u)!=0u) {
        precise float3 selected = select((flags & 16777216u)!=0u, side.rgb, ((float3)(side.g)));
        mfp = selected*(qcm_4d09_byte(params.constant_registers[86].z,16u)*asfloat(0x3c008081u));
    }
    precise float thickness = asfloat(0x3b808081u);
    if ((flags & 16384u)!=0u) {
        // Own SSA1196->1197->1198, compressed eleven bits BEFORE half.
        thickness=max(side.a*qcm_4d09_half((params.constant_registers[87].z<<4u)&32752u),asfloat(0x3b808081u));
    }
    precise float luma = dot(rgb,float3(asfloat(0x3e59b3d0u), asfloat(0x3f371759u), asfloat(0x3d93dd98u)));
    precise float3 hue = ((float3)(1.0));
    if (luma>asfloat(0x33ff8cf1u)) { hue=qcm_4d09_sat3(rgb/luma); }
    precise float3 base = qcm_4d09_compressed3(params.constant_registers[93].y);
    precise float3 side_rgb = (hue-base)*(qcm_4d09_byte(params.constant_registers[87].x,24u)*asfloat(0x3b808081u))+base;
    // Original flags17/18 and execution17 clear: shape/amount/presence/retro0,
    // but their latent RGB above remains a real carrier, not an erased input.
    return qcm_4d09_local_record_make(rgb,reflectance,smoothness,normal_xy,normal.b,mfp,thickness,side_rgb,eager_gate,eager_weather);
}

qcm_4d09_post_record qcm_4d09_post(Surface s, qcm_4d09_local_record a) {
    precise float metal = qcm_4d09_sat(a.s-0.1)*asfloat(0x3f8e38e4u);
    precise float3 cd = qcm_4d09_sat3(a.rgb*qcm_4d09_sat(1.0-metal));
    precise float3 f0 = qcm_4d09_sat3(metal*a.rgb+((float3)(min(a.s,0.1))));
    precise float3 mfp = a.mfp;
    if ((params.constant_registers[8].x & 131072u)!=0u) {
        precise float maximum = max(max(cd.r,cd.g),cd.b);
        precise float reciprocal = 0.0;
        if (maximum>0.0) { reciprocal=asfloat(2129859010-asint(maximum)); }
        mfp=(cd*mfp)*reciprocal;
    }
    precise float3 q = (cd-((float3)(0.33)))*(cd-((float3)(0.33)));
    precise float3 rate = (100.0*(q*q)+((float3)(3.5)))/max(mfp,((float3)(0.00006103515625)));
    precise float3 first = exp2(rate*(a.thickness*asfloat(0xbfb8aa3bu)))*0.25;
    precise float3 second = exp2(rate*(a.thickness*asfloat(0xbef6384fu)))*0.75;
    precise float3 transport = second+first;
    precise float2 xy = a.normal_xy;
    precise float nz = 1.0-dot(xy,xy)*asfloat(0x3f19999au);
    precise float3 mapped = qcm_4d09_unit(float3(xy, nz),float3(0.0, 0.0, 1.0));
    precise float face = select(s.front_facing, 1.0, -1.0);
    precise float flip = select(!s.front_facing && (params.constant_registers[8].y & 4096u)!=0u, -1.0, 1.0);
    precise float3 n = s.world_normal;
    precise float3 t = s.world_tangent.xyz;
    precise float3 b = float3(n.y*t.z-n.z*t.y, n.z*t.x-n.x*t.z, n.x*t.y-n.y*t.x)*s.world_tangent.w;
    precise float3 transformed = mapped.x*(flip*t)+mapped.z*(face*n)+(mapped.y*flip)*b;
    return qcm_4d09_post_record_make(cd,f0,transport,qcm_4d09_unit(transformed,face*n),max(1.0-qcm_4d09_sat(a.g),0.03));
}
float qcm_4d09_angular_environment(float r, float nv) {
    precise float q = r*r;
    precise float fit = max(1.25-1.6*r,0.55-0.2*r);
    precise float a = nv*0.5+0.5;
    precise float root = asfloat((asint(a)>>1)+532487669);
    precise float first = ((min(q*4.0,1.0)+root)*fit/(root+0.025))*a;
    precise float second = (1.0-qcm_4d09_bits_pow5(1.0-nv))*asfloat(0x3f866666u);
    return (second+q*asfloat(0x3ec28f5cu))+(first-second)*r;
}
float qcm_4d09_angular_direct(float r, float nl, float nv, float nh, float vh) {
    precise float q = r*r;
    precise float fit = max(1.25-1.6*r,0.55-0.2*r);
    precise float first = ((min(q*4.0,1.0)+nh)*fit/(nh+0.025))*(vh*vh);
    precise float second = ((1.0-qcm_4d09_bits_pow5(1.0-nl))*asfloat(0x3f866666u))*(1.0-qcm_4d09_bits_pow5(asfloat(0x3f7fff58u)-nv));
    return (second+q*asfloat(0x3ec28f5cu))+(first-second)*r;
}
// Finite authored incoming direct/area mapper; analytic GGX is an explicit
// reference leaf, not recovered native t31/LUT/cache/visibility/area tables.
qcm_4d09_split_record qcm_4d09_light(Surface s, qcm_4d09_post_record p, float3 direction, float3 radiance) {
    precise float3 n = p.normal; precise float3 v = s.view_dir;
    precise float nl = qcm_4d09_sat(dot(n,direction)); precise float back = qcm_4d09_sat(-dot(n,direction));
    precise float nv = clamp(abs(dot(n,v)),0.00001,1.0);
    precise float3 h = qcm_4d09_unit(v+direction,n);
    precise float nh = qcm_4d09_sat(abs(dot(n,h))); precise float vh = qcm_4d09_sat(dot(v,h));
    precise float angular = qcm_4d09_angular_direct(p.roughness,nl,nv,nh,vh);
    precise float energy = 1.0-max(max(p.f0.r,p.f0.g),p.f0.b);
    precise float3 front = ((float3)((energy*angular)*(nl/PI)));
    // Ordinary route14031=1,14032=0,14033=1. T has NO extra Cd/F0/AO here.
    precise float3 d = (front+p.transport*back)*radiance;
    precise float alpha = p.roughness*p.roughness; precise float alpha2 = alpha*alpha;
    precise float denominator = nh*nh*(alpha2-1.0)+1.0;
    precise float distribution = alpha2/max(PI*denominator*denominator,0.0000001);
    precise float visibility = 0.5/max(nl*sqrt(nv*nv*(1.0-alpha2)+alpha2)+nv*sqrt(nl*nl*(1.0-alpha2)+alpha2),0.000001);
    precise float fc = pow(1.0-vh,5.0);
    precise float3 fresnel = p.f0+(((float3)(1.0))-p.f0)*fc;
    return qcm_4d09_split_record_make(d,((fresnel*distribution)*visibility)*(nl*radiance));
}
float3 qcm_4d09_lighting(Surface s, qcm_4d09_local_record a, qcm_4d09_post_record p) {
    precise float nv = qcm_4d09_sat(abs(dot(p.normal,s.view_dir)));
    precise float energy = 1.0-max(max(p.f0.r,p.f0.g),p.f0.b);
    precise float angular = qcm_4d09_angular_environment(p.roughness,nv);
    precise float3 front = sh_irradiance(p.normal)*(a.ao*angular);
    precise float3 incoming_back = sh_irradiance(-p.normal);
    // Own clear22 IBL consumer BEFORE final split; no extra Cd/F0/AO on back.
    precise float3 d = (front+incoming_back*p.transport)*energy;
    precise float3 reflected = reflect(-s.view_dir,p.normal);
    precise float lod = p.roughness*float(max(qcm_cod_4d09_reference_texture_levels(environment_specular),1u)-1u);
    precise float3 spec = environment_specular.SampleLevel(environment_sampler, latlong(reflected), lod).rgb*p.f0;
    for(uint i = 0u;i<min(frame.light_count.x,64u);i+=1u) {
        LightGpu light = lights[i];
        precise float3 direction = qcm_4d09_unit(light.source.xyz,float3(0.0, 0.0, 1.0));
        precise float3 radiance = max(light.radiance.rgb,((float3)(0.0)));
        if (light.source.w>0.5) {
            precise float3 delta = light.source.xyz-s.world_position;
            precise float distance2 = max(dot(delta,delta),1.0);
            direction=qcm_4d09_unit(delta,p.normal);
            // Named finite point/area projection. Axes are engine services;
            // original native shape/LUT/visibility is expressly unknown.
            precise float area = max(length(cross(light.axis_u.xyz,light.axis_v.xyz))*4.0,1.0);
            radiance*=area/distance2;
        }
        qcm_4d09_split_record split = qcm_4d09_light(s,p,direction,radiance);
        d+=split.d; spec+=split.s;
    }
    precise float3 root = sqrt(p.cd);
    precise float3 qd = min(root*d,((float3)(32255.0)));
    precise float3 qs = min(spec,((float3)(32255.0)));
    // SingleOpaque projection of native D/S MRT. Native alpha0/compositor
    // unknown; preview outputs alpha1 and combined HDR, not recovered MRT.
    return qs+qd*root;
}

float qcm_4d09_coverage_sample(float2 uv, float2 dx, float2 dy, float2 offset, float width) {
    precise float r = sample_l0_coverage_grad(uv+offset.x*dx+offset.y*dy,dx,dy).r;
    if (width<=0.0) { return select(r>0.5, 1.0, 0.0); }
    precise float q = qcm_4d09_sat((width-0.0625+0.125*r)/(2.0*width));
    return qcm_4d09_sat((q*q)*(3.0-2.0*q));
}
uint qcm_4d09_coverage_mask(float2 uv, float2 dx, float2 dy) {
    precise float scale = (params.coverage_controls.y+1.0)*params.coverage_controls.z;
    precise float width = sqrt(max(dot(dx*scale,dx*scale),dot(dy*scale,dy*scale)));
    uint native_reference_mask = 0u;
    for(uint i = 0u;i<4u;i+=1u) {
        // Paired own preFade%424=1 for exact clear21/22, not guessed COLOR.
        if (qcm_4d09_coverage_sample(uv,dx,dy,engine_sample_offset(4u,i),width)*1.0>params.coverage_controls.w) {
            native_reference_mask|=1u<<i;
        }
    }
    uint count = max(frame.light_count.z,1u);
    if (count==1u) { return select(native_reference_mask!=0u, 1u, 0u); }
    if (count==4u) { return native_reference_mask; }
    // Explicit finite engine-sample policy for other counts, not native MSAA.
    uint mask = 0u;
    for(uint i = 0u;i<min(count,32u);i+=1u) {
        if (qcm_4d09_coverage_sample(uv,dx,dy,engine_sample_offset(count,i),width)>params.coverage_controls.w) { mask|=1u<<i; }
    }
    return mask;
}