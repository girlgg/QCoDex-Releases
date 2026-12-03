uint qcm_cod_1a0_reference_texture_levels(Texture2D<float4> image) { uint w,h,levels; image.GetDimensions(0u,w,h,levels); return levels; }
// Complete value records and forward-used function declarations.
struct qcm_onea0_local {
    float3 rgb;float s;float g;float2 xy;float ao;float3 emission;
    float gate;float height;float height_complement;float4 eager_compound;float3 compound_rgb;
    float compound_thickness;float compound_shape;float compound_back;
    float3 latent_side;uint tag;float dirt_amount;float3 cd;float3 f0;bool valid;
};
struct qcm_onea0_ds {float3 d;float3 s;};
struct qcm_onea0_coverage_record {uint mask;float minimum;bool valid;};
qcm_onea0_local qcm_onea0_local_make(float3 rgb, float s, float g, float2 xy, float ao, float3 emission, float gate, float height, float height_complement, float4 eager_compound, float3 compound_rgb, float compound_thickness, float compound_shape, float compound_back, float3 latent_side, uint tag, float dirt_amount, float3 cd, float3 f0, bool valid);
qcm_onea0_ds qcm_onea0_ds_make(float3 d, float3 s);
qcm_onea0_coverage_record qcm_onea0_coverage_record_make(uint mask, float minimum, bool valid);
bool qcm_onea0_bit(uint w, uint b);
float qcm_onea0_half(uint w);
float3 qcm_onea0_packed3(uint w);
float qcm_onea0_byte(uint w, uint i);
float3 qcm_onea0_rgb_bytes(uint w);
bool qcm_onea0_finite(float v);
bool qcm_onea0_finite2(float2 v);
bool qcm_onea0_finite3(float3 v);
bool qcm_onea0_finite4(float4 v);
float4 qcm_onea0_source_color();
bool qcm_onea0_source_domain();
float2 qcm_onea0_uv(float2 primary);
float qcm_onea0_fast_sqrt(float t);
float3 qcm_onea0_fast_sqrt3(float3 t);
float qcm_onea0_height(float sampled);
qcm_onea0_local qcm_onea0_local_decode(float4 color, float4 normal, float mask, float4 compound, float height, float gate);
float3 qcm_onea0_world_normal(Surface s, qcm_onea0_local c);
float qcm_onea0_filtered_roughness(Surface s, qcm_onea0_local c);
float3 qcm_onea0_schlick(float3 f0, float cosine);
qcm_onea0_ds qcm_onea0_analytic_direct(float3 n, float3 v, float3 l, float3 f0, float roughness);
qcm_onea0_ds qcm_onea0_reference_ds(Surface s, qcm_onea0_local c, float3 n, float roughness);
float3 qcm_onea0_ordinary_projection(qcm_onea0_local c, qcm_onea0_ds ds);
bool qcm_onea0_carrier_finite(qcm_onea0_local c);
// Own PS1a0 local/ordinary D-S reference; no donor MFP/Side/light internal reference.
// Material source controls are exact; external integrations have named limits.

qcm_onea0_local qcm_onea0_local_make(float3 rgb, float s, float g, float2 xy, float ao, float3 emission, float gate, float height, float height_complement, float4 eager_compound, float3 compound_rgb, float compound_thickness, float compound_shape, float compound_back, float3 latent_side, uint tag, float dirt_amount, float3 cd, float3 f0, bool valid) { qcm_onea0_local result_struct = {rgb, s, g, xy, ao, emission, gate, height, height_complement, eager_compound, compound_rgb, compound_thickness, compound_shape, compound_back, latent_side, tag, dirt_amount, cd, f0, valid}; return result_struct; }

qcm_onea0_ds qcm_onea0_ds_make(float3 d, float3 s) { qcm_onea0_ds result_struct = {d, s}; return result_struct; }

