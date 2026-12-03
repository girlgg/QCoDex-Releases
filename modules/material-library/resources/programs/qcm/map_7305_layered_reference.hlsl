// PS7305/pre7755 opaque preview. The file layer count selects current
// records; FLAGS/EXEC select actual inputs, UV paths and blend modes.
// Four records fit this preview ABI. Four-bit role indices address 15 bank
// slots; 15 is inactive. Actual device resource budgets remain renderer checks.
// Original frame/SamplerState/LUT/MRT services remain explicit preview policies.
qcm_7305_layered_input map_7305_layered_reference_input(Surface s, uint k) {
    qcm_7305_layered_input i = (qcm_7305_layered_input)0;
    i.base_words=params.constant_registers[85];i.base_r91=params.constant_registers[91];i.prefix=params.constant_registers[8];
    switch (k) {
    case 0u: {
        i.words=params.constant_registers[85];
        i.r86=params.constant_registers[86];
        i.r87=params.constant_registers[87];
        i.r88=params.constant_registers[88];
        i.r89=params.constant_registers[89];
        i.r90=params.constant_registers[90];
        i.r91=params.constant_registers[91];
        i.r92=params.constant_registers[92];
        i.r93=params.constant_registers[93];
        i.r95=params.constant_registers[95];
     break; }
    case 1u: {
        i.words=params.constant_registers[96];
        i.r86=params.constant_registers[97];
        i.r87=params.constant_registers[98];
        i.r88=params.constant_registers[99];
        i.r89=params.constant_registers[100];
        i.r90=params.constant_registers[101];
        i.r91=params.constant_registers[102];
        i.r92=params.constant_registers[103];
        i.r93=params.constant_registers[104];
        i.r95=params.constant_registers[106];
     break; }
    case 2u: {
        i.words=params.constant_registers[107];
        i.r86=params.constant_registers[108];
        i.r87=params.constant_registers[109];
        i.r88=params.constant_registers[110];
        i.r89=params.constant_registers[111];
        i.r90=params.constant_registers[112];
        i.r91=params.constant_registers[113];
        i.r92=params.constant_registers[114];
        i.r93=params.constant_registers[115];
        i.r95=params.constant_registers[117];
     break; }
    case 3u: {
        i.words=params.constant_registers[118];
        i.r86=params.constant_registers[119];
        i.r87=params.constant_registers[120];
        i.r88=params.constant_registers[121];
        i.r89=params.constant_registers[122];
        i.r90=params.constant_registers[123];
        i.r91=params.constant_registers[124];
        i.r92=params.constant_registers[125];
        i.r93=params.constant_registers[126];
        i.r95=params.constant_registers[128];
     break; }
    default:{return i;}
    }
    i.frame=float4(1, 0, 0, 1);
    if ((i.words.x&2097152u)!=0u) {i.frame=s.normal_transforms[0];}
    i.argb=s.color;i.raw_uv=s.uv;i.secondary_uv=s.uv_layers[1];
    // This bridge is renderer geometry, never a recovered native ViewCB.
    i.tangent=s.world_tangent.xyz;
    i.bitangent=cross(s.raw_world_normal,s.world_tangent.xyz)*s.world_tangent.w;
    i.view_dir=s.view_dir;
    i.view_dot=dot(s.view_dir,s.raw_world_normal*select(s.front_facing, 1.0, -1.0));
    return i;
}
uint4 map_7305_layered_reference_roles(uint k) {
    switch (k) {
    case 0u:{return params.l0_native_roles;}
    case 1u:{return params.l1_native_roles;}
    case 2u:{return params.l2_native_roles;}
    case 3u:{return params.l3_native_roles;}
    default:{return ((uint4)(0xffffffffu));}
    }
}
uint map_7305_layered_reference_index(uint4 roles, uint role) {
    if (role==8u) {return roles.y&15u;}
    return (roles.x>>(4u*role))&15u;
}
float4 map_7305_layered_reference_sample(uint4 roles, uint role, float2 uv) {
    return qcm_bank15_level(map_7305_layered_reference_index(roles,role),uv,0.0);
}
bool map_7305_layered_reference_resident(uint4 roles, uint role) {
    return qcm_bank15_resident(map_7305_layered_reference_index(roles,role));
}
qcm_7305_layered_state map_7305_layered_reference_state(Surface s) {
    if (params.source_mode!=0u||params.face_policy!=1u||params.weight_uses_vertex_color!=1u
        ||params.reference_frame_policy!=1u||params.reference_screen_policy!=1u||params.reference_glint_policy!=1u
        ||params.reference_weather_policy!=1u||params.reference_media_policy!=1u||params.reference_overlay_policy!=1u
        ||params.reference_lighting_policy!=1u||params.reference_sampler_policy!=1u
        ||params.layer_count<1.0||params.layer_count>4.0||floor(params.layer_count)!=params.layer_count
        ||!qcm_7305_layered_finite3(s.world_position)||!qcm_7305_layered_finite3(s.raw_world_normal)
        ||!qcm_7305_layered_finite3(s.view_dir)||!qcm_7305_layered_unorm(s.color)
        ||dot(s.raw_world_normal,s.raw_world_normal)<=0.0||dot(s.view_dir,s.view_dir)<=0.0) {
        return qcm_7305_layered_empty(false);
    }
    qcm_7305_layered_state state = qcm_7305_layered_empty(true);
    for(uint k = 0u;k<uint(params.layer_count);k+=1u) {
        qcm_7305_layered_input i = map_7305_layered_reference_input(s,k);
        // Native eagerly samples Gate before EXEC13 for each declared layer.
        uint4 roles = map_7305_layered_reference_roles(k);
        if (!map_7305_layered_reference_resident(roles,8u)) {return qcm_7305_layered_empty(false);}
        i.t81=map_7305_layered_reference_sample(roles,8u,s.uv);
        if (!qcm_7305_layered_unorm(i.t81)) {return qcm_7305_layered_empty(false);}
        if ((i.words.y&8192u)==0u) {continue;}
        precise float4 native_uv = qcm_7305_layered_uv(i,state,k);
        if (!all(native_uv==native_uv)||!all(abs(native_uv)<=((float4)(asfloat(0x7f7fffffu))))) {
            return qcm_7305_layered_empty(false);
        }
        precise float2 uv = native_uv.zw;
        // Current and base height use their EXEC6 pre-centering coordinate.
        if ((i.words.x&2048u)!=0u) {
            if (!map_7305_layered_reference_resident(roles,4u)) {return qcm_7305_layered_empty(false);}
            precise float2 height_uv = select((i.words.y&64u)!=0u, native_uv.xy, uv);
            precise float4 height = map_7305_layered_reference_sample(roles,4u,height_uv);
            if (k==0u) {i.base_height=height;} else {i.t75=height;}
        }
        if ((i.words.x&1024u)!=0u&&(k!=0u||(i.words.x&2048u)!=0u)) {
            if (!map_7305_layered_reference_resident(roles,3u)) {return qcm_7305_layered_empty(false);}
            precise float4 mask = map_7305_layered_reference_sample(roles,3u,uv);
            if (k==0u) {i.base_mask=mask;} else {i.t74=mask;}
        }
        qcm_7305_layered_weight weight = qcm_7305_layered_weight_cut(i,state,k);
        if (!weight.valid||!qcm_7305_layered_unorm(i.t81)||!qcm_7305_layered_unorm(i.t74)
            ||!qcm_7305_layered_unorm(i.t75)||!qcm_7305_layered_unorm(i.base_height)||!qcm_7305_layered_unorm(i.base_mask)) {
            return qcm_7305_layered_empty(false);
        }
        if (k!=0u&&weight.value<asfloat(0x3b808081u)) {continue;}

        if ((i.words.x&128u)!=0u) {
            if (!map_7305_layered_reference_resident(roles,0u)) {return qcm_7305_layered_empty(false);}
            i.t71=map_7305_layered_reference_sample(roles,0u,uv);
        }
        if ((i.words.x&256u)!=0u) {
            if (!map_7305_layered_reference_resident(roles,1u)) {return qcm_7305_layered_empty(false);}
            i.t72=map_7305_layered_reference_sample(roles,1u,uv);
        }
        if ((i.words.x&512u)!=0u) {
            if (!map_7305_layered_reference_resident(roles,2u)) {return qcm_7305_layered_empty(false);}
            i.t73=map_7305_layered_reference_sample(roles,2u,uv);
        }
        if ((i.words.x&4096u)!=0u) {
            if (!map_7305_layered_reference_resident(roles,5u)) {return qcm_7305_layered_empty(false);}
            i.t76=map_7305_layered_reference_sample(roles,5u,uv);
        }
        if ((i.words.x&8192u)!=0u) {
            if (!map_7305_layered_reference_resident(roles,6u)) {return qcm_7305_layered_empty(false);}
            i.t77=map_7305_layered_reference_sample(roles,6u,uv);
        }
        if ((i.words.x&475136u)!=0u) {
            if (!map_7305_layered_reference_resident(roles,7u)) {return qcm_7305_layered_empty(false);}
            i.t78=map_7305_layered_reference_sample(roles,7u,uv);
        }
        if (!qcm_7305_layered_unorm(i.t71)||!qcm_7305_layered_unorm(i.t72)||!qcm_7305_layered_unorm(i.t73)
            ||!qcm_7305_layered_unorm(i.t76)||!qcm_7305_layered_unorm(i.t77)||!qcm_7305_layered_unorm(i.t78)) {
            return qcm_7305_layered_empty(false);
        }
        state=qcm_7305_layered_advance(i,state,k);
        if (!state.valid) {return state;}
    }
    return state;
}
qcm_7305_layered_post map_7305_layered_reference_project(Surface s) {
    qcm_7305_layered_state state = map_7305_layered_reference_state(s);precise float sampled_t5 = 0.0;
    if ((params.constant_registers[8].y&6u)==6u) {
        uint slot = params.prefix_native_roles.x&15u;
        if (!qcm_bank15_resident(slot)) {
            return qcm_7305_layered_post_make(s,qcm_7305_layered_empty(false),params.constant_registers[8],params.constant_registers[36],0.0);
        }
        sampled_t5=qcm_bank15_level(slot,s.uv,0.0).r;
    }
    return qcm_7305_layered_post_make(s,state,params.constant_registers[8],params.constant_registers[36],sampled_t5);
}

