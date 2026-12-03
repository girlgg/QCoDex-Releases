// requires: qcm_mfp_publish, qcm_mfp_workbench
// Actual owner primary hook; engine-owned composition supplies the feature scope.
/** @brief 由真实 primary hit、当前相机和冻结 controls 发布本样本的源局部 P/G，未把工作台参数声明为原生观测。 */
void material_path_screen_primary(Surface s, MaterialAttributes a, inout PathScreenSample sample_value) {
    sample_value.metadata.x|=1u;
    if(!a.material_valid) { sample_value.metadata.x|=4u; return; }
    qcm_MfpWorkbenchFrame adapter=qcm_mfp_workbench_frame(params.preview_mfp_phase_policy);
    if(adapter.issues!=0u) { sample_value.metadata.x|=adapter.issues<<2u; return; }
    float4 clip=mul(frame.view_projection,float4(s.world_position,1.0));
    qcm_MfpPublishMaterial material={surface_lit_diffuse(a),a.screen_mean_free_path,
        a.screen_mfp_presence,a.screen_aggregate_wet};
    qcm_MfpPublishFrame view={rcp(clip.w)*adapter.source_scale,
        1.0/float(frame.viewport.x*2u),adapter.tan_half_fov.x,
        params.preview_mfp_controls.x,params.preview_mfp_controls.y};
    qcm_MfpPublishResult published=qcm_mfp_publish(material,view);
    if(published.issues!=0u) { sample_value.metadata.x|=published.issues<<2u; return; }
    sample_value.sqrt_colour=float4(published.sqrt_color,1.0);
    if(published.write_p) sample_value.p=published.p;
    sample_value.g=float4(published.g,a.screen_aggregate_wet>=1.0?0.0:1.0,0.0);
    sample_value.metadata.z=published.publish_128;
}
