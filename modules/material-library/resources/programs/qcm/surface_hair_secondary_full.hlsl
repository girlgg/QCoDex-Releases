// Query the actual bound views; authored metadata remains independently qualified.
uint2 hairsec_noise_dimensions() {
    uint width, height, layers, levels;
    source_noise_texture.GetDimensions(0u, width, height, layers, levels);
    return uint2(width, height);
}
uint2 hairsec_visibility_dimensions() {
    uint width, height, layers, levels;
    engine_preparation_local_visibility.GetDimensions(0u, width, height, layers, levels);
    return uint2(width, height);
}
uint hairsec_environment_levels() {
    uint width, height, levels;
    environment_specular.GetDimensions(0u, width, height, levels);
    return levels;
}
// Source mip and complete-chain qualifications come from actual GPU uploads.
bool hairsec_global_sources() {
    return engine_brdf_energy_has_source_mip(0u) && engine_brdf_energy_has_source_mip_chain()
        && engine_source_noise_has_source_mip(0u) && engine_source_noise_has_source_mip_chain();
}
// Own 2e3c 16c bounded C/S/G/normal slice. SurfaceLit remains preview lighting.
// Independent secondary UV/basis are authored preview endpoints, not native varyings.
// First roles: C/N/Gate/Side/Control; later: C/N/Gate/Side/Mask/Control.
// Native first-layer branch bypasses T74/T76 weight modification.
uint hairsec_role(uint layer, uint role) {
    uint packed = select(layer==1u, params.l1_native_roles.x, params.l0_native_roles.x);
    if (layer==0u && role==4u) { return 15u; }
    uint ordinal = select(layer==0u && role==5u, 4u, role);
    return (packed>>(ordinal*4u))&15u;
}
bool hairsec_required(uint layer, uint role) { return qcm_bank9_resident(hairsec_role(layer,role)); }
bool hairsec_optional(uint layer, uint role) {
    uint index = hairsec_role(layer,role); return index==15u || qcm_bank9_resident(index);
}

// Legacy preview slot defaults are display policy, not native missing inputs.
// Keep the original generated-helper texturing toggle; strict source uses raw bank.
float4 hairsec_preview_sample(uint layer, uint role, float2 uv) {
    precise float4 sampled = qcm_bank9_bias(hairsec_role(layer,role),uv,0.0);
    precise float4 fallback = select(role==1u, float4(0.0, 0.5, 1.0, 0.5), ((float4)(1.0)));
    return select(frame.light_count.y!=0u, sampled, fallback);
}

