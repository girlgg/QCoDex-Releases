// Uses the same deformation function and packed scene ABI as raster/overlays.
[[vk::binding(0,3)]] ByteAddressBuffer ray_source_vertices;
[[vk::binding(1,3)]] RWByteAddressBuffer ray_deformed_positions;
[numthreads(64,1,1)]
void cs_ray_deform(uint3 id:SV_DispatchThreadID){
    uint bytes;ray_deformed_positions.GetDimensions(bytes);if(id.x>=bytes/12)return;
    uint offset=id.x*188;
    VertexInput input=(VertexInput)0;
    input.position=asfloat(ray_source_vertices.Load4(offset));
    input.normal=asfloat(ray_source_vertices.Load3(offset+16));
    input.tangent=asfloat(ray_source_vertices.Load4(offset+28));
    input.joints=ray_source_vertices.Load4(offset+76);
    input.weights0=asfloat(ray_source_vertices.Load4(offset+92));
    input.weights1=asfloat(ray_source_vertices.Load4(offset+124));
    float3 position, normal, tangent;
    engine_skin_values(input,position,normal,tangent);
    ray_deformed_positions.Store3(id.x*12,asuint(position));
}
