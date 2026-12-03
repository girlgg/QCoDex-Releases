/** @brief 来自实际原packed顶点和真实文件放置的既有通道；不包含当前native draw index。 */
struct world_d591_reference_Input {
    [[vk::location(19)]] float4 packed_q : TEXCOORD12;
    [[vk::location(27)]] float4 pose_q : TEXCOORD13;
    [[vk::location(28)]] float4 pose_scale : TEXCOORD14;
};
/** @brief ownVS两次叉积的原q旋转；不normalize输入列或q。 */
float3 world_d591_reference_rotate(float3 value,float4 q){
    precise float3 crossed=cross(q.xyz,value);
    crossed=crossed*2.0;
    precise float3 result=value+q.w*crossed;
    return result+cross(q.xyz,crossed);
}
/** @brief ownVS切线输出保留原来的减法与加法次序，不借法线的叉积末尾分组。 */
float3 world_d591_reference_rotate_tangent(float3 value,float4 q){
    precise float3 crossed=cross(q.xyz,value);
    crossed=crossed*2.0;
    precise float x=value.x-q.z*crossed.y;
    x=x+q.w*crossed.x;
    x=x+q.y*crossed.z;
    precise float y=q.w*crossed.y+value.y;
    y=y-q.x*crossed.z;
    y=y+q.z*crossed.x;
    precise float z=q.x*crossed.y+value.z;
    z=z+q.w*crossed.z;
    z=z-q.y*crossed.x;
    return float3(x,y,z);
}
/** @brief 原位Source31位置与原10109帧；实例值由scene_model逐放置准备。 */
VertexOutput world_d591_reference_values(VertexInput input,world_d591_reference_Input source,uint vertex){
    input.position=iw24_smodel_buffer_position(vertex);
    VertexOutput output=engine_vertex_values(input);
    uint packed=uint(source.packed_q.x)|(uint(source.packed_q.y)<<16u);
    float3 n;float4 t;
    iw24_eye_source_decode(packed,n,t);
    precise float4 q=source.pose_q/65535.0;
    q=q*2.0;
    q=q-1.0;
    precise float4 pose=source.pose_q*(2.0/65535.0);
    pose=pose-1.0;
    float scale=f16tof32(uint(source.pose_scale.x));
    // 工作台本次全局模型旋转；文件原始q与列幅度不从归一化instance矩阵逆算。
    float3x3 workbench=engine_columns3(normalize(engine_column4(frame.model,0u).xyz),
        normalize(engine_column4(frame.model,1u).xyz),normalize(engine_column4(frame.model,2u).xyz));
    output.world_normal=mul(workbench,world_d591_reference_rotate(n,q));
    output.world_tangent=float4(mul(workbench,world_d591_reference_rotate_tangent(t.xyz,q)),t.w*input.normal0.w);
    output.mesh_normal=n;output.mesh_tangent=t;
    precise float3 x=float3(1.0-2.0*pose.y*pose.y-2.0*pose.z*pose.z,
        2.0*(pose.x*pose.y+pose.w*pose.z),2.0*(pose.x*pose.z-pose.w*pose.y));
    precise float3 y=float3(2.0*(pose.x*pose.y-pose.w*pose.z),
        1.0-2.0*pose.x*pose.x-2.0*pose.z*pose.z,2.0*(pose.y*pose.z+pose.w*pose.x));
    precise float3 z=float3(2.0*(pose.x*pose.z+pose.w*pose.y),
        2.0*(pose.y*pose.z-pose.w*pose.x),1.0-2.0*pose.x*pose.x-2.0*pose.y*pose.y);
    float divisor=length(y);
    output.object_axis_x=mul(workbench,x/divisor);
    output.object_axis_y=mul(workbench,y/divisor);
    output.object_axis_z=float4(mul(workbench,z/divisor),scale*divisor);
    return output;
}
VertexOutput world_d591_reference_vertex(VertexInput input,world_d591_reference_Input source,uint vertex:SV_VertexID){
    return world_d591_reference_values(input,source,vertex);
}
/** @brief 原R8乘C8.y系数减去自身混合项；本域C36.y.bit0确切关闭曝光臂。 */
PackedEyeAttributes evaluate_material(Surface s){
    PackedEyeAttributes a=iw24_evaluate_eye_frame(s,true,params.native_eye_tint_words,true);
    precise float3 emission=sample_native_d591_emission(a.iris_uv).rgb;
    uint word=params.native_d591_emission_words.y;
    float3 coefficients=f16tof32(uint3((word<<4u)&32752u,(word>>7u)&32752u,(word>>22u)<<5u));
    emission=coefficients*emission;
    precise float3 removed=emission*a.sclera_weight;
    a.native_emission=emission-removed;
    a.native_emission_enabled=1.0;
    return a;
}