struct HairsecUv { float2 value; bool valid; };
HairsecUv HairsecUv_make(float2 value, bool valid) { HairsecUv result_struct = {value, valid}; return result_struct; }
struct HairsecLocal { float3 rgb; float s; float g; float2 xy; float o; bool valid; };
HairsecLocal HairsecLocal_make(float3 rgb, float s, float g, float2 xy, float o, bool valid) { HairsecLocal result_struct = {rgb, s, g, xy, o, valid}; return result_struct; }
bool hairsec_finite(float v) { return (asuint(v)&0x7f800000u)!=0x7f800000u; }
bool hairsec_finite2(float2 v) { return hairsec_finite(v.x)&&hairsec_finite(v.y); }
bool hairsec_finite3(float3 v) { return hairsec_finite2(v.xy)&&hairsec_finite(v.z); }
bool hairsec_finite4(float4 v) { return hairsec_finite3(v.xyz)&&hairsec_finite(v.w); }
float3 hairsec_packed3(uint w) {
    return float3(float2(f16tof32(((w<<4u)&32752u) & 65535u), f16tof32(((w<<4u)&32752u) >> 16u)).x, float2(f16tof32(((w>>7u)&32752u) & 65535u), f16tof32(((w>>7u)&32752u) >> 16u)).x, float2(f16tof32(((w>>22u)<<5u) & 65535u), f16tof32(((w>>22u)<<5u) >> 16u)).x);
}
float3 hairsec_tint(uint4 words, uint4 r88, uint scope, uint instance_word) {
    precise float3 tint = float3(float(r88.x&255u), float((r88.x>>8u)&255u), float((r88.x>>16u)&255u))*0.003921568859368563;
    // Own SSA927..950: EXEC bit25 / t8 scope bit3; U32 is never transported as F32.
    if ((words.y&33554432u)!=0u && (scope&8u)!=0u) { tint=hairsec_packed3(instance_word); }
    return tint;
}
HairsecUv hairsec_uv(uint4 words, uint4 r89, float2 primary, float2 secondary, uint scope, uint instance_offset) {
    precise float2 uv = primary;
    if ((words.x&2097152u)!=0u) { uv=secondary; } // own SSA1177/1178
    precise float2 offset = float2(f16tof32((words.w) & 65535u), f16tof32((words.w) >> 16u));
    if ((words.y&67108864u)!=0u && (scope&4u)!=0u) { offset=float2(f16tof32((instance_offset) & 65535u), f16tof32((instance_offset) >> 16u)); }
    precise float2 scale = hairsec_packed3(words.z).xy;
    precise float angle0 = hairsec_packed3(words.z).z;
    precise float2 scroll = float2(f16tof32((r89.z) & 65535u), f16tof32((r89.z) >> 16u)); precise float2 centring = float2(f16tof32((r89.w) & 65535u), f16tof32((r89.w) >> 16u));
    precise float spin = float2(f16tof32((r89.y) & 65535u), f16tof32((r89.y) >> 16u)).y; precise float time = params.uv_time;
    // Original mandatory SSA1285..1297, even when scroll/spin are zero.
    precise float sx = time*scroll.x; precise float sy = time*scroll.y; precise float sa = time*spin;
    precise float ox = frac(sx)+offset.x; precise float oy = frac(sy)+offset.y;
    precise float ar = frac(sa)*6.2831854820251465; precise float angle = ar+angle0;
    precise float sine = sin(angle); precise float cosine = cos(angle); precise float minus_sine = -0.0-sine;
    precise float cx = uv.x+-0.5; precise float cy = uv.y+-0.5;
    precise float px = cx*centring.x; precise float py = cy*centring.y;
    precise float bx = px+0.5; precise float by = py+0.5;
    precise float x = bx*scale.x; precise float y = by*scale.y;
    precise float rx = x*cosine; precise float ry = x*sine;
    precise float vx = mad(minus_sine,y,rx); precise float vy = mad(cosine,y,ry);
    precise float2 result = float2(ox+vx, oy+vy);
    bool valid = hairsec_finite2(uv)&&hairsec_finite2(offset)&&hairsec_finite2(scale)
        &&all(scale>((float2)(0.0)))&&hairsec_finite(angle0)&&hairsec_finite2(scroll)
        &&hairsec_finite2(centring)&&hairsec_finite(spin)&&hairsec_finite(time)
        &&hairsec_finite(sx)&&hairsec_finite(sy)&&hairsec_finite(sa)
        &&hairsec_finite(ox)&&hairsec_finite(oy)&&hairsec_finite(ar)&&hairsec_finite(angle)
        &&hairsec_finite(sine)&&hairsec_finite(cosine)&&hairsec_finite(px)&&hairsec_finite(py)
        &&hairsec_finite(bx)&&hairsec_finite(by)&&hairsec_finite(x)&&hairsec_finite(y)
        &&hairsec_finite(rx)&&hairsec_finite(ry)&&hairsec_finite(vx)&&hairsec_finite(vy)&&hairsec_finite2(result);
    // Invalid coordinate carrier is address safety, not a successful UV fallback.
    return HairsecUv_make(select(valid, result, ((float2)(0.0))),valid);
}
HairsecLocal hairsec_local(uint4 words, uint4 r86, float3 tint, float4 c, float4 n, float4 basis) {
    // Selected FLAGS7/8 true, FLAGS12/29/30/31 false. Own basic SSA1911..1925.
    precise float3 tr = tint*tint; precise float3 tm = tr-((float3)(1.0));
    precise float3 tk = ((float3)(1.0))+1.0*tm; precise float3 rgb = tk*c.rgb;
    precise float s_mul = c.a*float(r86.x&255u); precise float s_add = s_mul+float((r86.x>>8u)&255u);
    precise float sval = s_add*0.003921568393707275;
    precise float strength = float((r86.y>>16u)&255u)*0.003921568393707275;
    precise float g_mul = n.r*float(r86.y&255u); precise float g_add = g_mul+float((r86.y>>8u)&255u);
    precise float gval = g_add*0.003921568393707275;
    precise float ng = n.g+-0.5; precise float na = n.a+-0.5;
    precise float sg = ng*strength; precise float sa = na*strength;
    precise float og = sg+0.5; precise float oa = sa+0.5;
    precise float tg = og*2.0; precise float ta = oa*2.0;
    precise float u = tg+-1.0; precise float v = ta+-1.0;
    precise float localx = (u+v)*0.5; precise float localy = (u-v)*0.5;
    precise float z0 = 1.0-abs(localx); precise float localz = z0-abs(localy);
    precise float3 local = float3(localx, localy, localz); precise float norm = dot(local,local);
    precise float inv = rsqrt(norm); precise float nx = localx*inv; precise float ny = localy*inv;
    precise float4 selected_basis = float4(1.0, 0.0, 0.0, 1.0);
    if ((words.x&2097152u)!=0u) { selected_basis=basis; }
    // Own SSA2014/2015. This is independent of UV sin/cos.
    precise float2 xy = float2(dot(float2(nx, ny),selected_basis.xy), dot(float2(nx, ny),selected_basis.zw));
    bool valid = hairsec_finite3(tint)&&all(tint>=((float3)(0.0)))&&hairsec_finite4(c)&&hairsec_finite4(n)
        &&hairsec_finite3(tr)&&hairsec_finite3(tm)&&hairsec_finite3(tk)&&hairsec_finite3(rgb)
        &&hairsec_finite(s_mul)&&hairsec_finite(s_add)&&hairsec_finite(sval)
        &&hairsec_finite(g_mul)&&hairsec_finite(g_add)&&hairsec_finite(gval)&&hairsec_finite(strength)
        &&hairsec_finite(ng)&&hairsec_finite(na)&&hairsec_finite(sg)&&hairsec_finite(sa)
        &&hairsec_finite(og)&&hairsec_finite(oa)&&hairsec_finite(tg)&&hairsec_finite(ta)
        &&hairsec_finite(u)&&hairsec_finite(v)&&hairsec_finite3(local)&&hairsec_finite(norm)&&norm>0.0
        &&hairsec_finite(inv)&&hairsec_finite2(float2(nx, ny))&&hairsec_finite4(selected_basis)&&hairsec_finite2(xy);
    return HairsecLocal_make(rgb,sval,gval,xy,n.b,valid);
}
SurfaceLitAttributes hairsec_legacy(Surface s) {
    SurfaceLitAttributes a = surface_lit_defaults(s);
    // UV transform is explicitly authored; it does not reconstruct packed VS %203.
    precise float2 secondary_mul = s.uv*params.secondary_uv_scale;
    precise float2 secondary = secondary_mul+params.secondary_uv_offset;
    HairsecUv p0 = hairsec_uv(params.constant_registers[85],params.constant_registers[89],s.uv,secondary,params.instance_scope_flags.x,params.instance_uv_offsets.x);
    HairsecUv p1 = hairsec_uv(params.constant_registers[96],params.constant_registers[100],s.uv,secondary,params.instance_scope_flags.y,params.instance_uv_offsets.y);
    // Original gate is at primary UV and before EXEC13. All implicit samples
    // precede the first varying rejection; no gate is replaced by white.
    precise float gate0 = hairsec_preview_sample(0u,2u,s.uv).r;
    precise float4 c0 = hairsec_preview_sample(0u,0u,p0.value); precise float4 n0 = hairsec_preview_sample(0u,1u,p0.value);
    precise float gate1 = hairsec_preview_sample(1u,2u,s.uv).r;
    precise float4 c1 = hairsec_preview_sample(1u,0u,p1.value); precise float4 n1 = hairsec_preview_sample(1u,1u,p1.value);
    precise float weight0 = s.color.r*gate0; precise float weight1 = s.color.g*gate1;
    precise float3 tint0 = hairsec_tint(params.constant_registers[85],params.constant_registers[88],params.instance_scope_flags.x,params.instance_tint_words.x);
    precise float3 tint1 = hairsec_tint(params.constant_registers[96],params.constant_registers[99],params.instance_scope_flags.y,params.instance_tint_words.y);
    bool valid = params.source_inputs_origin==1u&&params.secondary_inputs_origin==1u&&params.runtime_layer_count==2u
        &&hairsec_required(0u,0u)&&hairsec_required(0u,1u)&&hairsec_required(0u,2u)
        &&hairsec_required(1u,0u)&&hairsec_required(1u,1u)&&hairsec_required(1u,2u)
        &&frame.light_count.y!=0u&&p0.valid&&p1.valid&&hairsec_finite2(secondary_mul)&&hairsec_finite2(secondary)
        &&hairsec_finite4(s.color)&&hairsec_finite(weight0)&&hairsec_finite(weight1)
        &&hairsec_finite(gate0)&&hairsec_finite(gate1)&&hairsec_finite3(params.color_factor.xyz);
    HairsecLocal acc = hairsec_local(params.constant_registers[85],params.constant_registers[86],tint0,c0,n0,params.secondary_normal_basis);
    valid=valid&&acc.valid;
    if (weight1>=0.003921568859368563) {
        HairsecLocal next = hairsec_local(params.constant_registers[96],params.constant_registers[97],tint1,c1,n1,params.secondary_normal_basis);
        valid=valid&&next.valid;
        // Own mode0 SSA2183..2194, followed by aux3 SSA2288 -> latch.
        precise float3 dr = next.rgb-acc.rgb; precise float3 wr = weight1*dr; acc.rgb=wr+acc.rgb;
        precise float ds = next.s-acc.s; precise float ws = weight1*ds; acc.s=ws+acc.s;
        valid=valid&&hairsec_finite3(dr)&&hairsec_finite3(wr)&&hairsec_finite3(acc.rgb)
            &&hairsec_finite(ds)&&hairsec_finite(ws)&&hairsec_finite(acc.s);
        // Original aux3 retains first-layer G/XY/O; secondary Dot2 still ran.
    }
    // Own post-loop SSA2758..2764 z-shape, then explicit Surface/TBN preview.
    precise float xy2 = dot(acc.xy,acc.xy); precise float zscale = xy2*0.6000000238418579; precise float z = 1.0-zscale;
    precise float3 local = float3(acc.xy, z); precise float norm = dot(local,local);
    precise float worldnorm = dot(s.world_normal,s.world_normal); precise float tangentnorm = dot(s.world_tangent.xyz,s.world_tangent.xyz);
    valid=valid&&hairsec_finite(xy2)&&hairsec_finite(zscale)&&hairsec_finite(z)&&hairsec_finite(norm)&&norm>0.0
        &&hairsec_finite3(s.world_normal)&&hairsec_finite4(s.world_tangent)&&hairsec_finite(worldnorm)&&worldnorm>0.0
        &&hairsec_finite(tangentnorm)&&tangentnorm>0.0;
    a.material_valid=valid;
    if (valid) {
        a.albedo=acc.rgb*params.color_factor.rgb; a.reflectance=acc.s; a.smoothness=acc.g; a.occlusion=acc.o;
        a.normal=mat_apply_normal(s,local*rsqrt(norm),1.0);
        // Original E is disabled by both selected FLAGS9. Opaque primary preview,
        // original deb7 coverage and native Target1/SSS are separate unresolved paths.
        a.emissive=((float3)(0.0)); a.opacity=1.0;
        a.material_valid=hairsec_finite3(a.albedo)&&hairsec_finite3(a.normal);
    }
    return a;
}


