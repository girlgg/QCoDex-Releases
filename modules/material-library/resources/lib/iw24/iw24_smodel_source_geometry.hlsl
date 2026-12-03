// 每个实际 programme 独立核验自己的完整原生来源；入口由 programme 自己维护。
/** @brief 已核 packed 位置纯核；完整原32B行的首16B与同源packed8B实际参与位置。 */
float3 iw24_smodel_source_position(uint2 packed,float4 bounds){
    uint3 q=uint3(packed.x&2097151u,(packed.x>>21u)|((packed.y<<11u)&2095104u),(packed.y>>10u)&2097151u);
    precise float3 normalized=float3(q)/2097151.0;
    precise float3 doubled=normalized*2.0;
    precise float3 signed_position=doubled-1.0;
    precise float3 scaled=bounds.w*signed_position;
    precise float3 result=bounds.xyz+scaled;
    return result;
}
/** @brief 紧凑缓冲 offset0 指向已冻结的真实文件行，不推原生当前表索引。 */
float3 iw24_smodel_buffer_position(uint vertex){
    return iw24_smodel_source_position(engine_mesh_source_buffer.Load2(32u+vertex*8u),
        asfloat(engine_mesh_source_buffer.Load4(0u)));
}
VertexOutput iw24_smodel_source_vertex(VertexInput input,uint vertex:SV_VertexID){
    input.position=iw24_smodel_buffer_position(vertex);
    return engine_vertex_values(input);
}
