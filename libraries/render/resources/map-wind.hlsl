struct WindPageUniform {
    float4 direction_speed_cell;
    float4 noise;
};
[[vk::binding(10, 0)]] ConstantBuffer<WindPageUniform> wind_page;
[[vk::binding(11, 0)]] Texture2D<float> wind_noise;
[[vk::binding(12, 0)]] SamplerState wind_sampler;
[[vk::binding(13, 0)]] RWTexture2D<float2> wind_write;

[numthreads(8, 8, 1)]
void cs_map_global_wind_page(uint3 cell : SV_DispatchThreadID) {
    const float cell_size = wind_page.direction_speed_cell.w;
    const float2 source_eye = engine_source_position(frame.camera_exposure.xyz).xy;
    const float2 origin = (floor(source_eye / cell_size) - 4.0) * cell_size;
    const float2 source_point = origin + (float2(cell.xy) + 0.5) * cell_size;
    const float texture_value = wind_noise.SampleLevel(wind_sampler, source_point * wind_page.noise.x, 0.0);
    const float angle = atan2(wind_page.direction_speed_cell.y, wind_page.direction_speed_cell.x);
    const float angular_offset = (2.0 * texture_value - 1.0) * wind_page.noise.y;
    const float encoded_turn = (6.2831854820251465 + angle + angular_offset) * 0.15915493667125702;
    const float encoded_speed = wind_page.direction_speed_cell.z * wind_page.noise.z;
    wind_write[cell.xy] = saturate(float2(fmod(encoded_turn, 1.0), encoded_speed));
}
