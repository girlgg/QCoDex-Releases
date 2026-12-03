uint2 rare1a_raw_array_size(RWTexture2DArray<float4> image) { uint w,h,layers; image.GetDimensions(w,h,layers); return uint2(w,h); }
uint3 rare1a_raw_volume_size(RWTexture3D<float4> image) { uint w,h,depth; image.GetDimensions(w,h,depth); return uint3(w,h,depth); }
// Variant-owned origin1 authored raw scene-field producer. No material response is evaluated here.
// Same-instance PreparationParams comes from explicit editable raw-texel corners.
// RGBA8Unorm is an authored preview format/quantization policy, not recovered native format.
float rare1a_raw_bilinear(float2 q, float4 corners) {
    return lerp(lerp(corners.x,corners.y,q.x),lerp(corners.z,corners.w,q.x),q.y);
}
float3 rare1a_raw_trilinear(float3 q, float3 c000, float3 c100, float3 c010, float3 c110, float3 c001, float3 c101, float3 c011, float3 c111) {
    precise float3 low = lerp(lerp(c000,c100,q.x),lerp(c010,c110,q.x),q.y);
    precise float3 high = lerp(lerp(c001,c101,q.x),lerp(c011,c111,q.x),q.y);
    return lerp(low,high,q.z);
}
[numthreads(8,8,1)]
void prepare_rare1a_raw_fields(uint3 p : SV_DispatchThreadID) {
    uint2 interval_size = rare1a_raw_array_size(engine_preparation_source_interval);
    if (p.x<interval_size.x && p.y<interval_size.y) {
        precise float2 q = (((float2)(p.xy))+((float2)(0.5)))/((float2)(interval_size));
        precise float lower = rare1a_raw_bilinear(q,((float4)(preparation_params.rare1a_interval_lower_bytes)))/255.0;
        precise float upper = rare1a_raw_bilinear(q,((float4)(preparation_params.rare1a_interval_upper_bytes)))/255.0;
        // Layer0 is declared padding, not a recovered original texel. Successful class0 reads only layers1/2.
        engine_preparation_source_interval[int3(((int2)(p.xy)), 0)] = float4(lower, 0.0, 0.0, 1.0);
        engine_preparation_source_interval[int3(((int2)(p.xy)), 1)] = float4(lower, 0.0, 0.0, 1.0);
        engine_preparation_source_interval[int3(((int2)(p.xy)), 2)] = float4(upper, 0.0, 0.0, 1.0);
    }
    uint3 volume_attenuation_size = rare1a_raw_volume_size(engine_preparation_source_volume_attenuation);
    if (p.x<volume_attenuation_size.x && p.y<volume_attenuation_size.y) {
        for(uint z = 0u;z<volume_attenuation_size.z;z+=1u) {
            precise float3 q = (((float3)(uint3(p.xy, z)))+((float3)(0.5)))/((float3)(volume_attenuation_size));
            precise float3 raw = rare1a_raw_trilinear(q,preparation_params.rare1a_volume_attenuation_000,preparation_params.rare1a_volume_attenuation_100,preparation_params.rare1a_volume_attenuation_010,preparation_params.rare1a_volume_attenuation_110,preparation_params.rare1a_volume_attenuation_001,preparation_params.rare1a_volume_attenuation_101,preparation_params.rare1a_volume_attenuation_011,preparation_params.rare1a_volume_attenuation_111);
            engine_preparation_source_volume_attenuation[((int3)(uint3(p.xy, z)))] = float4(raw, 1.0);
        }
    }
    uint3 volume_additive_size = rare1a_raw_volume_size(engine_preparation_source_volume_additive);
    if (p.x<volume_additive_size.x && p.y<volume_additive_size.y) {
        for(uint z = 0u;z<volume_additive_size.z;z+=1u) {
            precise float3 q = (((float3)(uint3(p.xy, z)))+((float3)(0.5)))/((float3)(volume_additive_size));
            precise float3 raw = rare1a_raw_trilinear(q,preparation_params.rare1a_volume_additive_000,preparation_params.rare1a_volume_additive_100,preparation_params.rare1a_volume_additive_010,preparation_params.rare1a_volume_additive_110,preparation_params.rare1a_volume_additive_001,preparation_params.rare1a_volume_additive_101,preparation_params.rare1a_volume_additive_011,preparation_params.rare1a_volume_additive_111);
            engine_preparation_source_volume_additive[((int3)(uint3(p.xy, z)))] = float4(raw, 1.0);
        }
    }
    uint3 extinction_size = rare1a_raw_volume_size(engine_preparation_source_extinction);
    if (p.x<extinction_size.x && p.y<extinction_size.y) {
        for(uint z = 0u;z<extinction_size.z;z+=1u) {
            precise float3 q = (((float3)(uint3(p.xy, z)))+((float3)(0.5)))/((float3)(extinction_size));
            precise float3 raw = rare1a_raw_trilinear(q,preparation_params.rare1a_extinction_000,preparation_params.rare1a_extinction_100,preparation_params.rare1a_extinction_010,preparation_params.rare1a_extinction_110,preparation_params.rare1a_extinction_001,preparation_params.rare1a_extinction_101,preparation_params.rare1a_extinction_011,preparation_params.rare1a_extinction_111);
            engine_preparation_source_extinction[((int3)(uint3(p.xy, z)))] = float4(raw, 1.0);
        }
    }
}