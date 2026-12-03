// 原始 t3 消费路径按相机距离缩减位移。源缓冲中的每个 float 已包含图集样本的 0.5 倍率。
VertexOutput terrain_displacement_vertex(VertexInput input, uint vertex : SV_VertexID) {
    VertexOutput output = engine_vertex_values(input);
    float offset = asfloat(engine_mesh_source_buffer.Load(vertex * 4u));
    float display_scale = length(engine_column4(frame.model, 0u).xyz);
    float distance_to_view = length(output.world_position - frame.camera_exposure.xyz) / display_scale;
    float weight = 1.0 - saturate(distance_to_view * params.distance_fade.x + params.distance_fade.y);
    float4x4 instance = engine_columns4(input.instance0, input.instance1, input.instance2, input.instance3);
    float3 direction = mul(mul(frame.model, instance), float4(input.normal, 0.0)).xyz;
    output.world_position += direction * (offset * weight);
    output.clip_position = mul(frame.view_projection, float4(output.world_position, 1.0));
    return output;
}
