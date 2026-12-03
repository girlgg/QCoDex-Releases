/** @brief 使用原位移半字和 R7 高度同步更新颜色与不透明深度的顶点位置。 */
VertexOutput qcm_map_world_displacement_vertex(VertexInput input) {
    VertexOutput output = engine_vertex_values(input);
    const uint packed = engine_mesh_source_buffer.Load(input.vertex_index * 4u);
    const float scale = f16tof32(packed & 65535u);
    const float texel_factor = f16tof32(packed >> 16u);
    if (scale == 0.0) {
        return output;
    }

    // MP VS8B3BF0 / SP VS1AB1CB 使用正视深、Y 投影倍率与原帧位移设置。
    const float3 projection_y = float3(engine_column4(frame.view_projection, 0u).y,
        engine_column4(frame.view_projection, 1u).y, engine_column4(frame.view_projection, 2u).y);
    const float source_scale = length(engine_column4(frame.model, 0u).xyz);
    const float view_depth = max(0.0001, output.clip_position.w / source_scale);
    uint width, height;
    world_displacement_texture.GetDimensions(width, height);
    // MP 08269983、08274B5A 与 SP 080E90F9、080F42A9 的普通默认值为 12、1、0.5。
    const float mip = log2(view_depth * texel_factor * float(width) / (length(projection_y) * 12.0)) + 0.5;
    const float red = sample_world_displacement_level(input.texcoords_01.zw, mip).r;
    const float displacement = (params.world_displacement_scale_bias.y + params.world_displacement_scale_bias.x * red)
        * scale / texel_factor;
    output.world_position += output.world_normal * (displacement * source_scale);
    output.clip_position = mul(frame.view_projection, float4(output.world_position, 1.0));
    return output;
}
