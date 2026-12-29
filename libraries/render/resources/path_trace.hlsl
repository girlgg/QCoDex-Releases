[numthreads(64,1,1)]
void cs_path_init(uint3 id:SV_DispatchThreadID){
    uint pixel=id.x;if(pixel>=path_tile_count())return;uint2 coordinates=path_pixel_coordinates(pixel);
    uint sample=frame.viewport.z+path_step.values.z;uint rng=path_hash((coordinates.x+coordinates.y*frame.viewport.x)^path_hash(sample+frame.light_count.w));
    float2 jitter=float2(path_random(rng),path_random(rng));float2 uv=(float2(coordinates)+jitter)/float2(frame.viewport.xy);
    float4 far_point=mul(frame.inverse_view_projection,float4(uv*float2(2,-2)+float2(-1,1),0,1));
    PathState state=(PathState)0;state.origin=float4(frame.camera_exposure.xyz,1);state.direction=float4(normalize(far_point.xyz/far_point.w-frame.camera_exposure.xyz),1);
    state.throughput=float4(1,1,1,0);state.hit.w=rng;path_states[pixel]=state;
#ifdef QCODEX_PATH_SCREEN
    path_screen_states[pixel]=(PathScreenState)0;
    PathScreenSample sample_value=(PathScreenSample)0;
    sample_value.metadata.y=0x7f7fffffu;
    path_screen_samples[path_screen_index(coordinates)]=sample_value;
#endif
}
[numthreads(64,1,1)]
void cs_path_trace(uint3 id:SV_DispatchThreadID){
    uint active=id.x;if(active>=path_control.Load(0))return;uint pixel=path_active[active];PathState state=path_states[pixel];
    RayDesc ray = path_ray(state.origin.xyz,state.direction.xyz,1e20);
    if(path_step.values.y==0){
        float4 near_h=mul(frame.inverse_view_projection,float4(0,0,1,1));
        float4 far_h=mul(frame.inverse_view_projection,float4(0,0,0,1));
        float3 forward=engine_camera_forward();
        float near_distance=rcp(near_h.w);
        float far_distance=rcp(far_h.w);
        float cosine=dot(state.direction.xyz,forward);
        float scale=length(path_source_direction(state.direction.xyz));
        ray.TMin=near_distance/cosine*scale;ray.TMax=far_distance/cosine*scale;
    }
    RayQuery<RAY_FLAG_CULL_BACK_FACING_TRIANGLES> query;query.TraceRayInline(path_scene,0,255,ray);while(query.Proceed()){
#ifdef QCODEX_RAY_COVERAGE
        if(query.CandidateType()==CANDIDATE_NON_OPAQUE_TRIANGLE &&
            qcodex_ray_coverage(query.CandidateInstanceID(),query.CandidatePrimitiveIndex(),
                query.CandidateTriangleBarycentrics(),query.CandidateTriangleFrontFace(),state.direction.xyz))
            query.CommitNonOpaqueTriangleHit();
#endif
    }
    if(query.CommittedStatus()==COMMITTED_NOTHING){
        bool show=state.direction.w!=0.0?frame.environment.z!=0.0:(frame.viewport.w&256u)==0;
        if(show) {
            bool primary = state.direction.w != 0.0;
            float gain = primary ? frame.diffuse_sh[2].w : frame.environment.y;
            float3 incoming = primary && frame.environment.z >= 2.0
                ? preview_backdrop((path_pixel_coordinates(pixel).y + 0.5) / frame.viewport.y)
                : environment_background.SampleLevel(environment_sampler,latlong(state.direction.xyz),0).rgb * gain;
#ifdef QCODEX_PATH_SCREEN
            path_screen_add_radiance(pixel,state,incoming);
#else
            state.radiance.rgb+=state.throughput.rgb*incoming;
#endif
        }
        state.origin.w=0;state.hit.x=0;
    }else{
        state.hit.xyz=uint3(query.CommittedInstanceID()+1,query.CommittedPrimitiveIndex(),query.CommittedTriangleFrontFace()?1:0);
        state.bary_t=float4(query.CommittedTriangleBarycentrics(),query.CommittedRayT(),0);
        uint group=path_instances[state.hit.x-1].x;uint previous;
        InterlockedExchange(path_heads[group],pixel+1,previous);path_next[pixel]=previous;
        uint ignored;path_control.InterlockedExchange(16+group*12,1,ignored);
    }
    path_states[pixel]=state;
}
[numthreads(64,1,1)]
void cs_path_accumulate(uint3 id:SV_DispatchThreadID){
    uint pixel=id.x;if(pixel>=path_tile_count())return;uint2 coordinates=path_pixel_coordinates(pixel);uint count=frame.viewport.z+path_step.values.z;
    float3 radiance=path_states[pixel].radiance.rgb;
#ifdef QCODEX_PATH_SCREEN
    uint screen_index=path_screen_index(coordinates);
    PathScreenSample sample_value=path_screen_samples[screen_index];
    PathScreenState split=path_screen_states[pixel];
    sample_value.radiance=float4(radiance,1.0);
    sample_value.diffuse=float4(split.radiance_diffuse.rgb,0.0);
    if(split.throughput_non_diffuse.w!=0.0) {
        if(all(isfinite(radiance)) && all(isfinite(sample_value.diffuse.rgb))
            && all(radiance>=0.0) && all(sample_value.diffuse.rgb>=0.0)) sample_value.metadata.x|=2u;
        else sample_value.metadata.x|=4u;
    }
    path_screen_samples[screen_index]=sample_value;
    path_screen_depth[coordinates]=asfloat(sample_value.metadata.y);
#else
    float3 value;
    if(count==0)value=radiance;else value=(path_history[coordinates].rgb*float(count)+radiance)/float(count+1);
    path_history[coordinates]=float4(value,1);
#endif
    uint plane=frame.viewport.x*frame.viewport.y*16;
    uint offset=(coordinates.x+coordinates.y*frame.viewport.x)*16;
    float3 albedo=path_states[pixel].guide_albedo.rgb,normal=path_states[pixel].guide_normal.rgb;
    if(count!=0){
        albedo=(asfloat(path_denoise.Load3(plane*4+offset))*float(count)+albedo)/float(count+1);
        normal=(asfloat(path_denoise.Load3(plane*5+offset))*float(count)+normal)/float(count+1);
    }
    path_denoise.Store4(plane*4+offset,asuint(float4(albedo,1)));
    path_denoise.Store4(plane*5+offset,asuint(float4(normal,1)));
}

