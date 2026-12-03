/** @brief F835 ownVS 原10/10/9解码；从实际提供方生成字恢复N/T，避开公共normal的预归一化。
 * @note packed字是有限CPU参考算法输出，不是原GPU当前页观测；解码图保留原运算次序。
 */
void qcm_spline_reference_decode(uint packed,out float3 n,out float4 t) {
    precise float x=float(packed&1023u)*asfloat(0x3ab53240u)-asfloat(0x3f3504f3u);
    precise float y=float((packed>>10u)&1023u)*asfloat(0x3ab53240u)-asfloat(0x3f3504f3u);
    precise float z=float((packed>>20u)&511u)*asfloat(0x3b355fa3u)-asfloat(0x3f3504f3u);
    float d=sqrt(1.0-saturate(dot(float3(x,y,z),float3(x,y,z))));
    float4 q;
    uint largest=packed>>30u;
    if(largest==0u) {
        q=float4(d,x,y,z);
    } else if(largest==1u) {
        q=float4(x,d,y,z);
    } else {
        q=float4(x,y,largest==2u?d:z,largest==2u?z:d);
    }
    precise float tx=1.0-(q.y*2.0)*q.y;
    tx=tx-(q.z*q.z)*2.0;
    precise float ty=(q.w*q.z+q.y*q.x)*2.0;
    precise float tz=q.z*(q.x*2.0)-q.w*(q.y*2.0);
    precise float nx=(q.w*q.y+q.z*q.x)*2.0;
    precise float ny=(q.y*2.0)*q.z-q.w*(q.x*2.0);
    precise float nz=1.0-(q.x*2.0)*q.x;
    nz=nz-(q.y*2.0)*q.y;
    n=float3(nx,ny,nz);
    t=float4(tx,ty,tz,(packed&0x20000000u)!=0u?-1.0:1.0);
}

/** @brief 既有location19的真实曲线生成字，低/高16位均可由float精确表达。 */
struct qcm_SplineReferenceInput {
    [[vk::location(19)]] float4 packed_q : TEXCOORD12;
};
/** @brief 工作台真实object axes旋转原列，不重新normalize或正交化；P使用同一公共来源/BLAS。 */
VertexOutput qcm_spline_reference_vertex(VertexInput input,qcm_SplineReferenceInput source){
    VertexOutput output=engine_vertex_values(input);
    uint packed=uint(source.packed_q.x)|(uint(source.packed_q.y)<<16u);
    float3 normal;float4 tangent;
    qcm_spline_reference_decode(packed,normal,tangent);
    float3x3 rotation=engine_columns3(output.object_axis_x,output.object_axis_y,output.object_axis_z.xyz);
    output.world_normal=mul(rotation,normal);
    output.world_tangent=float4(mul(rotation,tangent.xyz),tangent.w*input.normal0.w);
    output.mesh_normal=normal;output.mesh_tangent=tangent;
    return output;
}
