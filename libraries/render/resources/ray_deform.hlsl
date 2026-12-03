// Uses the same skin_matrix() and packed scene ABI as the raster vertex path.
[[vk::binding(0,3)]] ByteAddressBuffer ray_source_vertices;
[[vk::binding(1,3)]] RWByteAddressBuffer ray_deformed_positions;
[numthreads(64,1,1)]
void cs_ray_deform(uint3 id:SV_DispatchThreadID){
    uint bytes;ray_deformed_positions.GetDimensions(bytes);if(id.x>=bytes/12)return;
    uint offset=id.x*184;
    VertexInput input=(VertexInput)0;
    input.position=asfloat(ray_source_vertices.Load3(offset));
    input.joints=ray_source_vertices.Load4(offset+72);
    input.weights0=asfloat(ray_source_vertices.Load4(offset+88));
    input.weights1=asfloat(ray_source_vertices.Load4(offset+120));
    float3 position=mul(skin_matrix(input),float4(input.position,1)).xyz;
    ray_deformed_positions.Store3(id.x*12,asuint(position));
}