// Reset only queue metadata. Path state and accumulated radiance survive each bounce.
[numthreads(64,1,1)]
void cs_path_reset(uint3 id:SV_DispatchThreadID){
    if(id.x==0){path_control.Store(0,0);path_control.Store3(4,uint3(0,1,1));}
    if(id.x<path_step.queue.x){path_heads[id.x]=0;path_control.Store3(16+id.x*12,uint3(0,1,1));}
}
[numthreads(64,1,1)]
void cs_path_compact(uint3 id:SV_DispatchThreadID){
    uint pixel=id.x;if(pixel>=path_tile_count()||path_states[pixel].origin.w==0)return;
    uint slot,unused;path_control.InterlockedAdd(0,1,slot);path_active[slot]=pixel;
    path_control.InterlockedMax(4,(slot+64)/64,unused);
}

[numthreads(8,8,1)]
void cs_path_display(uint3 id:SV_DispatchThreadID){
    if(any(id.xy>=frame.viewport.xy))return;
    // Restore raw history after the raster depth/clear passes even when this
    // frame schedules no new samples. UI-only redraws must retain the image.
    path_output[id.xy]=path_history[id.xy];
}
[numthreads(8,8,1)]
void cs_path_denoise_pack(uint3 id:SV_DispatchThreadID){
    if(any(id.xy>=frame.viewport.xy))return;
    uint plane=frame.viewport.x*frame.viewport.y*16,offset=(id.x+id.y*frame.viewport.x)*16;
    path_denoise.Store4(offset,asuint(float4(max(path_history[id.xy].rgb,0.0),1)));
    path_denoise.Store4(plane+offset,asuint(float4(saturate(asfloat(path_denoise.Load3(plane*4+offset))),1)));
    path_denoise.Store4(plane*2+offset,asuint(float4(clamp(asfloat(path_denoise.Load3(plane*5+offset)),-1.0,1.0),1)));
}
[numthreads(8,8,1)]
void cs_path_denoise_unpack(uint3 id:SV_DispatchThreadID){
    if(any(id.xy>=frame.viewport.xy))return;
    uint plane=frame.viewport.x*frame.viewport.y*16,offset=(id.x+id.y*frame.viewport.x)*16;
    // Only the display HDR image is replaced. Raw history and guide means stay untouched.
    path_output[id.xy]=float4(asfloat(path_denoise.Load3(plane*3+offset)),1);
}

#ifdef QCODEX_PATH_SCREEN
// This boundary is reached only after every tile of the same path sample has
// published D0/P/G and the actual screen kernel has completed. Never average
// profiles/depth from different camera jitter samples before the nonlinear kernel.
[numthreads(8,8,1)]
void cs_path_accumulate_screen(uint3 id:SV_DispatchThreadID) {
    if(any(id.xy>=frame.viewport.xy)) return;
    PathScreenSample sample_value=path_screen_samples[path_screen_index(id.xy)];
    float3 radiance=sample_value.radiance.rgb;
    if((sample_value.metadata.x&1u)!=0u) radiance=path_screen_resolved.Load(int4(id.xy,0,0)).rgb;
    else if((sample_value.metadata.x&2u)!=0u) radiance+=sample_value.diffuse.rgb*sample_value.sqrt_colour.rgb;
    // A failed source donor is a material error, not a reason to drop its
    // diffuse lane and publish a plausible non-diffuse-only image.
    if((sample_value.metadata.x&1u)==0u && (sample_value.metadata.x&~3u)!=0u) radiance=float3(1.0,0.0,1.0);
    uint count=frame.viewport.z+path_step.values.z;
    float3 value=count==0u?radiance:(path_history[id.xy].rgb*float(count)+radiance)/float(count+1u);
    path_history[id.xy]=float4(value,1.0);
}
#endif
