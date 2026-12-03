/** @brief PS95eb 自身两种 UV 域和传感输出；所有帧输入与 eye-relief varying 都须真实准备。 */
NativeScopeColourAttributes evaluate_material(Surface s){
    NativeScopeColourAttributes a;
    float3 primary=sample_scope_primary(s.uv).rgb;
    // This channel is the original VS855 eye-relief varying; provider refuses its absence.
    float3 relief=sample_scope_relief(s.material_values[0].xy).rgb;
    uint flags=params.native_scope_sensor_flags;
    bool sensor=(flags&3u)!=0u&&(flags&4u)==0u;
    if((flags&3u)!=0u&&(flags&4u)!=0u){
        precise float2 scale=params.native_scope_stable_scale*params.native_scope_stable_ratio;
        precise float2 coordinates=scale*s.fragment_position.xy;
        float screen_red=sample_native_scope_screen_level(coordinates,0.0).r;
        sensor=iw24_scope_sensor(flags,screen_red,params.native_scope_sensor_cutoff);
    }
    a.coefficient=iw24_scope_colour(primary,params.native_scope_colour_gain,relief,sensor);
    return a;
}
