// Complete value records and forward-used function declarations.
struct qcm_Rare1aFScene {
    float time504w;float scene30x;float scene23x;float scene39z;float camera9x;float2 camera8zw;
    float camera5x;uint scene248z;uint scene24x;float sh_red108;float3 scene134;float3 scene135;float3 scene136;
    float3 selfvis97;qcm_Rare1aEGate gate;qcm_Rare1aEGate sh_gate;
};
struct qcm_Rare1aFInstance {
    uint4 packed225;uint control211;uint select208;uint subindex197;
    uint scope_flags1092;uint scope_frame1196;uint word189;uint word190;qcm_Rare1aEGate gate;
};
struct qcm_Rare1aFMesh {
    float2 uv119;float4 color121;float2 screen129;float clip_reciprocal_w132;
    float3 raw_normal116;float4 raw_tangent112;bool front_facing;
    qcm_Rare1aEGate geometry_gate;qcm_Rare1aEGate uv_gate;
};
struct qcm_Rare1aFAssetGates {
    qcm_Rare1aEGate c;qcm_Rare1aEGate n;qcm_Rare1aEGate side;qcm_Rare1aEGate tx;
    qcm_Rare1aEGate r81;qcm_Rare1aEGate r74;qcm_Rare1aEGate r5;qcm_Rare1aEGate noise;
};
struct qcm_Rare1aFChain {
    qcm_Rare1aFGeometry geometry;qcm_Rare1aPClass class_state;qcm_Rare1aFFirst first;
    qcm_Rare1aPFirstNormal normal;qcm_Rare1aPostLayer post;qcm_Rare1aPResponse response;uint computed;uint issues;
};
qcm_Rare1aFScene qcm_Rare1aFScene_make(float time504w, float scene30x, float scene23x, float scene39z, float camera9x, float2 camera8zw, float camera5x, uint scene248z, uint scene24x, float sh_red108, float3 scene134, float3 scene135, float3 scene136, float3 selfvis97, qcm_Rare1aEGate gate, qcm_Rare1aEGate sh_gate);
qcm_Rare1aFInstance qcm_Rare1aFInstance_make(uint4 packed225, uint control211, uint select208, uint subindex197, uint scope_flags1092, uint scope_frame1196, uint word189, uint word190, qcm_Rare1aEGate gate);
qcm_Rare1aFMesh qcm_Rare1aFMesh_make(float2 uv119, float4 color121, float2 screen129, float clip_reciprocal_w132, float3 raw_normal116, float4 raw_tangent112, bool front_facing, qcm_Rare1aEGate geometry_gate, qcm_Rare1aEGate uv_gate);
qcm_Rare1aFAssetGates qcm_Rare1aFAssetGates_make(qcm_Rare1aEGate c, qcm_Rare1aEGate n, qcm_Rare1aEGate side, qcm_Rare1aEGate tx, qcm_Rare1aEGate r81, qcm_Rare1aEGate r74, qcm_Rare1aEGate r5, qcm_Rare1aEGate noise);
float2 qcm_rare1a_f_address_uv(float2 uv);
qcm_Rare1aFChain qcm_rare1a_first_chain(qcm_Rare1aFRaw raw, qcm_Rare1aFInstance instance, qcm_Rare1aFScene scene, qcm_Rare1aFMesh mesh, qcm_Rare1aFAssetGates assets, qcm_Rare1aEGate sampler_gate, uint4 noise_view, SamplerState s9, SamplerState s11, Texture2DArray<float4> noise35, Texture2D<float4> r81, Texture2D<float4> r74, Texture2D<float4> color71, Texture2D<float4> normal72, Texture2D<float4> side78, Texture2D<float4> tx77, Texture2D<float4> mask5);
// requires: qcm_rare1a_first_layer
// Private bounded private material caller: actual texture operations -> original first/post-layer consumers.
// Requires first_layer + exact energy_transport + side_beer + post_layer. No entry or new renderer interface.
// All flags/count/bound handles must come from the same qualified own38 instance, uniformly for this draw.

qcm_Rare1aFScene qcm_Rare1aFScene_make(float time504w, float scene30x, float scene23x, float scene39z, float camera9x, float2 camera8zw, float camera5x, uint scene248z, uint scene24x, float sh_red108, float3 scene134, float3 scene135, float3 scene136, float3 selfvis97, qcm_Rare1aEGate gate, qcm_Rare1aEGate sh_gate) { qcm_Rare1aFScene result_struct = {time504w, scene30x, scene23x, scene39z, camera9x, camera8zw, camera5x, scene248z, scene24x, sh_red108, scene134, scene135, scene136, selfvis97, gate, sh_gate}; return result_struct; }

