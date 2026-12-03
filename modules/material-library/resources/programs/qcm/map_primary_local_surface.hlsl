// File-owned local BRDF with independent depth preparation. NoScreen
// omits scene diffusion; native height/mask remain live layer weights.
SurfaceLitAttributes evaluate_material(Surface s){
    float2 source_uv0=qcm_map_layer_source_uv(s,params.constant_registers[85],0u,0u);
    float2 uv0=qcm_map_layer_authored_uv(source_uv0,params.l0_uv,params.constant_registers[85],params.constant_registers[86],params.constant_registers[89],params.constant_registers[90],params.l0_atlas_phase);
    float2 dx0=ddx(uv0),dy0=ddy(uv0);
    float2 source_uv1=qcm_map_layer_source_uv(s,params.constant_registers[96],1u,0u);
    float2 uv1=qcm_map_layer_authored_uv(source_uv1,params.l1_uv,params.constant_registers[96],params.constant_registers[97],params.constant_registers[100],params.constant_registers[101],params.l1_atlas_phase);
    float2 dx1=ddx(uv1),dy1=ddy(uv1);
    float2 pdx=ddx(s.uv),pdy=ddy(s.uv);qcm_map_layer accumulator=(qcm_map_layer)0;float presence=0.0;
    if(params.layer_count>0.0&&qcm_map_layer_active(params.constant_registers[85])){
        float4 color=1.0,normal=float4(0,0,0,0),tint=1.0,emission=0.0;
        if(qcm_map_layer_bit(params.constant_registers[85].x,7u))color=sample_l0_color_grad(uv0,dx0,dy0);
        if(qcm_map_layer_bit(params.constant_registers[85].x,8u))normal=sample_l0_normal_grad(uv0,dx0,dy0);
        if(qcm_map_layer_bit(params.constant_registers[85].x,12u))tint=sample_l0_tint_mask_grad(uv0,dx0,dy0);
        if(qcm_map_layer_bit(params.constant_registers[85].x,9u))emission=sample_l0_emissive_grad(uv0,dx0,dy0);
        qcm_map_layer local=qcm_map_layer_local(params.constant_registers[85],params.constant_registers[86],params.constant_registers[87],params.constant_registers[88],params.constant_registers[89],color,normal,tint,emission);
        accumulator=qcm_map_layer_source_frame(local,params.constant_registers[85],s.normal_transforms[0],0u,0u);
        presence=qcm_map_layer_bit(params.constant_registers[85].y,17u)?1.0:0.0;
    }
    if(params.layer_count>1.0&&qcm_map_layer_active(params.constant_registers[96])){
        float gate=sample_l1_gate_grad(s.uv,pdx,pdy).r,height=1.0,mask=1.0;
        if(qcm_map_layer_bit(params.constant_registers[96].x,11u))height=sample_l1_height_grad(uv1,dx1,dy1).r;
        if(qcm_map_layer_bit(params.constant_registers[96].x,10u))mask=sample_l1_mask_grad(uv1,dx1,dy1).r;
        float weight=qcm_map_layer_weight(s.color,params.constant_registers[96].x,1u,gate,mask,height,params.constant_registers[97].w,1u);
        if(weight>=0.003921568859368563){
        float4 color=1.0,normal=float4(0,0,0,0),tint=1.0,emission=0.0;
        if(qcm_map_layer_bit(params.constant_registers[96].x,7u))color=sample_l1_color_grad(uv1,dx1,dy1);
        if(qcm_map_layer_bit(params.constant_registers[96].x,8u))normal=sample_l1_normal_grad(uv1,dx1,dy1);
        if(qcm_map_layer_bit(params.constant_registers[96].x,12u))tint=sample_l1_tint_mask_grad(uv1,dx1,dy1);
        if(qcm_map_layer_bit(params.constant_registers[96].x,9u))emission=sample_l1_emissive_grad(uv1,dx1,dy1);
            qcm_map_layer local=qcm_map_layer_local(params.constant_registers[96],params.constant_registers[97],params.constant_registers[98],params.constant_registers[99],params.constant_registers[100],color,normal,tint,emission);
            qcm_map_layer current=qcm_map_layer_source_frame(local,params.constant_registers[96],s.normal_transforms[0],1u,0u);
            accumulator=qcm_map_layer_blend(accumulator,current,params.constant_registers[96].x,weight);presence=qcm_map_layer_side_presence(presence,params.constant_registers[96],weight,0u);
        }
    }
    SurfaceLitSide side=(SurfaceLitSide)0;side.presence=presence;
    return qcm_map_layer_surface_output(s,accumulator,params.constant_registers[8],1u,float3(0,0,0),side);
}
