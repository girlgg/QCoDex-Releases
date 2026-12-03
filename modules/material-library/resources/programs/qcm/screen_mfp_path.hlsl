// requires: qcm_mfp_publish, qcm_mfp_workbench
// Camera-first-hit path adapter. P/G are published to the same typed views as
// raster MFP only after the complete path-lighting sample has been assembled.

struct MfpPathPublishVertex { float4 position:SV_Position; };
MfpPathPublishVertex vs_mfp_path_publish(uint vertex:SV_VertexID) {
    float2 position=float2(vertex==2u?3.0:-1.0,vertex==1u?3.0:-1.0);
    MfpPathPublishVertex output;
    output.position=float4(position,0.0,1.0);
    return output;
}
struct MfpPathPublishOutput {
    float3 non_diffuse:SV_Target0;
    float3 diffuse:SV_Target1;
    float4 p:SV_Target2;
    float2 g:SV_Target3;
};
/** @brief 完整路径样本发布到真实 typed 四附件；D0 与独立项保留原发布 clamp，P/G 由附件格式量化。 */
MfpPathPublishOutput fs_mfp_path_publish(MfpPathPublishVertex input) {
    uint2 pixel=uint2(input.position.xy);
    PathScreenSample sample_value=path_screen_samples[path_screen_index(pixel)];
    MfpPathPublishOutput output=(MfpPathPublishOutput)0;
    uint status=sample_value.metadata.x;
    float3 diffuse=min(sample_value.diffuse.rgb,32255.0);
    float3 non_diffuse=min(sample_value.radiance.rgb,32255.0);
    if((status&1u)!=0u) {
        output.non_diffuse=non_diffuse+(sample_value.metadata.z!=0u?0.0:diffuse*sample_value.sqrt_colour.rgb);
        output.p=sample_value.p;
        output.g=sample_value.g.xy;
    } else output.non_diffuse=sample_value.radiance.rgb+sample_value.diffuse.rgb*sample_value.sqrt_colour.rgb;
    if((status&2u)!=0u) output.diffuse=diffuse;
    uint word=(pixel.y*engine_preparation_extent.viewport.x+pixel.x)*4u;
    engine_preparation_mfp_status[word]=status;
    engine_preparation_mfp_status[word+1u]=0u;
    engine_preparation_mfp_status[word+2u]=0u;
    engine_preparation_mfp_status[word+3u]=0u;
    return output;
}