qcm_Rare1aFInstance qcm_Rare1aFInstance_make(uint4 packed225, uint control211, uint select208, uint subindex197, uint scope_flags1092, uint scope_frame1196, uint word189, uint word190, qcm_Rare1aEGate gate) { qcm_Rare1aFInstance result_struct = {packed225, control211, select208, subindex197, scope_flags1092, scope_frame1196, word189, word190, gate}; return result_struct; }

qcm_Rare1aFMesh qcm_Rare1aFMesh_make(float2 uv119, float4 color121, float2 screen129, float clip_reciprocal_w132, float3 raw_normal116, float4 raw_tangent112, bool front_facing, qcm_Rare1aEGate geometry_gate, qcm_Rare1aEGate uv_gate) { qcm_Rare1aFMesh result_struct = {uv119, color121, screen129, clip_reciprocal_w132, raw_normal116, raw_tangent112, front_facing, geometry_gate, uv_gate}; return result_struct; }

qcm_Rare1aFAssetGates qcm_Rare1aFAssetGates_make(qcm_Rare1aEGate c, qcm_Rare1aEGate n, qcm_Rare1aEGate side, qcm_Rare1aEGate tx, qcm_Rare1aEGate r81, qcm_Rare1aEGate r74, qcm_Rare1aEGate r5, qcm_Rare1aEGate noise) { qcm_Rare1aFAssetGates result_struct = {c, n, side, tx, r81, r74, r5, noise}; return result_struct; }

