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
SurfaceLitAttributes evaluate_material(Surface s) {
    if (params.full_profile!=0u) { SurfaceLitAttributes rejected = surface_lit_defaults(s); rejected.material_valid=false; return rejected; }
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