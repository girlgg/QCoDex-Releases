VertexInput path_vertex(uint vertex,uint placement){
    uint at=vertex*188,instance=placement*192;VertexInput v=(VertexInput)0;
    v.position=asfloat(path_vertices.Load4(at));v.normal=asfloat(path_vertices.Load3(at+16));v.tangent=asfloat(path_vertices.Load4(at+28));
    v.texcoords_01=asfloat(path_vertices.Load4(at+44));v.color=asfloat(path_vertices.Load4(at+60));v.joints=path_vertices.Load4(at+76);
    v.weights0=asfloat(path_vertices.Load4(at+92));v.texcoords_23=asfloat(path_vertices.Load4(at+108));v.weights1=asfloat(path_vertices.Load4(at+124));
    v.uv_normal1=asfloat(path_vertices.Load4(at+140));v.uv_normal2=asfloat(path_vertices.Load4(at+156));v.uv_normal3=asfloat(path_vertices.Load4(at+172));
    v.instance0=asfloat(path_placements.Load4(instance));v.instance1=asfloat(path_placements.Load4(instance+16));
    v.instance2=asfloat(path_placements.Load4(instance+32));v.instance3=asfloat(path_placements.Load4(instance+48));
    v.normal0=asfloat(path_placements.Load4(instance+64));v.normal1=asfloat(path_placements.Load4(instance+80));v.normal2=asfloat(path_placements.Load4(instance+96));return v;
}
VertexOutput path_interpolate(VertexOutput a,VertexOutput b,VertexOutput c,float3 w){
    VertexOutput v;
    v.baked_sample=0u;
    v.clip_position=a.clip_position*w.x+b.clip_position*w.y+c.clip_position*w.z;
    v.world_position=a.world_position*w.x+b.world_position*w.y+c.world_position*w.z;
    v.world_normal=a.world_normal*w.x+b.world_normal*w.y+c.world_normal*w.z;
    v.world_tangent=a.world_tangent*w.x+b.world_tangent*w.y+c.world_tangent*w.z;
    v.uv=a.uv*w.x+b.uv*w.y+c.uv*w.z;
    v.color=a.color*w.x+b.color*w.y+c.color*w.z;
    v.model_position=a.model_position*w.x+b.model_position*w.y+c.model_position*w.z;
    v.source_instance_xy = a.source_instance_xy;
    v.mesh_normal=a.mesh_normal*w.x+b.mesh_normal*w.y+c.mesh_normal*w.z;
    v.mesh_tangent=a.mesh_tangent*w.x+b.mesh_tangent*w.y+c.mesh_tangent*w.z;
    v.object_axis_x=a.object_axis_x*w.x+b.object_axis_x*w.y+c.object_axis_x*w.z;
    v.object_axis_y=a.object_axis_y*w.x+b.object_axis_y*w.y+c.object_axis_y*w.z;
    v.object_axis_z=a.object_axis_z*w.x+b.object_axis_z*w.y+c.object_axis_z*w.z;
    v.uv1=a.uv1*w.x+b.uv1*w.y+c.uv1*w.z;
    v.uv23=a.uv23*w.x+b.uv23*w.y+c.uv23*w.z;
    v.uv_normal1=a.uv_normal1*w.x+b.uv_normal1*w.y+c.uv_normal1*w.z;
    v.uv_normal2=a.uv_normal2*w.x+b.uv_normal2*w.y+c.uv_normal2*w.z;
    v.uv_normal3=a.uv_normal3*w.x+b.uv_normal3*w.y+c.uv_normal3*w.z;
#ifdef QCODEX_FLAT_NORMAL_TRANSFORM_SIGNS
    v.normal_transform_signs=a.normal_transform_signs;
#endif
    return v;
}
#ifndef QCODEX_CUSTOM_PATH_SURFACE
Surface engine_path_hit_surface(uint3 indices, float3 weights, uint placement, bool front) {
    VertexOutput a = engine_vertex_values(path_vertex(indices.x, placement));
    VertexOutput b = engine_vertex_values(path_vertex(indices.y, placement));
    VertexOutput c = engine_vertex_values(path_vertex(indices.z, placement));
    Surface s = engine_surface(path_interpolate(a, b, c, weights), front);
    s.triangle_available = true;
    s.triangle_world_a = a.world_position;
    s.triangle_world_b = b.world_position;
    s.triangle_world_c = c.world_position;
    return s;
}
#endif
bool path_coverage(uint placement, uint primitive, float2 barycentrics, bool front, float3 direction) {
    uint3 indices = path_indices.Load3(primitive * 12);
    float3 weights = float3(1.0 - barycentrics.x - barycentrics.y, barycentrics);
    Surface s = engine_path_hit_surface(indices, weights, placement, front);
    s.view_dir = -direction;
    s.fragment_position = 0;
    s.sample_index_available = false;
    MaterialAttributes a = evaluate_material(s);
    return params.engine_alpha_cutoff < 0.0 || engine_opacity(a) >= params.engine_alpha_cutoff;
}
float3 path_transmission(uint placement, uint primitive, float2 barycentrics, bool front, float3 direction) {
#ifdef QCODEX_PATH_TRANSMISSION
    uint3 indices = path_indices.Load3(primitive * 12);
    float3 weights = float3(1.0 - barycentrics.x - barycentrics.y, barycentrics);
    Surface s = engine_path_hit_surface(indices, weights, placement, front);
    s.view_dir = -direction;
    s.fragment_position = 0;
    s.sample_index_available = false;
    return engine_path_transmission(s, evaluate_material(s));
#else
    return 0.0;
#endif
}
void path_shade(uint pixel){
    PathState state=path_states[pixel];if(state.origin.w==0||state.hit.x==0)return;
    uint2 instance=path_instances[state.hit.x-1];if(instance.x!=path_step.values.x)return;
    uint3 indices=path_indices.Load3(state.hit.y*12);float3 weights=float3(1.0-state.bary_t.x-state.bary_t.y,state.bary_t.xy);
    Surface s=engine_path_hit_surface(indices,weights,instance.y,state.hit.z!=0);s.view_dir=-state.direction.xyz;s.fragment_position=0;s.sample_index_available=false;
    MaterialAttributes attributes=evaluate_material(s);MaterialSurfaceResponse material=engine_path_response(s,attributes);
    if(path_step.values.y==0)state.guide_normal=float4(normalize(material.normal),1);
    if(path_step.values.y==0&&frame.environment.w!=0){state.radiance.rgb=engine_path_debug(s,attributes,frame.environment.w);state.origin.w=0;path_states[pixel]=state;return;}
    // A diagnostic/inspection color is visible to the camera but never poses
    // as native emission or leaks checker colors into another material's GI.
#ifdef QCODEX_PATH_CAMERA_ONLY
    if (path_step.values.y > 0) {
        state.origin.w = 0;
        path_states[pixel] = state;
        return;
    }
#endif
#ifdef QCODEX_PATH_SCREEN
    if(path_step.values.y==0) {
        uint address=path_screen_index(path_pixel_coordinates(pixel));
        PathScreenSample sample_value=path_screen_samples[address];
        sample_value.metadata.y=asuint(engine_view_depth(s.world_position));
#if defined(QCODEX_PATH_COMPONENTS_AVAILABLE) && QCODEX_PATH_DIFFUSE_DONOR
        if(engine_path_components_valid(attributes) && all(isfinite(material.diffuse)) && all(material.diffuse>=0.0)) {
            sample_value.sqrt_colour=float4(sqrt(material.diffuse),1.0);
            sample_value.g.z=1.0;
            PathScreenState split=(PathScreenState)0;
            split.throughput_non_diffuse=float4(1.0,1.0,1.0,1.0);
            path_screen_states[pixel]=split;
        } else sample_value.metadata.x|=4u;
#endif
#ifdef QCODEX_PATH_SCREEN_OWNER
        material_path_screen_primary(s,attributes,sample_value);
#endif
        path_screen_samples[address]=sample_value;
    }
    path_screen_add_radiance(pixel,state,material.emission);
#else
    state.radiance.rgb+=state.throughput.rgb*material.emission;
#endif
    if(material.model==1){state.origin.w=0;path_states[pixel]=state;return;}
    float3 n=normalize(material.normal),v=-state.direction.xyz;uint rng=state.hit.w;
    for(uint light_index=0;light_index<frame.light_count.x;++light_index){LightGpu light=lights[light_index];float3 direction=normalize(light.source.xyz);float maximum=1e20,weight=1;
        if(light.source.w>0.5){float3 light_position=light.source.xyz+(path_random(rng)-0.5)*light.axis_u.xyz+(path_random(rng)-0.5)*light.axis_v.xyz;
            float3 delta=light_position-s.world_position;float distance_squared=max(dot(delta,delta),0.0001);maximum=sqrt(distance_squared);direction=delta/maximum;
            float3 area_normal=cross(light.axis_u.xyz,light.axis_v.xyz);float area=length(area_normal);weight=area*abs(dot(area_normal/max(area,1e-8),-direction))/distance_squared;
        }
        float3 visibility = path_visibility(s.world_position+n*(dot(n,direction)>=0?0.0001:-0.0001),direction,max(maximum-0.0002,0.0001));
        if(any(visibility > 0.0)){
#if defined(QCODEX_PATH_SCREEN) && defined(QCODEX_PATH_COMPONENTS_AVAILABLE) && QCODEX_PATH_DIFFUSE_DONOR
            if(path_step.values.y==0 && path_screen_states[pixel].throughput_non_diffuse.w!=0.0) {
                float3 coefficient,non_diffuse;
                engine_path_brdf_components(s,attributes,material,n,v,direction,coefficient,non_diffuse);
                PathScreenSample primary=path_screen_samples[path_screen_index(path_pixel_coordinates(pixel))];
                float3 incoming=light.radiance.xyz*visibility*weight;
                state.radiance.rgb+=non_diffuse*incoming;
                PathScreenState split=path_screen_states[pixel];
                split.radiance_diffuse.rgb+=coefficient*primary.sqrt_colour.rgb*primary.g.z*incoming;
                path_screen_states[pixel]=split;
            } else
#endif
            {
#ifdef QCODEX_PATH_SCREEN
#ifdef QCODEX_CUSTOM_PATH_SURFACE
                float3 incoming=engine_path_direct(s,attributes,material,n,v,direction,light.radiance.xyz*visibility)*weight;
#else
                float3 incoming=engine_path_brdf(s,attributes,material,n,v,direction)*light.radiance.xyz*visibility*weight;
#endif
                path_screen_add_radiance(pixel,state,incoming);
#else
#ifdef QCODEX_CUSTOM_PATH_SURFACE
            state.radiance.rgb+=state.throughput.rgb*engine_path_direct(s,attributes,material,n,v,direction,light.radiance.xyz*visibility)*weight;
#else
            state.radiance.rgb+=state.throughput.rgb*engine_path_brdf(s,attributes,material,n,v,direction)*light.radiance.xyz*visibility*weight;
#endif
#endif
            }
        }
    }
    float transmission_probability = 0.0;
#ifdef QCODEX_PATH_TRANSMISSION
    float3 transmission = engine_path_transmission(s, attributes);
    float transmission_weight = max(transmission.x, max(transmission.y, transmission.z));
    float coverage = engine_path_coverage(attributes);
    float surface_weight = coverage * max(max(material.diffuse.x, max(material.diffuse.y, material.diffuse.z)),
        max(material.f0.x, max(material.f0.y, material.f0.z)));
    // Proposal weight only: side/back responses can remain nonzero even when
    // the base Cd/F0 pair is zero. Never drop their continuous branch.
    if (coverage > 0.0) surface_weight = max(surface_weight, 0.001);
    if (transmission_weight > 0.0) {
        transmission_probability = surface_weight <= 0.0 ? 1.0
            : clamp(transmission_weight / (transmission_weight + surface_weight), 0.05, 0.95);
    }
    if (path_random(rng) < transmission_probability) {
        float3 transmitted_direction = engine_path_transmission_direction(s, attributes);
        float3 response = transmission / transmission_probability;
        if (path_step.values.y == 0) state.guide_albedo = float4(response, 1);
        if (path_step.values.y + 1 >= path_step.values.w) {
            state.origin.w = 0;
        } else {
            state.throughput.rgb *= response;
#ifdef QCODEX_PATH_SCREEN
            path_screen_multiply(pixel,response);
#endif
            state.origin = float4(s.world_position + n * (dot(n, transmitted_direction) >= 0.0 ? 0.0001 : -0.0001), 1);
            state.direction = float4(transmitted_direction, state.direction.w);
            state.hit.x = 0;
        }
        state.hit.w = rng;
        path_states[pixel] = state;
        return;
    }
#endif
    float specular=max(material.f0.x,max(material.f0.y,material.f0.z)),diffuse=max(material.diffuse.x,max(material.diffuse.y,material.diffuse.z));
    float specular_probability=diffuse<=0?1.0:specular<=0?0.0:clamp(specular/(specular+diffuse),0.1,0.9);
    // Source two-sided normals may deliberately keep their sign. A cosine
    // proposal still covers the complete native response when V is behind N.
    if (dot(n,v)<=0.0 || (diffuse<=0.0 && specular<=0.0)) specular_probability=0.0;
    float u=path_random(rng),phi=2.0*PI*path_random(rng);float3 direction;
    float alpha=max(material.roughness*material.roughness,0.0009),a2=alpha*alpha;
    float back_probability=engine_path_back_probability(attributes);
    bool back_sample=path_random(rng)<back_probability;
    if(back_sample) direction=path_basis(-n,float3(sqrt(u)*cos(phi),sqrt(u)*sin(phi),sqrt(1.0-u)));
    else if(path_random(rng)<specular_probability){float cosine=sqrt((1.0-u)/(1.0+(a2-1.0)*u));float sine=sqrt(max(1.0-cosine*cosine,0.0));
        float3 half_vector=path_basis(n,float3(sine*cos(phi),sine*sin(phi),cosine));direction=reflect(-v,half_vector);
    }else direction=path_basis(n,float3(sqrt(u)*cos(phi),sqrt(u)*sin(phi),sqrt(1.0-u)));
    float nl=dot(n,direction);if(!back_sample&&nl<=0){state.origin.w=0;path_states[pixel]=state;return;}
    float pdf;
    if(back_sample) pdf=back_probability*max(-nl,0.0)/PI;
    else {
        float3 h=normalize(v+direction);float nh=max(dot(n,h),0.0);float distribution=a2/(PI*pow(nh*nh*(a2-1.0)+1.0,2.0));
        pdf=(1.0-back_probability)*(specular_probability*distribution*nh/max(4.0*abs(dot(v,h)),1e-8)+(1.0-specular_probability)*nl/PI);
    }
    pdf *= 1.0 - transmission_probability;
    if(pdf<=0){state.origin.w=0;path_states[pixel]=state;return;}
    float3 response=engine_path_brdf(s,attributes,material,n,v,direction)/pdf;
    // A noisy white-environment reflectance estimate from the actual BRDF, not a base texture.
    if(path_step.values.y==0)state.guide_albedo=float4(max(response,0.0),1);
    if(path_step.values.y+1>=path_step.values.w){state.origin.w=0;state.hit.w=rng;path_states[pixel]=state;return;}
#ifdef QCODEX_PATH_SCREEN
#if defined(QCODEX_PATH_COMPONENTS_AVAILABLE) && QCODEX_PATH_DIFFUSE_DONOR
    if(path_step.values.y==0 && path_screen_states[pixel].throughput_non_diffuse.w!=0.0) {
        float3 coefficient,non_diffuse;
        engine_path_brdf_components(s,attributes,material,n,v,direction,coefficient,non_diffuse);
        PathScreenSample primary=path_screen_samples[path_screen_index(path_pixel_coordinates(pixel))];
        PathScreenState split=path_screen_states[pixel];
        split.throughput_non_diffuse.rgb=non_diffuse/pdf;
        split.throughput_diffuse.rgb=coefficient*primary.sqrt_colour.rgb*primary.g.z/pdf;
        path_screen_states[pixel]=split;
    } else
#endif
    path_screen_multiply(pixel,response);
#endif
    state.throughput.rgb*=response;
    if(path_step.values.y>=3){float survival=clamp(max(state.throughput.x,max(state.throughput.y,state.throughput.z)),0.05,0.95);
        if(path_random(rng)>=survival){state.origin.w=0;path_states[pixel]=state;return;}state.throughput.rgb/=survival;
#ifdef QCODEX_PATH_SCREEN
        path_screen_multiply(pixel,1.0/survival);
#endif
    }
    state.origin=float4(s.world_position+n*(nl>=0?0.0001:-0.0001),1);state.direction=float4(direction,0);state.hit.x=0;state.hit.w=rng;path_states[pixel]=state;
}

// A binding group consumes only its actual hit list. No bindless feature is required.
[numthreads(64,1,1)]
void cs_path_material(uint3 id:SV_DispatchThreadID){
    for(;;){
        uint head=path_heads[path_step.values.x],observed;
        if(head==0)return;
        InterlockedCompareExchange(path_heads[path_step.values.x],head,path_next[head-1],observed);
        if(observed==head)path_shade(head-1);
    }
}
void fs_path_depth(VertexOutput input){}