// Full own16c finite material caller. Resource acquisition policies are labelled
// authored preview cuts; formulas belong to original PS2e3c, not surface_lit GGX.
struct Hair16Post { uint issues; float3 color; float3 emission; float height; float complement; };
Hair16Post Hair16Post_make(uint issues, float3 color, float3 emission, float height, float complement) { Hair16Post result_struct = {issues, color, emission, height, complement}; return result_struct; }
Hair16Post hair16_post(float3 color, float height_sample) {
    uint i = 0u;
    // Own R8.y bit2 is set; original prefix R5 and height arithmetic execute.
    precise float4 r36 = asfloat(params.constant_registers[36]);
    precise float base = select(r36.x>=0.0, r36.x, params.scene23_x);
    precise float scale = r36.y; precise float attenuation = 1.0;
    if ((params.constant_registers[8].z&268435456u)!=0u) {
        precise float difference = params.instance_height.x-params.scene23_x;
        precise float shifted = difference+base; precise float product = shifted*params.instance_height.y;
        base=product+params.scene23_x;
        scale=scale*params.instance_height.y; attenuation=params.instance_height.y;
        if (!hairsec_finite(difference)||!hairsec_finite(shifted)||!hairsec_finite(product)) { i|=qcm_hair_2e3c_issue_nonfinite; }
    }
    precise float inverse = 1.0-attenuation; precise float complement = qcm_hair_2e3c_sat(inverse);
    precise float height_product = scale*height_sample; precise float height = height_product+base;
    precise float3 c = color; precise float3 e = ((float3)(0.0)); // both own FLAGS9 clear, after the real loop
    uint low8 = params.instance_prefix_flags&255u;
    // Keep the original exact low8 U32->F32->U32 transport, separate from flags.
    uint converted = uint(float(low8));
    if ((converted&6u)==6u && (params.constant_registers[8].y&32u)!=0u) {
        precise float3 overlay = params.scene20_color_weight.xyz; precise float weight = params.scene20_color_weight.w;
        if ((params.scene20_flags&16u)!=0u) { precise float3 d = overlay-e; precise float3 p = d*weight; e=p+e; if (!hairsec_finite3(d)||!hairsec_finite3(p)) { i|=qcm_hair_2e3c_issue_nonfinite; } }
        if ((params.scene20_flags&32u)!=0u) { precise float3 d = overlay-c; precise float3 p = d*weight; c=p+c; if (!hairsec_finite3(d)||!hairsec_finite3(p)) { i|=qcm_hair_2e3c_issue_nonfinite; } }
    }
    precise float2 half_e = float2(f16tof32((params.instance_packet.x) & 65535u), f16tof32((params.instance_packet.x) >> 16u));
    precise float eblue = float2(f16tof32((params.instance_packet.y) & 65535u), f16tof32((params.instance_packet.y) >> 16u)).x;
    e=float3(half_e, eblue)*e; // original unconditional E gains
    precise float3 tint = hairsec_packed3(params.instance_packet.z);
    precise float scalar = float2(f16tof32((params.instance_packet.w) & 65535u), f16tof32((params.instance_packet.w) >> 16u)).x;
    bool selected = (params.instance_mask&(1u<<(params.instance_bit_index&31u)))!=0u;
    if (selected && asfloat(params.constant_registers[77].w)==0.0) {
        precise float3 product = tint*c; c=product*scalar;
        if (!hairsec_finite3(product)) { i|=qcm_hair_2e3c_issue_nonfinite; }
    }
    if (!hairsec_finite4(r36)||!hairsec_finite(params.scene23_x)||!hairsec_finite2(params.instance_height)
        ||!hairsec_finite(height_sample)||!hairsec_finite(base)||!hairsec_finite(scale)||!hairsec_finite(inverse)
        ||!hairsec_finite(height_product)||!hairsec_finite(height)||!hairsec_finite3(c)||!hairsec_finite3(e)
        ||!hairsec_finite3(tint)||!hairsec_finite(scalar)||!hairsec_finite2(half_e)||!hairsec_finite(eblue)
        ||!hairsec_finite4(params.scene20_color_weight)) { i|=qcm_hair_2e3c_issue_nonfinite; }
    // Own bit29set skips the complete wet/decal region %2846..%3624.
    if ((params.constant_registers[8].x&536870912u)==0u || ((params.constant_registers[8].x>>7u)&7u)!=1u) { i|=qcm_hair_2e3c_issue_profile; }
    return Hair16Post_make(i,c,e,height,complement);
}
qcm_Hair16cSide hair16_side(qcm_Hair16cProfile q, uint layer, float3 c, float4 side, float4 control, bool sampled) {
    bool later = layer==1u;
    uint4 words = select(later, params.constant_registers[96], params.constant_registers[85]);
    uint4 r86 = select(later, params.constant_registers[97], params.constant_registers[86]);
    uint4 r87 = select(later, params.constant_registers[98], params.constant_registers[87]);
    uint4 r90 = select(later, params.constant_registers[101], params.constant_registers[90]);
    uint4 r93 = select(later, params.constant_registers[104], params.constant_registers[93]);
    return qcm_hair16c_side(q,qcm_Hair16cSideInputs_make(qcm_Hair2e3cWordInput_make(true,layer),
        qcm_Hair2e3cWordsInput_make(true,words),qcm_Hair2e3cWordsInput_make(true,r86),qcm_Hair2e3cWordsInput_make(true,r87),
        qcm_Hair2e3cWordsInput_make(true,r90),qcm_Hair2e3cWordsInput_make(true,r93),qcm_Hair2e3cVec3Input_make(sampled,c),
        qcm_Hair2e3cVec4Input_make(sampled,side),qcm_Hair2e3cQualification_make(sampled,sampled),
        qcm_Hair2e3cVec4Input_make(sampled,control),qcm_Hair2e3cQualification_make(sampled,sampled)));
}
qcm_Hair2e3cMainInputs hair16_main_input(bool source, float4 lut) {
    bool provided = params.own_origin==1u;
    return qcm_Hair2e3cMainInputs_make(qcm_Hair2e3cScalarInput_make(provided,params.main_control.x),
        qcm_Hair2e3cVec3Input_make(provided,params.main_direction),qcm_Hair2e3cVec3Input_make(provided,params.main_radiance),
        qcm_Hair2e3cScalarInput_make(provided,params.scene30.x),qcm_Hair2e3cIntInput_make(provided,params.main_smoothness_mode),
        qcm_Hair2e3cScalarInput_make(provided,params.main_control.y),qcm_Hair2e3cVec3Input_make(provided,params.main_visibility),
        qcm_Hair2e3cQualification_make(provided,provided),qcm_Hair2e3cVec4Input_make(source,lut),qcm_Hair2e3cQualification_make(source,source));
}