SurfaceLitAttributes evaluate_material(Surface s) {
    qcm_7305_layered_post p = map_7305_layered_reference_project(s);
    if (!p.valid) {return SurfaceLitAttributes_make(float3(1, 0, 1),0.04,0.5,s.world_normal,true,1.0,((float3)(0)),
        1.0,((float3)(0)),1.0,((float3)(0)),((float3)(0)),((float3)(0)),((float4)(0)),((float4)(0)),surface_lit_side_defaults());}
    return qcm_7305_layered_attributes(p);
}
EngineFragmentOutput map_7305_layered_reference_fragment(VertexOutput input, bool front_facing : SV_IsFrontFace) {
    Surface s = engine_surface(input,front_facing);qcm_7305_layered_post p = map_7305_layered_reference_project(s);
    if (!p.valid) {return EngineFragmentOutput_make(float4(engine_highlight(float3(1, 0, 1)), 1),0xffffffffu);}
    SurfaceLitAttributes attributes = qcm_7305_layered_attributes(p);precise float view_mode = frame.environment.w;
    float3 color = (float3)0;
    if (view_mode>=1.0&&view_mode<=6.0) {color=engine_debug(s,attributes,view_mode);}
    else {color=qcm_7305_layered_shade(s,p,params.constant_registers[8]);}
    // Own main/pre opaque BackCull, no mask/discard. Native MRT alpha0 and
    // mono/aux compositor are not represented by this named singleOpaque
    // previewalpha1. HDR cap/compose precedes ordinary renderer tonemapping.
    return EngineFragmentOutput_make(float4(engine_highlight(color), 1),0xffffffffu);
}