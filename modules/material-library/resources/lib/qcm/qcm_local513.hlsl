// Material-local PS513 single-layer record124 operations, migrated from the
// original qcm_local513.wgsl. Packet controls and native views remain instance
// inputs; runtime overrides, side/T/coverage and native lighting are not added.
// Inputs and inverse-square-root operands retain the original finite domain.
// There is no epsilon, Gram-Schmidt frame, strength clamp or frame repair.
struct qcm_local513_PreSideSurface {
    float3 pre_side_scene_layer_rgb;
    float encoded_s;
    float smoothness_g;
    float2 local_normal_xy;
    float visibility_b;
};
struct qcm_local513_NormalFrame {
    float3 signed_raw_geometric_normal;
    float3 signed_raw_tangent;
    float3 signed_raw_bitangent;
    float3 local_normal;
    float3 world_normal;
};
// PS1417-1430/1506-1509, PS2549-2556/2659-2674 and PS2731-2787.
// Keep tint-square/subtract/multiply/add stages and the two distinct reciprocal
// bit patterns. visibility_b is a private visibility lane, not environment AO.
qcm_local513_PreSideSurface qcm_local513_single_layer_surface(float4 color_sample,
    float4 normal_sample,uint tint_rgb_word,uint s_coefficient_word,uint g_normal_coefficient_word) {
    uint3 rgb_bytes=uint3(tint_rgb_word&255u,(tint_rgb_word>>8u)&255u,(tint_rgb_word>>16u)&255u);
    precise float3 tint=float3(rgb_bytes)*asfloat(0x3b808081u);
    precise float3 tint_squared=tint*tint;
    precise float3 tint_delta=tint_squared+float3(-1.0,-1.0,-1.0);
    precise float3 masked_delta=float3(1.0,1.0,1.0)*tint_delta;
    precise float3 tint_multiplier=masked_delta+float3(1.0,1.0,1.0);
    precise float3 layer_rgb=tint_multiplier*color_sample.rgb;
    float s_gain=float(s_coefficient_word&255u),s_bias=float((s_coefficient_word>>8u)&255u);
    precise float s_product=color_sample.a*s_gain;
    precise float s_shifted=s_product+s_bias;
    precise float encoded_s=s_shifted*asfloat(0x3b808080u);
    float g_gain=float(g_normal_coefficient_word&255u),g_bias=float((g_normal_coefficient_word>>8u)&255u);
    float normal_byte=float((g_normal_coefficient_word>>16u)&255u);
    precise float normal_strength=normal_byte*asfloat(0x3b808080u);
    precise float g_product=normal_sample.r*g_gain;
    precise float g_shifted=g_product+g_bias;
    precise float smoothness_g=g_shifted*asfloat(0x3b808080u);
    precise float2 ga_shifted=float2(normal_sample.g,normal_sample.a)+float2(-0.5,-0.5);
    precise float2 ga_scaled=ga_shifted*normal_strength;
    precise float2 ga_recentered=ga_scaled+float2(0.5,0.5);
    precise float2 ga_doubled=ga_recentered*float2(2.0,2.0);
    precise float2 ga_signed=ga_doubled+float2(-1.0,-1.0);
    precise float diagonal_sum=ga_signed.x+ga_signed.y;
    precise float diagonal_x=diagonal_sum*0.5;
    precise float diagonal_difference=ga_signed.x-ga_signed.y;
    precise float diagonal_y=diagonal_difference*0.5;
    precise float first_z=1.0-abs(diagonal_x);
    precise float diagonal_z=first_z-abs(diagonal_y);
    float3 diagonal=float3(diagonal_x,diagonal_y,diagonal_z);
    float inv_diagonal=rsqrt(dot(diagonal,diagonal));
    precise float2 decoded_xy=float2(diagonal_x*inv_diagonal,diagonal_y*inv_diagonal);
    float2 rotated_xy=float2(dot(decoded_xy,float2(1.0,0.0)),dot(decoded_xy,float2(0.0,1.0)));
    qcm_local513_PreSideSurface result={layer_rgb,encoded_s,smoothness_g,rotated_xy,normal_sample.b};return result;
}
// PREFIX c8.y is record+44, independently of layer c85 execution controls.
// Bit12 flips raw T/B only on a backface; raw Tw retains its magnitude.
qcm_local513_NormalFrame qcm_local513_normal_frame(float3 raw_n,float3 raw_t,float raw_tw,
    bool front_facing,uint prefix_c8_y,float2 normal_xy) {
    float face_sign=front_facing?1.0:-1.0;
    precise float3 signed_n=raw_n*face_sign;
    precise float cross_x=raw_n.y*raw_t.z-raw_n.z*raw_t.y;
    precise float cross_y=raw_n.z*raw_t.x-raw_n.x*raw_t.z;
    precise float cross_z=raw_n.x*raw_t.y-raw_n.y*raw_t.x;
    precise float3 raw_b=float3(cross_x,cross_y,cross_z)*raw_tw;
    float xy_squared=dot(normal_xy,normal_xy);
    precise float z_correction=xy_squared*asfloat(0x3f19999au);
    precise float local_z=1.0-z_correction;
    float3 local_source=float3(normal_xy,local_z);
    float inv_local=rsqrt(dot(local_source,local_source));
    precise float3 local_n=float3(inv_local*normal_xy.x,inv_local*normal_xy.y,local_z*inv_local);
    bool flip_tangent=(face_sign<0.0)&&((prefix_c8_y&4096u)!=0u);
    float tangent_sign=flip_tangent?-1.0:1.0;
    precise float3 signed_t=tangent_sign*raw_t,signed_b=tangent_sign*raw_b;
    precise float3 normal_term=local_n.z*signed_n,tangent_term=local_n.x*signed_t;
    precise float3 first=tangent_term+normal_term;
    precise float3 bitangent_term=local_n.y*signed_b;
    precise float3 world_source=first+bitangent_term;
    float inv_world=rsqrt(dot(world_source,world_source));
    precise float3 world_n=world_source*inv_world;
    qcm_local513_NormalFrame result={signed_n,signed_t,signed_b,local_n,world_n};return result;
}