float2 qcm_rare1a_f_address_uv(float2 uv) {
    // Address safety only. Original computed/issues and qualification survive in the result.
    return select(qcm_rare1a_e_finite2(uv), uv, ((float2)(0.0)));
}
qcm_Rare1aFChain qcm_rare1a_first_chain(qcm_Rare1aFRaw raw, qcm_Rare1aFInstance instance, qcm_Rare1aFScene scene, qcm_Rare1aFMesh mesh, qcm_Rare1aFAssetGates assets, qcm_Rare1aEGate sampler_gate, uint4 noise_view, SamplerState s9, SamplerState s11, Texture2DArray<float4> noise35, Texture2D<float4> r81, Texture2D<float4> r74, Texture2D<float4> color71, Texture2D<float4> normal72, Texture2D<float4> side78, Texture2D<float4> tx77, Texture2D<float4> mask5) {
    qcm_Rare1aFChain r = (qcm_Rare1aFChain)0;
    // No varying return/discard before any implicit sample. Pure failed plans return only to this caller.
    qcm_Rare1aFPrimitive primitive = qcm_rare1a_f_primitive(instance.packed225,instance.control211,instance.select208,instance.subindex197,instance.gate);
    qcm_Rare1aFGeometry geometry = qcm_rare1a_f_geometry(mesh.screen129,mesh.clip_reciprocal_w132,scene.camera9x,scene.camera8zw,
        scene.scene134,scene.scene135,scene.scene136,mesh.raw_normal116,mesh.raw_tangent112,scene.selfvis97,scene.sh_red108,mesh.front_facing,mesh.geometry_gate);
    qcm_Rare1aPClass class_state = qcm_rare1a_p_class(scene.scene24x,scene.camera5x,scene.sh_red108,scene.gate,scene.gate,scene.sh_gate);
    uint3 noise_extent = noise_view.xyz; // actual bound engine_<noise_slot>_view_info(), never provider constant/UI/native assumption.
    float noise_values[4] = {(float)0, (float)0, (float)0, (float)0};uint noise_issues = 0u;
    qcm_Rare1aFNoisePlan np0 = qcm_rare1a_f_noise_plan(geometry.screen151,scene.scene39z,0u,scene.gate);
    int3 nc0 = qcm_rare1a_f_load_coord(np0,noise_extent);
    precise float nl0 = noise35.Load(int4(nc0.xy, nc0.z, 0)).r; // original F1244..1247, k=0; float R, no /255.
    noise_values[0u]=nl0;noise_issues|=np0.issues;
    if (np0.computed!=1u) {noise_issues|=1u;}
    if (any(np0.coord<((int3)(0)))||any(((uint3)(np0.coord))>=noise_extent)) {noise_issues|=8u;}
    if (!qcm_rare1a_e_finite(nl0)) {noise_issues|=4u;}
    qcm_Rare1aFNoisePlan np1 = qcm_rare1a_f_noise_plan(geometry.screen151,scene.scene39z,1u,scene.gate);
    int3 nc1 = qcm_rare1a_f_load_coord(np1,noise_extent);
    precise float nl1 = noise35.Load(int4(nc1.xy, nc1.z, 0)).r; // original F1244..1247, k=1; float R, no /255.
    noise_values[1u]=nl1;noise_issues|=np1.issues;
    if (np1.computed!=1u) {noise_issues|=1u;}
    if (any(np1.coord<((int3)(0)))||any(((uint3)(np1.coord))>=noise_extent)) {noise_issues|=8u;}
    if (!qcm_rare1a_e_finite(nl1)) {noise_issues|=4u;}
    qcm_Rare1aFNoisePlan np2 = qcm_rare1a_f_noise_plan(geometry.screen151,scene.scene39z,2u,scene.gate);
    int3 nc2 = qcm_rare1a_f_load_coord(np2,noise_extent);
    precise float nl2 = noise35.Load(int4(nc2.xy, nc2.z, 0)).r; // original F1244..1247, k=2; float R, no /255.
    noise_values[2u]=nl2;noise_issues|=np2.issues;
    if (np2.computed!=1u) {noise_issues|=1u;}
    if (any(np2.coord<((int3)(0)))||any(((uint3)(np2.coord))>=noise_extent)) {noise_issues|=8u;}
    if (!qcm_rare1a_e_finite(nl2)) {noise_issues|=4u;}
    qcm_Rare1aFNoisePlan np3 = qcm_rare1a_f_noise_plan(geometry.screen151,scene.scene39z,3u,scene.gate);
    int3 nc3 = qcm_rare1a_f_load_coord(np3,noise_extent);
    precise float nl3 = noise35.Load(int4(nc3.xy, nc3.z, 0)).r; // original F1244..1247, k=3; float R, no /255.
    noise_values[3u]=nl3;noise_issues|=np3.issues;
    if (np3.computed!=1u) {noise_issues|=1u;}
    if (any(np3.coord<((int3)(0)))||any(((uint3)(np3.coord))>=noise_extent)) {noise_issues|=8u;}
    if (!qcm_rare1a_e_finite(nl3)) {noise_issues|=4u;}
    // Actual runtime subset: word190==65535 selects original no-global-volume prelude.
    // Rejection is accumulated; mandatory original loop view and samples still execute before caller return.
    qcm_Rare1aFGeometry loop_view = qcm_rare1a_f_loop_view(geometry);
    precise float2 primary_uv = qcm_rare1a_f_address_uv(mesh.uv119);
    precise float r81_value = r81.Sample(s11, primary_uv).r; // F1414
    qcm_Rare1aFUV uv = qcm_rare1a_f_uv(raw,primitive,mesh.uv119,scene.time504w,scene.scene30x,
        instance.scope_flags1092,instance.scope_frame1196,instance.gate);
    precise float2 layer_uv = qcm_rare1a_f_address_uv(uv.uv1615);
    precise float r74_value = 0.0; // Unconsumed carrier only; no gate/sample in the original inactive R74 arm.
    if ((raw.layer[0u]&1024u)!=0u) {r74_value=r74.Sample(s11, layer_uv).r;} // F2290
    qcm_Rare1aFWeight weight = qcm_rare1a_f_weight(r81_value,mesh.color121.x,r74_value,raw.layer[0u],sampler_gate);
    qcm_Rare1aFDecode decoded = qcm_rare1a_f_decode(raw); // original mandatory raw decode prelude before C sample.
    precise float4 c_value = color71.Sample(s9, layer_uv); // F2642: actual C flag always on.
    qcm_Rare1aFColor color = qcm_rare1a_f_color(raw,decoded,uv,c_value,sampler_gate);
    // Original FLAGS9=0 E phi is 0; no invented E texture operation, but both coefficient adds above remain evaluated.
    precise float4 n_value = ((float4)(0.0));
    if ((raw.layer[0u]&256u)!=0u) {n_value=normal72.Sample(s9, layer_uv);} // F2843
    qcm_Rare1aFNormal normal = qcm_rare1a_f_normal(raw,n_value,sampler_gate);
    precise float4 side_value = side78.Sample(s11, layer_uv); // F2910
    uint4 words0 = uint4(raw.layer[0u], raw.layer[1u], raw.r8.y, raw.layer[8u]); // FLAGS,EXEC,R8y,R87x@172.
    uint4 words1 = uint4(raw.layer[6u], raw.layer[7u], raw.layer[10u], raw.layer[11u]); // @164,168,180,184.
    uint4 words2 = uint4(raw.layer[23u], 0u, 0u, 0u); // @232, other words unconsumed.
    qcm_Rare1aSide side = qcm_rare1a_f_side(words0,words1,words2,side_value,decoded);
    qcm_Rare1aFColorSide color_side = qcm_rare1a_f_color_side(color,decoded); // F2965..2990 before Tx.
    precise float3 tx_value = tx77.Sample(s11, layer_uv).rgb; // F3048
    qcm_Rare1aBeer beer = qcm_rare1a_beer(words0,words1,side,tx_value);
    precise float r5_value = mask5.Sample(s11, primary_uv).r; // F3725; actual R8y bit1/2 on, uses primary UV not layer UV.
    qcm_Rare1aFFirst first = qcm_rare1a_f_finish(raw,primitive,uv,color,normal,side,color_side,beer,weight.value,r5_value,
        scene.scene23x,noise_values,sampler_gate);
    uint asset_issues = qcm_rare1a_e_gate(assets.c,2u)|qcm_rare1a_e_gate(assets.side,2u)|qcm_rare1a_e_gate(assets.tx,2u)
        |qcm_rare1a_e_gate(assets.r81,2u)|qcm_rare1a_e_gate(assets.r5,2u)|qcm_rare1a_e_gate(assets.noise,2u);
    if ((raw.layer[0u]&256u)!=0u) {asset_issues|=qcm_rare1a_e_gate(assets.n,2u);}
    if ((raw.layer[0u]&1024u)!=0u) {asset_issues|=qcm_rare1a_e_gate(assets.r74,2u);}
    uint upstream_issues = asset_issues|noise_issues|loop_view.issues|class_state.issues|weight.issues|qcm_rare1a_e_gate(mesh.uv_gate,1u);
    if (any(noise_view.xyz==((uint3)(0u)))||noise_view.w==0u) {upstream_issues|=8u;} // Actual bound view/mip presence, not UI.
    if (loop_view.computed!=1u||class_state.computed!=1u||weight.computed!=1u) {upstream_issues|=1u;}
    if ((instance.word190&65535u)!=65535u) {upstream_issues|=16u;}
    if (!qcm_rare1a_e_finite2(mesh.uv119)||!qcm_rare1a_e_finite(mesh.color121.x)) {upstream_issues|=4u;}
    first.issues|=upstream_issues;if (first.issues!=0u) {first.computed=0u;first.first.computed=0u;first.first.issues|=first.issues;}
    // These are genuine consumers of the computed texture packet, never editable final attributes.
    qcm_Rare1aPFirstNormal world_normal = qcm_rare1a_f_world_normal(first.xy2816,geometry,mesh.raw_tangent112,raw.r8.y,
        mesh.geometry_gate,sampler_gate,raw.gate);
    qcm_Rare1aPSinglePlan single_plan = qcm_rare1a_p_single_plan(raw.r8.x,instance.word189,scene.camera5x,scene.scene248z,
        raw.gate,instance.gate,scene.gate,scene.gate);
    qcm_Rare1aPostLayer post = qcm_rare1a_p_single_phi(first.first,world_normal,single_plan);
    qcm_Rare1aPResponse response = qcm_rare1a_p_response(post,class_state,raw.r8,scene.scene24x,instance.gate,raw.gate);
    r.geometry=loop_view;r.class_state=class_state;r.first=first;r.normal=world_normal;r.post=post;r.response=response;
    r.issues=upstream_issues|first.issues|world_normal.issues|single_plan.issues|post.issues|response.issues;
    if (first.computed!=1u||world_normal.computed!=1u||single_plan.computed!=1u||post.computed!=1u||response.computed!=1u) {r.issues|=1u;}
    if (r.issues!=0u) {return r;}r.computed=1u;return r;
}