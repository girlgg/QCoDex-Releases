// direction.w keeps camera-background visibility through delta transmission;
// continuous BSDF sampling clears it so a display background never lights GI.
struct PathState {float4 origin;float4 direction;float4 throughput;float4 radiance;uint4 hit;float4 bary_t;float4 guide_albedo;float4 guide_normal;};
[[vk::binding(0,3)]] RaytracingAccelerationStructure path_scene;
[[vk::binding(1,3)]] RWStructuredBuffer<PathState> path_states;
[[vk::binding(2,3)]] StructuredBuffer<uint2> path_instances;
[[vk::binding(4,3)]] ByteAddressBuffer path_vertices;
[[vk::binding(5,3)]] ByteAddressBuffer path_indices;
[[vk::binding(6,3)]] ByteAddressBuffer path_placements;
[[vk::binding(7,3)]] RWTexture2D<float4> path_output;
[[vk::binding(8,3)]] RWTexture2D<float4> path_history;
// Six float4 planes: color, albedo, signed world normal, output, raw albedo mean, raw normal mean.
[[vk::binding(14,3)]] RWByteAddressBuffer path_denoise;
[[vk::binding(10,3)]] RWStructuredBuffer<uint> path_heads;
[[vk::binding(11,3)]] RWStructuredBuffer<uint> path_next;
[[vk::binding(12,3)]] RWStructuredBuffer<uint> path_active;
[[vk::binding(13,3)]] RWByteAddressBuffer path_control;
// values: mesh, bounce, sample offset, maximum depth; tile: x, y, width, height.
// queue.x is the number of material binding groups, including unused visibility keys.
struct PathStep {uint4 values;uint4 tile;uint4 queue;};
// mesh, bounce, sample offset in this recorded batch, maximum depth.
[[vk::binding(9,3)]] ConstantBuffer<PathStep> path_step;
uint path_hash(uint x){x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);}
float path_random(inout uint state){state=path_hash(state+0x9e3779b9u);return (float(state>>8)+0.5)*(1.0/16777216.0);}
float3 path_source_position(float3 world){
    float3 x=engine_column4(frame.model,0).xyz,y=engine_column4(frame.model,1).xyz,z=engine_column4(frame.model,2).xyz;
    float3 relative=world-engine_column4(frame.model,3).xyz;float determinant=dot(x,cross(y,z));
    return float3(dot(relative,cross(y,z)),dot(relative,cross(z,x)),dot(relative,cross(x,y)))/determinant;
}
// Transform vectors without subtracting translated positions (important at map scale).
float3 path_source_direction(float3 direction){
    float3 x=engine_column4(frame.model,0).xyz,y=engine_column4(frame.model,1).xyz,z=engine_column4(frame.model,2).xyz;
    float determinant=dot(x,cross(y,z));
    return float3(dot(direction,cross(y,z)),dot(direction,cross(z,x)),dot(direction,cross(x,y)))/determinant;
}
RayDesc path_ray(float3 origin,float3 direction,float maximum){
    float3 local=path_source_position(origin),delta=path_source_direction(direction);float scale=length(delta);
    RayDesc ray;ray.Origin=local;ray.Direction=delta/scale;ray.TMin=0.00001*scale;ray.TMax=maximum*scale;return ray;
}
float3 path_visibility(float3 origin,float3 direction,float maximum){
    float3 visibility = 1.0;
    RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH|RAY_FLAG_CULL_BACK_FACING_TRIANGLES> query;
    query.TraceRayInline(path_scene,0,255,path_ray(origin,direction,maximum));while(query.Proceed()){
#ifdef QCODEX_RAY_COVERAGE
        if(query.CandidateType()==CANDIDATE_NON_OPAQUE_TRIANGLE &&
            qcodex_ray_coverage(query.CandidateInstanceID(),query.CandidatePrimitiveIndex(),
                query.CandidateTriangleBarycentrics(),query.CandidateTriangleFrontFace(),direction)) {
            float3 transmission = qcodex_ray_transmission(query.CandidateInstanceID(),query.CandidatePrimitiveIndex(),
                query.CandidateTriangleBarycentrics(),query.CandidateTriangleFrontFace(),direction);
            visibility *= transmission;
            if (!any(visibility > 0.0)) query.CommitNonOpaqueTriangleHit();
        }
#endif
    }
    return query.CommittedStatus()!=COMMITTED_NOTHING ? 0.0 : visibility;
}
float3 path_basis(float3 n,float3 local){
    float3 tangent=normalize(cross(abs(n.z)<0.99?float3(0,0,1):float3(0,1,0),n));
    return tangent*local.x+cross(n,tangent)*local.y+n*local.z;
}

uint path_tile_count(){return path_step.tile.z*path_step.tile.w;}
uint2 path_pixel_coordinates(uint pixel){return path_step.tile.xy+uint2(pixel%path_step.tile.z,pixel/path_step.tile.z);}

// Camera-first-hit screen transport is an explicit workbench execution mode.
// The complete throughput in PathState remains the proposal/roulette control.
#ifdef QCODEX_PATH_SCREEN
struct PathScreenState {
    float4 throughput_non_diffuse;
    float4 throughput_diffuse;
    float4 radiance_diffuse;
};
struct PathScreenSample {
    float4 radiance;
    float4 diffuse;
    float4 sqrt_colour;
    float4 p;
    float4 g;
    uint4 metadata; // source status, positive display depth bits, publish128, reserved.
};
[[vk::binding(16,3)]] RWStructuredBuffer<PathScreenState> path_screen_states;
[[vk::binding(17,3)]] RWStructuredBuffer<PathScreenSample> path_screen_samples;
[[vk::binding(18,3)]] RWTexture2D<float> path_screen_depth;
[[vk::binding(19,3)]] Texture2DArray<float4> path_screen_resolved;
uint path_screen_index(uint2 pixel) { return pixel.y*frame.viewport.x+pixel.x; }
void path_screen_add_radiance(uint pixel, inout PathState state, float3 radiance) {
    PathScreenState split=path_screen_states[pixel];
    if(split.throughput_non_diffuse.w!=0.0) {
        state.radiance.rgb+=split.throughput_non_diffuse.rgb*radiance;
        split.radiance_diffuse.rgb+=split.throughput_diffuse.rgb*radiance;
        path_screen_states[pixel]=split;
    } else state.radiance.rgb+=state.throughput.rgb*radiance;
}
void path_screen_multiply(uint pixel, float3 factor) {
    PathScreenState split=path_screen_states[pixel];
    if(split.throughput_non_diffuse.w!=0.0) {
        split.throughput_non_diffuse.rgb*=factor;
        split.throughput_diffuse.rgb*=factor;
        path_screen_states[pixel]=split;
    }
}
#endif