// Native %1481 -> %1522; selector4 is the layer ordinal and5 is literal1.
float hair16_weight(uint flags, uint layer, float4 color, float gate, float mask) {
    uint selected = (flags>>4u)&7u;
    if (selected==4u) { selected=layer; }
    precise float channel = 1.0;
    switch (selected) {
        case 0u:{channel=color.x; break; } case 1u:{channel=color.y; break; }
        case 2u:{channel=color.z; break; } case 3u:{channel=color.w; break; }
        default:{ break; }
    }
    precise float weight = channel*gate;
    if (layer!=0u && (flags&1024u)!=0u) {
        precise float threshold = select(mask>asfloat(0x3f008081u), 1.0, 0.0);
        weight=weight*select((flags&8388608u)!=0u, threshold, mask);
    }
    return weight;
}
SurfaceLitAttributes evaluate_material(Surface s) {
    if (params.full_profile==0u) { return hairsec_legacy(s); }
    SurfaceLitAttributes a = surface_lit_defaults(s); a.material_valid=false;
    bool authored = params.own_origin==1u;
    bool asset = engine_source_record_validated() && qcm_bank9_source_mips(0u);
    bool sampler_ready = params.own_sampler_origin==1u;
    bool same_quad = params.own_quad_origin==1u;
    bool identity = engine_source_record_validated();
    qcm_Hair2e3cQualification sem = qcm_Hair2e3cQualification_make(authored,authored);
    qcm_Hair16cProfile profile = qcm_hair16c_profile(qcm_Hair16cProfileInputs_make(qcm_Hair2e3cQualification_make(identity,identity),
        qcm_Hair2e3cWordInput_make(params.source_inputs_origin==1u,params.runtime_layer_count),
        qcm_Hair2e3cWordsInput_make(identity,params.constant_registers[8]),qcm_Hair2e3cWordsInput_make(identity,params.constant_registers[9]),
        qcm_Hair2e3cWordsInput_make(identity,params.constant_registers[10]),qcm_Hair2e3cWordsInput_make(identity,params.constant_registers[85]),
        qcm_Hair2e3cWordsInput_make(identity,params.constant_registers[86]),qcm_Hair2e3cWordsInput_make(identity,params.constant_registers[88]),
        qcm_Hair2e3cWordsInput_make(identity,params.constant_registers[93])));
    precise float2 secondary_mul = s.uv*params.secondary_uv_scale;
    precise float2 secondary = secondary_mul+params.secondary_uv_offset;
    HairsecUv uv0 = hairsec_uv(params.constant_registers[85],params.constant_registers[89],s.uv,secondary,params.instance_scope_flags.x,params.instance_uv_offsets.x);
    HairsecUv uv1 = hairsec_uv(params.constant_registers[96],params.constant_registers[100],s.uv,secondary,params.instance_scope_flags.y,params.instance_uv_offsets.y);
    // All implicit sites and coarse producers precede the first varying reject.
    // Layer1's actual threshold branch uses the explicitly authored Grad policy.
    precise float2 uv1dx = ddx_coarse(uv1.value); precise float2 uv1dy = ddy_coarse(uv1.value);
    precise float gate0 = qcm_bank9_bias(hairsec_role(0u,2u),s.uv,0.0).r;
    precise float4 c0 = qcm_bank9_bias(hairsec_role(0u,0u),uv0.value,0.0); precise float4 n0 = qcm_bank9_bias(hairsec_role(0u,1u),uv0.value,0.0);
    precise float4 side0 = qcm_bank9_bias(hairsec_role(0u,3u),uv0.value,0.0); precise float4 control0 = qcm_bank9_bias(hairsec_role(0u,5u),uv0.value,0.0);
    precise float gate1 = qcm_bank9_bias(hairsec_role(1u,2u),s.uv,0.0).r;
    precise float height = qcm_bank9_bias(params.prefix_native_roles.x&15u,s.uv,0.0).r;
    qcm_Hair2e3cFrame frame_basis = qcm_hair_2e3c_frame(profile.base,qcm_Hair2e3cFrameInputs_make(
        qcm_Hair2e3cVec3Input_make(authored,s.raw_world_normal),qcm_Hair2e3cVec4Input_make(authored,s.world_tangent),
        authored,s.front_facing,sem));
    precise float3 ngdx = ddx_coarse(frame_basis.ng); precise float3 ngdy = ddy_coarse(frame_basis.ng);
    // Native first body enters directly with Gate*COLOR; only later layers
    // apply FLAGS10/23 T74 before the threshold. First RGB is initialized directly.
    precise float mask1 = qcm_bank9_bias(hairsec_role(1u,4u),uv1.value,0.0).r;
    precise float weight0 = hair16_weight(params.constant_registers[85].x,0u,s.color,gate0,1.0);
    precise float weight1 = hair16_weight(params.constant_registers[96].x,1u,s.color,gate1,mask1);
    precise float3 tint0 = hairsec_tint(params.constant_registers[85],params.constant_registers[88],params.instance_scope_flags.x,params.instance_tint_words.x);
    HairsecLocal acc = hairsec_local(params.constant_registers[85],params.constant_registers[86],tint0,c0,n0,params.secondary_normal_basis);
    bool sample0 = asset&&sampler_ready&&uv0.valid&&hairsec_required(0u,0u)&&hairsec_required(0u,1u)
        &&hairsec_optional(0u,3u)&&hairsec_optional(0u,5u);
    qcm_Hair16cSide first_side = hair16_side(profile,0u,acc.rgb,side0,control0,sample0);
    uint layer_issues = first_side.issues;
    bool valid = hairsec_required(0u,2u)&&hairsec_required(1u,2u)
        &&hairsec_optional(1u,4u)
        &&qcm_bank9_resident(params.prefix_native_roles.x&15u)&&acc.valid&&uv0.valid&&uv1.valid&&hairsec_finite2(secondary_mul)&&hairsec_finite2(secondary)
        &&hairsec_finite4(s.color)&&hairsec_finite(weight0)&&hairsec_finite(weight1)&&hairsec_finite(gate0)&&hairsec_finite(gate1)
        &&hairsec_finite2(uv1dx)&&hairsec_finite2(uv1dy);
    if (weight1>=asfloat(0x3b808081u)) {
        precise float4 c1 = qcm_bank9_grad(hairsec_role(1u,0u),uv1.value,uv1dx,uv1dy);
        precise float4 n1 = qcm_bank9_grad(hairsec_role(1u,1u),uv1.value,uv1dx,uv1dy);
        precise float4 side1 = qcm_bank9_grad(hairsec_role(1u,3u),uv1.value,uv1dx,uv1dy);
        precise float3 tint1 = hairsec_tint(params.constant_registers[96],params.constant_registers[99],params.instance_scope_flags.y,params.instance_tint_words.y);
        HairsecLocal next = hairsec_local(params.constant_registers[96],params.constant_registers[97],tint1,c1,n1,params.secondary_normal_basis);
        qcm_Hair16cSide second_side = hair16_side(profile,1u,next.rgb,side1,((float4)(0.0)),asset&&sampler_ready&&uv1.valid&&hairsec_required(1u,0u)&&hairsec_required(1u,1u)&&hairsec_optional(1u,3u));
        layer_issues|=second_side.issues; valid=valid&&next.valid;
        precise float3 dr = next.rgb-acc.rgb; precise float3 wr = weight1*dr; acc.rgb=wr+acc.rgb;
        precise float ds = next.s-acc.s; precise float ws = weight1*ds; acc.s=ws+acc.s;
        valid=valid&&hairsec_finite3(dr)&&hairsec_finite3(wr)&&hairsec_finite3(acc.rgb)&&hairsec_finite(ds)&&hairsec_finite(ws)&&hairsec_finite(acc.s);
        // Own aux3 keeps G/XY/O and side/coat/control after next was calculated.
    }
    Hair16Post post = hair16_post(acc.rgb,height);
    precise float xy2 = dot(acc.xy,acc.xy); precise float zscale = xy2*asfloat(0x3f19999au); precise float z = 1.0-zscale;
    qcm_Hair2e3cVec3 ln = qcm_hair_2e3c_normalize(float3(acc.xy, z));
    precise float3 from_z = ln.value.z*frame_basis.signed_normal; precise float3 from_x = ln.value.x*frame_basis.tangent;
    precise float3 base_normal = from_x+from_z; precise float3 from_y = ln.value.y*frame_basis.bitangent;
    qcm_Hair2e3cVec3 mapped = qcm_hair_2e3c_normalize(base_normal+from_y);
    qcm_Hair2e3cLocalSurface surface = qcm_hair16c_response(profile,first_side,qcm_Hair2e3cVec3Input_make(authored,post.color),
        qcm_Hair2e3cScalarInput_make(authored,acc.s),qcm_Hair2e3cScalarInput_make(authored,acc.g),
        qcm_Hair2e3cVec3Input_make(authored,mapped.value),qcm_Hair2e3cScalarInput_make(authored,acc.o),
        qcm_Hair2e3cScalarInput_make(authored,1.0),qcm_Hair2e3cScalarInput_make(authored,first_side.mark),sem);
    qcm_Hair2e3cFilter filtered = qcm_hair_2e3c_filter(surface,frame_basis,qcm_Hair2e3cFilterInputs_make(
        qcm_Hair2e3cVec3Input_make(same_quad,ngdx),qcm_Hair2e3cVec3Input_make(same_quad,ngdy),
        qcm_Hair2e3cScalarInput_make(authored,params.camera9_z),qcm_Hair2e3cQualification_make(same_quad,same_quad)));
    precise float3 position = (s.world_position-frame.camera_exposure.xyz)*params.position_scale;
    qcm_Hair2e3cVec3Input position_input = qcm_Hair2e3cVec3Input_make(authored,position);
    qcm_Hair2e3cView view = qcm_hair_2e3c_view(surface,position_input,sem);
    precise float nvdx = ddx_coarse(view.nv); precise float nvdy = ddy_coarse(view.nv);
    // Four original source35 Loads are mandatory even if later Random is unused.
    bool noise_ok = params.noise_origin==1u&&hairsec_global_sources();
    noise_ok=noise_ok&&engine_source_noise_is_resident();
    uint2 noise_size = hairsec_noise_dimensions(); uint noise_layers = engine_source_noise_view_info().z;
    if (any(noise_size!=((uint2)(128u))) || noise_layers!=64u || !hairsec_finite(params.noise_phase)
        || params.noise_phase<0.0 || params.noise_phase>=4294967296.0
        || !hairsec_finite4(s.fragment_position) || any(s.fragment_position.xy<((float2)(0.0)))
        || any(s.fragment_position.xy>=((float2)(2147483648.0)))) { noise_ok=false; }
    // Integer conversions are performed only after domain validation; this is a
    // resource-address failure branch, never a successful zero Random fallback.
    if (noise_ok) {
        int2 pixel = ((int2)(s.fragment_position.xy)); precise float2 fp = ((float2)(pixel));
        for(uint n = 0u;n<4u;n+=1u) {
            precise float dx = float(n)*asfloat(0x42c13faau); precise float dy = float(n)*asfloat(0x4291e10eu);
            precise float sx = fp.x+dx; precise float sy = fp.y+dy;
            precise float rx = sx%128.0; precise float ry = sy%128.0; precise float layer = params.noise_phase%64.0;
            precise float4 actual_noise = source_noise_texture.Load(int4(int2(int(rx), int(ry)), int(uint(layer)), 0));
            noise_ok=noise_ok&&hairsec_finite(dx)&&hairsec_finite(dy)&&hairsec_finite(sx)&&hairsec_finite(sy)&&hairsec_finite4(actual_noise);
        }
    }
    // Nothing below has implicit samples or derivative operations.
    if (params.full_profile!=1u || !authored || !same_quad || !asset || !sampler_ready || !noise_ok
        || params.secondary_inputs_origin!=1u || params.source_inputs_origin!=1u || !valid || frame.light_count.y==0u
        || profile.issues!=0u || frame_basis.issues!=0u || layer_issues!=0u || post.issues!=0u || ln.issues!=0u || mapped.issues!=0u
        || surface.issues!=0u || filtered.issues!=0u || view.issues!=0u || !hairsec_finite(params.position_scale) || params.position_scale<=0.0
        || !hairsec_finite(xy2)||!hairsec_finite(zscale)||!hairsec_finite(z)||!hairsec_finite3(from_z)||!hairsec_finite3(from_x)
        ||!hairsec_finite3(base_normal)||!hairsec_finite3(from_y)||!hairsec_finite(nvdx)||!hairsec_finite(nvdy)
        || params.scene24_flags!=0u || params.local_count>1u) { return a; }
    qcm_Hair2e3cSLightingQualification lq = qcm_Hair2e3cSLightingQualification_make(0u,1u,params.scene24_flags);
    qcm_Hair2e3cSLocal local = qcm_Hair2e3cSLocal_make(first_side.issues,first_side.controls,first_side.layer_mfp);
    qcm_Hair2e3cSAxes axes = qcm_hair_2e3c_s_axes(profile.s,frame_basis,surface,local);
    qcm_Hair2e3cVec3 mfp = qcm_hair_2e3c_s_mfp(profile.s,surface,local,sem);
    qcm_Hair2e3cSMaterial material = qcm_hair16c_material(profile,first_side,qcm_Hair2e3cVec3Input_make(authored,post.emission),sem);
    qcm_Hair2e3cFrontInputs front_input = qcm_Hair2e3cFrontInputs_make(qcm_Hair2e3cVec3Input_make(authored,params.self_visibility.xyz),
        qcm_Hair2e3cScalarInput_make(authored,params.self_visibility.w),qcm_Hair2e3cVec3Input_make(authored,params.irradiance),
        qcm_Hair2e3cVec3Input_make(authored,params.highlight_direction),qcm_Hair2e3cScalarInput_make(authored,params.scene42_y),
        qcm_Hair2e3cScalarInput_make(authored,params.scene30.x),qcm_Hair2e3cScalarInput_make(authored,params.scene30.y),
        qcm_Hair2e3cIntInput_make(authored,params.scene30_w),qcm_Hair2e3cIntInput_make(authored,params.scene724_x),sem);
    qcm_Hair2e3cVec3 front = qcm_hair_2e3c_front_producer(surface,frame_basis,front_input);
    qcm_Hair2e3cVec3 back = qcm_hair_2e3c_s_back_direction(surface,axes,qcm_Hair2e3cVec3Input_make(authored,view.away),sem);
    qcm_Hair2e3cSIrradiancePair irrad_pair = qcm_hair_2e3c_s_irradiance_pair(profile.s,surface,frame_basis,front_input,back,front);
    qcm_Hair2e3cScalar kd = qcm_hair_2e3c_probe_k16(frame_basis,position_input,qcm_Hair2e3cProbeInputs_make(
        qcm_Hair2e3cScalarInput_make(authored,params.entity_gain.z),qcm_Hair2e3cVec4Input_make(authored,params.probe_position_radius),
        authored,params.probe_packed_position,qcm_Hair2e3cVec3Input_make(authored,params.scene196),qcm_Hair2e3cVec4Input_make(authored,params.scene8),sem));
    qcm_Hair2e3cScalar ks = qcm_hair_2e3c_s_probe_gain(frame_basis,position_input,qcm_Hair2e3cSProbeInputs_make(
        qcm_Hair2e3cScalarInput_make(authored,params.entity_gain.x),qcm_Hair2e3cVec4Input_make(authored,params.probe_position_radius),
        authored,params.probe_packed_position,qcm_Hair2e3cVec3Input_make(authored,params.scene196),qcm_Hair2e3cVec4Input_make(authored,params.scene8),sem));
    qcm_HairSFrameProducerResult fprod = qcm_hair_s_frame_source_producer(qcm_HairSFrameProducerInputs_make(qcm_HairSFrameQualification_make(identity,identity),
        qcm_HairSFrameWordInput_make(identity,params.constant_registers[8].z),qcm_HairSFrameFloatInput_make(authored,view.nv),
        qcm_HairSFrameFloatInput_make(same_quad,nvdx),qcm_HairSFrameFloatInput_make(same_quad,nvdy),qcm_HairSFrameQualification_make(same_quad,same_quad),
        qcm_HairSFrameFloatInput_make(authored,params.entity_gain.y),qcm_HairSFrameFloatInput_make(authored,params.scene7.y),
        qcm_HairSFrameFloatInput_make(authored,params.scene7.z),qcm_HairSFrameQualification_make(authored,authored)));
    qcm_Hair2e3cScalar fr = qcm_hair_2e3c_s_frame_response(lq,view,qcm_Hair2e3cSFrameResponseInput_make(authored,qcm_Hair2e3cWordInput_make(true,1u),
        qcm_Hair2e3cScalarInput_make(authored,params.scene7.y),qcm_Hair2e3cScalarInput_make(authored,params.scene7.z),
        qcm_Hair2e3cScalarInput_make(authored,params.entity_gain.y),qcm_Hair2e3cScalarInput_make(same_quad,nvdx),
        qcm_Hair2e3cScalarInput_make(same_quad,nvdy),qcm_Hair2e3cScalarInput_make(authored,view.nv),sem,
        qcm_Hair2e3cQualification_make(same_quad,same_quad),sem),fprod);
    qcm_Hair2e3cUV auv = qcm_hair_2e3c_ambient_lut_uv(view,filtered);
    qcm_Hair2e3cMainGeometry geometry = qcm_hair_2e3c_main_geometry(profile.base,surface,view,filtered,hair16_main_input(false,((float4)(0.0))));
    qcm_Hair2e3cUV muv = qcm_hair_2e3c_main_lut_uv(geometry);
    precise float4 alut = brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(auv.value,engine_texture_metrics.values[9]), 0.0);
    precise float4 mlut = brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(muv.value,engine_texture_metrics.values[9]), 0.0);
    bool alut_ok = engine_brdf_energy_is_resident()&&hairsec_global_sources()&&auv.issues==0u;
    bool mlut_ok = engine_brdf_energy_is_resident()&&hairsec_global_sources()&&muv.issues==0u;
    // Real existing environment acquisition, explicitly independent from original
    // cubemap/SH scheduling. No completed reflected RGB value is hand supplied.
    if (params.reflection_source!=1u || !(frame.environment.y>0.0)) { return a; }
    precise float3 reflected = reflect(view.away,surface.normal);
    precise float levels = float(hairsec_environment_levels());
    precise float refl_lod = filtered.roughness*(levels-1.0);
    precise float3 reflection = environment_specular.SampleLevel(environment_sampler, latlong(reflected), refl_lod).rgb*frame.environment.y;
    qcm_Hair2e3cContribution ad = qcm_hair16c_ambient_d(profile.base,surface,view,filtered,front,kd,qcm_Hair2e3cAmbientInputs_make(
        qcm_Hair2e3cVec4Input_make(authored,params.entity48),qcm_Hair2e3cScalarInput_make(authored,params.scene7.x),
        qcm_Hair2e3cVec4Input_make(alut_ok,alut),qcm_Hair2e3cQualification_make(alut_ok,alut_ok)));
    qcm_Hair2e3cSAmbient ambient_s = qcm_hair16c_ambient_s(lq,profile.s,surface,view,material,irrad_pair,ks,fr,qcm_Hair2e3cSAmbientInputs_make(
        qcm_Hair2e3cVec4Input_make(authored,params.entity32),qcm_Hair2e3cScalarInput_make(authored,params.scene7.x),
        qcm_Hair2e3cVec3Input_make(authored,reflection),sem,qcm_Hair2e3cVec4Input_make(alut_ok,alut),qcm_Hair2e3cQualification_make(alut_ok,alut_ok)));
    qcm_Hair2e3cMainInputs main_input = hair16_main_input(mlut_ok,mlut);
    qcm_Hair2e3cMainWithCoat md = qcm_hair16c_main_d_with_coat(surface,view,geometry,main_input);
    qcm_Hair2e3cContribution ms = qcm_hair16c_main_s(profile.base,lq,profile.s,surface,view,filtered,axes,material,ambient_s,main_input,
        qcm_Hair2e3cSMainInputs_make(qcm_Hair2e3cScalarInput_make(authored,params.scene84.x),qcm_Hair2e3cScalarInput_make(authored,params.scene84.y),
        sem,qcm_HairSCachedQualification_make(authored,authored),qcm_HairSCachedWordInput_make(true,1u)),geometry,md.coat);
    qcm_Hair2e3cVec3 incoming_d = qcm_hair_2e3c_incoming(profile.base,ad,md.contribution);
    qcm_Hair2e3cVec3 incoming_s = qcm_hair_2e3c_s_incoming(ambient_s,ms);
    uint local_issues = 0u;
    if (params.local_count==1u) {
        if (params.local_record_origin!=1u || axes.issues!=0u || ambient_s.issues!=0u
            || any(s.fragment_position.xy<((float2)(0.0)))) { return a; }
        // Original record+48 / t11 instance+24 eligibility is an independent
        // authored U32 packet. This finite selected-record domain is explicit:
        // bit16 eligible, bit26 distance-fade clear, no instance visibility gain.
        if (params.local_record_flags!=65536u || params.local_instance_visibility_word!=0u) { return a; }
        uint record_scope = params.local_record_flags>>16u;
        uint instance_selection = ((params.local_instance_visibility_word<<1u)&2u)|1u;
        if ((record_scope&instance_selection)==0u) { return a; }
        uint2 dims = hairsec_visibility_dimensions();
        uint2 address = ((uint2)(s.fragment_position.xy))>>((uint2)(5u));
        if (any(address>=dims)) { return a; }
        uint visibility_word = asuint(engine_preparation_local_visibility.Load(int4(((int2)(address)), 0, 0)).r);
        // Source visibility class0 chooses literal1 AFTER the real record load.
        // Atlas class3/4 and other media cannot silently become unshadowed success.
        if ((visibility_word&7u)!=0u) { return a; }
        qcm_Hair16cLocalInputs li = qcm_Hair16cLocalInputs_make(sem,position,view.away,surface.normal,axes.axis_a,axes.axis_b,reflected,
            filtered.smoothness,surface.local_g,axes.anisotropy,surface.occlusion,surface.micro_override,
            surface.coat_exponent,surface.coat_amount,material.coat_color,surface.f0,surface.cd,
            asfloat(params.constant_registers[10]).xyz,asfloat(params.constant_registers[10]).w,ambient_s.phi,view.nv_raw,view.nv,
            params.local_axis,params.local_position,params.local_rgb,params.local_shape.x,params.local_shape.y,params.local_shape.z,
            params.scene30.x,surface.coverage,((float3)(1.0)),sem,params.local_medium_word,surface.extra,surface.film);
        qcm_Hair16cLocalGeometry lg = qcm_hair16c_local_geometry(li);
        precise float4 lut = brdf_energy_texture.SampleLevel(brdf_energy_sampler, engine_physical_uv(lg.lut_uv,engine_texture_metrics.values[9]), 0.0);
        qcm_Hair16cLocalLight lr = qcm_hair16c_local_response(li,lg,qcm_Hair2e3cVec4Input_make(hairsec_global_sources(),lut),
            qcm_Hair2e3cQualification_make(hairsec_global_sources(),hairsec_global_sources()));
        local_issues=lr.issues;
        if (lr.issues==0u && lr.computed) {
            // Original incoming prefix then selected local record addition order.
            incoming_d.value=incoming_d.value+lr.diffuse;
            incoming_s.value=incoming_s.value+lr.primary;
        }
    }
    qcm_Hair2e3cSAux aux = qcm_hair16c_aux(lq,surface,mfp,qcm_Hair2e3cSAuxInputs_make(qcm_Hair2e3cScalarInput_make(authored,s.fragment_position.w),
        qcm_Hair2e3cScalarInput_make(authored,params.aux_controls.x),qcm_Hair2e3cScalarInput_make(authored,params.aux_controls.y),
        qcm_Hair2e3cVec2Input_make(authored,params.aux_controls.zw),sem));
    qcm_Hair2e3cSTerminal terminal = qcm_hair16c_terminal(lq,profile.s,surface,incoming_s,incoming_d,
        qcm_Hair2e3cScalarInput_make(authored,params.entity_gain.w),aux,sem);
    uint issues = terminal.issues|axes.issues|irrad_pair.issues|material.issues|mfp.issues|local_issues;
    if (issues!=0u || !hairsec_finite3(reflection)||!hairsec_finite(refl_lod)||!hairsec_finite3(reflected)
        || !hairsec_finite4(terminal.target0)||!hairsec_finite4(terminal.target1)) { return a; }
    a.material_valid=true; a.own_available=true;
    a.albedo=surface.cd; a.reflectance=acc.s; a.smoothness=filtered.smoothness; a.normal=surface.normal;
    a.occlusion=surface.occlusion; a.emissive=material.emission; a.opacity=1.0;
    a.own_target0=terminal.target0.xyz; a.own_target1=terminal.target1.xyz; a.own_f0=surface.f0;
    a.own_mfp=mfp.value; a.own_half_mfp=aux.half_mfp; a.own_sqrt_cd=aux.sqrt_cd; a.own_aux_enabled=aux.enabled;
    // Private fields may be DCE'd; no native MRT/UAV store or SSS donor claim.
    return a;
}