qcm_onea0_coverage_record qcm_onea0_coverage_record_make(uint mask, float minimum, bool valid) { qcm_onea0_coverage_record result_struct = {mask, minimum, valid}; return result_struct; }
bool qcm_onea0_bit(uint w, uint b) {return (w&(1u<<b))!=0u;}
float qcm_onea0_half(uint w) {return float2(f16tof32((w&65535u) & 65535u), f16tof32((w&65535u) >> 16u)).x;}
float3 qcm_onea0_packed3(uint w) {
    // Original shift BEFORE half, not integer multiplied decoded half.
    return float3(qcm_onea0_half((w<<4u)&32752u), qcm_onea0_half((w>>7u)&32752u), qcm_onea0_half((w>>22u)<<5u));
}
float qcm_onea0_byte(uint w, uint i) {return float((w>>(8u*i))&255u);}
float3 qcm_onea0_rgb_bytes(uint w) {
    return float3(qcm_onea0_byte(w,0u), qcm_onea0_byte(w,1u), qcm_onea0_byte(w,2u))*asfloat(0x3b808081u);
}
bool qcm_onea0_finite(float v) {return v==v&&abs(v)<=3.402823466e+38;}
bool qcm_onea0_finite2(float2 v) {return all(v==v)&&all(abs(v)<=((float2)(3.402823466e+38)));}
bool qcm_onea0_finite3(float3 v) {return all(v==v)&&all(abs(v)<=((float3)(3.402823466e+38)));}
bool qcm_onea0_finite4(float4 v) {return all(v==v)&&all(abs(v)<=((float4)(3.402823466e+38)));}
float4 qcm_onea0_source_color() {
    // Own VS258..275 absent stream -> packed -1; byte extraction743..768.
    // Only the host's sameSource inspected absent descriptors authorize this.
    return ((float4)(255.0))*asfloat(0x3b808081u);
}
bool qcm_onea0_source_domain() {
    // Native branches still outside this finite projection: alternate source
    // frame (EXEC6), view-projected UV (EXEC8), and nonlinear initial weight
    // (EXEC9). Scale, rotation, offsets, atlas and final UV clamp are read below;
    // their values do not qualify a child material.
    return (params.constant_registers[8].x&0x08600000u)==0u&&(params.constant_registers[8].z&0x00400000u)==0u
        &&(params.constant_registers[85].y&8192u)!=0u
        &&(params.constant_registers[85].y&0x00000340u)==0u;
}
float2 qcm_onea0_uv(float2 primary) {
    // Original PS1a0 %599..755. Preview services independently retain clock0
    // and scale1; all authored UV words remain live, including EXEC22/30.
    uint4 words = params.constant_registers[85];uint4 r86 = params.constant_registers[86];
    uint4 r89 = params.constant_registers[89];precise float3 packed = qcm_onea0_packed3(words.z);
    precise float2 scale = select(qcm_onea0_bit(words.y,22u), ((float2)(1.0)), packed.xy);
    precise float phase = frac(params.reference_clock*qcm_onea0_half(r89.y>>16u));
    precise float angle = packed.z+phase*6.2831854820251465;
    precise float2 scroll = frac(float2(f16tof32((r89.z) & 65535u), f16tof32((r89.z) >> 16u))*params.reference_clock);
    precise float atlas_phase = params.reference_clock*qcm_onea0_half(params.constant_registers[88].w>>16u)
        +qcm_onea0_half(params.constant_registers[95].x);
    return qcm_material_uv_ordered(primary,scale,angle,float2(f16tof32((words.w) & 65535u), f16tof32((words.w) >> 16u))+scroll,
        float2(f16tof32((r89.w) & 65535u), f16tof32((r89.w) >> 16u)),float2(qcm_onea0_byte(r86.x,2u), qcm_onea0_byte(r86.x,3u)),
        atlas_phase,qcm_onea0_bit(words.y,30u));
}
float qcm_onea0_fast_sqrt(float t) {
    // Own bit29 arithmetic, exact bitcast seed and multiply/subtract order.
    precise float y0 = asfloat(1597463174-(asint(t)>>1));
    precise float yt = y0*t;precise float half_y = y0*0.5;precise float product = half_y*yt;
    return (1.5-product)*yt;
}
float3 qcm_onea0_fast_sqrt3(float3 t) {
    return float3(qcm_onea0_fast_sqrt(t.x), qcm_onea0_fast_sqrt(t.y), qcm_onea0_fast_sqrt(t.z));
}
float qcm_onea0_height(float sampled) {
    // Own1333..1481 signed C91.word3 gain, high-half curve, native reciprocal.
    precise float2 controls = float2(f16tof32((params.constant_registers[91].w) & 65535u), f16tof32((params.constant_registers[91].w) >> 16u));precise float gain = controls.x;
    if (gain==0.0) {return -1.0;}
    precise float chosen = select(gain<0.0, 1.0-sampled, sampled);
    int exponent_bits = int(1065292416.0-controls.y*8327808.0);
    precise float extent = abs(gain)*asfloat(exponent_bits);
    precise float low = saturate(0.5-extent);precise float high = saturate(0.5+extent);
    precise float reciprocal = asfloat(2129859010-asint(high-low));
    return saturate(reciprocal*(chosen-low));
}
qcm_onea0_local qcm_onea0_local_decode(float4 color, float4 normal, float mask, float4 compound, float height, float gate) {
    uint flags = params.constant_registers[85].x;precise float3 packed0 = qcm_onea0_rgb_bytes(params.constant_registers[88].x);precise float3 packed1 = qcm_onea0_rgb_bytes(params.constant_registers[88].y);
    precise float3 gains = float3(float2(f16tof32((params.constant_registers[88].z) & 65535u), f16tof32((params.constant_registers[88].z) >> 16u)), qcm_onea0_half(params.constant_registers[88].w));
    precise float scale = asfloat(0x3b808080u);
    precise float reflectivity = (color.a*qcm_onea0_byte(params.constant_registers[86].x,0u)+qcm_onea0_byte(params.constant_registers[86].x,1u))*scale;
    precise float3 rgb = color.rgb;precise float s = reflectivity;
    if (qcm_onea0_bit(flags,29u)) {
        precise float3 adjusted = saturate((qcm_onea0_fast_sqrt3(color.rgb)-packed1)*gains+packed0);
        precise float3 squared = adjusted*adjusted;
        rgb=color.rgb+(squared-color.rgb)*mask;
        precise float delta = (qcm_onea0_byte(params.constant_registers[88].x,3u)-qcm_onea0_byte(params.constant_registers[88].y,3u))*asfloat(0x3b808081u);
        precise float adjusted_s = saturate(reflectivity+delta);s=reflectivity+(adjusted_s-reflectivity)*mask;
    } else if (qcm_onea0_bit(flags,31u)) {
        precise float3 p = (sqrt(packed0)-((float3)(0.5)))*mask+((float3)(0.5));
        precise float3 root = sqrt(color.rgb);precise float3 twice_p = p*2.0;
        precise float3 curved = ((((float3)(1.0))-twice_p)*root+twice_p)*root;
        rgb=curved*curved;
    } else {
        precise float3 squared = packed0*packed0;precise float3 multiplier = (squared-((float3)(1.0)))*mask+((float3)(1.0));
        rgb=multiplier*color.rgb;
    }
    precise float strength = qcm_onea0_byte(params.constant_registers[86].y,2u)*scale;
    // Own2016..2041 ordered operations; diamond has no generic oct fold.
    precise float2 ga = (normal.ga-((float2)(0.5)))*strength+((float2)(0.5));
    precise float2 uv = ga*2.0-((float2)(1.0));
    precise float2 diamond_xy = float2((uv.x+uv.y)*0.5, (uv.x-uv.y)*0.5);
    precise float diamond_z = (1.0-abs(diamond_xy.x))-abs(diamond_xy.y);
    precise float3 diamond = normalize(float3(diamond_xy, diamond_z));
    precise float g = (normal.r*qcm_onea0_byte(params.constant_registers[86].y,0u)+qcm_onea0_byte(params.constant_registers[86].y,1u))*scale;
    if (qcm_onea0_bit(flags,30u)) {
        precise float2 controls = float2(f16tof32((params.constant_registers[89].x) & 65535u), f16tof32((params.constant_registers[89].x) >> 16u));precise float offset = qcm_onea0_half(params.constant_registers[89].y);
        precise float adjusted = saturate((g-controls.y)*controls.x+offset);g=g+(adjusted-g)*mask;
    }
    // Own eager T78 read2065..2149; clear16/17/18 each owns a zero phi,
    // not a missing texture. Latent side RGB comes from OWN albedo luma.
    bool mode24 = qcm_onea0_bit(flags,24u);precise float channel0 = select(mode24, 1.0, compound.r);precise float channel2 = select(mode24, 1.0, compound.b);
    precise float3 compound_rgb = ((float3)(0.0));precise float thickness = 0.0;precise float shape = 0.0;precise float back = 0.0;
    if (qcm_onea0_bit(flags,16u)) {
        precise float amount = qcm_onea0_byte(params.constant_registers[86].y,2u)*asfloat(0x3c008081u);
        precise float chosen0 = select(mode24, compound.r, compound.g);precise float chosen2 = select(mode24, compound.b, compound.g);
        compound_rgb=float3(chosen0, compound.g, chosen2)*amount;
    }
    if (qcm_onea0_bit(flags,17u)) {
        thickness=qcm_onea0_byte(params.constant_registers[86].y,3u)*asfloat(0x3b808081u)*channel0;
        shape=qcm_onea0_half(params.constant_registers[90].w);
        if (qcm_onea0_bit(params.constant_registers[8].x,21u)) {shape=channel2*shape;}
    }
    if (qcm_onea0_bit(flags,18u)) {back=channel2*qcm_onea0_half((params.constant_registers[86].w>>22u)<<5u);}
    precise float luma = dot(rgb,float3(0.2125999927520752, 0.7152000069618225, 0.0722000002861023));
    precise float3 normalized_rgb = ((float3)(1.0));
    if (luma>0.00000011899999918796311) {normalized_rgb=saturate(rgb/luma);}
    precise float3 side_source = qcm_onea0_packed3(params.constant_registers[93].y);
    precise float side_blend = qcm_onea0_byte(params.constant_registers[87].x,3u)*asfloat(0x3b808081u);
    precise float3 latent_side = (normalized_rgb-side_source)*side_blend+side_source;
    precise float metal = saturate(s-0.10000000149011612)*1.1111111640930176;
    precise float3 cd = saturate(saturate(1.0-metal)*rgb);
    precise float3 f0 = saturate(rgb*metal+((float3)(min(s,0.10000000149011612))));
    // Own local bit9 is clear in every admitted raw record; original1471..73
    // zero phi persists through active C8.bit17 normalization3694..3752.
    precise float3 emission = ((float3)(0.0));
    if (qcm_onea0_bit(params.constant_registers[8].x,17u)) {
        precise float highest = max(cd.x,max(cd.y,cd.z));precise float reciprocal = 0.0;
        if (highest>0.0) {reciprocal=asfloat(2129859010-asint(highest));}
        emission=(cd*emission)*reciprocal;
    }
    // Own C83 negative sentinel7445..7479 uses FINAL gloss %5106, not a
    // guessed weather mixer. NoNativeDirtWriterReference has external0.
    precise float4 c83 = asfloat(params.constant_registers[83]);precise float dirt = c83.y;
    if (dirt<0.0) {
        uint selector = (params.constant_registers[8].w>>3u)&15u;precise float first = c83.x;
        if (first<0.0) {first=select(selector==11u||selector<1u||selector>10u, 0.0, 1.0);}
        precise float selected = first*(1.0-g)+g;
        precise float q = saturate((s-0.10000000149011612)*10.0);
        precise float curve = (q*q)*(3.0-2.0*q);
        dirt=saturate(((0.6000000238418579-selected)-(1.0-selected)*thickness)*3.3333332538604736)*(1.0-curve);
    }
    // First assignment is unconditional, with original %1891 opacity1.
    // The sampled T81 primary-R gate survives independently, never an early
    // alpha discard or an invented texture-coverage substitute.
    precise float bounded_height = max(-1.0,height);
    precise float height_complement = select(bounded_height>=0.0, saturate(1.0-bounded_height), -1.0);
    return qcm_onea0_local_make(rgb,s,g,diamond.xy,normal.b,emission,gate,bounded_height,height_complement,compound,compound_rgb,
        thickness,shape,back,latent_side,params.constant_registers[92].w,dirt,cd,f0,true);
}
float3 qcm_onea0_world_normal(Surface s, qcm_onea0_local c) {
    precise float z = 1.0-0.6000000238418579*dot(c.xy,c.xy);
    precise float length_factor = rsqrt(dot(c.xy,c.xy)+z*z);
    precise float front_sign = select(s.front_facing, 1.0, -1.0);
    precise float tangent_sign = select(!s.front_facing&&qcm_onea0_bit(params.constant_registers[8].y,12u), -1.0, 1.0);
    return mat_apply_normal(s,float3(c.xy*tangent_sign, z*front_sign)*length_factor,1.0);
}
float qcm_onea0_filtered_roughness(Surface s, qcm_onea0_local c) {
    // OWN native9933..9969 geometric derivative AA, with explicitly named
    // viewport pixelScale1 replacing missing CB2[8].z, not a material flag.
    precise float3 g = normalize(s.world_normal);precise float width = params.reference_pixel_scale*0.3535533845424652;
    precise float3 gradients = abs(ddx_coarse(g))+abs(ddy_coarse(g));precise float3 perturbed = normalize(g+gradients*width);
    precise float roughness = max(1.0-c.g,0.029999999329447746);precise float alpha = roughness*roughness;
    precise float difference = dot(perturbed,g)-1.0;
    precise float alpha_squared = max(alpha*alpha-difference*0.013571701943874359,0.0);
    return exp2(log2(alpha_squared)*0.25);
}
float3 qcm_onea0_schlick(float3 f0, float cosine) {
    precise float one_minus = 1.0-saturate(cosine);precise float squared = one_minus*one_minus;
    precise float fifth = (squared*squared)*one_minus;
    return f0+(((float3)(1.0))-f0)*fifth;
}
qcm_onea0_ds qcm_onea0_analytic_direct(float3 n, float3 v, float3 l, float3 f0, float roughness) {
    // Own1a0AnalyticGGXReference: standalone normalized GGX/Smith/Fresnel
    // explicitly replaces unavailable native BRDF LUT/shadow integration.
    // It consumes OWN normal, filtered gloss/F0; never another family's attrs.
    precise float nl = saturate(dot(n,l));precise float nv = max(saturate(dot(n,v)),0.001);
    if (nl<=0.0) {return qcm_onea0_ds_make(((float3)(0.0)),((float3)(0.0)));}
    precise float3 sum = v+l;precise float3 h = sum*rsqrt(max(dot(sum,sum),0.000000000001));
    precise float nh = saturate(dot(n,h));precise float vh = saturate(dot(v,h));
    precise float alpha = roughness*roughness;precise float alpha2 = alpha*alpha;
    precise float denominator = (nh*nh)*(alpha2-1.0)+1.0;
    precise float distribution = alpha2/(PI*denominator*denominator);
    precise float gv = nl*sqrt(alpha2+(1.0-alpha2)*nv*nv);
    precise float gl = nv*sqrt(alpha2+(1.0-alpha2)*nl*nl);
    precise float visibility = 0.5/max(gv+gl,0.000001);
    precise float3 fresnel = qcm_onea0_schlick(f0,vh);
    return qcm_onea0_ds_make((((float3)(1.0))-fresnel)*(nl/PI),fresnel*(distribution*visibility*nl));
}
qcm_onea0_ds qcm_onea0_reference_ds(Surface s, qcm_onea0_local c, float3 n, float roughness) {
    // Frozen LightGpu supplies same-world directional/rectangle center/axes.
    // AreaCentroidReference replaces native area LTC/frame visibility only.
    precise float3 d = ((float3)(0.0));precise float3 specular = ((float3)(0.0));
    for(uint i = 0u;i<frame.light_count.x;i+=1u) {
        LightGpu light = lights[i];precise float3 l = normalize(light.source.xyz);precise float attenuation = 1.0;
        if (light.source.w>0.5) {
            precise float3 delta = light.source.xyz-s.world_position;precise float distance_squared = max(dot(delta,delta),0.0001);
            l=delta*rsqrt(distance_squared);attenuation=max(length(cross(light.axis_u.xyz,light.axis_v.xyz)),0.0001)/distance_squared;
        }
        qcm_onea0_ds contribution = qcm_onea0_analytic_direct(n,s.view_dir,l,c.f0,roughness);
        precise float3 incoming = light.radiance.xyz*attenuation;d+=contribution.d*incoming;specular+=contribution.s*incoming;
    }
    if (frame.environment.y>0.0) {
        // Own1a0SHIrradianceReference and SpecularEnvironmentReference replace
        // native probes/LUT. Gloss selects actual preview mip, NoV feeds the
        // declared analytic Fresnel. AmbientAOReference consumes actual T72.B
        // only for incoming ambient D/S; direct/area are not blindly AO gated.
        precise float nv = saturate(dot(n,s.view_dir));precise float3 reflection = reflect(-s.view_dir,n);
        precise float levels = float(qcm_cod_1a0_reference_texture_levels(environment_specular));
        precise float3 radiance = environment_specular.SampleLevel(environment_sampler, latlong(reflection), roughness*max(levels-1.0,0.0)).rgb;
        precise float3 fresnel = qcm_onea0_schlick(c.f0,nv);precise float ambient = saturate(c.ao)*frame.environment.y;
        d+=(sh_irradiance(n)*(((float3)(1.0))-fresnel)/PI)*ambient;
        specular+=(radiance*fresnel)*ambient;
    }
    return qcm_onea0_ds_make(d,specular);
}
float3 qcm_onea0_ordinary_projection(qcm_onea0_local c, qcm_onea0_ds ds) {
    // OWN main16220..16350 ordinary shaderFlags0/scattering0 RT projection:
    // q=sqrt(Cd); RT1=cap(q*D); RT0=cap(q*D)*q+cap(S), not cap(total).
    precise float3 q = sqrt(c.cd);precise float3 diffuse_bucket = min(q*ds.d,((float3)(32255.0)));
    precise float3 specular_bucket = min(ds.s,((float3)(32255.0)));
    precise float3 ordinary = diffuse_bucket*q+specular_bucket+c.emission;
    // Own16321..16327 consumes material C8.word2.bit13 (all own24 clear).
    return select(qcm_onea0_bit(params.constant_registers[8].z,13u), ((float3)(0.0)), ordinary);
}
bool qcm_onea0_carrier_finite(qcm_onea0_local c) {
    return c.valid&&qcm_onea0_finite3(c.rgb)&&qcm_onea0_finite(c.s)&&qcm_onea0_finite(c.g)&&qcm_onea0_finite2(c.xy)
        &&qcm_onea0_finite(c.ao)&&qcm_onea0_finite3(c.emission)&&qcm_onea0_finite(c.gate)&&qcm_onea0_finite(c.height)&&qcm_onea0_finite(c.height_complement)
        &&qcm_onea0_finite4(c.eager_compound)&&qcm_onea0_finite3(c.compound_rgb)&&qcm_onea0_finite(c.compound_thickness)
        &&qcm_onea0_finite(c.compound_shape)&&qcm_onea0_finite(c.compound_back)&&qcm_onea0_finite3(c.latent_side)
        &&qcm_onea0_finite(c.dirt_amount)&&qcm_onea0_finite3(c.cd)&&qcm_onea0_finite3(c.f0);
}